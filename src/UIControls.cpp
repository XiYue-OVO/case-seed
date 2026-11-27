#include "UIControls.h"

#include <algorithm>
#include <cstring>

// ==================== UIPanel ====================
void UIPanel::Paint(D2DRenderer& r) {
    DrawCardShadow(r.RT(), m_rect, 10.0f);
    r.RoundRect(m_rect, 10.0f, Theme::Card, Theme::CardLine, 1.0f);
    // 顶部强调细条
    if (!m_title.empty()) {
        const D2D1_RECT_F bar = D2D1::RectF(m_rect.left + 14, m_rect.top + 1,
                                            m_rect.left + 46, m_rect.top + 4);
        r.RoundRect(bar, 1.5f, Theme::AccentBar, D2D1::ColorF(0, 0.0f), 0.0f);
        const D2D1_RECT_F tr = D2D1::RectF(m_rect.left + 16, m_rect.top + 8,
                                           m_rect.right - 12, m_rect.top + 30);
        r.DrawText(m_title, tr, 13.0f, true, Theme::Text);
    }
}

// ==================== UILabel ====================
void UILabel::Paint(D2DRenderer& r) {
    r.DrawText(m_text, m_rect, m_size, m_bold, m_color,
               DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

// ==================== UIButton ====================
void UIButton::Paint(D2DRenderer& r) {
    // 链接样式：无背景/边框，蓝色文字 + 下划线
    if (m_link) {
        const D2D1_COLOR_F color = !m_enabled ? Theme::TextMuted
                                  : (m_hover ? Theme::PrimaryHover : Theme::Primary);
        r.DrawText(m_text, m_rect, 12.0f, false, color,
                   DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if (m_enabled) {
            const float tw = MeasureTextWidth(m_text, 12.0f);
            const float ty = m_rect.top + (m_rect.bottom - m_rect.top) * 0.5f + 9.0f;
            r.RT()->DrawLine(D2D1::Point2F(m_rect.left, ty),
                             D2D1::Point2F(m_rect.left + tw, ty), r.Brush(color), 1.0f);
        }
        return;
    }
    D2D1_COLOR_F fill;
    D2D1_COLOR_F line;
    D2D1_COLOR_F textColor;
    if (!m_enabled) {
        fill = D2D1::ColorF(0xEEF1F6, 1.0f);
        line = Theme::CardLine;
        textColor = Theme::TextMuted;
    } else if (m_primary) {
        fill = m_press ? Theme::PrimaryPress : (m_hover ? Theme::PrimaryHover : Theme::Primary);
        line = fill;
        textColor = D2D1::ColorF(0xFFFFFF, 1.0f);
    } else {
        fill = m_press ? Theme::ButtonHover : (m_hover ? Theme::ButtonHover : Theme::Button);
        line = Theme::ButtonLine;
        textColor = Theme::Text;
    }
    r.RoundRect(m_rect, 7.0f, fill, line, 1.0f);
    const D2D1_RECT_F tr = D2D1::RectF(m_rect.left, m_rect.top, m_rect.right, m_rect.bottom);
    r.DrawText(m_text, tr, 12.0f, m_primary, textColor,
               DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (m_focused && m_enabled) {
        const D2D1_RECT_F fr = D2D1::RectF(m_rect.left + 2, m_rect.top + 2,
                                           m_rect.right - 2, m_rect.bottom - 2);
        r.RoundRect(fr, 6.0f, D2D1::ColorF(0, 0.0f), Theme::FieldFocus, 1.5f);
    }
}

void UIButton::OnMouseDown(const UIMouseMsg& m) {
    if (!m_enabled) return;
    m_press = true;
    (void)m;
}

void UIButton::OnMouseMove(const UIMouseMsg& m) {
    m_hover = m_enabled && HitTest(m.x, m.y);
    if (!HitTest(m.x, m.y)) m_press = false;
}

void UIButton::OnMouseUp(const UIMouseMsg& m) {
    if (!m_enabled) return;
    const bool wasPress = m_press;
    m_press = false;
    if (wasPress && HitTest(m.x, m.y) && m_onClick) {
        m_onClick();
    }
}

bool UIButton::OnKeyDown(WPARAM key, const UIMouseMsg&) {
    if (!m_enabled) return false;
    if (key == VK_RETURN || key == VK_SPACE) {
        if (m_onClick) m_onClick();
        return true;
    }
    return false;
}

// ==================== UIRadio ====================
void UIRadio::Paint(D2DRenderer& r) {
    const float cy = (m_rect.top + m_rect.bottom) * 0.5f;
    const float cx = m_rect.left + 9.0f;
    const float radius = 6.0f;
    // 外圈
    auto ring = r.RT();
    ID2D1SolidColorBrush* br = r.Brush(Theme::FieldLine);
    ring->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), br, 1.5f);
    if (m_checked) {
        ring->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 3.2f, 3.2f),
                          r.Brush(Theme::Primary));
    } else if (m_hover) {
        ring->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 2.5f, 2.5f),
                          r.Brush(D2D1::ColorF(0xC9D3E0, 1.0f)));
    }
    const D2D1_RECT_F tr = D2D1::RectF(m_rect.left + 22, m_rect.top,
                                       m_rect.right, m_rect.bottom);
    r.DrawText(m_text, tr, 12.0f, false, Theme::Text,
               DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void UIRadio::OnMouseDown(const UIMouseMsg&) {
    if (m_checked) return;
    m_checked = true;
    if (m_onSelect) m_onSelect();
}

bool UIRadio::OnKeyDown(WPARAM key, const UIMouseMsg&) {
    if (key == VK_SPACE || key == VK_RETURN) {
        if (!m_checked) {
            m_checked = true;
            if (m_onSelect) m_onSelect();
        }
        return true;
    }
    return false;
}

// ==================== UIListBox ====================
void UIListBox::SetItems(const std::vector<std::wstring>& items) {
    m_items = items;
    if (m_selected >= static_cast<int>(m_items.size())) {
        m_selected = m_items.empty() ? -1 : static_cast<int>(m_items.size()) - 1;
    }
    if (m_scrollTop >= static_cast<int>(m_items.size())) m_scrollTop = 0;
}

void UIListBox::SetSelectedIndex(int i) {
    if (i >= 0 && i < static_cast<int>(m_items.size())) m_selected = i;
}

int ItemAtY(const UIMouseMsg& m, const D2D1_RECT_F& r, int scrollTop, int count, float rowH) {
    if (m.x < r.left || m.x >= r.right || m.y < r.top || m.y >= r.bottom) return -1;
    const int row = static_cast<int>((m.y - r.top) / rowH) + scrollTop;
    return (row >= 0 && row < count) ? row : -1;
}

void UIListBox::Paint(D2DRenderer& r) {
    r.RoundRect(m_rect, 6.0f, Theme::FieldBg, Theme::FieldLine, 1.0f);
    r.RT()->PushAxisAlignedClip(m_rect, D2D1_ANTIALIAS_MODE_ALIASED);
    const float rowH = 20.0f;
    const int visible = static_cast<int>((m_rect.bottom - m_rect.top) / rowH) + 1;
    for (int i = 0; i < visible && (m_scrollTop + i) < static_cast<int>(m_items.size()); ++i) {
        const int idx = m_scrollTop + i;
        const D2D1_RECT_F row = D2D1::RectF(m_rect.left + 1, m_rect.top + i * rowH,
                                            m_rect.right - 1, m_rect.top + (i + 1) * rowH);
        if (idx == m_selected) {
            r.RoundRect(row, 3.0f, Theme::ListSelected, D2D1::ColorF(0, 0.0f), 0.0f);
        } else if (idx == m_hover) {
            r.RoundRect(row, 3.0f, Theme::ListHover, D2D1::ColorF(0, 0.0f), 0.0f);
        }
        r.DrawText(m_items[idx], D2D1::RectF(row.left + 8, row.top, row.right - 4, row.bottom),
                   11.5f, false, Theme::Text);
    }
    r.RT()->PopAxisAlignedClip();
}

void UIListBox::OnMouseDown(const UIMouseMsg& m) {
    const int idx = ItemAtY(m, m_rect, m_scrollTop, static_cast<int>(m_items.size()), 20.0f);
    if (idx >= 0) {
        m_selected = idx;
        SetFocused(true);
    }
}

void UIListBox::OnMouseMove(const UIMouseMsg& m) {
    m_hover = ItemAtY(m, m_rect, m_scrollTop, static_cast<int>(m_items.size()), 20.0f);
}

void UIListBox::OnMouseWheel(int delta) {
    const int maxScroll = std::max(0, static_cast<int>(m_items.size()) - 3);
    m_scrollTop -= (delta > 0 ? 1 : -1);
    m_scrollTop = std::clamp(m_scrollTop, 0, maxScroll);
}

void UIListBox::OnDoubleClick(const UIMouseMsg& m) {
    const int idx = ItemAtY(m, m_rect, m_scrollTop, static_cast<int>(m_items.size()), 20.0f);
    if (idx >= 0 && m_onDbl) m_onDbl(idx);
}

bool UIListBox::OnKeyDown(WPARAM key, const UIMouseMsg&) {
    if (m_items.empty()) return false;
    if (key == VK_DOWN) {
        m_selected = std::clamp(m_selected + 1, 0, static_cast<int>(m_items.size()) - 1);
        return true;
    }
    if (key == VK_UP) {
        m_selected = std::clamp(m_selected - 1, 0, static_cast<int>(m_items.size()) - 1);
        return true;
    }
    return false;
}

// ==================== UITextEdit ====================
void UITextEdit::SetText(const std::wstring& t) {
    m_text = t;
    m_caret = m_text.size();
    m_selStart = m_selEnd = m_caret;
    m_scrollX = 0.0f;
    m_scrollY = 0;
    m_undo.clear();
    m_redo.clear();
}

void UITextEdit::SetSelection(size_t start, size_t end) {
    m_selStart = std::min(start, m_text.size());
    m_selEnd = std::min(end, m_text.size());
    m_caret = m_selEnd;
}

void UITextEdit::SelectAll() {
    m_selStart = 0;
    m_selEnd = m_text.size();
    m_caret = m_selEnd;
}

void UITextEdit::MoveCaretToEnd() {
    m_caret = m_text.size();
    m_selStart = m_selEnd = m_caret;
}

std::vector<UITextEdit::LineInfo> UITextEdit::BuildLines() const {
    std::vector<LineInfo> lines;
    size_t start = 0;
    for (size_t i = 0; i <= m_text.size(); ++i) {
        if (i == m_text.size() || m_text[i] == L'\n') {
            LineInfo info;
            info.start = start;
            info.length = i - start;
            lines.push_back(info);
            start = i + 1;
        }
    }
    if (lines.empty()) lines.push_back(LineInfo{0, 0});
    return lines;
}

int UITextEdit::LineAt(size_t index, const std::vector<LineInfo>& lines) const {
    for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
        const size_t end = lines[i].start + lines[i].length;
        if (index <= end) return i;
    }
    return static_cast<int>(lines.size()) - 1;
}

