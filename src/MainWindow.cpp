#include "MainWindow.h"

#include "Config.h"
#include "D2DRender.h"
#include "Dialogs.h"
#include "FileDialogs.h"
#include "Template.h"
#include "UIControls.h"
#include "UpdateChecker.h"
#include "Worker.h"
#include "resource.h"

#include <algorithm>
#include <memory>
#include <shellapi.h>
#include <string>
#include <vector>

// ---------------- 控件 ID ----------------
#define ID_EDIT_TEMPLATE      3001
#define ID_BTN_ADDINPUT       3002
#define ID_EDIT_SOURCE        3010
#define ID_RADIO_SOURCE       3011
#define ID_RADIO_EXE          3012
#define ID_EDIT_EXEPATH       3013
#define ID_BTN_BROWSE_EXE     3014
#define ID_EDIT_GPP           3015
#define ID_BTN_BROWSE_GPP     3016
#define ID_LIST_PLACEHOLDERS  3020
#define ID_BTN_PROP           3021
#define ID_BTN_REFRESH        3022
#define ID_EDIT_COUNT         3023
#define ID_EDIT_OUTDIR        3024
#define ID_BTN_BROWSE_OUT     3025
#define ID_BTN_GEN_IN         3026
#define ID_BTN_RUN_OUT        3027
#define ID_BTN_GEN_RUN        3028
#define ID_BTN_OPEN_OUT       3029
#define ID_EDIT_LOG           3030
#define ID_EDIT_ZIPNAME       3031

// 标题栏按钮 ID
#define ID_TITLE_MIN          3101
#define ID_TITLE_MAX          3102
#define ID_TITLE_CLOSE        3103
// 工具栏按钮 ID
#define ID_TB_IMPORT          3110
#define ID_TB_EXPORT          3111
#define ID_TB_SAVE            3112
#define ID_TB_OPTIONS         3113
#define ID_TB_ABOUT           3114
#define ID_TB_WIKI            3115

namespace {

struct AppState {
    HWND hwnd = nullptr;
    D2DRenderer renderer;

    // 自绘控件
    std::unique_ptr<UIPanel> pTemplate, pStd, pPlace, pOutput;
    std::unique_ptr<UILabel> lFmt, lSrc, lExe, lGpp, lPh, lCount, lOut, lLog, lProgress, lZipName;
    std::unique_ptr<UITextEdit> eTemplate, eSource, eExePath, eGpp, eCount, eOutDir, eLog, eZipName;
    std::unique_ptr<UIButton> bAddInput, bBrowseExe, bBrowseGpp, bProp, bRefresh;
    std::unique_ptr<UIButton> bBrowseOut, bGenIn, bRunOut, bGenRun, bOpenOut;
    std::unique_ptr<UIRadio> rSource, rExe;
    std::unique_ptr<UIListBox> listPh;
    std::unique_ptr<UIButton> bMin, bMax, bClose;
    std::unique_ptr<UIButton> tbImport, tbExport, tbSave, tbOptions, tbAbout, tbWiki;

    std::vector<UIControl*> controls;  // 按绘制顺序（后绘制在上）
    UIControl* focused = nullptr;
    UIControl* hovered = nullptr;
    UIControl* dragControl = nullptr;  // 正在拖动选择的控件（鼠标左键按下期间）

    AppConfig cfg;
    PlaceholderMap configs;
    TemplateDoc doc;
    std::vector<std::wstring> order;
    bool busy = false;

