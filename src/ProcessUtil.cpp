#include "ProcessUtil.h"

#include <algorithm>
#include <thread>
#include <vector>

namespace {

// 把管道内容读到内存，读到 EOF 或出错为止。
// 子进程退出后其写端关闭，ReadFile 返回 0，线程自然结束。
void ReadPipeToEnd(HANDLE h, std::string& out) {
    char buf[8192] = {};
    for (;;) {
        DWORD read = 0;
        if (!ReadFile(h, buf, static_cast<DWORD>(sizeof(buf)), &read, nullptr) || read == 0) {
            break;
        }
        out.append(buf, static_cast<size_t>(read));
    }
    CloseHandle(h);
}

// 把输入写入 stdin 管道。
// 【断管处理】子进程可能提前退出（例如输入格式不合法直接 return），
// 此时管道读端已关闭，WriteFile 会返回 ERROR_BROKEN_PIPE。
// 这是完全正常的现象：直接停止写入即可，绝不能阻塞或当成致命错误，
// 否则工作线程会永久卡死在写入上。
void WritePipeAndClose(HANDLE h, const std::string& data) {
    size_t offset = 0;
    while (offset < data.size()) {
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(
            data.size() - offset, static_cast<size_t>(65536)));
        DWORD written = 0;
        if (!WriteFile(h, data.data() + offset, chunk, &written, nullptr) || written == 0) {
            break;  // 断管 / 写入失败：立即停止
        }
        offset += static_cast<size_t>(written);
    }
    CloseHandle(h);
}

void CloseIf(HANDLE& h) {
    if (h != nullptr) {
        CloseHandle(h);
        h = nullptr;
    }
}

}  // namespace

std::wstring QuotePath(const std::wstring& path) {
    if (path.find(L' ') == std::wstring::npos) {
        return path;
    }
    return L"\"" + path + L"\"";
}

ProcResult RunProcess(const std::wstring& commandLine, const std::string& inputText,
                      DWORD timeoutMs, const std::atomic<bool>* cancelFlag,
                      const std::wstring& workingDir) {
    ProcResult result;

    SECURITY_ATTRIBUTES sa = {};
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = nullptr;
    sa.bInheritHandle = TRUE;

    HANDLE hInR = nullptr;
    HANDLE hInW = nullptr;
    HANDLE hOutR = nullptr;
    HANDLE hOutW = nullptr;
    HANDLE hErrR = nullptr;
    HANDLE hErrW = nullptr;

    if (!CreatePipe(&hInR, &hInW, &sa, 0) ||
        !CreatePipe(&hOutR, &hOutW, &sa, 0) ||
        !CreatePipe(&hErrR, &hErrW, &sa, 0)) {
        result.error = L"创建管道失败";
        CloseIf(hInR); CloseIf(hInW);
        CloseIf(hOutR); CloseIf(hOutW);
        CloseIf(hErrR); CloseIf(hErrW);
        return result;
    }

    // 只让子进程持有它的那一端；父进程端必须标记为不可继承，
    // 否则子进程退出后父进程端仍"开着"，读线程永远等不到 EOF。
    SetHandleInformation(hInW, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(hOutR, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(hErrR, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.hStdInput = hInR;
    si.hStdOutput = hOutW;
    si.hStdError = hErrW;
    si.wShowWindow = SW_HIDE;

    PROCESS_INFORMATION pi = {};
    std::wstring cmd = commandLine;
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');

    // 用 Job 对象托管整棵进程树：超时/取消时能连同孙进程一起终止。
    // 否则孙进程会继续持有管道写端，读线程永远等不到 EOF，join 卡死。
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job != nullptr) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jinfo = {};
        jinfo.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jinfo, sizeof(jinfo));
    }

    // CREATE_SUSPENDED：先挂起，加入 Job 后再恢复，避免进程在加入 Job 前就派生子进程
    const BOOL created = CreateProcessW(
        nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW | CREATE_SUSPENDED,
        nullptr,
        workingDir.empty() ? nullptr : workingDir.c_str(),
        &si, &pi);

    if (!created) {
        const DWORD err = GetLastError();
        // 直接用 std::wstring 拼接：命令行可能很长，绝不能用固定缓冲区 + swprintf_s
        // （缓冲区不足时 CRT 会 __fastfail，导致程序无提示闪退）。
        result.error = L"启动进程失败，错误码 " + std::to_wstring(err) +
                       L"：" + commandLine;
        CloseIf(hInR); CloseIf(hInW);
        CloseIf(hOutR); CloseIf(hOutW);
        CloseIf(hErrR); CloseIf(hErrW);
        if (job != nullptr) CloseHandle(job);
        return result;
    }
    if (job != nullptr) {
        AssignProcessToJobObject(job, pi.hProcess);  // 失败则退回 TerminateProcess
    }
    ResumeThread(pi.hThread);

    result.started = true;
    // 父进程不再需要子进程的那一端
    CloseIf(hInR);
    CloseIf(hOutW);
    CloseIf(hErrW);

    // 三个方向并发处理，避免"写满 stdin 管道等子进程读 / 子进程写满 stdout
    // 管道等父进程读"的互相死锁。
    std::string outData;
    std::string errData;
    std::thread tOut(ReadPipeToEnd, hOutR, std::ref(outData));
    std::thread tErr(ReadPipeToEnd, hErrR, std::ref(errData));
    std::thread tIn(WritePipeAndClose, hInW, std::cref(inputText));
    hOutR = nullptr;
    hErrR = nullptr;
    hInW = nullptr;

    const ULONGLONG begin = GetTickCount64();
    bool finished = false;
    for (;;) {
        const DWORD wait = WaitForSingleObject(pi.hProcess, 100);
        if (wait == WAIT_OBJECT_0) {
            finished = true;
            break;
        }
        if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_relaxed)) {
            result.cancelled = true;
            if (job != nullptr) TerminateJobObject(job, 1);
            TerminateProcess(pi.hProcess, 1);
            break;
        }
        if (GetTickCount64() - begin >= static_cast<ULONGLONG>(timeoutMs)) {
            result.timedOut = true;  // 超时强制结束进程
            if (job != nullptr) TerminateJobObject(job, 1);
            TerminateProcess(pi.hProcess, 1);
            break;
        }
    }
    if (!finished) {
        WaitForSingleObject(pi.hProcess, 2000);
    }
    result.elapsedMs = GetTickCount64() - begin;

    DWORD code = 0;
    if (GetExitCodeProcess(pi.hProcess, &code)) {
        result.exitCode = code;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    // 关闭 Job（KILL_ON_JOB_CLOSE）：清理任何仍存活的孙进程，
    // 它们持有的管道写端随之关闭，下面的 join 才不会永久阻塞。
    if (job != nullptr) {
        CloseHandle(job);
    }

    // 进程已结束，管道写端关闭，三个 I/O 线程都会读到 EOF / 断管并退出。
    tIn.join();
    tOut.join();
    tErr.join();

    result.stdoutData = std::move(outData);
    result.stderrData = std::move(errData);
    return result;
}