void UITextEdit::PushUndo() {
    if (m_readonly) return;
    m_undo.push_back(m_text);
    if (m_undo.size() > 100) m_undo.erase(m_undo.begin());
    m_redo.clear();
}

void UITextEdit::DeleteSelection() {
    if (m_selStart == m_selEnd) return;
    // 选区两端顺序不定（从后往前拖时 selEnd < selStart），
    // 必须先归一化，否则 erase 的 count 为负数(size_t 下溢)导致删错位置。
    const size_t lo = std::min(m_selStart, m_selEnd);
    const size_t hi = std::max(m_selStart, m_selEnd);
    m_text.erase(lo, hi - lo);
    m_caret = lo;
    m_selStart = m_selEnd = m_caret;
}

void UITextEdit::InsertText(const std::wstring& s) {
    if (m_readonly || s.empty()) return;
    PushUndo();
    if (m_selStart != m_selEnd) DeleteSelection();
    m_text.insert(m_caret, s);
    m_caret += s.size();
    m_selStart = m_selEnd = m_caret;
    OnTextChanged();
    EnsureCaretVisible();
}

void UITextEdit::SetFocused(bool f) {
    m_focused = f;
    if (!f) m_imeActive = false;
}

void UITextEdit::OnImeComposition(const std::wstring& comp) {
    m_ime = comp;
    m_imeActive = !comp.empty();
}

