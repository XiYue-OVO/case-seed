#pragma once

// Config.h - config.ini 读写（存放于 <exe目录>\CaseSeed\config.ini，免注册表）

#include "Common.h"

// 当前软件版本（用于启动时与 Gitee 最新 release 的 tag_name 比较，也用于"关于"页显示）
constexpr const wchar_t* kAppVersion = L"1.2.0Beta";

struct AppConfig {
    std::wstring outputDir;
    std::wstring zipName = L"Data";  // 导出 zip 包名（不含 .zip 后缀）
    std::wstring appDir;             // 软件所在目录（exe 目录，仅作记录）
    std::wstring gppPath = L"g++";
    int sampleCount = 10;
    bool sourceMode = true;   // true=粘贴源码并编译；false=直接使用已有 exe
    std::wstring exePath;
    int timeoutSec = 10;
    bool crlf = false;        // false: \n ; true: \r\n
    std::wstring seed;        // 空字符串表示每次取系统时间
};

std::wstring ConfigPath();
AppConfig LoadConfig();
bool SaveConfig(const AppConfig& cfg);
