#pragma once

// Common.h - 公共头文件：Win32 基础、字符串/编码工具、跨线程消息定义

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

// 工作线程 -> 主窗口的自定义消息
constexpr UINT WM_APP_LOG = WM_APP + 1;  // lParam = new LogEntry（主线程负责 delete）
constexpr UINT WM_APP_PROGRESS = WM_APP + 2;  // wParam = 当前, lParam = 总数
constexpr UINT WM_APP_DONE = WM_APP + 3;      // wParam = 1 成功 / 0 失败或取消
constexpr UINT WM_APP_ZIP_ERROR = WM_APP + 4; // lParam = new std::wstring（zip 失败原因，主线程 delete）
constexpr UINT WM_APP_ZIP_OK = WM_APP + 5;    // zip 导出成功，主线程弹"导出完成"
constexpr UINT WM_APP_UPDATE_LOG = WM_APP + 6;    // lParam = new std::wstring（更新检查日志）
constexpr UINT WM_APP_UPDATE_READY = WM_APP + 7;  // lParam = new std::wstring（新版本号），主线程发系统通知

enum class LogLevel { Info, Success, Warning, Error };

struct LogEntry {
    LogLevel level = LogLevel::Info;
    std::wstring text;
};

namespace cs {

// 拼接目录与文件名：自动补一个反斜杠（IFileDialog 选文件夹返回的路径不带末尾反斜杠）。
// 若目录末尾已有 '\' 或 '/' 则不重复添加。
std::wstring JoinPath(const std::wstring& dir, const std::wstring& fileName);

// UTF-8 <-> UTF-16 转换（Windows API 全宽字符，文件统一 UTF-8）
std::wstring Utf8ToWide(const std::string& bytes);
std::string WideToUtf8(const std::wstring& text);

// 把任意种子字符串映射为 64 位整数（用于 mt19937_64）
uint64_t HashString(const std::wstring& s);

// 字符串工具
std::wstring Trim(const std::wstring& s);
void ReplaceAll(std::wstring& s, const std::wstring& from, const std::wstring& to);
std::vector<std::wstring> SplitLines(const std::wstring& s);  // 兼容 \r\n / \n / \r
std::wstring FormatTimeNow();                                  // HH:MM:SS

// 文本读写：自动识别 UTF-8(BOM/无 BOM)、UTF-16LE/BE、ANSI；写出为 UTF-8
bool ReadTextFile(const std::wstring& path, std::wstring& out, std::wstring* err = nullptr);
bool WriteTextFile(const std::wstring& path, const std::wstring& text, bool writeBom,
                   std::wstring* err = nullptr);

// 获取 exe 所在目录（末尾带反斜杠）
std::wstring GetExeDir();

// 软件数据目录：<exe目录>\CaseSeed\（末尾带反斜杠）。调用时会确保目录存在。
// 该目录下存放 config.ini、CaseSeedOIDataTmp、CaseSeedNewVision 等运行时数据。
std::wstring AppDataDir();

// 临时数据目录：<软件数据目录>\CaseSeedOIDataTmp\（末尾带反斜杠）
std::wstring TempDataDir();

// 加载编译进 exe 的程序图标，按指定尺寸。
// 兼容图标资源名为整数 ID 或字符串名两种情况；失败返回 nullptr。
HICON LoadAppIcon(HINSTANCE hInst, int cx, int cy);

// 过滤 Windows 非法文件名字符 \ / : * ? " < > | 及控制字符，并去掉首尾空格/点。
// 结果为空时返回 fallback（默认 "Data"）。
std::wstring SanitizeFileName(const std::wstring& name, const std::wstring& fallback = L"Data");

}  // namespace cs