void UITextEdit::ClearIme() {
    m_ime.clear();
    m_imeActive = false;
}

D2D1_RECT_F UITextEdit::CharRect(size_t index) {
    // 计算字符在控件客户区中的像素位置（考虑滚动）
    const std::vector<LineInfo> lines = BuildLines();
    const int lineIdx = LineAt(index, lines);
    const LineInfo& line = lines[lineIdx];
    const size_t col = index - line.start;
    const std::wstring lineText = m_text.substr(line.start, line.length);
    const std::wstring before = lineText.substr(0, std::min(col, lineText.size()));

    // 用 DirectWrite 真实字形宽度定位光标：等宽近似会让 i/l 这类窄字符
    // 累积误差，光标不断右移。必须与 Paint 中的字号（12.0f）保持一致。
    const float x = MeasureTextWidth(before, 12.0f);
    const float y = (lineIdx - m_scrollY) * m_lineHeight;
    return D2D1::RectF(m_rect.left + m_textLeft - m_scrollX + x,
                       m_rect.top + y,
                       m_rect.left + m_textLeft - m_scrollX + x + 2.0f,
                       m_rect.top + y + m_lineHeight);
}

size_t UITextEdit::CharIndexFromPoint(int x, int y) {
    const std::vector<LineInfo> lines = BuildLines();
    int lineIdx = static_cast<int>((y - m_rect.top) / m_lineHeight) + m_scrollY;
    lineIdx = std::clamp(lineIdx, 0, static_cast<int>(lines.size()) - 1);
    const LineInfo& line = lines[lineIdx];
    const std::wstring lineText = m_text.substr(line.start, line.length);
    const float px = static_cast<float>(x) - (m_rect.left + m_textLeft - m_scrollX);
    // 鼠标定位同样用 DirectWrite 命中测试，和光标渲染同源
    const size_t col = HitTestTextPos(lineText, px, 12.0f);
    return std::min(line.start + col, m_text.size());
}

