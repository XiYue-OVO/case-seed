#pragma once

// UIControls.h - 轻量自绘控件库（Direct2D 绘制，无原生子窗口）
// 控件不是 HWND，而是由主窗口统一做命中测试与消息分发。
// 重点：UITextEdit 自实现光标、选区、滚动、IME 中文输入、剪贴板与撤销。

#include "D2DRender.h"
#include "Common.h"

#include <functional>
#include <string>
#include <vector>

// 鼠标/键盘事件由主窗口转发给控件
struct UIMouseMsg {
    int x = 0;      // 客户区坐标
    int y = 0;
    bool shift = false;
    bool control = false;
};

enum class UIControlKind { Panel, Label, Button, Radio, Edit, ListBox, CheckBox, ComboBox };

class UIControl {
public:
    UIControl(UIControlKind kind, int id) : m_kind(kind), m_id(id) {}
    virtual ~UIControl() = default;

    UIControlKind Kind() const { return m_kind; }
    int Id() const { return m_id; }

    D2D1_RECT_F Rect() const { return m_rect; }
    void SetRect(float x, float y, float w, float h) {
        m_rect = D2D1::RectF(x, y, x + w, y + h);
    }
    bool Visible() const { return m_visible; }
    void SetVisible(bool v) { m_visible = v; }
    bool Enabled() const { return m_enabled; }
    void SetEnabled(bool e) { m_enabled = e; }
    bool Focusable() const { return m_focusable; }
    void SetFocusable(bool f) { m_focusable = f; }
    bool Focused() const { return m_focused; }
    virtual void SetFocused(bool f) { m_focused = f; }

    virtual bool HitTest(int x, int y) const {
        return x >= m_rect.left && x < m_rect.right &&
               y >= m_rect.top && y < m_rect.bottom;
    }

    virtual void Paint(D2DRenderer& r) = 0;

    // 事件钩子，默认不处理
    virtual void OnMouseDown(const UIMouseMsg&) {}
    virtual void OnMouseMove(const UIMouseMsg&) {}
    virtual void OnMouseUp(const UIMouseMsg&) {}
    virtual void OnMouseWheel(int) {}
    virtual void OnDoubleClick(const UIMouseMsg&) {}
    virtual bool OnKeyDown(WPARAM, const UIMouseMsg&) { return false; }
    virtual bool OnChar(wchar_t) { return false; }
    virtual void OnTextChanged() {}

    // 右键：返回 true 表示控件自行处理了右键
    virtual bool OnContextMenu(int, int) { return false; }

protected:
    UIControlKind m_kind;
    int m_id;
    D2D1_RECT_F m_rect{};
    bool m_visible = true;
    bool m_enabled = true;
    bool m_focusable = false;
    bool m_focused = false;
};

// ---------------- 面板卡片 ----------------
class UIPanel : public UIControl {
public:
    UIPanel(int id, const std::wstring& title)
        : UIControl(UIControlKind::Panel, id), m_title(title) {}
    void Paint(D2DRenderer& r) override;
private:
    std::wstring m_title;
};

// ---------------- 静态文本 ----------------
class UILabel : public UIControl {
public:
    UILabel(int id, const std::wstring& text, float size = 12.0f, bool bold = false)
        : UIControl(UIControlKind::Label, id), m_text(text), m_size(size), m_bold(bold) {}
    void SetText(const std::wstring& t) { m_text = t; }
    std::wstring Text() const { return m_text; }
    void SetColor(D2D1_COLOR_F c) { m_color = c; }
    void Paint(D2DRenderer& r) override;
private:
    std::wstring m_text;
    float m_size;
    bool m_bold;
    D2D1_COLOR_F m_color = Theme::Text;
};

