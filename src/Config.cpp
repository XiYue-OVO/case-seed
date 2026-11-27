#include "Config.h"

#include <algorithm>

namespace {

const wchar_t* kSection = L"CaseSeed";

int GetInt(const std::wstring& path, const wchar_t* key, int def) {
    return static_cast<int>(GetPrivateProfileIntW(kSection, key, def, path.c_str()));
}

std::wstring GetStr(const std::wstring& path, const wchar_t* key, const std::wstring& def) {
    wchar_t buf[2048] = {};
    const DWORD n = GetPrivateProfileStringW(kSection, key, def.c_str(), buf,
                                             static_cast<DWORD>(_countof(buf)), path.c_str());
    return std::wstring(buf, n);
}

void PutInt(const std::wstring& path, const wchar_t* key, int value) {
    wchar_t buf[32] = {};
    swprintf_s(buf, _countof(buf), L"%d", value);
    WritePrivateProfileStringW(kSection, key, buf, path.c_str());
}

void PutStr(const std::wstring& path, const wchar_t* key, const std::wstring& value) {
    WritePrivateProfileStringW(kSection, key, value.c_str(), path.c_str());
}

}  // namespace

std::wstring ConfigPath() {
    const std::wstring path = cs::AppDataDir() + L"config.ini";
    // 一次性迁移：新位置（CaseSeed\config.ini）不存在、而旧的 exe 同目录 config.ini
    // 存在时，把旧配置移进来，避免升级后用户重新配置。移动失败也不影响运行。
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        const std::wstring legacy = cs::GetExeDir() + L"config.ini";
        if (GetFileAttributesW(legacy.c_str()) != INVALID_FILE_ATTRIBUTES) {
            MoveFileW(legacy.c_str(), path.c_str());
        }
    }
    return path;
}

AppConfig LoadConfig() {
    const std::wstring path = ConfigPath();
    AppConfig cfg;
    cfg.outputDir = GetStr(path, L"OutputDir", L"");
    cfg.zipName = GetStr(path, L"ZipName", L"Data");
    // 软件目录：未配置时默认 exe 所在目录，并立即写回 ini 便于用户查看
    cfg.appDir = GetStr(path, L"AppDir", L"");
    if (cfg.appDir.empty()) {
        cfg.appDir = cs::GetExeDir();
        PutStr(path, L"AppDir", cfg.appDir);
    }
    cfg.gppPath = GetStr(path, L"GppPath", L"g++");
    cfg.sampleCount = std::clamp(GetInt(path, L"SampleCount", 10), 1, 1000);
    cfg.sourceMode = GetInt(path, L"SourceMode", 1) != 0;
    cfg.exePath = GetStr(path, L"ExePath", L"");
    cfg.timeoutSec = std::clamp(GetInt(path, L"TimeoutSec", 10), 1, 3600);
    cfg.crlf = GetInt(path, L"Newline", 0) != 0;
    cfg.seed = GetStr(path, L"Seed", L"");
    return cfg;
}

bool SaveConfig(const AppConfig& cfg) {
    const std::wstring path = ConfigPath();
    PutStr(path, L"OutputDir", cfg.outputDir);
    PutStr(path, L"ZipName", cfg.zipName);
    PutStr(path, L"AppDir", cfg.appDir);
    PutStr(path, L"GppPath", cfg.gppPath);
    PutInt(path, L"SampleCount", cfg.sampleCount);
    PutInt(path, L"SourceMode", cfg.sourceMode ? 1 : 0);
    PutStr(path, L"ExePath", cfg.exePath);
    PutInt(path, L"TimeoutSec", cfg.timeoutSec);
    PutInt(path, L"Newline", cfg.crlf ? 1 : 0);
    PutStr(path, L"Seed", cfg.seed);
    return true;
}