void UITextEdit::EnsureCaretVisible() {
    const std::vector<LineInfo> lines = BuildLines();
    const int lineIdx = LineAt(m_caret, lines);
    const int visibleLines = static_cast<int>((m_rect.bottom - m_rect.top) / m_lineHeight);
    if (lineIdx < m_scrollY) {
        m_scrollY = lineIdx;
    } else if (lineIdx >= m_scrollY + visibleLines) {
        m_scrollY = lineIdx - visibleLines + 1;
    }
    if (!m_multi) {
        // 单行：水平滚动使光标可见
        const D2D1_RECT_F cr = CharRect(m_caret);
        if (cr.right > m_rect.right - 4) {
            m_scrollX += cr.right - (m_rect.right - 4);
        } else if (cr.left < m_rect.left + 2) {
            m_scrollX -= (m_rect.left + 2) - cr.left;
            if (m_scrollX < 0) m_scrollX = 0;
        }
    }
}

void UITextEdit::Paint(D2DRenderer& r) {
    const bool focused = m_focused;
    r.RoundRect(m_rect, 6.0f, Theme::FieldBg,
                focused ? Theme::FieldFocus : Theme::FieldLine, focused ? 1.8f : 1.0f);
    r.RT()->PushAxisAlignedClip(m_rect, D2D1_ANTIALIAS_MODE_ALIASED);

    const std::vector<LineInfo> lines = BuildLines();
    float y = m_rect.top - m_scrollY * m_lineHeight + 1.0f;

    if (m_text.empty() && !m_focused && !m_placeholder.empty()) {
        r.DrawText(m_placeholder,
                   D2D1::RectF(m_rect.left + m_textLeft, m_rect.top,
                               m_rect.right - 4, m_rect.bottom),
                   12.0f, false, Theme::TextMuted);
    }

    // 选区高亮必须先于文本绘制：作为背景，文字画在其上才清晰可见。
    // （曾错误地在文本之后绘制不透明高亮，把选中文字整个盖住。）
    if (m_selStart != m_selEnd) {
        const size_t lo = std::min(m_selStart, m_selEnd);
        const size_t hi = std::max(m_selStart, m_selEnd);
        for (size_t i = lo; i < hi; ++i) {
            const D2D1_RECT_F cr = CharRect(i);
            if (cr.bottom < m_rect.top || cr.top > m_rect.bottom) continue;
            const wchar_t c = (i < m_text.size()) ? m_text[i] : L' ';
            const float cw = MeasureTextWidth(std::wstring(1, c), 12.0f);
            r.RoundRect(D2D1::RectF(cr.left, cr.top, cr.left + (cw > 0.5f ? cw : 6.0f), cr.bottom),
                        0.0f, Theme::Selection, D2D1::ColorF(0, 0.0f), 0.0f);
        }
    }

    for (const LineInfo& line : lines) {
        if (y > m_rect.bottom) break;
        if (y + m_lineHeight >= m_rect.top) {
            const std::wstring text = m_text.substr(line.start, line.length);
            if (!text.empty()) {
                r.DrawText(text,
                           D2D1::RectF(m_rect.left + m_textLeft - m_scrollX, y,
                                       m_rect.right - 4, y + m_lineHeight),
                           12.0f, false, Theme::Text);
            }
        }
        y += m_lineHeight;
    }

    // 光标
    if (focused && !m_readonly) {
        const D2D1_RECT_F cr = CharRect(m_caret);
        if (cr.top >= m_rect.top && cr.bottom <= m_rect.bottom) {
            r.RT()->DrawLine(D2D1::Point2F(cr.left, cr.top + 2),
                             D2D1::Point2F(cr.left, cr.bottom - 2),
                             r.Brush(Theme::Caret), 1.5f);
        }
    }

    // IME 组合串（下划线预览，显示在光标处）
    if (m_imeActive && !m_ime.empty()) {
        const D2D1_RECT_F cr = CharRect(m_caret);
        r.DrawText(m_ime,
                   D2D1::RectF(cr.left, cr.top, cr.left + 120.0f, cr.bottom),
                   12.0f, false, Theme::Text);
        r.RT()->DrawLine(D2D1::Point2F(cr.left, cr.bottom - 1),
                         D2D1::Point2F(cr.left + m_ime.size() * 12.0f, cr.bottom - 1),
                         r.Brush(Theme::Caret), 1.5f);
    }

    r.RT()->PopAxisAlignedClip();
}

