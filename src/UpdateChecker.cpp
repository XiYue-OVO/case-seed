#include "UpdateChecker.h"

#include "Config.h"

#include <winhttp.h>
#include <shellapi.h>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace {

constexpr const wchar_t* kApiHost = L"gitee.com";
constexpr const wchar_t* kApiPath =
    L"/api/v5/repos/MC_XiYue_OvO/case-seed/releases/latest";

void PostUpdateLog(HWND hwnd, const std::wstring& text) {
    auto* s = new std::wstring(text);
    if (!PostMessageW(hwnd, WM_APP_UPDATE_LOG, 0, reinterpret_cast<LPARAM>(s))) {
        delete s;
    }
}

// ---------------- 极简 JSON 字段提取 ----------------
// 只需从 Gitee release JSON 里取 tag_name 与 type=="exe" 的 asset 下载地址，
// 故做针对性扫描而非完整解析器（保持零依赖、低风险）。

// 解析 JSON 字符串字面量：pos 指向起始引号，返回内容并把 pos 移到结束引号之后
std::string ReadJsonString(const std::string& s, size_t& pos) {
    std::string out;
    if (pos >= s.size() || s[pos] != '"') return out;
    ++pos;
    while (pos < s.size()) {
        const char c = s[pos];
        if (c == '\\' && pos + 1 < s.size()) {
            const char n = s[pos + 1];
            switch (n) {
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    // 简化：\uXXXX，按 ASCII 处理；非 ASCII 直接跳过（URL 一般不需要）。
                    // 手动解析十六进制，不用 std::stoul —— 后者遇到非法字符会抛异常，
                    // 在后台线程未捕获会导致 std::terminate（0xc0000409 闪退）。
                    if (pos + 5 < s.size()) {
                        unsigned int cp = 0;
                        bool valid = true;
                        for (int k = 0; k < 4; ++k) {
                            const char h = s[pos + 2 + k];
                            unsigned int d = 0;
                            if (h >= '0' && h <= '9') d = static_cast<unsigned int>(h - '0');
                            else if (h >= 'a' && h <= 'f') d = static_cast<unsigned int>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') d = static_cast<unsigned int>(h - 'A' + 10);
                            else { valid = false; break; }
                            cp = cp * 16u + d;
                        }
                        if (valid) {
                            if (cp < 0x80) out.push_back(static_cast<char>(cp));
                            pos += 6;
                            continue;
                        }
                    }
                    break;
                }
                default: out.push_back(n); break;
            }
            pos += 2;
            continue;
        }
        if (c == '"') {
            ++pos;
            return out;
        }
        out.push_back(c);
        ++pos;
    }
    return out;
}

