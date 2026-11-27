#pragma once

// ProcessUtil.h - 进程创建、管道重定向、超时与断管处理
// 不使用 system() / _popen 等 shell 调用，全部走 CreateProcessW。

#include "Common.h"

#include <atomic>
#include <string>

struct ProcResult {
    bool started = false;
    bool timedOut = false;
    bool cancelled = false;
    DWORD exitCode = 0;
    std::string stdoutData;
    std::string stderrData;
    ULONGLONG elapsedMs = 0;
    std::wstring error;
};

// 启动进程并重定向三个标准流。
//   commandLine : 完整命令行（路径含空格时由调用方加引号）
//   inputText   : 写入 stdin 的原始字节，为空则立即关闭 stdin 写端
//   timeoutMs   : 运行超时（毫秒）
//   cancelFlag  : 可为 nullptr；被置 true 时强制结束进程
ProcResult RunProcess(const std::wstring& commandLine, const std::string& inputText,
                      DWORD timeoutMs, const std::atomic<bool>* cancelFlag,
                      const std::wstring& workingDir = std::wstring());

// 探测 g++ 支持的最高 C++ 标准，返回 "-std=c++17" / "-std=c++14" / "-std=c++11"
// 全部失败时返回空串（不传 -std，用编译器默认）。
// 老版本编译器（如 TDM-GCC 4.9.2）不认识 -std=c++17，需自动降级。
std::wstring DetectCppStandard(const std::wstring& gppPath, DWORD timeoutMs,
                               const std::atomic<bool>* cancelFlag);

// 调用 g++ 把源码编译成 exe，编译输出（含报错）保存在 result.stderrData/stdoutData
// stdFlag 由 DetectCppStandard 得到，例如 "-std=c++14"
ProcResult CompileSource(const std::wstring& gppPath, const std::wstring& cppPath,
                         const std::wstring& exePath, const std::wstring& workDir,
                         const std::wstring& stdFlag, DWORD timeoutMs,
                         const std::atomic<bool>* cancelFlag);

// 运行标程：stdin 内容由调用方从 Ti.in 读入
ProcResult RunStdProgram(const std::wstring& exePath, const std::string& inputText,
                         DWORD timeoutMs, const std::atomic<bool>* cancelFlag);

std::wstring QuotePath(const std::wstring& path);
