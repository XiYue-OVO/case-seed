#include "Worker.h"

#include "ProcessUtil.h"
#include "RandomGen.h"
#include "ZipWriter.h"

#include <shellapi.h>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

namespace {

std::atomic<bool> g_running{false};
std::atomic<bool> g_cancel{false};
std::unique_ptr<WorkerParams> g_params;
HANDLE g_thread = nullptr;  // 工作线程句柄（保留到下一次启动或退出时等待）

void PostLog(HWND hwnd, LogLevel level, const std::wstring& text) {
    auto* entry = new LogEntry{level, text};
    if (!PostMessageW(hwnd, WM_APP_LOG, 0, reinterpret_cast<LPARAM>(entry))) {
        delete entry;  // 投递失败，避免内存泄漏
    }
}

void PostProgress(HWND hwnd, int current, int total) {
    PostMessageW(hwnd, WM_APP_PROGRESS, static_cast<WPARAM>(current),
                 static_cast<LPARAM>(total));
}

void PostDone(HWND hwnd, bool ok) {
    PostMessageW(hwnd, WM_APP_DONE, ok ? 1 : 0, 0);
}

std::wstring ErrorText(DWORD err) {
    wchar_t* raw = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                       FORMAT_MESSAGE_IGNORE_INSERTS,
                   nullptr, err, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                   reinterpret_cast<LPWSTR>(&raw), 0, nullptr);
    std::wstring text = (raw != nullptr) ? raw : L"";
    if (raw != nullptr) {
        LocalFree(raw);
    }
    return cs::Trim(text);
}

std::wstring IndexTag(int i) {
    return L"第 " + std::to_wstring(i) + L" 个样例";
}

bool FileExists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

void PostZipError(HWND hwnd, const std::wstring& reason) {
    auto* text = new std::wstring(reason);
    if (!PostMessageW(hwnd, WM_APP_ZIP_ERROR, 0, reinterpret_cast<LPARAM>(text))) {
        delete text;
    }
}

// 读取文件全部字节（打包 .in/.out 用）
std::vector<uint8_t> ReadAllBytes(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::vector<uint8_t>();
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(file)),
                                std::istreambuf_iterator<char>());
}

// 把目录下的所有文件移至回收站（保留目录本身）
// 用 SHFileOperationW + FOF_ALLOWUNDO，符合"移至回收站"而非永久删除。
bool MoveFilesToRecycleBin(const std::wstring& dir) {
    std::wstring fileList;
    WIN32_FIND_DATAW fd{};
    const std::wstring pattern = cs::JoinPath(dir, L"*");
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) {
        return true;  // 目录不存在或无文件，视为已清空
    }
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        fileList += cs::JoinPath(dir, fd.cFileName);
        fileList.push_back(L'\0');
    } while (FindNextFileW(hFind, &fd));
    FindClose(hFind);

    if (fileList.empty()) return true;
    fileList.push_back(L'\0');  // 双 null 结尾

    SHFILEOPSTRUCTW op{};
    op.hwnd = nullptr;
    op.wFunc = FO_DELETE;
    op.pFrom = fileList.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT |
                FOF_NOERRORUI | FOF_NOCONFIRMMKDIR;
    const int result = SHFileOperationW(&op);
    return result == 0 && !op.fAnyOperationsAborted;
}

