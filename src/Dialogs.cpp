#include "Dialogs.h"

#include "Config.h"
#include "Expression.h"
#include "ModalDialog.h"

#include <shellapi.h>

#include <algorithm>

// 用系统默认浏览器打开 URL
static void OpenUrl(const wchar_t* url) {
    ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
}

namespace {

// ---------------- 占位符属性对话框 ----------------
class PlaceholderDialog : public ModalDialog {
public:
    PlaceholderDialog(PlaceholderConfig& cfg, bool isNew)
        : ModalDialog(isNew ? L"新建占位符" : L"占位符属性", 470, 470),
          m_cfg(cfg), m_isNew(isNew) {}

    void BuildControls(float W, float) override {
        const float x = 16.0f;
        const float labelW = 92.0f;
        const float fieldX = x + labelW;
        const float fieldW = W - fieldX - 24.0f;
        float y = 14.0f;
        const float rowH = 30.0f;

        AddControl<UILabel>(1, L"占位符名称", 12.0f, true)->SetRect(x, y, labelW, 24);
        auto* nameText = AddControl<UILabel>(2, L"$" + m_cfg.name + L"$", 12.0f, false);
        nameText->SetRect(fieldX, y, fieldW, 24);
        nameText->SetColor(Theme::Primary);
        y += rowH;

        AddControl<UILabel>(3, L"数据类型", 12.0f, false)->SetRect(x, y, labelW, 24);
        m_comboType = AddControl<UIComboBox>(4);
        m_comboType->SetItems({L"整数", L"长整数", L"浮点数", L"字符", L"字符串"},
                              ValueTypeToIndex(m_cfg.type));
        m_comboType->SetRect(fieldX, y, 150, 26);
        y += rowH;

        AddControl<UILabel>(5, L"最小值 (表达式)", 12.0f, false)->SetRect(x, y, labelW, 24);
        m_editMin = AddControl<UITextEdit>(6, false, false);
        m_editMin->SetText(m_cfg.minExpr);
        m_editMin->SetRect(fieldX, y, fieldW, 26);
        y += rowH;

        AddControl<UILabel>(7, L"最大值 (表达式)", 12.0f, false)->SetRect(x, y, labelW, 24);
        m_editMax = AddControl<UITextEdit>(8, false, false);
        m_editMax->SetText(m_cfg.maxExpr);
        m_editMax->SetRect(fieldX, y, fieldW, 26);
        y += rowH;

        AddControl<UILabel>(9, L"小数位", 12.0f, false)->SetRect(x, y, labelW, 24);
        m_editDec = AddControl<UITextEdit>(10, false, false);
        m_editDec->SetText(std::to_wstring(m_cfg.decimals));
        m_editDec->SetRect(fieldX, y, 90, 26);
        y += rowH;

        AddControl<UILabel>(11, L"字符集", 12.0f, false)->SetRect(x, y, labelW, 24);
        m_editCharset = AddControl<UITextEdit>(12, false, false);
        m_editCharset->SetText(m_cfg.charset);
        m_editCharset->SetRect(fieldX, y, fieldW, 26);
        y += rowH;

        AddControl<UILabel>(13, L"长度范围", 12.0f, false)->SetRect(x, y, labelW, 24);
        m_editLenMin = AddControl<UITextEdit>(14, false, false);
        m_editLenMin->SetText(m_cfg.lenMinExpr);
        m_editLenMin->SetRect(fieldX, y, 90, 26);
        m_editLenMax = AddControl<UITextEdit>(15, false, false);
        m_editLenMax->SetText(m_cfg.lenMaxExpr);
        m_editLenMax->SetRect(fieldX + 110, y, 90, 26);
        AddControl<UILabel>(16, L"~", 12.0f, false)->SetRect(fieldX + 100, y, 10, 26);
        y += rowH;

        AddControl<UILabel>(17, L"前缀", 12.0f, false)->SetRect(x, y, labelW, 24);
        m_editPrefix = AddControl<UITextEdit>(18, false, false);
        m_editPrefix->SetText(m_cfg.prefix);
        m_editPrefix->SetRect(fieldX, y, 150, 26);
        AddControl<UILabel>(19, L"后缀", 12.0f, false)->SetRect(fieldX + 166, y, 40, 24);
        m_editSuffix = AddControl<UITextEdit>(20, false, false);
        m_editSuffix->SetText(m_cfg.suffix);
        m_editSuffix->SetRect(fieldX + 206, y, 120, 26);
        y += rowH + 4;

        m_chkDup = AddControl<UICheckBox>(21, L"允许重复", m_cfg.allowDuplicate);
        m_chkDup->SetRect(x + 4, y, 120, 26);
        m_chkBoundary = AddControl<UICheckBox>(22, L"优先取边界值", m_cfg.preferBoundary);
        m_chkBoundary->SetRect(x + 140, y, 150, 26);
        y += rowH + 2;

        auto* hint = AddControl<UILabel>(23,
            L"范围支持表达式：1、100、n、n*n、n-1、m；纯数字范围写反会自动交换。",
            11.0f, false);
        hint->SetColor(Theme::TextMuted);
        hint->SetRect(x, y, W - 2 * x, 40);
    }

