#include "D2DRender.h"

bool D2DRenderer::Init(HWND hwnd) {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                 m_factory.GetAddressOf()))) {
        return false;
    }
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(m_dw.GetAddressOf())))) {
        return false;
    }
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const int w = static_cast<int>(rc.right - rc.left);
    const int h = static_cast<int>(rc.bottom - rc.top);
    const D2D1_SIZE_U size = D2D1::SizeU(
        static_cast<UINT32>(w > 1 ? w : 1),
        static_cast<UINT32>(h > 1 ? h : 1));
    if (FAILED(m_factory->CreateHwndRenderTarget(
            D2D1::RenderTargetProperties(),
            D2D1::HwndRenderTargetProperties(hwnd, size), m_rt.GetAddressOf()))) {
        return false;
    }
    m_rt->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::Black), m_brush.GetAddressOf());
    return true;
}

void D2DRenderer::Shutdown() {
    m_brush.Reset();
    m_fmtNormal.Reset();
    m_fmtBold.Reset();
    m_rt.Reset();
    m_dw.Reset();
    m_factory.Reset();
}

bool D2DRenderer::Resize(UINT width, UINT height) {
    if (!m_rt) {
        return false;
    }
    return SUCCEEDED(m_rt->Resize(D2D1::SizeU(width > 1 ? width : 1,
                                              height > 1 ? height : 1)));
}

void D2DRenderer::BeginDraw() {
    if (m_rt) {
        m_rt->BeginDraw();
    }
}

void D2DRenderer::EndDraw() {
    if (m_rt) {
        m_rt->EndDraw();
    }
}

IDWriteTextFormat* D2DRenderer::TextFormat(float size, bool bold) {
    ComPtr<IDWriteTextFormat>& slot = bold ? m_fmtBold : m_fmtNormal;
    if (!slot) {
        if (FAILED(m_dw->CreateTextFormat(L"Microsoft YaHei UI", nullptr,
                                         bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                         size, L"zh-CN", &slot))) {
            return nullptr;
        }
        slot->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        slot->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    }
    return slot.Get();
}

ID2D1SolidColorBrush* D2DRenderer::Brush(D2D1_COLOR_F color) {
    if (m_brush) {
        m_brush->SetColor(color);
    }
    return m_brush.Get();
}

void D2DRenderer::RoundRect(D2D1_RECT_F r, float radius, D2D1_COLOR_F fill,
                            D2D1_COLOR_F stroke, float strokeWidth) {
    if (!m_rt) {
        return;
    }
    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r, radius, radius);
    if (fill.a > 0.0f) {
        m_rt->FillRoundedRectangle(rr, Brush(fill));
    }
    if (stroke.a > 0.0f && strokeWidth > 0.0f) {
        m_rt->DrawRoundedRectangle(rr, Brush(stroke), strokeWidth);
    }
}

D2D1_RECT_F D2DRenderer::DrawText(const std::wstring& text, D2D1_RECT_F r,
                                  float size, bool bold, D2D1_COLOR_F color,
                                  DWRITE_TEXT_ALIGNMENT align,
                                  DWRITE_PARAGRAPH_ALIGNMENT para) {
    if (!m_rt || text.empty()) {
        return r;
    }
    ComPtr<IDWriteTextFormat> fmt;
    if (FAILED(m_dw->CreateTextFormat(L"Microsoft YaHei UI", nullptr,
                                     bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                     DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                     size, L"zh-CN", fmt.GetAddressOf()))) {
        return r;
    }
    fmt->SetTextAlignment(align);
    fmt->SetParagraphAlignment(para);
    const UINT32 len = static_cast<UINT32>(text.size());
    const float w = (r.right - r.left) > 1.0f ? (r.right - r.left) : 1.0f;
    const float h = (r.bottom - r.top) > 1.0f ? (r.bottom - r.top) : 1.0f;
    ComPtr<IDWriteTextLayout> layout;
    if (SUCCEEDED(m_dw->CreateTextLayout(text.c_str(), len, fmt.Get(), w, h, layout.GetAddressOf()))) {
        DWRITE_TEXT_METRICS metrics{};
        layout->GetMetrics(&metrics);
        m_rt->DrawTextLayout(D2D1::Point2F(r.left, r.top), layout.Get(), Brush(color),
                             D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    return r;
}

IDWriteFactory* SharedDWriteFactory() {
    static ComPtr<IDWriteFactory> factory;
    if (!factory) {
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(factory.GetAddressOf())))) {
            return nullptr;
        }
    }
    return factory.Get();
}