// 找到 key 对应的字符串值（key 形如 "tag_name"）
bool FindJsonStringField(const std::string& s, const std::string& key, std::string& value) {
    const std::string pattern = "\"" + key + "\"";
    size_t p = s.find(pattern);
    if (p == std::string::npos) return false;
    p = s.find(':', p + pattern.size());
    if (p == std::string::npos) return false;
    ++p;
    while (p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n')) ++p;
    if (p >= s.size() || s[p] != '"') return false;
    value = ReadJsonString(s, p);
    return true;
}

// 找到 key 对应的布尔值（key 形如 "prerelease"）
bool FindJsonBoolField(const std::string& s, const std::string& key, bool& value) {
    const std::string pattern = "\"" + key + "\"";
    size_t p = s.find(pattern);
    if (p == std::string::npos) return false;
    p = s.find(':', p + pattern.size());
    if (p == std::string::npos) return false;
    ++p;
    while (p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n')) ++p;
    if (s.compare(p, 4, "true") == 0) {
        value = true;
        return true;
    }
    if (s.compare(p, 5, "false") == 0) {
        value = false;
        return true;
    }
    return false;
}

// 在 assets 数组里找到 name 含 "CaseSeed" 的对象的 browser_download_url
bool FindCaseSeedAssetUrl(const std::string& json, std::string& url) {
    const size_t assetsPos = json.find("\"assets\"");
    if (assetsPos == std::string::npos) return false;
    size_t p = json.find('[', assetsPos);
    if (p == std::string::npos) return false;
    ++p;
    // 逐个对象扫描（简单括号配对，忽略字符串内的括号）
    while (p < json.size()) {
        while (p < json.size() && (json[p] == ' ' || json[p] == ',' || json[p] == '\r' ||
                                   json[p] == '\n' || json[p] == '\t')) ++p;
        if (p >= json.size() || json[p] == ']') break;
        if (json[p] != '{') { ++p; continue; }
        const size_t objStart = p;
        int depth = 0;
        bool inStr = false;
        for (; p < json.size(); ++p) {
            const char c = json[p];
            if (inStr) {
                if (c == '\\') ++p;
                else if (c == '"') inStr = false;
                continue;
            }
            if (c == '"') inStr = true;
            else if (c == '{') ++depth;
            else if (c == '}') {
                --depth;
                if (depth == 0) { ++p; break; }
            }
        }
        const std::string obj = json.substr(objStart, p - objStart);
        std::string name;
        if (FindJsonStringField(obj, "name", name)) {
            // 名字含 CaseSeed（不区分大小写）且为 exe 时匹配
            std::string lower = name;
            for (char& ch : lower) ch = static_cast<char>(::tolower(static_cast<unsigned char>(ch)));
            if (lower.find("caseseed") != std::string::npos &&
                lower.size() >= 4 && lower.rfind(".exe") == lower.size() - 4) {
                if (FindJsonStringField(obj, "browser_download_url", url)) {
                    return true;
                }
            }
        }
    }
    return false;
}

// ---------------- WinHTTP ----------------
struct WinHttpHandleCloser {
    void operator()(HINTERNET h) const { if (h) WinHttpCloseHandle(h); }
};
using WinHttpHandle = std::unique_ptr<void, WinHttpHandleCloser>;

// 发起 GET 请求，读取全部响应体到 out
bool HttpGet(HINTERNET session, const std::wstring& url, std::string& out,
             DWORD* statusCode) {
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {};
    wchar_t path[4096] = {};
    uc.lpszHostName = host;
    uc.dwHostNameLength = _countof(host);
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = _countof(path);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) return false;

    const bool https = (uc.nScheme == INTERNET_SCHEME_HTTPS);
    WinHttpHandle conn(WinHttpConnect(session, host, uc.nPort, 0));
    if (!conn) return false;
    WinHttpHandle req(WinHttpOpenRequest(conn.get(), L"GET", path, nullptr,
                                         WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                         https ? WINHTTP_FLAG_SECURE : 0));
    if (!req) return false;
    // 允许自动跟随重定向（Gitee 下载会 302）
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(req.get(), WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect));

    if (!WinHttpSendRequest(req.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        return false;
    }
    if (!WinHttpReceiveResponse(req.get(), nullptr)) return false;

    if (statusCode) {
        DWORD code = 0;
        DWORD len = sizeof(code);
        WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX);
        *statusCode = code;
    }

    out.clear();
    DWORD avail = 0;
    do {
        avail = 0;
        if (!WinHttpQueryDataAvailable(req.get(), &avail)) return false;
        if (avail == 0) break;
        std::vector<char> buf(avail);
        DWORD read = 0;
        if (!WinHttpReadData(req.get(), buf.data(), avail, &read)) return false;
        out.append(buf.data(), read);
    } while (avail > 0);
    return true;
}