    void Apply() override {
        m_cfg.type = ValueTypeFromIndex(m_comboType->SelectedIndex());
        m_cfg.minExpr = cs::Trim(m_editMin->Text());
        m_cfg.maxExpr = cs::Trim(m_editMax->Text());
        m_cfg.charset = m_editCharset->Text();
        m_cfg.lenMinExpr = cs::Trim(m_editLenMin->Text());
        m_cfg.lenMaxExpr = cs::Trim(m_editLenMax->Text());
        m_cfg.prefix = m_editPrefix->Text();
        m_cfg.suffix = m_editSuffix->Text();
        int dec = 2;
        try { dec = std::stoi(m_editDec->Text()); } catch (...) { dec = 2; }
        m_cfg.decimals = std::clamp(dec, 0, 10);
        m_cfg.allowDuplicate = m_chkDup->Checked();
        m_cfg.preferBoundary = m_chkBoundary->Checked();

        double lo = 0.0, hi = 0.0;
        std::wstring ignored;
        if (EvaluateExpression(m_cfg.minExpr, nullptr, lo, &ignored) &&
            EvaluateExpression(m_cfg.maxExpr, nullptr, hi, &ignored) && lo > hi) {
            std::swap(m_cfg.minExpr, m_cfg.maxExpr);
        }
        if (EvaluateExpression(m_cfg.lenMinExpr, nullptr, lo, &ignored) &&
            EvaluateExpression(m_cfg.lenMaxExpr, nullptr, hi, &ignored) && lo > hi) {
            std::swap(m_cfg.lenMinExpr, m_cfg.lenMaxExpr);
        }
        m_cfg.configured = true;
    }

private:
    PlaceholderConfig& m_cfg;
    bool m_isNew;
    UIComboBox* m_comboType = nullptr;
    UITextEdit* m_editMin = nullptr;
    UITextEdit* m_editMax = nullptr;
    UITextEdit* m_editDec = nullptr;
    UITextEdit* m_editCharset = nullptr;
    UITextEdit* m_editLenMin = nullptr;
    UITextEdit* m_editLenMax = nullptr;
    UITextEdit* m_editPrefix = nullptr;
    UITextEdit* m_editSuffix = nullptr;
    UICheckBox* m_chkDup = nullptr;
    UICheckBox* m_chkBoundary = nullptr;
};

// ---------------- 选项对话框 ----------------
class OptionsDialog : public ModalDialog {
public:
    OptionsDialog(AppConfig& cfg)
        : ModalDialog(L"选项", 420, 240), m_cfg(cfg) {}