void UITextEdit::OnMouseDown(const UIMouseMsg& m) {
    SetFocused(true);
    if (m_readonly) return;
    const size_t idx = CharIndexFromPoint(m.x, m.y);
    m_caret = idx;
    m_selStart = m_selEnd = idx;
    m_dragging = true;
}

void UITextEdit::OnMouseMove(const UIMouseMsg& m) {
    if (m_dragging && !m_readonly) {
        const size_t idx = CharIndexFromPoint(m.x, m.y);
        m_selStart = m_caret;
        m_selEnd = idx;
    }
}

void UITextEdit::OnMouseWheel(int delta) {
    const int lines = delta > 0 ? -3 : 3;
    if (m_multi) {
        m_scrollY = std::max(0, m_scrollY + lines);
    } else {
        m_scrollX = std::max(0.0f, m_scrollX - lines * 20.0f);
    }
}

void UITextEdit::OnDoubleClick(const UIMouseMsg& m) {
    SelectAll();
    (void)m;
}

bool UITextEdit::OnKeyDown(WPARAM key, const UIMouseMsg& mod) {
    if (m_readonly) return false;
    const bool hasSel = m_selStart != m_selEnd;
    const bool ctrl = mod.control;

    if (ctrl) {
        switch (key) {
            case 'A': case 'a': SelectAll(); return true;
            case 'C': case 'c': Copy(); return true;
            case 'X': case 'x': Cut(); return true;
            case 'V': case 'v': Paste(); return true;
            case 'Z': case 'z': Undo(); return true;
            case 'Y': case 'y': Redo(); return true;
            default: break;
        }
    }

    switch (key) {
        case VK_LEFT: {
            if (hasSel && !mod.shift) { m_caret = std::min(m_selStart, m_selEnd); }
            else if (m_caret > 0) --m_caret;
            if (!mod.shift) m_selStart = m_selEnd = m_caret;
            else m_selEnd = m_caret;
            EnsureCaretVisible();
            return true;
        }
        case VK_RIGHT: {
            if (hasSel && !mod.shift) { m_caret = std::max(m_selStart, m_selEnd); }
            else if (m_caret < m_text.size()) ++m_caret;
            if (!mod.shift) m_selStart = m_selEnd = m_caret;
            else m_selEnd = m_caret;
            EnsureCaretVisible();
            return true;
        }
        case VK_HOME: {
            const std::vector<LineInfo> lines = BuildLines();
            const int li = LineAt(m_caret, lines);
            m_caret = lines[li].start;
            m_selStart = m_selEnd = m_caret;
            return true;
        }
        case VK_END: {
            const std::vector<LineInfo> lines = BuildLines();
            const int li = LineAt(m_caret, lines);
            m_caret = lines[li].start + lines[li].length;
            m_selStart = m_selEnd = m_caret;
            EnsureCaretVisible();
            return true;
        }
        case VK_BACK: {
            if (hasSel) {
                PushUndo();
                DeleteSelection();
            } else if (m_caret > 0) {
                PushUndo();
                m_text.erase(m_caret - 1, 1);
                --m_caret;
                m_selStart = m_selEnd = m_caret;
            }
            OnTextChanged();
            return true;
        }
        case VK_DELETE: {
            if (hasSel) {
                PushUndo();
                DeleteSelection();
            } else if (m_caret < m_text.size()) {
                PushUndo();
                m_text.erase(m_caret, 1);
                m_selStart = m_selEnd = m_caret;
            }
            OnTextChanged();
            return true;
        }
        case VK_RETURN: {
            if (m_multi) {
                InsertText(L"\n");
                return true;
            }
            return false;
        }
        case VK_TAB: {
            InsertText(L"    ");
            return true;
        }
        case VK_UP: {
            if (!m_multi) return false;
            const std::vector<LineInfo> lines = BuildLines();
            int li = std::max(0, LineAt(m_caret, lines) - 1);
            const size_t col = m_caret - lines[LineAt(m_caret, lines)].start;
            m_caret = lines[li].start + std::min(col, lines[li].length);
            m_selStart = m_selEnd = m_caret;
            EnsureCaretVisible();
            return true;
        }
        case VK_DOWN: {
            if (!m_multi) return false;
            const std::vector<LineInfo> lines = BuildLines();
            int li = std::min(static_cast<int>(lines.size()) - 1, LineAt(m_caret, lines) + 1);
            const size_t col = m_caret - lines[LineAt(m_caret, lines)].start;
            m_caret = lines[li].start + std::min(col, lines[li].length);
            m_selStart = m_selEnd = m_caret;
            EnsureCaretVisible();
            return true;
        }
        default: break;
    }
    return false;
}