// 下载到文件（先写 .tmp 再改名，避免半成品）
bool DownloadToFile(HINTERNET session, const std::wstring& url, const std::wstring& dest,
                    DWORD* statusCode) {
    std::string data;
    if (!HttpGet(session, url, data, statusCode)) return false;
    if (statusCode && *statusCode != 200) return false;
    if (data.empty()) return false;

    const std::wstring tmp = dest + L".tmp";
    FILE* fp = nullptr;
    if (_wfopen_s(&fp, tmp.c_str(), L"wb") != 0 || fp == nullptr) return false;
    const size_t written = fwrite(data.data(), 1, data.size(), fp);
    fclose(fp);
    if (written != data.size()) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    DeleteFileW(dest.c_str());
    if (!MoveFileW(tmp.c_str(), dest.c_str())) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

std::wstring NormalizeVersion(const std::wstring& v) {
    std::wstring s = v;
    if (!s.empty() && (s.front() == L'v' || s.front() == L'V')) s.erase(s.begin());
    return s;
}

// ---- 语义化版本比较 ----
// 只按 major.minor.patch 比较，并在数字相同时认为"正式版 > 预发布版"，
// 避免远端版本更旧（或 tag 写法为 1.2 而非 1.2.0）时被误判成"有新版本"。
struct SemVer {
    int major = 0;
    int minor = 0;
    int patch = 0;
    bool prerelease = false;  // 数字段后带非数字内容，如 1.2.0Beta / 1.2.0-beta
};

SemVer ParseSemVer(const std::wstring& version) {
    SemVer s;
    const std::wstring t = NormalizeVersion(version);
    int* parts[3] = {&s.major, &s.minor, &s.patch};
    int idx = 0;
    size_t i = 0;
    while (i < t.size() && idx < 3) {
        const wchar_t c = t[i];
        if (c >= L'0' && c <= L'9') {
            long long num = 0;
            while (i < t.size() && t[i] >= L'0' && t[i] <= L'9') {
                if (num < 100000000) num = num * 10 + (t[i] - L'0');  // 防溢出
                ++i;
            }
            *parts[idx++] = static_cast<int>(num);
            if (i < t.size() && t[i] == L'.') {
                ++i;
                continue;
            }
            break;
        }
        s.prerelease = true;  // 非数字开头（如 "beta"）
        break;
    }
    // 数字段之后仍有非空字符（不是小数点）→ 预发布
    if (i < t.size() && t[i] != L'.') {
        s.prerelease = true;
    }
    return s;
}

int CompareSemVer(const SemVer& a, const SemVer& b) {
    if (a.major != b.major) return (a.major < b.major) ? -1 : 1;
    if (a.minor != b.minor) return (a.minor < b.minor) ? -1 : 1;
    if (a.patch != b.patch) return (a.patch < b.patch) ? -1 : 1;
    if (a.prerelease != b.prerelease) return a.prerelease ? -1 : 1;
    return 0;
}

struct UpdateParams {
    HWND hwnd = nullptr;
};

std::unique_ptr<UpdateParams> g_updateParams;

DWORD WINAPI UpdateThread(LPVOID) {
    if (!g_updateParams) return 0;
    const HWND hwnd = g_updateParams->hwnd;

    WinHttpHandle session(WinHttpOpen(L"CaseSeed/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) {
        PostUpdateLog(hwnd, L"更新检查：无法初始化网络组件。");
        return 0;
    }
    // 短超时，避免启动时长时间等待
    WinHttpSetTimeouts(session.get(), 5000, 5000, 5000, 5000);

    const std::wstring apiUrl = std::wstring(L"https://") + kApiHost + kApiPath;
    std::string body;
    DWORD status = 0;
    if (!HttpGet(session.get(), apiUrl, body, &status) || status != 200) {
        PostUpdateLog(hwnd, L"更新检查：请求失败（状态码 " + std::to_wstring(status) + L"）。");
        return 0;
    }

    std::string tag;
    if (!FindJsonStringField(body, "tag_name", tag)) {
        PostUpdateLog(hwnd, L"更新检查：响应中未找到 tag_name。");
        return 0;
    }
    const std::wstring tagW = cs::Utf8ToWide(tag);
    const SemVer curVer = ParseSemVer(kAppVersion);
    const SemVer remoteVer = ParseSemVer(tagW);
    if (CompareSemVer(remoteVer, curVer) <= 0) {
        PostUpdateLog(hwnd, L"更新检查：当前版本 " + std::wstring(kAppVersion) +
                               L" 不低于最新版本 " + tagW + L"，无需更新。");
        return 0;
    }

    // 预发行版（prerelease=true）不推送更新：只有正式版才下载安装。
    // 字段缺失时按正式版处理（向后兼容）。
    bool prerelease = false;
    if (FindJsonBoolField(body, "prerelease", prerelease) && prerelease) {
        PostUpdateLog(hwnd, L"更新检查：最新版本 " + tagW +
                               L" 为预发行版（prerelease），不推送更新。");
        return 0;
    }

    PostUpdateLog(hwnd, L"更新检查：发现新版本 " + tagW + L"（当前 " +
                           std::wstring(kAppVersion) + L"），开始下载…");

    std::string url;
    if (!FindCaseSeedAssetUrl(body, url)) {
        PostUpdateLog(hwnd, L"更新检查：未在 assets 中找到 CaseSeed 的 exe。");
        return 0;
    }
    std::wstring urlW = cs::Utf8ToWide(url);

    // 目标目录：<exe目录>\CaseSeed\CaseSeedNewVision\（与 config.ini、临时目录同级）
    const std::wstring dir = cs::AppDataDir() + L"CaseSeedNewVision\\";
    CreateDirectoryW(dir.c_str(), nullptr);

    // 文件名沿用 url 最后一段
    std::wstring fileName = L"CaseSeed.exe";
    const size_t slash = urlW.find_last_of(L"/\\");
    if (slash != std::wstring::npos && slash + 1 < urlW.size()) {
        fileName = urlW.substr(slash + 1);
        const size_t q = fileName.find(L'?');
        if (q != std::wstring::npos) fileName.resize(q);
    }
    const std::wstring dest = dir + fileName;

    DWORD dlStatus = 0;
    if (!DownloadToFile(session.get(), urlW, dest, &dlStatus)) {
        PostUpdateLog(hwnd, L"更新检查：下载失败（状态码 " + std::to_wstring(dlStatus) + L"）。");
        return 0;
    }

    PostUpdateLog(hwnd, L"更新检查：已下载到 " + dest);

    auto* ver = new std::wstring(tagW);
    if (!PostMessageW(hwnd, WM_APP_UPDATE_READY, 0, reinterpret_cast<LPARAM>(ver))) {
        delete ver;
    }
    return 0;
}

}  // namespace

void StartUpdateCheck(HWND notifyHwnd) {
    g_updateParams.reset(new UpdateParams{notifyHwnd});
    const HANDLE t = CreateThread(nullptr, 0, UpdateThread, nullptr, 0, nullptr);
    if (t == nullptr) {
        g_updateParams.reset();
        return;
    }
    CloseHandle(t);
}

void ShowUpdateNotification(HWND hwnd, const std::wstring& version) {
    // 用 Windows 系统通知（托盘气泡 NIIF_INFO）。
    // 注意：NIF_INFO 只能出现在一次调用里，否则会弹两次气泡。
    // 这里先用 NIM_ADD 仅添加图标，再用 NIM_MODIFY 显示气泡。
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = 0xC5EE;

    // 1) 仅添加托盘图标（不含 NIF_INFO）
    nid.uFlags = NIF_ICON | NIF_TIP;
    nid.hIcon = LoadIconW(nullptr, IDI_INFORMATION);
    // 用 wcsncpy_s + _TRUNCATE：超长时静默截断，不会像 wcscpy_s 那样触发 __fastfail
    wcsncpy_s(nid.szTip, _countof(nid.szTip), L"CaseSeed 更新", _TRUNCATE);
    Shell_NotifyIconW(NIM_ADD, &nid);

    // 2) 用 NIM_MODIFY 显示气泡（只弹一次）
    nid.uFlags = NIF_INFO;
    wcsncpy_s(nid.szInfoTitle, _countof(nid.szInfoTitle), L"CaseSeed 新版本", _TRUNCATE);
    const std::wstring msg =
        L"CaseSeed新版本" + version + L"已就绪，下次启动时自动完成替换。";
    wcsncpy_s(nid.szInfo, _countof(nid.szInfo), msg.c_str(), _TRUNCATE);
    nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void RemoveUpdateNotificationIcon(HWND hwnd) {
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = 0xC5EE;
    Shell_NotifyIconW(NIM_DELETE, &nid);
}