// ---------------- 按钮 ----------------
class UIButton : public UIControl {
public:
    UIButton(int id, const std::wstring& text, bool primary = false)
        : UIControl(UIControlKind::Button, id), m_text(text), m_primary(primary) {
        m_focusable = true;
    }
    void SetText(const std::wstring& t) { m_text = t; }
    std::wstring Text() const { return m_text; }
    void SetPrimary(bool p) { m_primary = p; }
    // 链接样式：无背景/边框，蓝色文字带下划线（用于"关于"里的超链接按钮）
    void SetLink(bool link) { m_link = link; }
    void SetOnClick(std::function<void()> cb) { m_onClick = std::move(cb); }

    void Paint(D2DRenderer& r) override;
    void OnMouseDown(const UIMouseMsg& m) override;
    void OnMouseMove(const UIMouseMsg& m) override;
    void OnMouseUp(const UIMouseMsg& m) override;
    bool OnKeyDown(WPARAM key, const UIMouseMsg&) override;
private:
    std::wstring m_text;
    bool m_primary = false;
    bool m_link = false;
    bool m_hover = false;
    bool m_press = false;
    std::function<void()> m_onClick;
};

// ---------------- 单选按钮 ----------------
class UIRadio : public UIControl {
public:
    UIRadio(int id, const std::wstring& text, int group)
        : UIControl(UIControlKind::Radio, id), m_text(text), m_group(group) {
        m_focusable = true;
    }
    bool Checked() const { return m_checked; }
    void SetChecked(bool c) { m_checked = c; }
    int Group() const { return m_group; }
    void SetOnSelect(std::function<void()> cb) { m_onSelect = std::move(cb); }

    void Paint(D2DRenderer& r) override;
    void OnMouseDown(const UIMouseMsg&) override;
    void OnMouseMove(const UIMouseMsg& m) override { m_hover = HitTest(m.x, m.y); }
    bool OnKeyDown(WPARAM key, const UIMouseMsg&) override;
private:
    std::wstring m_text;
    int m_group;
    bool m_checked = false;
    bool m_hover = false;
    std::function<void()> m_onSelect;
};

// ---------------- 自绘文本编辑器 ----------------
// 支持单行/多行、只读、光标、选区、水平/垂直滚动、IME、剪贴板、撤销。
class UITextEdit : public UIControl {
public:
    UITextEdit(int id, bool multiline = false, bool readonly = false)
        : UIControl(UIControlKind::Edit, id), m_multi(multiline), m_readonly(readonly) {
        m_focusable = true;
    }

    void SetText(const std::wstring& t);
    std::wstring Text() const { return m_text; }
    bool ReadOnly() const { return m_readonly; }
    bool Multiline() const { return m_multi; }
    void SetPlaceholder(const std::wstring& p) { m_placeholder = p; }

    // 光标与选区（字符索引）
    size_t Caret() const { return m_caret; }
    void SetSelection(size_t start, size_t end);
    void SelectAll();
    void MoveCaretToEnd();

    void Paint(D2DRenderer& r) override;
    void OnMouseDown(const UIMouseMsg& m) override;
    void OnMouseMove(const UIMouseMsg& m) override;
    void OnMouseUp(const UIMouseMsg&) override { m_dragging = false; }
    void OnMouseWheel(int delta) override;
    void OnDoubleClick(const UIMouseMsg& m) override;
    bool OnKeyDown(WPARAM key, const UIMouseMsg& mod) override;
    bool OnChar(wchar_t ch) override;
    bool OnContextMenu(int screenX, int screenY) override;
    void SetFocused(bool f) override;

    // IME 支持（由主窗口转发 WM_IME_*）
    void OnImeComposition(const std::wstring& comp);
    void ClearIme();

    // 剪贴板操作（右键菜单/快捷键共用）
    void Copy();
    void Cut();
    void Paste();
    void Undo();
    void Redo();

private:
    struct LineInfo { size_t start = 0; size_t length = 0; };

    void EnsureCaretVisible();
    std::vector<LineInfo> BuildLines() const;
    int LineAt(size_t index, const std::vector<LineInfo>& lines) const;
    size_t CharIndexFromPoint(int x, int y);
    D2D1_RECT_F CharRect(size_t index);
    void InsertText(const std::wstring& s);
    void DeleteSelection();
    void PushUndo();

