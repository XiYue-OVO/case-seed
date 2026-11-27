#pragma once

// UpdateChecker.h - 启动时后台检查 Gitee 最新 release
// 若 tag_name 与当前版本不同，下载 assets 中 name 含 CaseSeed 的 exe
// 到 <exe目录>\CaseSeed\CaseSeedNewVision\，并用 Windows 系统通知提示。
// 仅使用 WinHTTP（系统自带），不引第三方库。

#include "Common.h"

// 启动一次更新检查（后台线程，不阻塞 UI）。结果通过 WM_APP_UPDATE_LOG /
// WM_APP_UPDATE_READY 回传主窗口。
void StartUpdateCheck(HWND notifyHwnd);

// 由主线程调用：弹出 Windows 系统通知（托盘气泡），提示新版本已就绪。
void ShowUpdateNotification(HWND hwnd, const std::wstring& version);

// 移除临时托盘图标（通知显示若干秒后调用）
void RemoveUpdateNotificationIcon(HWND hwnd);