float MeasureTextWidth(const std::wstring& text, float fontSize, bool bold) {
    IDWriteFactory* dw = SharedDWriteFactory();
    if (!dw || text.empty()) {
        return 0.0f;
    }
    ComPtr<IDWriteTextFormat> fmt;
    if (FAILED(dw->CreateTextFormat(L"Microsoft YaHei UI", nullptr,
                                    bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                    fontSize, L"zh-CN", fmt.GetAddressOf()))) {
        return 0.0f;
    }
    const UINT32 len = static_cast<UINT32>(text.size());
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dw->CreateTextLayout(text.c_str(), len, fmt.Get(), 1.0e6f, 100.0f,
                                    layout.GetAddressOf()))) {
        return 0.0f;
    }
    DWRITE_TEXT_METRICS metrics{};
    if (FAILED(layout->GetMetrics(&metrics))) {
        return 0.0f;
    }
    // 关键：光标定位必须包含尾部空格宽度，否则 Tab 插入的空格不被计入，
    // 光标画在空格前面、真实插入点却在空格后面，导致光标显示与实际不符。
    // metrics.width 会丢弃尾部空格，widthIncludingTrailingWhitespace 才正确。
    return metrics.widthIncludingTrailingWhitespace;
}

size_t HitTestTextPos(const std::wstring& text, float px, float fontSize) {
    IDWriteFactory* dw = SharedDWriteFactory();
    if (!dw || text.empty()) {
        return 0;
    }
    ComPtr<IDWriteTextFormat> fmt;
    if (FAILED(dw->CreateTextFormat(L"Microsoft YaHei UI", nullptr,
                                    DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, fontSize, L"zh-CN",
                                    fmt.GetAddressOf()))) {
        return 0;
    }
    const UINT32 len = static_cast<UINT32>(text.size());
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dw->CreateTextLayout(text.c_str(), len, fmt.Get(), 1.0e6f, 100.0f,
                                    layout.GetAddressOf()))) {
        return 0;
    }
    BOOL trailing = FALSE;
    BOOL inside = FALSE;
    DWRITE_HIT_TEST_METRICS hm{};
    // 点 y 用行高中线，x 为相对行首像素
    layout->HitTestPoint(px, fontSize * 0.6f, &trailing, &inside, &hm);
    return static_cast<size_t>(hm.textPosition) + (trailing ? hm.length : 0);
}

void DrawCardShadow(ID2D1HwndRenderTarget* rt, D2D1_RECT_F r, float radius) {
    if (!rt) {
        return;
    }
    // 三层渐淡阴影，模拟柔和投影，无需第三方效果库
    const float offsets[] = {3.0f, 2.0f, 1.0f};
    const float alphas[] = {0.05f, 0.07f, 0.09f};
    for (int i = 0; i < 3; ++i) {
        const D2D1_RECT_F sr = D2D1::RectF(r.left, r.top + offsets[i],
                                           r.right, r.bottom + offsets[i]);
        const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(sr, radius, radius);
        ComPtr<ID2D1SolidColorBrush> b;
        if (SUCCEEDED(rt->CreateSolidColorBrush(
                D2D1::ColorF(0x1F2A3D, alphas[i]), b.GetAddressOf()))) {
            rt->FillRoundedRectangle(rr, b.Get());
        }
    }
}