bool UITextEdit::OnChar(wchar_t ch) {
    if (m_readonly) return false;
    // 关键：TranslateMessage 会为 Backspace(0x08)、Tab(0x09) 等控制键额外产生 WM_CHAR。
    // 这些键已在 OnKeyDown 中处理，若在此当文本插入，会出现"删一个又冒出一个幽灵字符、
    // 且 Backspace 永远删不掉"的问题。控制字符一律忽略，只接受可打印字符。
    if (ch < 0x20) return false;
    InsertText(std::wstring(1, ch));
    return true;
}

void UITextEdit::Copy() {
    if (m_selStart == m_selEnd) return;
    // 反向选择时 selEnd < selStart，需归一化后再取子串
    const size_t lo = std::min(m_selStart, m_selEnd);
    const size_t hi = std::max(m_selStart, m_selEnd);
    const std::wstring sel = m_text.substr(lo, hi - lo);
    if (!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    const size_t bytes = (sel.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem) {
        wchar_t* p = static_cast<wchar_t*>(GlobalLock(mem));
        if (p) {
            memcpy(p, sel.c_str(), bytes);
            GlobalUnlock(mem);
            SetClipboardData(CF_UNICODETEXT, mem);
        } else {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
}

void UITextEdit::Cut() {
    if (m_selStart == m_selEnd || m_readonly) return;
    Copy();
    PushUndo();
    DeleteSelection();
    OnTextChanged();
}

void UITextEdit::Paste() {
    if (m_readonly) return;
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return;
    if (!OpenClipboard(nullptr)) return;
    HGLOBAL mem = GetClipboardData(CF_UNICODETEXT);
    if (mem) {
        const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(mem));
        if (p) {
            InsertText(std::wstring(p));
            GlobalUnlock(mem);
        }
    }
    CloseClipboard();
}

void UITextEdit::Undo() {
    if (m_readonly || m_undo.empty()) return;
    m_redo.push_back(m_text);
    m_text = m_undo.back();
    m_undo.pop_back();
    m_caret = std::min(m_caret, m_text.size());
    m_selStart = m_selEnd = m_caret;
    OnTextChanged();
}

void UITextEdit::Redo() {
    if (m_readonly || m_redo.empty()) return;
    m_undo.push_back(m_text);
    m_text = m_redo.back();
    m_redo.pop_back();
    m_caret = std::min(m_caret, m_text.size());
    m_selStart = m_selEnd = m_caret;
    OnTextChanged();
}

bool UITextEdit::OnContextMenu(int screenX, int screenY) {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, 1, L"剪切\tCtrl+X");
    AppendMenuW(menu, MF_STRING, 2, L"复制\tCtrl+C");
    AppendMenuW(menu, MF_STRING, 3, L"粘贴\tCtrl+V");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 4, L"全选\tCtrl+A");
    EnableMenuItem(menu, 1, m_readonly || m_selStart == m_selEnd ? MF_GRAYED : MF_ENABLED);
    EnableMenuItem(menu, 2, m_selStart == m_selEnd ? MF_GRAYED : MF_ENABLED);
    EnableMenuItem(menu, 3, m_readonly ? MF_GRAYED : MF_ENABLED);

    const int cmd = static_cast<int>(TrackPopupMenuEx(
        menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screenX, screenY, GetActiveWindow(), nullptr));
    DestroyMenu(menu);
    switch (cmd) {
        case 1: Cut(); break;
        case 2: Copy(); break;
        case 3: Paste(); break;
        case 4: SelectAll(); break;
        default: break;
    }
    return true;
}

