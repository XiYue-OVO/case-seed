#include "AutoUpdate.h"

#include "Config.h"

#include <shellapi.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

constexpr const wchar_t* kOldPrefix = L"CaseSeed.exe.old-";
constexpr const wchar_t* kFromArg = L"--updated-from=";
constexpr const wchar_t* kOldPidArg = L"--old-pid=";

// ---------------- 基础工具 ----------------

std::wstring SelfPath() {
    wchar_t buf[MAX_PATH] = {};
    const DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return std::wstring(buf, len);
}

std::wstring SelfDir() {
    const std::wstring self = SelfPath();
    const size_t pos = self.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? std::wstring() : self.substr(0, pos + 1);
}

bool PathExists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool IsDirectory(const std::wstring& path) {
    const DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

// 轻量更新日志（写在 <exe目录>\CaseSeed\update.log，不污染其它位置）
void UpdateLog(const std::wstring& text) {
    const std::wstring path = cs::AppDataDir() + L"update.log";
    FILE* fp = nullptr;
    if (_wfopen_s(&fp, path.c_str(), L"ab") != 0 || fp == nullptr) {
        return;
    }
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t stamp[64] = {};
    swprintf_s(stamp, _countof(stamp), L"[%04d-%02d-%02d %02d:%02d:%02d] ",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    const std::string line = cs::WideToUtf8(std::wstring(stamp) + text + L"\r\n");
    fwrite(line.data(), 1, line.size(), fp);
    fclose(fp);
}

// 至少是"非空且带 MZ 头"的 PE 文件（不做完整签名校验）
bool IsValidPeFile(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) return false;
    if ((fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) return false;
    // 太小的文件不可能是有效 exe
    if (fad.nFileSizeHigh == 0 && fad.nFileSizeLow < 1024) return false;

    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    unsigned char mz[2] = {};
    DWORD read = 0;
    const bool okRead = ReadFile(h, mz, 2, &read, nullptr) != FALSE;
    CloseHandle(h);
    return okRead && read == 2 && mz[0] == 'M' && mz[1] == 'Z';
}

// 永久删除目录（递归）。失败不报错，调用方决定是否记录日志。
bool RemoveDirRecursive(const std::wstring& dir) {
    if (!PathExists(dir)) return true;
    std::wstring from = dir;
    from.push_back(L'\0');
    from.push_back(L'\0');
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    // 不加 FOF_ALLOWUNDO：更新残留无需进回收站
    op.fFlags = FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOF_NOCONFIRMMKDIR;
    const int rc = SHFileOperationW(&op);
    return rc == 0 && !op.fAnyOperationsAborted;
}

// 删除文件并重试若干次：旧进程的 exe 映像在进程完全退出前仍占用该文件，
// 直接删除会失败（ERROR_SHARING_VIOLATION / ACCESS_DENIED）。
bool DeleteFileWithRetry(const std::wstring& path, int attempts, DWORD intervalMs) {
    for (int i = 0; i < attempts; ++i) {
        if (DeleteFileW(path.c_str())) return true;
        if (!PathExists(path)) return true;  // 已经不存在，视为成功
        if (i + 1 < attempts) Sleep(intervalMs);
    }
    return !PathExists(path);
}

// 等待指定的旧进程退出（最多 timeoutMs 毫秒）
void WaitForProcessExit(DWORD pid, DWORD timeoutMs) {
    if (pid == 0) return;
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (h == nullptr) return;
    WaitForSingleObject(h, timeoutMs);
    CloseHandle(h);
}

// 清理上次残留的 CaseSeed.exe.old-*（强杀进程等场景）
void CleanupOldFiles(const std::wstring& exeDir) {
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((exeDir + kOldPrefix + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
        const std::wstring p = exeDir + fd.cFileName;
        if (!DeleteFileWithRetry(p, 10, 200) && PathExists(p)) {
            UpdateLog(L"清理残留退避文件失败: " + p);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

// 在 NewVision 目录里找第一个合法的 exe
bool FindValidNewExe(const std::wstring& nvDir, std::wstring& outExe) {
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((nvDir + L"*.exe").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
        const std::wstring p = nvDir + fd.cFileName;
        if (IsValidPeFile(p)) {
            outExe = p;
            found = true;
            break;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

// 解析 --updated-from=<退避文件名>。只接受纯文件名（防路径穿越）。
bool GetUpdatedFromArg(std::wstring& fileName) {
    const std::wstring cmd = GetCommandLineW();
    const size_t pos = cmd.find(kFromArg);
    if (pos == std::wstring::npos) return false;
    size_t start = pos + wcslen(kFromArg);
    if (start < cmd.size() && cmd[start] == L'"') ++start;
    size_t end = start;
    while (end < cmd.size() && cmd[end] != L'"' && cmd[end] != L' ') ++end;
    std::wstring name = cmd.substr(start, end - start);
    if (name.empty()) return false;
    // 安全：必须是退避文件名，且不含路径分隔符
    if (name.find_first_of(L"\\/:") != std::wstring::npos) return false;
    if (name.rfind(kOldPrefix, 0) != 0) return false;
    fileName = name;
    return true;
}

// 解析 --old-pid=<旧进程 PID>，用于等待旧进程完全退出后再删退避文件
DWORD GetOldPidArg() {
    const std::wstring cmd = GetCommandLineW();
    const size_t pos = cmd.find(kOldPidArg);
    if (pos == std::wstring::npos) return 0;
    const size_t start = pos + wcslen(kOldPidArg);
    size_t end = start;
    while (end < cmd.size() && cmd[end] != L'"' && cmd[end] != L' ') ++end;
    if (end <= start) return 0;
    const std::wstring num = cmd.substr(start, end - start);
    for (const wchar_t c : num) {
        if (c < L'0' || c > L'9') return 0;  // 非法则忽略
    }
    return static_cast<DWORD>(wcstoul(num.c_str(), nullptr, 10));
}

// 生成不冲突的退避文件名
std::wstring MakeUniqueOldName(const std::wstring& exeDir) {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t suffix[64] = {};
    swprintf_s(suffix, _countof(suffix), L"%04d%02d%02d_%02d%02d%02d",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::wstring name = std::wstring(kOldPrefix) + suffix;
    int n = 1;
    while (PathExists(exeDir + name)) {
        name = std::wstring(kOldPrefix) + suffix + L"_" + std::to_wstring(n++);
    }
    return name;
}

void ShowUpdateMessage(const wchar_t* text, UINT icon) {
    MessageBoxW(nullptr, text, L"CaseSeed 更新", MB_OK | icon);
}

// 执行替换。返回 true 表示已启动新进程（调用方应退出）。
bool PerformReplace(const std::wstring& exeDir, const std::wstring& newExe) {
    const std::wstring currentExe = exeDir + L"CaseSeed.exe";
    const std::wstring oldName = MakeUniqueOldName(exeDir);
    const std::wstring oldPath = exeDir + oldName;

    // 阶段 1-1：把正在运行的 exe 改名（运行中的 exe 允许 rename，同卷内）
    if (!MoveFileW(currentExe.c_str(), oldPath.c_str())) {
        const DWORD err = GetLastError();
        UpdateLog(L"重命名当前 exe 失败，错误码 " + std::to_wstring(err));
        if (err == ERROR_ACCESS_DENIED || err == ERROR_WRITE_PROTECT) {
            // 典型：安装在 Program Files 等只读目录
            ShowUpdateMessage(
                L"当前目录不可写，自动更新跳过。\n\n"
                L"请手动以管理员身份替换 CaseSeed.exe（新版本已保留在 CaseSeed\\CaseSeedNewVision\\）。",
                MB_ICONWARNING);
        } else {
            ShowUpdateMessage(L"自动更新失败，旧版本已恢复。", MB_ICONWARNING);
        }
        return false;  // 正常启动旧版本
    }

    // 阶段 1-2：把新 exe 复制到原文件名
    if (!CopyFileW(newExe.c_str(), currentExe.c_str(), FALSE)) {
        const DWORD err = GetLastError();
        DeleteFileW(currentExe.c_str());            // 清理可能的半成品
        MoveFileW(oldPath.c_str(), currentExe.c_str());  // 回滚
        UpdateLog(L"复制新 exe 失败，错误码 " + std::to_wstring(err) + L"，已回滚");
        ShowUpdateMessage(L"自动更新失败，旧版本已恢复。", MB_ICONWARNING);
        return false;
    }

    // 阶段 2：启动新进程，传入退避文件名与旧进程 PID。
    // 旧进程 PID 供新进程等待其完全退出后再删除退避文件
    // （运行中的 exe 映像会占用该文件，不等待会导致删除失败）。
    const std::wstring cmd = L"\"" + currentExe + L"\" " + kFromArg + oldName +
                             L" " + kOldPidArg + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');
    const BOOL started = CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE, 0,
                                        nullptr, exeDir.c_str(), &si, &pi);
    if (!started) {
        const DWORD err = GetLastError();
        DeleteFileW(currentExe.c_str());
        MoveFileW(oldPath.c_str(), currentExe.c_str());  // 回滚
        UpdateLog(L"启动新版本失败，错误码 " + std::to_wstring(err) + L"，已回滚");
        ShowUpdateMessage(L"自动更新失败，旧版本已恢复。", MB_ICONWARNING);
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    UpdateLog(L"已启动新版本，退避文件: " + oldName);
    ExitProcess(0);  // 旧进程立即退出
    return true;     // 不会执行到这里
}

}  // namespace

bool RunAutoUpdateOnStartup() {
    const std::wstring exeDir = SelfDir();
    if (exeDir.empty()) return false;
    const std::wstring nvDir = cs::AppDataDir() + L"CaseSeedNewVision\\";

    // 0) 本次是"更新后启动"：清理退避文件与下载目录，然后正常初始化
    std::wstring fromFile;
    if (GetUpdatedFromArg(fromFile)) {
        // 旧进程的 exe 映像在它完全退出前仍占用退避文件，必须先等它退出
        const DWORD oldPid = GetOldPidArg();
        if (oldPid != 0) {
            WaitForProcessExit(oldPid, 15000);
        }
        const std::wstring oldPath = exeDir + fromFile;
        if (!DeleteFileWithRetry(oldPath, 20, 250) && PathExists(oldPath)) {
            UpdateLog(L"删除退避文件失败（下次启动再试）: " + oldPath);
        } else {
            UpdateLog(L"已删除退避文件: " + fromFile);
        }
        if (!RemoveDirRecursive(nvDir)) {
            UpdateLog(L"清理 CaseSeedNewVision 失败（忽略）");
        }

        // 本次是"由旧版本自动更新上来的新版本"首次启动：打开该版本的 release 页面。
        // （只有正式版才会走到自动替换，因此这里打开的一定是正式版）
        const std::wstring url =
            L"https://gitee.com/MC_XiYue_OvO/case-seed/releases/tag/" +
            std::wstring(kAppVersion);
        UpdateLog(L"打开版本发布页: " + url);
        ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    // 1) 每次启动都尝试清理残留的 .old-*（强杀/清理失败遗留）
    CleanupOldFiles(exeDir);

    // 2) 本进程若从 CaseSeedNewVision 目录启动（用户手动双击新版），不触发替换。
    //    用自身目录的叶子名判断，避免 AppDataDir 在嵌套场景下算错。
    std::wstring dirLeaf = exeDir;
    while (!dirLeaf.empty() && (dirLeaf.back() == L'\\' || dirLeaf.back() == L'/')) {
        dirLeaf.pop_back();
    }
    const size_t sep = dirLeaf.find_last_of(L"\\/");
    const std::wstring leaf = (sep == std::wstring::npos) ? dirLeaf : dirLeaf.substr(sep + 1);
    if (_wcsicmp(leaf.c_str(), L"CaseSeedNewVision") == 0) {
        return false;
    }

    // 3) 没有待更新目录 → 正常启动
    if (!IsDirectory(nvDir)) return false;

    // 4) 目录存在但无合法 exe（空目录 / 损坏文件）→ 删掉它再正常启动
    std::wstring newExe;
    if (!FindValidNewExe(nvDir, newExe)) {
        UpdateLog(L"CaseSeedNewVision 内无有效 exe，删除该目录");
        RemoveDirRecursive(nvDir);
        return false;
    }

    // 5) 执行替换
    UpdateLog(L"发现待更新 exe: " + newExe);
    return PerformReplace(exeDir, newExe);
}