    std::wstring m_text;
    std::wstring m_placeholder;
    std::wstring m_ime;       // 当前组合串（未提交）
    bool m_imeActive = false;
    size_t m_caret = 0;
    size_t m_selStart = 0;
    size_t m_selEnd = 0;      // 选区 [m_selStart, m_selEnd)，相等表示无选区
    bool m_multi = false;
    bool m_readonly = false;
    bool m_dragging = false;
    float m_scrollX = 0.0f;
    int m_scrollY = 0;        // 首行索引
    float m_lineHeight = 18.0f;
    float m_textLeft = 6.0f;
    std::vector<std::wstring> m_undo;
    std::vector<std::wstring> m_redo;
};

// ---------------- 自绘列表框 ----------------
class UIListBox : public UIControl {
public:
    UIListBox(int id) : UIControl(UIControlKind::ListBox, id) { m_focusable = true; }
    void SetItems(const std::vector<std::wstring>& items);
    int SelectedIndex() const { return m_selected; }
    void SetSelectedIndex(int i);
    void SetOnDoubleClick(std::function<void(int)> cb) { m_onDbl = std::move(cb); }

    void Paint(D2DRenderer& r) override;
    void OnMouseDown(const UIMouseMsg& m) override;
    void OnMouseMove(const UIMouseMsg& m) override;
    void OnMouseWheel(int delta) override;
    void OnDoubleClick(const UIMouseMsg& m) override;
    bool OnKeyDown(WPARAM key, const UIMouseMsg&) override;
private:
    std::vector<std::wstring> m_items;
    int m_selected = -1;
    int m_hover = -1;
    int m_scrollTop = 0;
    std::function<void(int)> m_onDbl;
};

// ---------------- 复选框 ----------------
class UICheckBox : public UIControl {
public:
    UICheckBox(int id, const std::wstring& text, bool checked = false)
        : UIControl(UIControlKind::CheckBox, id), m_text(text), m_checked(checked) {
        m_focusable = true;
    }
    bool Checked() const { return m_checked; }
    void SetChecked(bool c) { m_checked = c; }
    void Paint(D2DRenderer& r) override;
    void OnMouseDown(const UIMouseMsg&) override;
    void OnMouseMove(const UIMouseMsg& m) override { m_hover = HitTest(m.x, m.y); }
    bool OnKeyDown(WPARAM key, const UIMouseMsg&) override;
private:
    std::wstring m_text;
    bool m_checked = false;
    bool m_hover = false;
};

// ---------------- 下拉框 ----------------
// 点击展开一个自绘弹出列表；用 IsOpen / ItemRect 供宿主窗口做命中测试。
class UIComboBox : public UIControl {
public:
    UIComboBox(int id) : UIControl(UIControlKind::ComboBox, id) {}
    void SetItems(const std::vector<std::wstring>& items, int selected = 0);
    int SelectedIndex() const { return m_selected; }
    std::wstring SelectedText() const;
    void SetSelectedIndex(int i) { if (i >= 0 && i < (int)m_items.size()) m_selected = i; }

    bool IsOpen() const { return m_open; }
    void SetOpen(bool o) { m_open = o; }
    void Toggle() { m_open = !m_open; }
    // 弹出列表整体矩形（相对控件 rect 向下）
    D2D1_RECT_F PopupRect() const;
    int IndexAtPopupPoint(int x, int y) const;

    void Paint(D2DRenderer& r) override;
    void OnMouseDown(const UIMouseMsg&) override;
    void OnMouseMove(const UIMouseMsg& m) override;
private:
    std::vector<std::wstring> m_items;
    int m_selected = 0;
    bool m_open = false;
    bool m_hover = false;
    int m_hoverIndex = -1;  // 展开列表中鼠标所在项
    static const float kRowH;
};
