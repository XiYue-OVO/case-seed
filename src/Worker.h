#pragma once

// Worker.h - 后台工作线程接口
// 生成/编译/运行全部在工作线程完成，通过 PostMessage 向主窗口回传进度与日志。

#include "Common.h"
#include "Config.h"
#include "Template.h"

struct WorkerParams {
    TemplateDoc doc;
    PlaceholderMap configs;
    AppConfig cfg;
    std::wstring sourceCode;
    bool needIn = true;
    bool needOut = true;
    HWND notifyHwnd = nullptr;
    std::wstring seed;  // 已确定好的种子字符串（空则由线程生成）
    std::wstring zipPath;  // 目标 zip 完整路径（由主线程算好并做过同名检查）
};

bool StartWorker(const WorkerParams& params);
void CancelWorker();
bool IsWorkerRunning();