DWORD WINAPI WorkerThread(LPVOID) {
    HWND hwnd = nullptr;
    bool allOk = true;

    std::wstring tempDir;
    std::wstring cppPath;
    std::wstring stdExePath;
    // 标程 exe 是否由本程序编译生成：只有这种临时产物才在结束时删除；
    // 用户"已有 exe"模式提供的标程必须原样保留。
    bool ownStdExe = false;
    std::wstring dataTmpDir;  // 生成数据中转目录，结束时清空

    if (g_params) {
        const WorkerParams& p = *g_params;
        hwnd = p.notifyHwnd;

        // ---- 随机种子：空则取系统时间，日志中显式输出便于复现 ----
        std::wstring seed = p.seed;
        if (seed.empty()) {
            seed = std::to_wstring(GetTickCount64()) + L"_" +
                   std::to_wstring(static_cast<unsigned long>(GetCurrentProcessId()));
        }
        PostLog(hwnd, LogLevel::Info, L"随机种子: " + seed + L"（在“选项”填入相同值可复现）");

        // ---- 生成前检查：所有占位符必须已配置 ----
        for (const auto& name : CollectPlaceholderNames(p.doc)) {
            const auto it = p.configs.find(name);
            if (it == p.configs.end() || !it->second.configured) {
                PostLog(hwnd, LogLevel::Error,
                        L"占位符 $" + name + L"$ 尚未配置类型与范围，请右键或在列表中设置。");
                allOk = false;
                break;
            }
        }

        // ---- 准备标程 ----
        if (allOk && p.needOut) {
            if (p.cfg.sourceMode) {
                wchar_t tmpBuf[MAX_PATH] = {};
                GetTempPathW(MAX_PATH, tmpBuf);
                tempDir = std::wstring(tmpBuf) + L"CaseSeed_" +
                          std::to_wstring(static_cast<unsigned long>(GetCurrentProcessId())) +
                          L"_" + std::to_wstring(GetTickCount64()) + L"\\";
                CreateDirectoryW(tempDir.c_str(), nullptr);
                cppPath = tempDir + L"solution.cpp";
                stdExePath = tempDir + L"solution.exe";
                ownStdExe = true;  // 临时编译产物，结束时删除

                std::wstring err;
                if (!cs::WriteTextFile(cppPath, p.sourceCode, false, &err)) {
                    PostLog(hwnd, LogLevel::Error, err);
                    allOk = false;
                } else {
                    // 探测编译器支持的最高 C++ 标准：老版本 g++（如 TDM-GCC 4.9.2）
                    // 不认识 -std=c++17，自动降级到 c++14 / c++11。
                    const std::wstring stdFlag =
                        DetectCppStandard(p.cfg.gppPath, 15000, &g_cancel);
                    if (stdFlag.empty()) {
                        PostLog(hwnd, LogLevel::Warning,
                                L"未能探测到可用的 C++ 标准，将使用编译器默认标准。");
                    } else if (stdFlag != L"-std=c++17") {
                        PostLog(hwnd, LogLevel::Info,
                                L"编译器不支持 C++17，已自动降级为 " + stdFlag);
                    }
                    const std::wstring command = QuotePath(p.cfg.gppPath) + L" \"" + cppPath +
                                                 L"\" " + stdFlag + L" -O2 -o \"" +
                                                 stdExePath + L"\"";
                    PostLog(hwnd, LogLevel::Info, L"编译命令: " + command);
                    const ProcResult compile = CompileSource(
                        p.cfg.gppPath, cppPath, stdExePath, tempDir, stdFlag, 120000, &g_cancel);
                    if (!compile.started) {
                        PostLog(hwnd, LogLevel::Error, L"无法启动编译器: " + compile.error);
                        allOk = false;
                    } else if (compile.cancelled) {
                        PostLog(hwnd, LogLevel::Warning, L"编译已被取消。");
                        allOk = false;
                    } else if (compile.exitCode != 0) {
                        PostLog(hwnd, LogLevel::Error, L"标程编译失败（退出码 " +
                                                           std::to_wstring(compile.exitCode) + L"）：");
                        std::wstring compilerLog = cs::Utf8ToWide(compile.stderrData);
                        if (compilerLog.empty()) {
                            compilerLog = cs::Utf8ToWide(compile.stdoutData);
                        }
                        if (compilerLog.empty()) {
                            compilerLog = L"（编译器未输出错误信息）";
                        }
                        PostLog(hwnd, LogLevel::Error, cs::Trim(compilerLog));
                        allOk = false;
                    } else {
                        PostLog(hwnd, LogLevel::Success, L"标程编译成功。");
                    }
                }
            } else {
                stdExePath = p.cfg.exePath;
                ownStdExe = false;  // 用户提供的标程，绝不能删除
                if (!FileExists(stdExePath)) {
                    PostLog(hwnd, LogLevel::Error, L"找不到标程可执行文件: " + stdExePath);
                    allOk = false;
                }
            }
        }

        // ---- 逐样例生成 / 运行 ----
        if (allOk) {
            // 临时目录：<exe目录>\CaseSeed\CaseSeedOIDataTmp（不硬编码盘符）。
            // 是否有残留文件已由 UI 线程在启动前检查并处理，这里只需确保目录存在。
            dataTmpDir = cs::TempDataDir();
            CreateDirectoryW(dataTmpDir.c_str(), nullptr);

            const int total = p.cfg.sampleCount;
            const DWORD timeoutMs = static_cast<DWORD>(p.cfg.timeoutSec) * 1000u;

            for (int i = 1; i <= total; ++i) {
                if (g_cancel.load(std::memory_order_relaxed)) {
                    PostLog(hwnd, LogLevel::Warning, L"已取消生成。");
                    allOk = false;
                    break;
                }

                const std::wstring sampleSeed =
                    seed + L"#" + std::to_wstring(i);  // 每份样例独立、整体可复现
                const std::wstring baseName = L"T" + std::to_wstring(i);
                // 生成到固定临时目录，不在输出目录留下散落文件
                const std::wstring inPath =
                    cs::JoinPath(dataTmpDir, baseName + L".in");
                const std::wstring outPath =
                    cs::JoinPath(dataTmpDir, baseName + L".out");

                // needOut 也必须先生成 .in：标程的输入就是这个文件，
                // 否则"仅运行 out"会把空 stdin 喂给标程。
                if (p.needIn || p.needOut) {
                    std::wstring text;
                    std::wstring err;
                    if (!GenerateSample(p.doc, p.configs, cs::HashString(sampleSeed),
                                        p.cfg.crlf, text, err)) {
                        PostLog(hwnd, LogLevel::Error,
                                IndexTag(i) + L" 生成失败: " + err);
                        allOk = false;
                        break;
                    }
                    if (!cs::WriteTextFile(inPath, text, false, &err)) {
                        PostLog(hwnd, LogLevel::Error, IndexTag(i) + L" 写入失败: " + err);
                        allOk = false;
                        break;
                    }
                }

                if (p.needOut) {
                    std::ifstream inFile(inPath, std::ios::binary);
                    const std::string input((std::istreambuf_iterator<char>(inFile)),
                                            std::istreambuf_iterator<char>());
                    inFile.close();

                    const ProcResult run = RunStdProgram(stdExePath, input, timeoutMs, &g_cancel);
                    if (run.cancelled) {
                        PostLog(hwnd, LogLevel::Warning, L"已取消生成。");
                        allOk = false;
                        break;
                    }
                    if (!run.started) {
                        PostLog(hwnd, LogLevel::Error,
                                IndexTag(i) + L" 无法启动标程: " + run.error);
                        allOk = false;
                        continue;
                    }
                    if (run.timedOut) {
                        PostLog(hwnd, LogLevel::Error,
                                IndexTag(i) + L" 运行超时（" +
                                    std::to_wstring(p.cfg.timeoutSec) + L" 秒），已强制结束。");
                        allOk = false;
                        continue;
                    }
                    // stderr 先输出，便于诊断；随后即便因退出码非 0 中止也能看到原因
                    if (!run.stderrData.empty()) {
                        std::wstring stderrText = cs::Utf8ToWide(run.stderrData);
                        if (stderrText.size() > 2000) {
                            stderrText.resize(2000);
                            stderrText += L"\n...（stderr 过长已截断）";
                        }
                        PostLog(hwnd, LogLevel::Warning,
                                IndexTag(i) + L" stderr 输出（若为读取失败，请检查模板输入与标程是否一致）:\n" +
                                    cs::Trim(stderrText));
                    }
                    // 退出码非 0：进程异常/主动报错。不写 .out，避免"崩溃但仍留下看似正常的输出"
                    if (run.exitCode != 0) {
                        PostLog(hwnd, LogLevel::Error,
                                IndexTag(i) + L" 标程退出码非 0: " +
                                    std::to_wstring(run.exitCode) + L"，已跳过 .out 生成。");
                        allOk = false;
                        continue;
                    }
                    // 正常退出但没有任何输出：常见于输入不足导致标程读失败后直接返回
                    if (run.stdoutData.empty()) {
                        PostLog(hwnd, LogLevel::Error,
                                IndexTag(i) + L" 标程没有任何输出，请检查模板输入是否与标程匹配"
                                              L"（例如标程需要 4 个数而模板只写了 3 个）。已跳过 .out 生成。");
                        allOk = false;
                        continue;
                    }
                    std::ofstream outFile(outPath, std::ios::binary | std::ios::trunc);
                    if (outFile) {
                        outFile.write(run.stdoutData.data(),
                                      static_cast<std::streamsize>(run.stdoutData.size()));
                        outFile.close();
                    } else {
                        PostLog(hwnd, LogLevel::Error,
                                IndexTag(i) + L" 无法写入 " + outPath);
                        allOk = false;
                    }
                    PostLog(hwnd, LogLevel::Info,
                            IndexTag(i) + L" 完成，耗时 " +
                                std::to_wstring(run.elapsedMs) + L" ms。");
                } else {
                    PostLog(hwnd, LogLevel::Info, IndexTag(i) + L" .in 已生成。");
                }

                PostProgress(hwnd, i, total);
            }

            // ---- 生成完成：打包成 zip，然后清空临时目录 ----
            if (allOk && !g_cancel.load(std::memory_order_relaxed)) {
                PostLog(hwnd, LogLevel::Info, L"正在打包数据为 zip…");
                std::vector<ZipFileEntry> entries;

                WIN32_FIND_DATAW fd{};
                const std::wstring pattern = cs::JoinPath(dataTmpDir, L"T*.*");
                HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
                if (hFind != INVALID_HANDLE_VALUE) {
                    do {
                        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                        const std::wstring name = fd.cFileName;
                        // 只收集 T*.in / T*.out，直接放在 zip 根目录（无子文件夹）
                        if (name.size() < 2 || name[0] != L'T') continue;
                        const std::wstring full = cs::JoinPath(dataTmpDir, name);
                        ZipFileEntry entry;
                        entry.name = cs::WideToUtf8(name);
                        entry.data = ReadAllBytes(full);
                        entries.push_back(std::move(entry));
                    } while (FindNextFileW(hFind, &fd));
                    FindClose(hFind);
                }
                std::sort(entries.begin(), entries.end(),
                          [](const ZipFileEntry& a, const ZipFileEntry& b) {
                              return a.name < b.name;
                          });

                std::wstring zipErr;
                if (!WriteZipFile(p.zipPath, entries, &zipErr)) {
                    // 失败：WriteZipFile 已保证不留半成品；
                    PostZipError(hwnd, L"zip 写入失败：\n" + zipErr);
                    PostLog(hwnd, LogLevel::Error, L"导出失败: " + zipErr);
                    allOk = false;
                } else {
                    // 成功：把临时文件移至回收站，输出目录只留一个 zip
                    MoveFilesToRecycleBin(dataTmpDir);
                    PostLog(hwnd, LogLevel::Success,
                            L"导出完成: " + p.zipPath + L"（" +
                                std::to_wstring(entries.size()) + L" 个文件）");
                    PostMessageW(hwnd, WM_APP_ZIP_OK, 0, 0);
                }
            }
        }
    }

    // ---- 清理临时编译目录 ----
    // 只删除本程序生成的临时产物；用户"已有 exe"提供的标程必须保留
    if (ownStdExe) {
        if (!cppPath.empty()) {
            DeleteFileW(cppPath.c_str());
        }
        if (!stdExePath.empty()) {
            DeleteFileW(stdExePath.c_str());
        }
        if (!tempDir.empty()) {
            RemoveDirectoryW(tempDir.c_str());
        }
    }
    // 无论成功/失败/取消，临时数据目录都不留残留文件
    if (!dataTmpDir.empty()) {
        MoveFilesToRecycleBin(dataTmpDir);
    }

    if (hwnd != nullptr) {
        PostDone(hwnd, allOk);
    }
    g_running.store(false);
    return 0;
}

}  // namespace

bool StartWorker(const WorkerParams& params) {
    if (g_running.load()) {
        return false;
    }
    // 回收上一次的工作线程句柄（线程此时应已结束）
    if (g_thread != nullptr) {
        WaitForSingleObject(g_thread, 0);
        CloseHandle(g_thread);
        g_thread = nullptr;
    }
    g_cancel.store(false);
    g_params.reset(new WorkerParams(params));
    g_running.store(true);
    g_thread = CreateThread(nullptr, 0, WorkerThread, nullptr, 0, nullptr);
    if (g_thread == nullptr) {
        g_running.store(false);
        g_params.reset();
        return false;
    }
    return true;
}

void CancelWorker() {
    g_cancel.store(true);
}

bool IsWorkerRunning() {
    return g_running.load();
}

void WaitWorkerDone(DWORD timeoutMs) {
    if (g_thread != nullptr) {
        WaitForSingleObject(g_thread, timeoutMs);
        CloseHandle(g_thread);
        g_thread = nullptr;
    }
}