    void BuildControls(float W, float) override {
        const float x = 16.0f;
        const float labelW = 88.0f;
        const float fieldX = x + labelW;
        const float fieldW = W - fieldX - 24.0f;
        float y = 18.0f;

        AddControl<UILabel>(1, L"随机种子", 12.0f, false)->SetRect(x, y, labelW, 24);
        m_editSeed = AddControl<UITextEdit>(2, false, false);
        m_editSeed->SetText(m_cfg.seed);
        m_editSeed->SetRect(fieldX, y, fieldW, 26);
        y += 38;

        AddControl<UILabel>(3, L"换行符", 12.0f, false)->SetRect(x, y, labelW, 24);
        m_comboNewline = AddControl<UIComboBox>(4);
        m_comboNewline->SetItems({L"\\n (LF)", L"\\r\\n (CRLF)"}, m_cfg.crlf ? 1 : 0);
        m_comboNewline->SetRect(fieldX, y, fieldW, 26);
        y += 38;

        AddControl<UILabel>(5, L"超时 (秒)", 12.0f, false)->SetRect(x, y, labelW, 24);
        m_editTimeout = AddControl<UITextEdit>(6, false, false);
        m_editTimeout->SetText(std::to_wstring(m_cfg.timeoutSec));
        m_editTimeout->SetRect(fieldX, y, fieldW, 26);
        y += 38;

        auto* hint = AddControl<UILabel>(7,
            L"种子留空表示每次使用系统时间；填入固定值可复现同一批样例。",
            11.0f, false);
        hint->SetColor(Theme::TextMuted);
        hint->SetRect(x, y, W - 2 * x, 24);
    }

    void Apply() override {
        m_cfg.seed = cs::Trim(m_editSeed->Text());
        m_cfg.crlf = m_comboNewline->SelectedIndex() == 1;
        int t = 10;
        try { t = std::stoi(m_editTimeout->Text()); } catch (...) { t = 10; }
        m_cfg.timeoutSec = std::clamp(t, 1, 3600);
    }

private:
    AppConfig& m_cfg;
    UITextEdit* m_editSeed = nullptr;
    UIComboBox* m_comboNewline = nullptr;
    UITextEdit* m_editTimeout = nullptr;
};

// ---------------- 关于对话框 ----------------
class AboutDialog : public ModalDialog {
public:
    AboutDialog() : ModalDialog(L"关于 CaseSeed", 420, 256) {}
    void BuildControls(float W, float) override {
        auto* title = AddControl<UILabel>(1, L"CaseSeed", 24.0f, true);
        title->SetColor(Theme::Primary);
        title->SetRect(18, 22, W - 36, 36);
        // 版本号统一取自 Config.h 的 kAppVersion，避免多处硬编码不同步
        auto* version = AddControl<UILabel>(2, std::wstring(L"正式版 ") + kAppVersion, 13.0f, false);
        version->SetColor(Theme::TextMuted);
        version->SetRect(18, 62, W - 36, 24);

        // 两行两列的蓝色按钮（与底部"确定"同样的 primary 样式）
        const float gap = 12.0f;
        const float side = 18.0f;
        const float btnW = (W - side * 2 - gap) / 2.0f;
        const float btnH = 34.0f;
        const float row1 = 108.0f;
        const float row2 = row1 + btnH + 12.0f;
        const float col2 = side + btnW + gap;

        auto* bili = AddControl<UIButton>(3, L"B站主页", true);
        bili->SetRect(side, row1, btnW, btnH);
        bili->SetOnClick([] { OpenUrl(L"https://space.bilibili.com/3546842342099775"); });

        auto* gitee = AddControl<UIButton>(4, L"Gitee", true);
        gitee->SetRect(col2, row1, btnW, btnH);
        gitee->SetOnClick([] { OpenUrl(L"https://gitee.com/MC_XiYue_OvO/case-seed"); });

        auto* github = AddControl<UIButton>(5, L"Github仓库", true);
        github->SetRect(side, row2, btnW, btnH);
        github->SetOnClick([] { OpenUrl(L"https://github.com/XiYue-OVO/case-seed"); });

        auto* afdian = AddControl<UIButton>(6, L"爱发电", true);
        afdian->SetRect(col2, row2, btnW, btnH);
        afdian->SetOnClick([] { OpenUrl(L"https://ifdian.net/a/xiyueovo"); });
    }
    // 关于页只需一个"确定"
    bool ShowCancel() const override { return false; }
};

// ---------------- ZIP 同名覆盖确认 ----------------
class ZipOverwriteDialog : public ModalDialog {
public:
    ZipOverwriteDialog(const std::wstring& zipPath)
        : ModalDialog(L"文件已存在", 520, 180), m_path(zipPath) {}