// ==================== UICheckBox ====================
void UICheckBox::Paint(D2DRenderer& r) {
    const float cy = (m_rect.top + m_rect.bottom) * 0.5f;
    const float bx = m_rect.left + 2.0f;
    const float bs = 13.0f;
    const D2D1_RECT_F box = D2D1::RectF(bx, cy - bs / 2, bx + bs, cy + bs / 2);
    r.RoundRect(box, 3.0f,
                m_checked ? Theme::Primary : Theme::FieldBg,
                m_checked ? Theme::Primary : Theme::FieldLine, 1.0f);
    if (m_checked) {
        r.RT()->DrawLine(D2D1::Point2F(bx + 3, cy), D2D1::Point2F(bx + 6, cy + 4),
                         r.Brush(D2D1::ColorF(0xFFFFFF, 1.0f)), 2.0f);
        r.RT()->DrawLine(D2D1::Point2F(bx + 6, cy + 4), D2D1::Point2F(bx + 10.5f, cy - 3),
                         r.Brush(D2D1::ColorF(0xFFFFFF, 1.0f)), 2.0f);
    }
    r.DrawText(m_text, D2D1::RectF(bx + bs + 7, m_rect.top, m_rect.right, m_rect.bottom),
               12.0f, false, Theme::Text,
               DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void UICheckBox::OnMouseDown(const UIMouseMsg&) {
    m_checked = !m_checked;
}

bool UICheckBox::OnKeyDown(WPARAM key, const UIMouseMsg&) {
    if (key == VK_SPACE) { m_checked = !m_checked; return true; }
    return false;
}

// ==================== UIComboBox ====================
const float UIComboBox::kRowH = 24.0f;

void UIComboBox::SetItems(const std::vector<std::wstring>& items, int selected) {
    m_items = items;
    m_selected = std::clamp(selected, 0, std::max(0, static_cast<int>(items.size()) - 1));
    m_open = false;
    m_hoverIndex = -1;
}

void UIComboBox::OnMouseMove(const UIMouseMsg& m) {
    m_hover = HitTest(m.x, m.y);
    if (m_open) {
        m_hoverIndex = IndexAtPopupPoint(m.x, m.y);
    } else {
        m_hoverIndex = -1;
    }
}

std::wstring UIComboBox::SelectedText() const {
    if (m_items.empty()) return std::wstring();
    return m_items[static_cast<size_t>(m_selected)];
}

D2D1_RECT_F UIComboBox::PopupRect() const {
    const float top = m_rect.bottom + 2.0f;
    const float h = static_cast<float>(m_items.size()) * kRowH;
    return D2D1::RectF(m_rect.left, top, m_rect.right, top + h);
}

int UIComboBox::IndexAtPopupPoint(int x, int y) const {
    const D2D1_RECT_F pr = PopupRect();
    if (x < pr.left || x >= pr.right || y < pr.top || y >= pr.bottom) return -1;
    const int idx = static_cast<int>((y - pr.top) / kRowH);
    return (idx >= 0 && idx < static_cast<int>(m_items.size())) ? idx : -1;
}

void UIComboBox::Paint(D2DRenderer& r) {
    r.RoundRect(m_rect, 6.0f, Theme::FieldBg,
                m_focused || m_open ? Theme::FieldFocus : Theme::FieldLine,
                m_focused || m_open ? 1.6f : 1.0f);
    r.DrawText(SelectedText(),
               D2D1::RectF(m_rect.left + 8, m_rect.top, m_rect.right - 26, m_rect.bottom),
               12.0f, false, Theme::Text,
               DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    // 下拉三角（两条线画 V 形箭头）
    const float cx = m_rect.right - 15.0f;
    const float cy = (m_rect.top + m_rect.bottom) * 0.5f;
    r.RT()->DrawLine(D2D1::Point2F(cx - 4, cy - 1), D2D1::Point2F(cx, cy + 3),
                     r.Brush(Theme::TextMuted), 1.5f);
    r.RT()->DrawLine(D2D1::Point2F(cx, cy + 3), D2D1::Point2F(cx + 4, cy - 1),
                     r.Brush(Theme::TextMuted), 1.5f);
    if (m_open) {
        const D2D1_RECT_F pr = PopupRect();
        DrawCardShadow(r.RT(), pr, 5.0f);
        r.RoundRect(pr, 5.0f, Theme::FieldBg, Theme::FieldLine, 1.0f);
        const float rowH = kRowH;
        for (size_t i = 0; i < m_items.size(); ++i) {
            const D2D1_RECT_F row = D2D1::RectF(pr.left + 1, pr.top + i * rowH,
                                               pr.right - 1, pr.top + (i + 1) * rowH);
            // 鼠标悬停项用浅蓝高亮（与占位符列表一致），未悬停的选中项用较深蓝
            if (static_cast<int>(i) == m_hoverIndex) {
                r.RoundRect(row, 3.0f, Theme::ListHover, D2D1::ColorF(0, 0.0f), 0.0f);
            } else if (static_cast<int>(i) == m_selected) {
                r.RoundRect(row, 3.0f, Theme::ListSelected, D2D1::ColorF(0, 0.0f), 0.0f);
            }
            r.DrawText(m_items[i], D2D1::RectF(row.left + 8, row.top, row.right - 4, row.bottom),
                       12.0f, false, Theme::Text);
        }
    }
}

void UIComboBox::OnMouseDown(const UIMouseMsg& m) {
    if (m_open) {
        const int idx = IndexAtPopupPoint(m.x, m.y);
        if (idx >= 0) {
            m_selected = idx;
            m_open = false;
            m_hoverIndex = -1;
        } else if (!HitTest(m.x, m.y)) {
            m_open = false;  // 点击外部收起
            m_hoverIndex = -1;
        }
    } else {
        m_open = true;
        m_hoverIndex = -1;
    }
}
