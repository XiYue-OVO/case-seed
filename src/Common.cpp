#include "Common.h"

#include "resource.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <ctime>

namespace cs {

std::wstring JoinPath(const std::wstring& dir, const std::wstring& fileName) {
    if (dir.empty()) {
        return fileName;
    }
    const wchar_t last = dir.back();
    if (last == L'\\' || last == L'/') {
        return dir + fileName;
    }
    return dir + L"\\" + fileName;
}

uint64_t HashString(const std::wstring& s) {
    return static_cast<uint64_t>(std::hash<std::wstring>{}(s));
}

std::wstring Utf8ToWide(const std::string& bytes) {
    if (bytes.empty()) {
        return std::wstring();
    }
    const int size = static_cast<int>(bytes.size());
    int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), size, nullptr, 0);
    if (len <= 0) {
        // 非法 UTF-8 时退化为 ANSI（兼容老旧 .tpl 文件）
        len = MultiByteToWideChar(CP_ACP, 0, bytes.data(), size, nullptr, 0);
        if (len <= 0) {
            return std::wstring();
        }
        std::wstring out(static_cast<size_t>(len), L'\0');
        MultiByteToWideChar(CP_ACP, 0, bytes.data(), size, &out[0], len);
        return out;
    }
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), size, &out[0], len);
    return out;
}

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return std::string();
    }
    const int size = static_cast<int>(text.size());
    int len = WideCharToMultiByte(CP_UTF8, 0, text.data(), size, nullptr, 0, nullptr, nullptr);
    if (len <= 0) {
        return std::string();
    }
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), size, &out[0], len, nullptr, nullptr);
    return out;
}

std::wstring Trim(const std::wstring& s) {
    const auto first = s.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) {
        return std::wstring();
    }
    const auto last = s.find_last_not_of(L" \t\r\n");
    return s.substr(first, last - first + 1);
}

void ReplaceAll(std::wstring& s, const std::wstring& from, const std::wstring& to) {
    if (from.empty()) {
        return;
    }
    std::wstring::size_type pos = 0;
    while ((pos = s.find(from, pos)) != std::wstring::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
}

std::vector<std::wstring> SplitLines(const std::wstring& s) {
    std::vector<std::wstring> lines;
    std::wstring cur;
    for (std::wstring::size_type i = 0; i < s.size(); ++i) {
        const wchar_t ch = s[i];
        if (ch == L'\r') {
            lines.push_back(cur);
            cur.clear();
            if (i + 1 < s.size() && s[i + 1] == L'\n') {
                ++i;
            }
        } else if (ch == L'\n') {
            lines.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(ch);
        }
    }
    lines.push_back(cur);
    return lines;
}

std::wstring FormatTimeNow() {
    const std::time_t t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
    localtime_s(&local, &t);
    std::wostringstream oss;
    oss << std::setfill(L'0') << std::setw(2) << local.tm_hour << L':'
        << std::setw(2) << local.tm_min << L':' << std::setw(2) << local.tm_sec;
    return oss.str();
}

bool ReadTextFile(const std::wstring& path, std::wstring& out, std::wstring* err) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (err) {
            *err = L"无法打开文件: " + path;
        }
        return false;
    }
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    // 处理 BOM，统一转成 UTF-8 字节后再交给 Utf8ToWide
    std::string utf8;
    if (bytes.size() >= 3 &&
        static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF) {
        utf8.assign(bytes.begin() + 3, bytes.end());
    } else if (bytes.size() >= 2 &&
               static_cast<unsigned char>(bytes[0]) == 0xFF &&
               static_cast<unsigned char>(bytes[1]) == 0xFE) {
        // UTF-16LE
        std::wstring wide;
        for (size_t i = 2; i + 1 < bytes.size(); i += 2) {
            const wchar_t w = static_cast<wchar_t>(
                static_cast<unsigned char>(bytes[i]) |
                (static_cast<unsigned char>(bytes[i + 1]) << 8));
            wide.push_back(w);
        }
        out = wide;
        return true;
    } else if (bytes.size() >= 2 &&
               static_cast<unsigned char>(bytes[0]) == 0xFE &&
               static_cast<unsigned char>(bytes[1]) == 0xFF) {
        // UTF-16BE
        std::wstring wide;
        for (size_t i = 2; i + 1 < bytes.size(); i += 2) {
            const wchar_t w = static_cast<wchar_t>(
                (static_cast<unsigned char>(bytes[i]) << 8) |
                static_cast<unsigned char>(bytes[i + 1]));
            wide.push_back(w);
        }
        out = wide;
        return true;
    } else {
        utf8 = bytes;
    }

    out = Utf8ToWide(utf8);
    return true;
}

bool WriteTextFile(const std::wstring& path, const std::wstring& text, bool writeBom,
                   std::wstring* err) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (err) {
            *err = L"无法写入文件: " + path;
        }
        return false;
    }
    if (writeBom) {
        const char bom[3] = {static_cast<char>(0xEF), static_cast<char>(0xBB),
                             static_cast<char>(0xBF)};
        out.write(bom, 3);
    }
    const std::string bytes = WideToUtf8(text);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out) {
        if (err) {
            *err = L"写入文件失败: " + path;
        }
        return false;
    }
    return true;
}

std::wstring GetExeDir() {
    wchar_t buf[MAX_PATH] = {};
    const DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring path(buf, len);
    const auto pos = path.find_last_of(L"\\/");
    if (pos != std::wstring::npos) {
        return path.substr(0, pos + 1);
    }
    return path;
}

std::wstring AppDataDir() {
    const std::wstring dir = GetExeDir() + L"CaseSeed\\";
    // 幂等：已存在时 CreateDirectory 返回 ERROR_ALREADY_EXISTS，忽略即可
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

std::wstring TempDataDir() {
    return AppDataDir() + L"CaseSeedOIDataTmp\\";
}

HICON LoadAppIcon(HINSTANCE hInst, int cx, int cy) {
    // rc 对 ICON 语句的资源名可能是整数 ID（宏展开）或字符串名（未展开），
    // 两种都试一下，避免加载失败后回退成系统默认图标。
    HICON h = reinterpret_cast<HICON>(
        LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, cx, cy, LR_DEFAULTCOLOR));
    if (h == nullptr) {
        h = reinterpret_cast<HICON>(
            LoadImageW(hInst, L"IDI_APP_ICON", IMAGE_ICON, cx, cy, LR_DEFAULTCOLOR));
    }
    return h;
}

std::wstring SanitizeFileName(const std::wstring& name, const std::wstring& fallback) {
    std::wstring out;
    out.reserve(name.size());
    for (const wchar_t c : name) {
        // 过滤 Windows 非法字符与控制字符
        if (c < 0x20) continue;
        switch (c) {
            case L'\\': case L'/': case L':': case L'*': case L'?':
            case L'"': case L'<': case L'>': case L'|':
                continue;
            default:
                break;
        }
        out.push_back(c);
    }
    // 去掉首尾空格与结尾的点（Windows 文件名不允许以空格/点结尾）
    const auto first = out.find_first_not_of(L' ');
    const auto last = out.find_last_not_of(L" .");
    if (first == std::wstring::npos) {
        return fallback;
    }
    out = out.substr(first, last - first + 1);
    if (out.empty() || out == L"." || out == L"..") {
        return fallback;
    }
    return out;
}

}  // namespace cs
