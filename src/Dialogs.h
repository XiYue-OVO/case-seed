#pragma once

// Dialogs.h - 占位符属性 / 选项 / 关于 / ZIP 覆盖确认 / 提示对话框

#include "Common.h"
#include "Config.h"
#include "Template.h"

bool ShowPlaceholderDialog(HWND parent, PlaceholderConfig& cfg, bool isNew);
bool ShowOptionsDialog(HWND parent, AppConfig& cfg);
void ShowAboutDialog(HWND parent);

// ZIP 同名覆盖确认：返回 true=覆盖，false=取消
bool ShowZipOverwriteDialog(HWND parent, const std::wstring& zipPath);
// 临时目录残留确认：返回 true=覆盖（清空重建），false=取消
bool ShowTempDirOverwriteDialog(HWND parent, const std::wstring& dir);
// 通用提示框（只有"确定"按钮）
void ShowInfoDialog(HWND parent, const std::wstring& title, const std::wstring& message);