std::wstring DetectCppStandard(const std::wstring& gppPath, DWORD timeoutMs,
                               const std::atomic<bool>* cancelFlag) {
    // 用一段最小合法源码做仅语法检查，逐个尝试候选标准，取支持的最高版本。
    // 这样老编译器（TDM-GCC 4.9.2 等）不会因不认识 -std=c++17 而编译失败。
    static const wchar_t* candidates[] = {L"c++17", L"c++14", L"c++11"};
    const std::string probe = "int main(){return 0;}\n";
    for (const wchar_t* name : candidates) {
        if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_relaxed)) {
            return std::wstring();
        }
        const std::wstring cmd = QuotePath(gppPath) + L" -std=" + name +
                                 L" -x c++ -fsyntax-only -";
        const ProcResult probeResult = RunProcess(cmd, probe, timeoutMs, cancelFlag);
        if (probeResult.started && probeResult.exitCode == 0 && !probeResult.cancelled &&
            !probeResult.timedOut) {
            return std::wstring(L"-std=") + name;
        }
    }
    return std::wstring();  // 都不支持：不传 -std，用编译器默认
}

ProcResult CompileSource(const std::wstring& gppPath, const std::wstring& cppPath,
                         const std::wstring& exePath, const std::wstring& workDir,
                         const std::wstring& stdFlag, DWORD timeoutMs,
                         const std::atomic<bool>* cancelFlag) {
    std::wstring cmd = QuotePath(gppPath);
    cmd += L" \"" + cppPath + L"\" " + stdFlag + L" -O2 -o \"" + exePath + L"\"";
    return RunProcess(cmd, std::string(), timeoutMs, cancelFlag, workDir);
}

ProcResult RunStdProgram(const std::wstring& exePath, const std::string& inputText,
                         DWORD timeoutMs, const std::atomic<bool>* cancelFlag) {
    return RunProcess(L"\"" + exePath + L"\"", inputText, timeoutMs, cancelFlag);
}