    void BuildControls(float W, float) override {
        auto* line1 = AddControl<UILabel>(1, L"该目录下有同名zip文件！", 14.0f, true);
        line1->SetColor(Theme::LogError);
        line1->SetRect(16, 14, W - 32, 28);

        const std::wstring fileName = m_path.substr(m_path.find_last_of(L"\\/") + 1);
        auto* line2 = AddControl<UILabel>(2, L"文件名：" + fileName + L"\n完整路径：" + m_path,
                                          11.0f, false);
        line2->SetColor(Theme::Text);
        line2->SetRect(16, 50, W - 32, 60);

        auto* tip = AddControl<UILabel>(3, L"选择“覆盖”将删除旧文件后重新生成，选择“取消”不产生任何文件。",
                                        10.5f, false);
        tip->SetColor(Theme::TextMuted);
        tip->SetRect(16, 108, W - 32, 20);
    }

    const wchar_t* OkLabel() const override { return L"覆盖"; }
    const wchar_t* CancelLabel() const override { return L"取消"; }

private:
    std::wstring m_path;
};

// ---------------- 通用提示（只有确定） ----------------
class InfoDialog : public ModalDialog {
public:
    InfoDialog(const std::wstring& title, const std::wstring& message)
        : ModalDialog(title, 460, 170), m_message(message) {}
    void BuildControls(float W, float) override {
        auto* msg = AddControl<UILabel>(1, m_message, 12.0f, false);
        msg->SetColor(Theme::Text);
        msg->SetRect(16, 18, W - 32, 80);
    }
    bool ShowCancel() const override { return false; }
    const wchar_t* OkLabel() const override { return L"确定"; }
private:
    std::wstring m_message;
};

// ---------------- 临时目录残留确认 ----------------
class TempDirOverwriteDialog : public ModalDialog {
public:
    TempDirOverwriteDialog(const std::wstring& dir)
        : ModalDialog(L"临时目录有残留", 520, 180), m_dir(dir) {}
    void BuildControls(float W, float) override {
        auto* line1 = AddControl<UILabel>(1, L"临时目录下有文件！", 14.0f, true);
        line1->SetColor(Theme::LogError);
        line1->SetRect(16, 14, W - 32, 28);

        auto* line2 = AddControl<UILabel>(2, L"临时目录路径：" + m_dir, 11.0f, false);
        line2->SetColor(Theme::Text);
        line2->SetRect(16, 50, W - 32, 54);

        auto* tip = AddControl<UILabel>(3,
            L"选择“覆盖”将删除该文件夹后重新生成，选择“取消”不产生任何文件。",
            10.5f, false);
        tip->SetColor(Theme::TextMuted);
        tip->SetRect(16, 108, W - 32, 20);
    }
    const wchar_t* OkLabel() const override { return L"覆盖"; }
    const wchar_t* CancelLabel() const override { return L"取消"; }
private:
    std::wstring m_dir;
};

}  // namespace

bool ShowTempDirOverwriteDialog(HWND parent, const std::wstring& dir) {
    TempDirOverwriteDialog dlg(dir);
    return dlg.DoModal(parent) == IDOK;
}

bool ShowZipOverwriteDialog(HWND parent, const std::wstring& zipPath) {
    ZipOverwriteDialog dlg(zipPath);
    return dlg.DoModal(parent) == IDOK;
}

void ShowInfoDialog(HWND parent, const std::wstring& title, const std::wstring& message) {
    InfoDialog dlg(title, message);
    dlg.DoModal(parent);
}

bool ShowPlaceholderDialog(HWND parent, PlaceholderConfig& cfg, bool isNew) {
    PlaceholderDialog dlg(cfg, isNew);
    return dlg.DoModal(parent) == IDOK;
}

bool ShowOptionsDialog(HWND parent, AppConfig& cfg) {
    OptionsDialog dlg(cfg);
    return dlg.DoModal(parent) == IDOK;
}

void ShowAboutDialog(HWND parent) {
    AboutDialog dlg;
    dlg.DoModal(parent);
}
