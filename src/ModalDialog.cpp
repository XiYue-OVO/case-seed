#include "ModalDialog.h"

#include "resource.h"

#include <algorithm>

namespace {
constexpr int ID_DLG_OK = 1;
constexpr int ID_DLG_CANCEL = 2;
constexpr float kBottomH = 44.0f;  // 底部按钮区高度
}

ModalDialog::ModalDialog(const std::wstring& title, int w, int h)
    : m_title(title), m_width(w), m_height(h) {}

void ModalDialog::LayoutButtons(float w, float h) {
    // 底部区由框架绘制，这里不额外加控件；OK/Cancel 在 WndProc 中命中测试处理。
    (void)w;
    (void)h;
}

void ModalDialog::OnPaint() {
    PAINTSTRUCT ps;
    BeginPaint(m_hwnd, &ps);
    m_renderer.BeginDraw();
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    const float W = static_cast<float>(rc.right);
    const float H = static_cast<float>(rc.bottom);
    m_renderer.RT()->Clear(Theme::Bg);

    // 分两遍绘制：先画普通控件，最后画展开的下拉框。
    // 否则下拉列表会被后添加的输入框覆盖，造成文字交叠。
    for (auto& c : m_controls) {
        if (!c->Visible()) continue;
        if (c->Kind() == UIControlKind::ComboBox &&
            static_cast<UIComboBox*>(c.get())->IsOpen()) {
            continue;  // 展开的下拉框延后绘制
        }
        c->Paint(m_renderer);
    }
    for (auto& c : m_controls) {
        if (c->Visible() && c->Kind() == UIControlKind::ComboBox &&
            static_cast<UIComboBox*>(c.get())->IsOpen()) {
            c->Paint(m_renderer);  // 弹出列表置于最上层
        }
    }

    // 底部按钮区
    const float sepY = H - kBottomH;
    m_renderer.RT()->DrawLine(D2D1::Point2F(0, sepY), D2D1::Point2F(W, sepY),
                              m_renderer.Brush(Theme::TitleBarLine), 1.0f);
    const float bw = 84.0f;
    const float bh = 30.0f;
    const float by = sepY + (kBottomH - bh) / 2.0f;
    // 有取消按钮时，确定靠左并排；无取消时，确定单独右对齐
    float okLeft = 0.0f;
    float okRight = 0.0f;
    if (ShowCancel()) {
        okLeft = W - 2 * bw - 24;
        okRight = W - bw - 12;
    } else {
        okRight = W - 12;         // 贴右边距
        okLeft = okRight - bw;    // 与取消按钮同宽
    }
    const D2D1_RECT_F ok = D2D1::RectF(okLeft, by, okRight, by + bh);
    m_renderer.RoundRect(ok, 6.0f, Theme::Primary, Theme::Primary, 1.0f);
    m_renderer.DrawText(OkLabel(), ok, 12.0f, true, D2D1::ColorF(0xFFFFFF, 1.0f),
                        DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (ShowCancel()) {
        const D2D1_RECT_F cancel = D2D1::RectF(W - bw - 12, by, W - 12, by + bh);
        m_renderer.RoundRect(cancel, 6.0f, Theme::Button, Theme::ButtonLine, 1.0f);
        m_renderer.DrawText(CancelLabel(), cancel, 12.0f, false, Theme::Text,
                            DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    m_renderer.EndDraw();
    EndPaint(m_hwnd, &ps);
}

LRESULT CALLBACK ModalDialog::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    ModalDialog* self = reinterpret_cast<ModalDialog*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
        case WM_CREATE:
            return 0;
        case WM_SIZE:
            self->m_renderer.Resize(static_cast<UINT>(LOWORD(lp)), static_cast<UINT>(HIWORD(lp)));
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            self->OnPaint();
            return 0;

        case WM_LBUTTONDOWN: {
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            RECT rc{};
            GetClientRect(hwnd, &rc);
            const float W = static_cast<float>(rc.right);
            const float H = static_cast<float>(rc.bottom);
            // 底部按钮命中
            const float sepY = H - kBottomH;
            if (y >= sepY) {
                const float bw = 84.0f;
                const float bh = 30.0f;
                const float by = sepY + (kBottomH - bh) / 2.0f;
                // 与 OnPaint 保持一致：无取消按钮时确定右对齐
                float okLeft = 0.0f;
                float okRight = 0.0f;
                if (self->ShowCancel()) {
                    okLeft = W - 2 * bw - 24;
                    okRight = W - bw - 12;
                } else {
                    okRight = W - 12;
                    okLeft = okRight - bw;
                }
                const bool inOk = x >= okLeft && x < okRight &&
                                  y >= by && y < by + bh;
                const bool inCancel = self->ShowCancel() &&
                                      x >= W - bw - 12 && x < W - 12 &&
                                      y >= by && y < by + bh;
                if (inOk) {
                    if (self->Validate()) { self->Apply(); self->SetResult(IDOK); self->m_done = true; DestroyWindow(hwnd); }
                    return 0;
                }
                if (inCancel) {
                    self->SetResult(IDCANCEL);
                    self->m_done = true;
                    DestroyWindow(hwnd);
                    return 0;
                }
                return 0;
            }
            // 控件命中：从后往前（含展开的下拉列表）
            UIMouseMsg m{x, y, false, false};
            // 先处理展开的下拉框
            for (auto it = self->m_controls.rbegin(); it != self->m_controls.rend(); ++it) {
                UIControl* c = it->get();
                if (c->Kind() == UIControlKind::ComboBox && c->Visible()) {
                    UIComboBox* cb = static_cast<UIComboBox*>(c);
                    if (cb->IsOpen()) {
                        cb->OnMouseDown(m);
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                }
            }
            for (auto it = self->m_controls.rbegin(); it != self->m_controls.rend(); ++it) {
                UIControl* c = it->get();
                if (c->Visible() && c->HitTest(x, y)) {
                    if (self->m_focused && self->m_focused != c) self->m_focused->SetFocused(false);
                    self->m_focused = c;
                    if (c->Focusable()) c->SetFocused(true);
                    c->OnMouseDown(m);
                    break;
                }
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEMOVE: {
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            UIMouseMsg m{x, y, false, false};
            for (auto& c : self->m_controls) {
                if (c->Visible()) c->OnMouseMove(m);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONUP: {
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            UIMouseMsg m{x, y, false, false};
            for (auto& c : self->m_controls) {
                if (c->Visible()) c->OnMouseUp(m);
            }
            return 0;
        }
        case WM_KEYDOWN: {
            if (wp == VK_ESCAPE) {
                self->SetResult(IDCANCEL);
                self->m_done = true;
                DestroyWindow(hwnd);
                return 0;
            }
            if (wp == VK_RETURN) {
                if (self->Validate()) { self->Apply(); self->SetResult(IDOK); self->m_done = true; DestroyWindow(hwnd); }
                return 0;
            }
            UIMouseMsg mod{0, 0, (GetKeyState(VK_SHIFT) & 0x8000) != 0,
                           (GetKeyState(VK_CONTROL) & 0x8000) != 0};
            // Ctrl+Tab 强制切换焦点（普通 Tab 已被文本框用于缩进）
            const bool forceTabNav = mod.control && wp == VK_TAB;
            if (!forceTabNav && self->m_focused && self->m_focused->OnKeyDown(wp, mod)) {
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wp == VK_TAB) {
                size_t idx = 0;
                for (size_t i = 0; i < self->m_controls.size(); ++i) {
                    if (self->m_controls[i].get() == self->m_focused) { idx = i; break; }
                }
                for (size_t k = 1; k <= self->m_controls.size(); ++k) {
                    UIControl* c = self->m_controls[(idx + k) % self->m_controls.size()].get();
                    if (c->Focusable() && c->Enabled() && c->Visible()) {
                        if (self->m_focused) self->m_focused->SetFocused(false);
                        self->m_focused = c;
                        c->SetFocused(true);
                        break;
                    }
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            return 0;
        }
        case WM_CHAR: {
            if (self->m_focused && self->m_focused->OnChar(static_cast<wchar_t>(wp))) {
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            return 0;
        }
        case WM_IME_STARTCOMPOSITION:
        case WM_IME_ENDCOMPOSITION:
            if (UITextEdit* e = dynamic_cast<UITextEdit*>(self->m_focused)) e->ClearIme();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_IME_COMPOSITION: {
            if ((lp & GCS_COMPSTR) && self->m_focused) {
                HIMC himc = ImmGetContext(hwnd);
                if (himc) {
                    const int len = ImmGetCompositionStringW(himc, GCS_COMPSTR, nullptr, 0);
                    if (len > 0) {
                        std::wstring comp(static_cast<size_t>(len) / sizeof(wchar_t), L'\0');
                        ImmGetCompositionStringW(himc, GCS_COMPSTR, &comp[0], static_cast<DWORD>(len));
                        if (UITextEdit* e = dynamic_cast<UITextEdit*>(self->m_focused)) {
                            e->OnImeComposition(comp);
                        }
                    }
                    ImmReleaseContext(hwnd, himc);
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_IME_CHAR:
            if (self->m_focused && self->m_focused->OnChar(static_cast<wchar_t>(wp))) {
                if (UITextEdit* e = dynamic_cast<UITextEdit*>(self->m_focused)) e->ClearIme();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            return 0;
        case WM_CLOSE:
            self->SetResult(IDCANCEL);
            self->m_done = true;
            DestroyWindow(hwnd);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

INT_PTR ModalDialog::DoModal(HWND parent) {
    m_parent = parent;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &ModalDialog::WndProc;
        wc.hInstance = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(parent, GWLP_HINSTANCE));
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        // 与主窗口一致：按系统要求加载对应尺寸，并兼容两种资源名
        wc.hIcon = cs::LoadAppIcon(wc.hInstance, GetSystemMetrics(SM_CXICON),
                                   GetSystemMetrics(SM_CYICON));
        wc.hIconSm = cs::LoadAppIcon(wc.hInstance, GetSystemMetrics(SM_CXSMICON),
                                     GetSystemMetrics(SM_CYSMICON));
        if (wc.hIcon == nullptr) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        if (wc.hIconSm == nullptr) wc.hIconSm = wc.hIcon;
        wc.lpszClassName = L"CaseSeedModalDialog";
        if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return IDCANCEL;
        }
        registered = true;
    }

    m_hwnd = CreateWindowExW(
        WS_EX_DLGMODALFRAME, L"CaseSeedModalDialog", m_title.c_str(),
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, m_width, m_height + 36,
        parent, nullptr,
        reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(parent, GWLP_HINSTANCE)),
        nullptr);
    if (!m_hwnd) return IDCANCEL;
    SetWindowLongPtrW(m_hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    // 居中于父窗口
    RECT pr{}, dr{};
    GetWindowRect(parent, &pr);
    GetWindowRect(m_hwnd, &dr);
    const int px = pr.left + (pr.right - pr.left - (dr.right - dr.left)) / 2;
    const int py = pr.top + (pr.bottom - pr.top - (dr.bottom - dr.top)) / 2;
    SetWindowPos(m_hwnd, nullptr, px, py, 0, 0, SWP_NOSIZE | SWP_NOZORDER);

    m_renderer.Init(m_hwnd);
    RECT cr{};
    GetClientRect(m_hwnd, &cr);
    BuildControls(static_cast<float>(cr.right), static_cast<float>(cr.bottom));
    ShowWindow(m_hwnd, SW_SHOW);
    UpdateWindow(m_hwnd);

    // 嵌套模态（例如对话框打开期间 Worker 投递警告触发了第二层对话框）时，
    // 只有最外层退出才能恢复父窗口，否则内层退出会让主窗口在对话框仍打开时变为可用。
    static int g_modalDepth = 0;
    ++g_modalDepth;
    EnableWindow(parent, FALSE);
    MSG msg{};
    while (!m_done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsWindow(m_hwnd)) break;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    --g_modalDepth;
    if (g_modalDepth == 0) {
        EnableWindow(parent, TRUE);
        SetForegroundWindow(parent);
    }

    m_renderer.Shutdown();
    if (IsWindow(m_hwnd)) DestroyWindow(m_hwnd);
    m_hwnd = nullptr;
    return m_result;
}
