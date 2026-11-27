// main.cpp - 程序入口（WinMain / Unicode）
#include "AutoUpdate.h"
#include "Common.h"
#include "MainWindow.h"
#include "resource.h"

#include <commctrl.h>
#include <objbase.h>

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR lpCmdLine, int nCmdShow) {
    (void)hPrev;
    (void)lpCmdLine;

    INITCOMMONCONTROLSEX init = {};
    init.dwSize = sizeof(init);
    init.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&init);

    // IFileDialog 需要 COM（单线程套间）；AutoUpdate 里的 SHFileOperation 也依赖 COM
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    // 启动时自动替换：检测 CaseSeedNewVision 里的新 exe，必要时替换并重启。
    // 必须在创建主窗口之前执行；若已启动新进程，本函数会直接退出当前进程。
    if (RunAutoUpdateOnStartup()) {
        CoUninitialize();
        return 0;
    }

    ACCEL accelerators[] = {
        {static_cast<BYTE>(FVIRTKEY | FCONTROL), static_cast<WORD>('S'),
         static_cast<WORD>(ID_CMD_SAVE_TPL)},
        {static_cast<BYTE>(FVIRTKEY), static_cast<WORD>(VK_F5),
         static_cast<WORD>(ID_CMD_GENRUN)},
        {static_cast<BYTE>(FVIRTKEY), static_cast<WORD>(VK_ESCAPE),
         static_cast<WORD>(ID_CMD_CANCEL)},
    };
    const HACCEL accelTable = CreateAcceleratorTableW(
        accelerators, static_cast<int>(_countof(accelerators)));

    const HWND hwnd = CreateMainWindow(hInst, nCmdShow);
    if (hwnd == nullptr) {
        if (accelTable != nullptr) {
            DestroyAcceleratorTable(accelTable);
        }
        CoUninitialize();
        return 1;
    }

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (accelTable == nullptr ||
            !TranslateAcceleratorW(hwnd, accelTable, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (accelTable != nullptr) {
        DestroyAcceleratorTable(accelTable);
    }
    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