    // 保留系统原生标题栏（可拖动/缩放/系统菜单），内容区只自绘工具栏
    const float titleH = 0.0f;
    const float toolH = 38.0f;
};

AppState g;

// ---------- 控件工具 ----------
template <typename T, typename... Args>
T* AddControl(std::unique_ptr<T>& slot, Args&&... args) {
    slot.reset(new T(std::forward<Args>(args)...));
    g.controls.push_back(slot.get());
    return slot.get();
}

UITextEdit* FindEdit(int id) {
    for (UIControl* c : g.controls) {
        if (c->Id() == id && c->Kind() == UIControlKind::Edit) {
            return static_cast<UITextEdit*>(c);
        }
    }
    return nullptr;
}

void SetText(int id, const std::wstring& text) {
    if (UITextEdit* e = FindEdit(id)) e->SetText(text);
}

std::wstring GetText(int id) {
    if (UITextEdit* e = FindEdit(id)) return e->Text();
    return std::wstring();
}

// 判断目录下是否有文件或子目录（目录不存在视为空）
bool DirHasEntries(const std::wstring& dir) {
    WIN32_FIND_DATAW fd{};
    HANDLE hFind = FindFirstFileW((dir + L"*").c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return false;
    bool has = false;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        has = true;
        break;
    } while (FindNextFileW(hFind, &fd));
    FindClose(hFind);
    return has;
}

// 递归删除整个目录（用于"覆盖"临时目录时删除后重建）
bool RemoveDirRecursive(const std::wstring& dir) {
    if (GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES) return true;
    // 目录需双 null 结尾
    std::wstring from = dir;
    from.push_back(L'\0');
    from.push_back(L'\0');
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    op.fFlags = FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOF_NOCONFIRMMKDIR;
    const int rc = SHFileOperationW(&op);
    return rc == 0 && !op.fAnyOperationsAborted;
}

void AppendLog(LogLevel level, const std::wstring& text) {
    const wchar_t* tag = L"[信息] ";
    if (level == LogLevel::Success) tag = L"[成功] ";
    if (level == LogLevel::Warning) tag = L"[警告] ";
    if (level == LogLevel::Error) tag = L"[错误] ";
    std::wstring line = L"[" + cs::FormatTimeNow() + L"] " + tag + text + L"\r\n";
    UITextEdit* e = FindEdit(ID_EDIT_LOG);
    if (e) {
        e->SetText(e->Text() + line);
        e->MoveCaretToEnd();
    }
}

void RefreshPlaceholders() {
    const std::wstring text = GetText(ID_EDIT_TEMPLATE);
    g.doc = ParseTemplate(text);
    g.order = CollectPlaceholderNames(g.doc);
    for (const auto& name : g.order) {
        if (g.configs.find(name) == g.configs.end()) {
            PlaceholderConfig cfg;
            cfg.name = name;
            g.configs[name] = cfg;
        }
    }
    std::vector<std::wstring> items;
    for (const auto& name : g.order) {
        const PlaceholderConfig& cfg = g.configs[name];
        std::wstring line = name + L"  [" + ValueTypeName(cfg.type) + L"]  ";
        if (cfg.configured) {
            if (cfg.type == ValueType::String) {
                line += cfg.lenMinExpr + L" ~ " + cfg.lenMaxExpr + L" 字符";
            } else {
                line += cfg.minExpr + L" ~ " + cfg.maxExpr;
            }
        } else {
            line += L"未配置";
        }
        items.push_back(line);
    }
    g.listPh->SetItems(items);
}

void AddInputPlaceholder() {
    int index = 1;
    std::wstring name;
    for (;;) {
        name = L"x" + std::to_wstring(index);
        const bool inTemplate =
            std::find(g.order.begin(), g.order.end(), name) != g.order.end();
        if (!inTemplate && g.configs.find(name) == g.configs.end()) break;
        ++index;
    }
    UITextEdit* e = FindEdit(ID_EDIT_TEMPLATE);
    if (!e) return;
    const std::wstring token = L"$" + name + L"$";
    e->SetFocused(true);
    g.focused = e;
    const size_t caret = e->Caret();
    std::wstring t = e->Text();
    t.insert(caret, token);
    e->SetText(t);
    e->SetSelection(caret + token.size(), caret + token.size());

    PlaceholderConfig cfg;
    cfg.name = name;
    cfg.configured = true;
    cfg.minExpr = L"1";
    cfg.maxExpr = L"100";
    g.configs[name] = cfg;
    RefreshPlaceholders();
    AppendLog(LogLevel::Info, L"已插入占位符 " + token);
}

void UpdateSourceControls() {
    const bool sourceMode = g.rSource->Checked();
    g.eSource->SetEnabled(sourceMode);
    g.eGpp->SetEnabled(sourceMode);
    g.bBrowseGpp->SetEnabled(sourceMode);
    g.eExePath->SetEnabled(!sourceMode);
    g.bBrowseExe->SetEnabled(!sourceMode);
}

void SetBusy(bool busy) {
    g.busy = busy;
    g.bGenIn->SetEnabled(!busy);
    g.bRunOut->SetEnabled(!busy);
    g.bGenRun->SetEnabled(!busy);
    g.bBrowseOut->SetEnabled(!busy);
    g.lProgress->SetText(busy ? L"正在生成…" : L"就绪");
}

// 判断字符位置是否落在某个 $name$ 区间内
bool IsInsidePlaceholder(const std::wstring& text, int pos, std::wstring& name) {
    const int n = static_cast<int>(text.size());
    if (pos < 0 || pos > n) return false;
    int open = -1;
    for (int i = pos - 1; i >= 0; --i) {
        if (text[static_cast<size_t>(i)] == L'$') { open = i; break; }
    }
    if (open < 0) {
        if (pos < n && text[static_cast<size_t>(pos)] == L'$') open = pos;
        else return false;
    }
    const size_t close = text.find(L'$', static_cast<size_t>(open) + 1);
    if (close == std::wstring::npos || pos > static_cast<int>(close)) return false;
    const std::wstring candidate = text.substr(static_cast<size_t>(open) + 1,
                                               close - static_cast<size_t>(open) - 1);
    if (!IsValidPlaceholderName(candidate)) return false;
    name = candidate;
    return true;
}

void OpenPlaceholderProperties(const std::wstring& name, bool isNew) {
    if (!IsValidPlaceholderName(name)) {
        AppendLog(LogLevel::Warning, L"无效占位符名称，已忽略。");
        return;
    }
    if (g.configs.find(name) == g.configs.end()) {
        PlaceholderConfig cfg;
        cfg.name = name;
        g.configs[name] = cfg;
    }
    PlaceholderConfig& cfg = g.configs[name];
    if (ShowPlaceholderDialog(g.hwnd, cfg, isNew)) {
        RefreshPlaceholders();
        AppendLog(LogLevel::Info, L"已更新占位符 $" + name + L"$ 的配置。");
    }
}

void UpdateConfigFromUi() {
    std::wstring countText = cs::Trim(GetText(ID_EDIT_COUNT));
    int count = 10;
    try { count = std::stoi(countText); } catch (...) { count = 10; }
    g.cfg.sampleCount = std::clamp(count, 1, 1000);
    g.cfg.outputDir = cs::Trim(GetText(ID_EDIT_OUTDIR));
    // 过滤非法文件名字符后保存；若过滤结果与输入不同，同步回输入框便于用户看到实际包名
    g.cfg.zipName = cs::SanitizeFileName(cs::Trim(GetText(ID_EDIT_ZIPNAME)), L"Data");
    if (g.cfg.zipName != GetText(ID_EDIT_ZIPNAME)) {
        SetText(ID_EDIT_ZIPNAME, g.cfg.zipName);
    }
    g.cfg.gppPath = cs::Trim(GetText(ID_EDIT_GPP));
    g.cfg.exePath = cs::Trim(GetText(ID_EDIT_EXEPATH));
    g.cfg.sourceMode = g.rSource->Checked();
}

void OnGenerate(bool needIn, bool needOut) {
    if (IsWorkerRunning()) {
        AppendLog(LogLevel::Warning, L"当前正在生成中，请稍候或按 Esc 取消。");
        return;
    }
    UpdateConfigFromUi();
    if (g.cfg.sampleCount < 1 || g.cfg.sampleCount > 1000) {
        AppendLog(LogLevel::Error, L"样例数量必须是 1 ~ 1000 之间的整数。");
        return;
    }
    if (g.cfg.outputDir.empty()) {
        AppendLog(LogLevel::Error, L"请先选择输出文件夹。");
        return;
    }
    if (needOut && g.cfg.sourceMode) {
        if (g.cfg.gppPath.empty()) {
            AppendLog(LogLevel::Error, L"请配置 g++ 编译器路径。");
            return;
        }
        if (GetText(ID_EDIT_SOURCE).empty()) {
            AppendLog(LogLevel::Error, L"标程输入框为空，请粘贴 C++ 源码。");
            return;
        }
    }
    if (needOut && !g.cfg.sourceMode && g.cfg.exePath.empty()) {
        AppendLog(LogLevel::Error, L"请选择已编译好的标程 exe。");
        return;
    }

    g.doc = ParseTemplate(GetText(ID_EDIT_TEMPLATE));

    // ---- ZIP 同名检查（UI 线程弹窗，决定取消/覆盖）----
    // zip 名过滤 Windows 非法字符，为空则回退 Data
    const std::wstring zipName = cs::SanitizeFileName(g.cfg.zipName, L"Data");
    const std::wstring zipPath = cs::JoinPath(g.cfg.outputDir, zipName + L".zip");
    if (GetFileAttributesW(zipPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
        if (!ShowZipOverwriteDialog(g.hwnd, zipPath)) {
            AppendLog(LogLevel::Info, L"已取消导出，未产生任何文件。");
            return;  // 取消：不生成任何文件
        }
        AppendLog(LogLevel::Info, L"选择覆盖: " + zipPath);
    }

    // ---- 临时目录残留检查（放在同名检查之后：此处有删除副作用）----
    const std::wstring dataTmpDir = cs::TempDataDir();
    if (DirHasEntries(dataTmpDir)) {
        if (!ShowTempDirOverwriteDialog(g.hwnd, dataTmpDir)) {
            AppendLog(LogLevel::Info, L"已取消导出，未产生任何文件。");
            return;  // 取消：不生成任何文件
        }
        // 覆盖：删除原临时目录，稍后由 Worker 重新创建
        if (!RemoveDirRecursive(dataTmpDir)) {
            AppendLog(LogLevel::Error, L"无法删除临时目录（可能被占用）：" + dataTmpDir);
            return;
        }
        AppendLog(LogLevel::Info, L"已清空临时目录: " + dataTmpDir);
    }

    WorkerParams params;
    params.doc = g.doc;
    params.configs = g.configs;
    params.cfg = g.cfg;
    params.sourceCode = GetText(ID_EDIT_SOURCE);
    params.needIn = needIn;
    params.needOut = needOut;
    params.notifyHwnd = g.hwnd;
    params.seed = g.cfg.seed;
    params.zipPath = zipPath;
    if (!StartWorker(params)) {
        AppendLog(LogLevel::Error, L"无法启动工作线程。");
        return;
    }
    SetBusy(true);
    SaveConfig(g.cfg);
    AppendLog(LogLevel::Info, needOut ? L"开始生成并导出 zip…" : L"开始生成 .in 并导出 zip…");
}

// ---------- 命令分发 ----------
void OnCommand(int id) {
    switch (id) {
        case ID_BTN_ADDINPUT: AddInputPlaceholder(); break;
        case ID_BTN_REFRESH: RefreshPlaceholders(); break;
        case ID_BTN_PROP:
            if (!g.order.empty()) {
                int sel = g.listPh->SelectedIndex();
                if (sel >= 0 && sel < static_cast<int>(g.order.size())) {
                    OpenPlaceholderProperties(g.order[sel], false);
                } else {
                    AppendLog(LogLevel::Warning, L"请先在列表中选择一个占位符。");
                }
            } else {
                AppendLog(LogLevel::Warning, L"模板中还没有占位符。");
            }
            break;
        case ID_BTN_BROWSE_OUT: {
            std::wstring path;
            if (PickFolder(g.hwnd, path)) {
                SetText(ID_EDIT_OUTDIR, path);
                g.cfg.outputDir = path;
                SaveConfig(g.cfg);
            }
            break;
        }
        case ID_BTN_BROWSE_EXE: {
            std::wstring path;
            if (PickOpenFile(g.hwnd, L"选择标程 exe",
                             {{L"可执行文件", L"*.exe"}, {L"所有文件", L"*.*"}}, L"exe", path)) {
                SetText(ID_EDIT_EXEPATH, path);
            }
            break;
        }
        case ID_BTN_BROWSE_GPP: {
            std::wstring path;
            if (PickOpenFile(g.hwnd, L"选择 g++.exe",
                             {{L"编译器", L"g++.exe;mingw32-g++.exe"},
                              {L"所有文件", L"*.*"}}, L"exe", path)) {
                SetText(ID_EDIT_GPP, path);
            }
            break;
        }
        case ID_BTN_GEN_IN: OnGenerate(true, false); break;
        case ID_BTN_RUN_OUT: OnGenerate(false, true); break;
        case ID_BTN_GEN_RUN: OnGenerate(true, true); break;
        case ID_BTN_OPEN_OUT: {
            UpdateConfigFromUi();
            if (!g.cfg.outputDir.empty()) {
                ShellExecuteW(g.hwnd, L"open", g.cfg.outputDir.c_str(), nullptr, nullptr,
                              SW_SHOWNORMAL);
            } else {
                AppendLog(LogLevel::Warning, L"输出目录为空。");
            }
            break;
        }
        case ID_TB_IMPORT: {
            std::wstring path;
            if (PickOpenFile(g.hwnd, L"导入模板",
                             {{L"模板文件", L"*.tpl"}, {L"所有文件", L"*.*"}}, L"tpl", path)) {
                std::wstring text, err;
                if (cs::ReadTextFile(path, text, &err)) {
                    SetText(ID_EDIT_TEMPLATE, text);
                    RefreshPlaceholders();
                    AppendLog(LogLevel::Success, L"已导入模板: " + path);
                } else {
                    AppendLog(LogLevel::Error, err);
                }
            }
            break;
        }
        case ID_TB_EXPORT: {
            std::wstring path;
            if (PickSaveFile(g.hwnd, L"导出模板", {{L"模板文件", L"*.tpl"}}, L"tpl", path)) {
                std::wstring err;
                if (cs::WriteTextFile(path, GetText(ID_EDIT_TEMPLATE), true, &err)) {
                    AppendLog(LogLevel::Success, L"已导出模板: " + path);
                } else {
                    AppendLog(LogLevel::Error, err);
                }
            }
            break;
        }
        case ID_TB_SAVE: {
            const std::wstring path = cs::GetExeDir() + L"template.tpl";
            std::wstring err;
            if (cs::WriteTextFile(path, GetText(ID_EDIT_TEMPLATE), true, &err)) {
                AppendLog(LogLevel::Success, L"模板已保存: " + path);
            } else {
                AppendLog(LogLevel::Error, err);
            }
            break;
        }
        case ID_TB_OPTIONS:
            UpdateConfigFromUi();
            if (ShowOptionsDialog(g.hwnd, g.cfg)) {
                SaveConfig(g.cfg);
                AppendLog(LogLevel::Info, L"选项已保存。");
            }
            break;
        case ID_TB_ABOUT: ShowAboutDialog(g.hwnd); break;
        case ID_TB_WIKI:
            // 打开 Gitee Wiki（使用系统默认浏览器）
            ShellExecuteW(g.hwnd, L"open",
                          L"https://gitee.com/MC_XiYue_OvO/case-seed/wikis/pages",
                          nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case ID_CMD_CANCEL:
            if (IsWorkerRunning()) {
                CancelWorker();
                AppendLog(LogLevel::Warning, L"已发送取消请求。");
            }
            break;
        case ID_TITLE_MIN: ShowWindow(g.hwnd, SW_MINIMIZE); break;
        case ID_TITLE_MAX: {
            WINDOWPLACEMENT wp{};
            wp.length = sizeof(wp);
            GetWindowPlacement(g.hwnd, &wp);
            ShowWindow(g.hwnd, wp.showCmd == SW_SHOWMAXIMIZED ? SW_RESTORE : SW_MAXIMIZE);
            break;
        }
        case ID_TITLE_CLOSE: PostMessageW(g.hwnd, WM_CLOSE, 0, 0); break;
        default: break;
    }
}

// ---------- 布局 ----------
void Layout(int width, int height) {
    const float M = 14.0f;
    const float titleH = g.titleH;
    const float toolY = titleH;
    const float toolH = g.toolH;
    const float top = titleH + toolH + M;

    // 标题栏按钮：使用原生标题栏，不再自绘，隐藏
    g.bClose->SetVisible(false);
    g.bMax->SetVisible(false);
    g.bMin->SetVisible(false);

    // 工具栏
    float tx = M;
    g.tbImport->SetRect(tx, toolY + 6, 84, 26); tx += 90;
    g.tbExport->SetRect(tx, toolY + 6, 84, 26); tx += 90;
    g.tbSave->SetRect(tx, toolY + 6, 90, 26); tx += 96;
    g.tbOptions->SetRect(tx, toolY + 6, 78, 26); tx += 84;
    g.tbWiki->SetRect(tx, toolY + 6, 62, 26); tx += 68;
    g.tbAbout->SetRect(tx, toolY + 6, 64, 26);

    const float contentH = height - top - M;
    const float leftW = static_cast<float>(std::max(320, width * 2 / 5));
    const float inM = 14.0f;

    // 左卡片：格式模板（卡片标题占顶部 ~30px）
    g.pTemplate->SetRect(M, top, leftW - M - M / 2, contentH);
    const float lx = M + inM;
    const float lw = g.pTemplate->Rect().right - M - inM - M / 2;
    g.lFmt->SetRect(lx, top + 34, lw, 20);
    const float fmtY = top + 58;
    const float btnH = 32.0f;
    g.eTemplate->SetRect(lx, fmtY, lw, g.pTemplate->Rect().bottom - fmtY - btnH - inM - 6);
    g.bAddInput->SetRect(lx, g.pTemplate->Rect().bottom - btnH - inM, 130, btnH);

    // 右列
    const float rx = leftW + M / 2;
    const float rw = width - rx - M;
    const float rightTopH = std::max(200.0f, contentH * 0.44f);

    // 右上卡片：标程
    g.pStd->SetRect(rx, top, rw, rightTopH);
    g.lSrc->SetRect(rx + inM, top + 34, 64, 24);
    g.rSource->SetRect(rx + inM + 68, top + 33, 100, 26);
    g.rExe->SetRect(rx + inM + 176, top + 33, 100, 26);
    const float stdTop = top + 64;
    const float srcH = std::max(48.0f, rightTopH - 64 - 2 * 32 - inM);
    g.eSource->SetRect(rx + inM, stdTop, rw - 2 * inM, srcH);
    const float row1 = stdTop + srcH + 8;
    g.lExe->SetRect(rx + inM, row1 + 4, 56, 20);
    g.eExePath->SetRect(rx + inM + 60, row1, rw - 2 * inM - 60 - 70, 28);
    g.bBrowseExe->SetRect(g.pStd->Rect().right - inM - 70, row1, 70, 28);
    const float row2 = row1 + 34;
    g.lGpp->SetRect(rx + inM, row2 + 4, 56, 20);
    g.eGpp->SetRect(rx + inM + 60, row2, rw - 2 * inM - 60 - 70, 28);
    g.bBrowseGpp->SetRect(g.pStd->Rect().right - inM - 70, row2, 70, 28);

    // 右下卡片：占位符 + 输出
    const float by2 = top + rightTopH + M / 2;
    g.pPlace->SetRect(rx, by2, rw, contentH - rightTopH - M / 2);
    const float py = by2;
    g.lPh->SetRect(rx + inM, py + 8, 80, 20);
    g.bRefresh->SetRect(rx + rw - inM - 60, py + 7, 60, 22);
    g.bProp->SetRect(rx + rw - inM - 60 - 68, py + 7, 60, 22);
    const float listY = py + 34;
    const float bottomH = g.pPlace->Rect().bottom - listY - inM;
    const float listH = std::max(66.0f, bottomH * 0.42f);
    const float halfW = (rw - 2 * inM - 10) / 2.0f;
    g.listPh->SetRect(rx + inM, listY, halfW, listH);
    const float cx = rx + inM + halfW + 10;
    const float cw = rw - 2 * inM - halfW - 10;
    g.lCount->SetRect(cx, listY + 2, 52, 20);
    g.eCount->SetRect(cx + 54, listY, cw - 54, 26);
    g.lOut->SetRect(cx, listY + 31, 52, 20);
    g.eOutDir->SetRect(cx + 54, listY + 29, cw - 54 - 76, 26);
    g.bBrowseOut->SetRect(cx + cw - 76, listY + 29, 76, 26);
    g.lZipName->SetRect(cx, listY + 60, 52, 20);
    g.eZipName->SetRect(cx + 54, listY + 58, cw - 54, 26);

    const float btnY = listY + std::max(listH, 96.0f) + 8;
    const float bw = (rw - 2 * inM - 18) / 4.0f;
    g.bGenIn->SetRect(rx + inM, btnY, bw, 30);
    g.bRunOut->SetRect(rx + inM + (bw + 6), btnY, bw, 30);
    g.bGenRun->SetRect(rx + inM + (bw + 6) * 2, btnY, bw, 30);
    g.bOpenOut->SetRect(rx + inM + (bw + 6) * 3, btnY, bw, 30);
    g.bGenRun->SetPrimary(true);

    const float logY = btnY + 38;
    g.lLog->SetRect(rx + inM, logY + 4, 40, 20);
    g.lProgress->SetRect(rx + inM + 44, logY + 4, rw - 2 * inM - 44, 20);
    g.eLog->SetRect(rx + inM, logY + 26, rw - 2 * inM,
                    g.pPlace->Rect().bottom - logY - 26 - inM);
}

// ---------- 消息分发 ----------
UIControl* HitTest(int x, int y) {
    for (auto it = g.controls.rbegin(); it != g.controls.rend(); ++it) {
        UIControl* c = *it;
        if (c->Visible() && c->Enabled() && c->HitTest(x, y)) return c;
    }
    return nullptr;
}

UIControl* HitTestAny(int x, int y) {
    for (auto it = g.controls.rbegin(); it != g.controls.rend(); ++it) {
        UIControl* c = *it;
        if (c->Visible() && c->HitTest(x, y)) return c;
    }
    return nullptr;
}

void SetFocus(UIControl* c) {
    if (g.focused && g.focused != c) g.focused->SetFocused(false);
    g.focused = c;
    if (c && c->Focusable()) c->SetFocused(true);
}

// ---------------- WndProc ----------------
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g.hwnd = hwnd;
            g.renderer.Init(hwnd);

            AddControl<UIPanel>(g.pTemplate, 1, L"格式模板");
            AddControl<UIPanel>(g.pStd, 2, L"标程设置");
            AddControl<UIPanel>(g.pPlace, 3, L"");  // 内容自带标签，不画卡片标题

            AddControl<UILabel>(g.lFmt, 4, L"顶部栏有 Wiki 入口", 11.5f, false);
            AddControl<UITextEdit>(g.eTemplate, ID_EDIT_TEMPLATE, true, false);
            AddControl<UIButton>(g.bAddInput, ID_BTN_ADDINPUT, L"添加输入", true);
            g.bAddInput->SetOnClick([] { AddInputPlaceholder(); });

            AddControl<UILabel>(g.lSrc, 5, L"标程来源", 11.5f, true);
            AddControl<UIRadio>(g.rSource, ID_RADIO_SOURCE, L"源码编译", 1);
            AddControl<UIRadio>(g.rExe, ID_RADIO_EXE, L"已有 exe", 1);
            AddControl<UITextEdit>(g.eSource, ID_EDIT_SOURCE, true, false);
            AddControl<UILabel>(g.lExe, 6, L"exe", 11.5f, false);
            AddControl<UITextEdit>(g.eExePath, ID_EDIT_EXEPATH, false, false);
            AddControl<UIButton>(g.bBrowseExe, ID_BTN_BROWSE_EXE, L"浏览…");
            g.bBrowseExe->SetOnClick([] { OnCommand(ID_BTN_BROWSE_EXE); });
            AddControl<UILabel>(g.lGpp, 7, L"g++", 11.5f, false);
            AddControl<UITextEdit>(g.eGpp, ID_EDIT_GPP, false, false);
            AddControl<UIButton>(g.bBrowseGpp, ID_BTN_BROWSE_GPP, L"浏览…");
            g.bBrowseGpp->SetOnClick([] { OnCommand(ID_BTN_BROWSE_GPP); });

            AddControl<UILabel>(g.lPh, 8, L"占位符列表", 11.5f, true);
            AddControl<UIButton>(g.bProp, ID_BTN_PROP, L"属性");
            g.bProp->SetOnClick([] { OnCommand(ID_BTN_PROP); });
            AddControl<UIButton>(g.bRefresh, ID_BTN_REFRESH, L"刷新");
            g.bRefresh->SetOnClick([] { OnCommand(ID_BTN_REFRESH); });
            AddControl<UIListBox>(g.listPh, ID_LIST_PLACEHOLDERS);
            g.listPh->SetOnDoubleClick([](int index) {
                if (index >= 0 && index < static_cast<int>(g.order.size())) {
                    OpenPlaceholderProperties(g.order[index], false);
                }
            });

            AddControl<UILabel>(g.lCount, 9, L"样例数", 11.5f, false);
            AddControl<UITextEdit>(g.eCount, ID_EDIT_COUNT, false, false);
            AddControl<UILabel>(g.lOut, 10, L"输出目录", 11.5f, false);
            AddControl<UITextEdit>(g.eOutDir, ID_EDIT_OUTDIR, false, false);
            AddControl<UIButton>(g.bBrowseOut, ID_BTN_BROWSE_OUT, L"选择文件夹");
            g.bBrowseOut->SetOnClick([] { OnCommand(ID_BTN_BROWSE_OUT); });
            AddControl<UILabel>(g.lZipName, 13, L"ZIP包名", 11.5f, false);
            AddControl<UITextEdit>(g.eZipName, ID_EDIT_ZIPNAME, false, false);

            AddControl<UIButton>(g.bGenIn, ID_BTN_GEN_IN, L"仅生成 in");
            g.bGenIn->SetOnClick([] { OnGenerate(true, false); });
            AddControl<UIButton>(g.bRunOut, ID_BTN_RUN_OUT, L"仅运行 out");
            g.bRunOut->SetOnClick([] { OnGenerate(false, true); });
            AddControl<UIButton>(g.bGenRun, ID_BTN_GEN_RUN, L"生成并运行", true);
            g.bGenRun->SetOnClick([] { OnGenerate(true, true); });
            AddControl<UIButton>(g.bOpenOut, ID_BTN_OPEN_OUT, L"打开输出目录");
            g.bOpenOut->SetOnClick([] { OnCommand(ID_BTN_OPEN_OUT); });

            AddControl<UILabel>(g.lLog, 11, L"日志", 11.5f, true);
            AddControl<UILabel>(g.lProgress, 12, L"就绪", 11.5f, false);
            AddControl<UITextEdit>(g.eLog, ID_EDIT_LOG, true, true);

            // 标题栏按钮
            AddControl<UIButton>(g.bMin, ID_TITLE_MIN, L"−");
            g.bMin->SetOnClick([] { OnCommand(ID_TITLE_MIN); });
            AddControl<UIButton>(g.bMax, ID_TITLE_MAX, L"□");
            g.bMax->SetOnClick([] { OnCommand(ID_TITLE_MAX); });
            AddControl<UIButton>(g.bClose, ID_TITLE_CLOSE, L"×");
            g.bClose->SetOnClick([] { OnCommand(ID_TITLE_CLOSE); });

            // 工具栏
            AddControl<UIButton>(g.tbImport, ID_TB_IMPORT, L"导入模板");
            g.tbImport->SetOnClick([] { OnCommand(ID_TB_IMPORT); });
            AddControl<UIButton>(g.tbExport, ID_TB_EXPORT, L"导出模板");
            g.tbExport->SetOnClick([] { OnCommand(ID_TB_EXPORT); });
            AddControl<UIButton>(g.tbSave, ID_TB_SAVE, L"保存模板");
            g.tbSave->SetOnClick([] { OnCommand(ID_TB_SAVE); });
            AddControl<UIButton>(g.tbOptions, ID_TB_OPTIONS, L"选项");
            g.tbOptions->SetOnClick([] { OnCommand(ID_TB_OPTIONS); });
            AddControl<UIButton>(g.tbWiki, ID_TB_WIKI, L"Wiki");
            g.tbWiki->SetOnClick([] { OnCommand(ID_TB_WIKI); });
            AddControl<UIButton>(g.tbAbout, ID_TB_ABOUT, L"关于");
            g.tbAbout->SetOnClick([] { OnCommand(ID_TB_ABOUT); });

            // 单选互斥
            g.rSource->SetOnSelect([] {
                g.rExe->SetChecked(false);
                UpdateSourceControls();
            });
            g.rExe->SetOnSelect([] {
                g.rSource->SetChecked(false);
                UpdateSourceControls();
            });

            // 模板编辑框内容变化 -> 刷新占位符列表
            // 通过轮询在 WM_PAINT 前检测（见 Paint 中的 m_lastTemplate）

            g.cfg = LoadConfig();
            SetText(ID_EDIT_OUTDIR, g.cfg.outputDir);
            SetText(ID_EDIT_ZIPNAME, g.cfg.zipName);
            SetText(ID_EDIT_GPP, g.cfg.gppPath);
            SetText(ID_EDIT_EXEPATH, g.cfg.exePath);
            SetText(ID_EDIT_COUNT, std::to_wstring(g.cfg.sampleCount));
            g.rSource->SetChecked(g.cfg.sourceMode);
            g.rExe->SetChecked(!g.cfg.sourceMode);
            UpdateSourceControls();

            SetText(ID_EDIT_TEMPLATE, L"$n$\n$a1$ $a2$ $a3$\n");
            RefreshPlaceholders();
            for (auto& pair : g.configs) {
                PlaceholderConfig& cfg = pair.second;
                cfg.configured = true;
                cfg.minExpr = L"1";
                cfg.maxExpr = (cfg.name == L"n") ? L"5" : L"100";
            }
            RefreshPlaceholders();

            AppendLog(LogLevel::Info, L"就绪。已载入示例模板，可直接“仅生成 in”体验。");
            AppendLog(LogLevel::Info, L"Ctrl+S 保存模板，F5 生成并运行，Esc 取消。");

            // 启动时后台检查一次新版本（不阻塞界面）
            StartUpdateCheck(g.hwnd);
            return 0;
        }

        case WM_SIZE:
            g.renderer.Resize(static_cast<UINT>(LOWORD(lp)), static_cast<UINT>(HIWORD(lp)));
            Layout(static_cast<int>(LOWORD(lp)), static_cast<int>(HIWORD(lp)));
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lp);
            info->ptMinTrackSize.x = 940;
            info->ptMinTrackSize.y = 660;
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            static std::wstring lastTemplate;
            const std::wstring nowTemplate = GetText(ID_EDIT_TEMPLATE);
            if (nowTemplate != lastTemplate) {
                lastTemplate = nowTemplate;
                RefreshPlaceholders();
            }

