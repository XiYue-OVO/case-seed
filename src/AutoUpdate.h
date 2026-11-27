#pragma once

// AutoUpdate.h - 启动时自动替换（rename-then-replace）
//
// 流程：主程序启动时若发现 <exe目录>\CaseSeed\CaseSeedNewVision\ 里有合法 exe，
// 就把自己重命名为 CaseSeed.exe.old-<时间戳>，再把新 exe 复制成 CaseSeed.exe，
// 启动新进程并传入 --updated-from=<退避文件名>，随后本进程退出。
// 新进程启动时据该参数删除退避文件与 CaseSeedNewVision 目录。
//
// 全部通过命令行参数传递，不写注册表、不依赖额外配置，保持单文件绿色。

#include "Common.h"

// 在创建主窗口之前调用。
// 返回 true 表示已启动新版本进程，本进程应立即退出（通常内部直接 ExitProcess）。
// 返回 false 表示继续正常启动。
bool RunAutoUpdateOnStartup();