            PAINTSTRUCT ps;
            BeginPaint(hwnd, &ps);
            g.renderer.BeginDraw();
            RECT client{};
            GetClientRect(hwnd, &client);
            const float W = static_cast<float>(client.right);

            g.renderer.RT()->Clear(Theme::Bg);
            // 工具栏底色与底线（标题栏交给系统原生绘制）
            g.renderer.RT()->FillRectangle(
                D2D1::RectF(0, 0, W, g.toolH), g.renderer.Brush(Theme::TitleBar));
            g.renderer.RT()->DrawLine(D2D1::Point2F(0, g.toolH),
                                      D2D1::Point2F(W, g.toolH),
                                      g.renderer.Brush(Theme::TitleBarLine), 1.0f);

            for (UIControl* c : g.controls) {
                if (c->Visible()) c->Paint(g.renderer);
            }
            g.renderer.EndDraw();
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_LBUTTONDOWN: {
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            UIMouseMsg m{x, y, (wp & MK_SHIFT) != 0, (wp & MK_CONTROL) != 0};
            UIControl* c = HitTest(x, y);
            SetFocus(c);
            if (c) c->OnMouseDown(m);
            // 记录拖动目标：拖动期间所有 MOUSEMOVE 只发给它，避免被 hover 的 (-1,-1) 干扰选区
            g.dragControl = (c && (c->Kind() == UIControlKind::Edit ||
                                   c->Kind() == UIControlKind::ListBox)) ? c : nullptr;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEMOVE: {
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            UIMouseMsg m{x, y, (wp & MK_SHIFT) != 0, (wp & MK_CONTROL) != 0};
            if (g.dragControl) {
                // 正在拖动：只通知目标控件，用真实坐标，不触发 hover 切换
                g.dragControl->OnMouseMove(m);
            } else {
                UIControl* hover = HitTestAny(x, y);
                if (hover != g.hovered) {
                    if (g.hovered) g.hovered->OnMouseMove(UIMouseMsg{-1, -1});
                    g.hovered = hover;
                }
                if (g.focused) g.focused->OnMouseMove(m);
                for (UIControl* c : g.controls) {
                    if (c->Kind() == UIControlKind::Button || c->Kind() == UIControlKind::Radio)
                        c->OnMouseMove(m);
                }
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONUP: {
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            UIMouseMsg m{x, y, (wp & MK_SHIFT) != 0, (wp & MK_CONTROL) != 0};
            for (UIControl* c : g.controls) {
                if (c->Visible() && c->Enabled()) c->OnMouseUp(m);
            }
            g.dragControl = nullptr;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONDBLCLK: {
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            UIMouseMsg m{x, y, false, false};
            UIControl* c = HitTest(x, y);
            if (c) c->OnDoubleClick(m);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            const int delta = GET_WHEEL_DELTA_WPARAM(wp);
            if (g.focused) g.focused->OnMouseWheel(delta);
            g.listPh->OnMouseWheel(delta);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_KEYDOWN: {
            UIMouseMsg mod{0, 0, (GetKeyState(VK_SHIFT) & 0x8000) != 0,
                           (GetKeyState(VK_CONTROL) & 0x8000) != 0};
            // 全局快捷键
            if (mod.control && wp == 'S') { OnCommand(ID_TB_SAVE); return 0; }
            if (wp == VK_F5) { OnGenerate(true, true); return 0; }
            if (wp == VK_ESCAPE) { OnCommand(ID_CMD_CANCEL); return 0; }
            // Ctrl+Tab 强制切换焦点（因为普通 Tab 已被文本框用于缩进）
            const bool forceTabNav = mod.control && wp == VK_TAB;
            // 焦点控件优先：文本框会消费 Tab 输入制表符，返回 true 表示已处理。
            if (!forceTabNav && g.focused && g.focused->OnKeyDown(wp, mod)) {
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            // 控件未处理 Tab 时，才做焦点循环
            if (wp == VK_TAB) {
                size_t idx = 0;
                for (size_t i = 0; i < g.controls.size(); ++i) {
                    if (g.controls[i] == g.focused) { idx = i; break; }
                }
                for (size_t k = 1; k <= g.controls.size(); ++k) {
                    UIControl* c = g.controls[(idx + k) % g.controls.size()];
                    if (c->Focusable() && c->Enabled() && c->Visible()) {
                        SetFocus(c);
                        break;
                    }
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            return 0;
        }
        case WM_CHAR: {
            if (g.focused && g.focused->OnChar(static_cast<wchar_t>(wp))) {
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            return 0;
        }
        case WM_IME_STARTCOMPOSITION:
        case WM_IME_ENDCOMPOSITION: {
            if (UITextEdit* e = dynamic_cast<UITextEdit*>(g.focused)) {
                e->ClearIme();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_IME_COMPOSITION: {
            if ((lp & GCS_COMPSTR) && g.focused) {
                HIMC himc = ImmGetContext(hwnd);
                if (himc) {
                    const int len = ImmGetCompositionStringW(himc, GCS_COMPSTR, nullptr, 0);
                    if (len > 0) {
                        std::wstring comp(static_cast<size_t>(len) / sizeof(wchar_t), L'\0');
                        ImmGetCompositionStringW(himc, GCS_COMPSTR, &comp[0],
                                                 static_cast<DWORD>(len));
                        if (UITextEdit* e = dynamic_cast<UITextEdit*>(g.focused)) {
                            e->OnImeComposition(comp);
                        }
                    }
                    ImmReleaseContext(hwnd, himc);
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_IME_CHAR: {
            if (g.focused && g.focused->OnChar(static_cast<wchar_t>(wp))) {
                if (UITextEdit* e = dynamic_cast<UITextEdit*>(g.focused)) e->ClearIme();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            return 0;
        }
        case WM_CONTEXTMENU: {
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            // 先检查是否点在模板占位符上
            if (x != -1 || y != -1) {
                POINT pt{x, y};
                ScreenToClient(hwnd, &pt);
                if (g.eTemplate->HitTest(pt.x, pt.y)) {
                    // 用近似字符位置判断（按点击 x 推算模板中的字符索引）
                    std::wstring name;
                    const std::wstring text = g.eTemplate->Text();
                    const int charPos = static_cast<int>(
                        (pt.x - g.eTemplate->Rect().left - 6) / 6.7f);
                    if (IsInsidePlaceholder(text, charPos, name)) {
                        OpenPlaceholderProperties(name, false);
                        return 0;
                    }
                }
            }
            UIControl* c = g.focused;
            if (c) c->OnContextMenu(x, y);
            return 0;
        }

        case WM_APP_LOG: {
            auto* entry = reinterpret_cast<LogEntry*>(lp);
            if (entry) {
                AppendLog(entry->level, entry->text);
                delete entry;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_APP_PROGRESS: {
            g.lProgress->SetText(L"进度: " + std::to_wstring(static_cast<int>(wp)) +
                                 L" / " + std::to_wstring(static_cast<int>(lp)));
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_APP_ZIP_ERROR: {
            auto* reason = reinterpret_cast<std::wstring*>(lp);
            if (reason) {
                ShowInfoDialog(hwnd, L"导出失败", *reason);
                delete reason;
            }
            return 0;
        }
        case WM_APP_ZIP_OK: {
            ShowInfoDialog(hwnd, L"导出完成", L"数据已导出为 zip 压缩包，已保存到输出目录");
            return 0;
        }
        case WM_APP_UPDATE_LOG: {
            auto* text = reinterpret_cast<std::wstring*>(lp);
            if (text) {
                AppendLog(LogLevel::Info, *text);
                delete text;
            }
            return 0;
        }
        case WM_APP_UPDATE_READY: {
            auto* ver = reinterpret_cast<std::wstring*>(lp);
            if (ver) {
                ShowUpdateNotification(hwnd, *ver);
                // 8 秒后移除临时托盘图标
                SetTimer(hwnd, 0xC5EE, 8000, nullptr);
                delete ver;
            }
            return 0;
        }
        case WM_TIMER:
            if (wp == 0xC5EE) {
                KillTimer(hwnd, 0xC5EE);
                RemoveUpdateNotificationIcon(hwnd);
                return 0;
            }
            break;
        case WM_APP_DONE: {
            SetBusy(false);
            AppendLog(wp != 0 ? LogLevel::Success : LogLevel::Warning,
                      wp != 0 ? L"全部完成。"
                              : L"任务结束（存在错误或已取消），请查看日志。");
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_COMMAND: {
            // 加速器表（Ctrl+S / F5 / Esc）经 TranslateAccelerator 转成 WM_COMMAND，
            // 必须在这里处理，否则按键会被 DefWindowProc 丢弃。
            switch (LOWORD(wp)) {
                case ID_CMD_SAVE_TPL: OnCommand(ID_TB_SAVE); break;
                case ID_CMD_GENRUN: OnGenerate(true, true); break;
                case ID_CMD_CANCEL: OnCommand(ID_CMD_CANCEL); break;
                default: break;
            }
            return 0;
        }

        case WM_CLOSE:
            if (IsWorkerRunning()) {
                // 先请求取消并等待线程收尾，避免直接退出导致临时目录/zip 残留
                CancelWorker();
                WaitWorkerDone(8000);
            }
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY: {
            UpdateConfigFromUi();
            SaveConfig(g.cfg);
            g.renderer.Shutdown();
            PostQuitMessage(0);
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

HWND CreateMainWindow(HINSTANCE hInst, int nCmdShow) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    // 程序图标（编译进 exe 的 icon.ico）。
    // 必须按系统要求分别加载大/小图标：LoadIconW 固定取 32x32，高 DPI 下
    // 任务栏/标题栏需要更大的尺寸，尺寸不符时会回退成 exe 默认图标。
    wc.hIcon = cs::LoadAppIcon(hInst, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"CaseSeedMainWindow";
    wc.hIconSm = cs::LoadAppIcon(hInst, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON));
    if (wc.hIcon == nullptr) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    if (wc.hIconSm == nullptr) wc.hIconSm = wc.hIcon;
    if (RegisterClassExW(&wc) == 0) return nullptr;

    const HWND hwnd = CreateWindowExW(
        0, L"CaseSeedMainWindow", L"CaseSeed - OI 样例生成器",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1240, 800,
        nullptr, nullptr, hInst, nullptr);
    if (hwnd == nullptr) return nullptr;
    // 标题栏 / 任务栏 / Alt+Tab 显示程序图标
    if (wc.hIcon != nullptr) {
        SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(wc.hIcon));
        SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(wc.hIconSm));
    }
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);
    return hwnd;
}
