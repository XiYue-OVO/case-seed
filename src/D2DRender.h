#pragma once

// D2DRender.h - Direct2D / DirectWrite 渲染基础
// 提供设备无关的绘制上下文、文本格式、圆角矩形、渐变与配色（浅色现代扁平）。

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include <string>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

// 浅色扁平主题配色（ARGB）
namespace Theme {
const D2D1_COLOR_F Bg = D2D1::ColorF(0xF4F6FA, 1.0f);          // 窗口背景
const D2D1_COLOR_F TitleBar = D2D1::ColorF(0xFFFFFF, 1.0f);    // 标题栏
const D2D1_COLOR_F TitleBarLine = D2D1::ColorF(0xE3E8F0, 1.0f);
const D2D1_COLOR_F Card = D2D1::ColorF(0xFFFFFF, 1.0f);        // 卡片/输入区
const D2D1_COLOR_F CardLine = D2D1::ColorF(0xDDE4EE, 1.0f);
const D2D1_COLOR_F FieldBg = D2D1::ColorF(0xFFFFFF, 1.0f);
const D2D1_COLOR_F FieldLine = D2D1::ColorF(0xC9D3E0, 1.0f);
const D2D1_COLOR_F FieldFocus = D2D1::ColorF(0x2F6FED, 1.0f);  // 聚焦蓝
const D2D1_COLOR_F Text = D2D1::ColorF(0x1F2A3D, 1.0f);
const D2D1_COLOR_F TextMuted = D2D1::ColorF(0x6B7A90, 1.0f);
const D2D1_COLOR_F Primary = D2D1::ColorF(0x2F6FED, 1.0f);     // 主按钮
const D2D1_COLOR_F PrimaryHover = D2D1::ColorF(0x245BD6, 1.0f);
const D2D1_COLOR_F PrimaryPress = D2D1::ColorF(0x1D4AB0, 1.0f);
const D2D1_COLOR_F Button = D2D1::ColorF(0xFFFFFF, 1.0f);      // 次按钮
const D2D1_COLOR_F ButtonHover = D2D1::ColorF(0xEEF3FB, 1.0f);
const D2D1_COLOR_F ButtonLine = D2D1::ColorF(0xC9D3E0, 1.0f);
const D2D1_COLOR_F Selection = D2D1::ColorF(0xB9D2FD, 1.0f);   // 文本选中
const D2D1_COLOR_F Caret = D2D1::ColorF(0x2F6FED, 1.0f);
const D2D1_COLOR_F LogInfo = D2D1::ColorF(0x334155, 1.0f);
const D2D1_COLOR_F LogSuccess = D2D1::ColorF(0x1B8F4A, 1.0f);
const D2D1_COLOR_F LogWarning = D2D1::ColorF(0xC9820A, 1.0f);
const D2D1_COLOR_F LogError = D2D1::ColorF(0xD13B3B, 1.0f);
const D2D1_COLOR_F ListAlt = D2D1::ColorF(0xF7F9FC, 1.0f);
const D2D1_COLOR_F ListHover = D2D1::ColorF(0xE8F0FE, 1.0f);
const D2D1_COLOR_F ListSelected = D2D1::ColorF(0xD3E3FD, 1.0f);
const D2D1_COLOR_F AccentBar = D2D1::ColorF(0x2F6FED, 1.0f);
}  // namespace Theme

// 渲染器：持有 HWND 渲染目标与 DirectWrite 工厂
class D2DRenderer {
public:
    bool Init(HWND hwnd);
    void Shutdown();
    bool Resize(UINT width, UINT height);
    void BeginDraw();
    void EndDraw();

    ID2D1HwndRenderTarget* RT() const { return m_rt.Get(); }
    IDWriteFactory* DW() const { return m_dw.Get(); }

    // 常用文本格式（惰性创建并缓存）
    IDWriteTextFormat* TextFormat(float size, bool bold = false);

    // 画刷工具（复用一个实心画刷，改色即可）
    ID2D1SolidColorBrush* Brush(D2D1_COLOR_F color);

    // 圆角矩形（填充 + 描边）
    void RoundRect(D2D1_RECT_F r, float radius, D2D1_COLOR_F fill,
                   D2D1_COLOR_F stroke, float strokeWidth = 1.0f);

    // 单行/多行文本绘制，返回实际绘制的 D2D1_RECT_F
    D2D1_RECT_F DrawText(const std::wstring& text, D2D1_RECT_F r,
                         float size, bool bold, D2D1_COLOR_F color,
                         DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING,
                         DWRITE_PARAGRAPH_ALIGNMENT para = DWRITE_PARAGRAPH_ALIGNMENT_NEAR);

private:
    ComPtr<ID2D1Factory> m_factory;
    ComPtr<ID2D1HwndRenderTarget> m_rt;
    ComPtr<IDWriteFactory> m_dw;
    ComPtr<ID2D1SolidColorBrush> m_brush;
    ComPtr<IDWriteTextFormat> m_fmtNormal;
    ComPtr<IDWriteTextFormat> m_fmtBold;
};

// 阴影：在卡片下方画几层半透明圆角矩形模拟柔和阴影
void DrawCardShadow(ID2D1HwndRenderTarget* rt, D2D1_RECT_F r, float radius);

// 供自绘文本框精确测量字形宽度（与渲染同源，避免光标偏移）。
// 内部共享一个 DirectWrite 工厂，线程内复用文本格式。
IDWriteFactory* SharedDWriteFactory();
float MeasureTextWidth(const std::wstring& text, float fontSize, bool bold = false);
// 返回点 px（相对行首的像素）落在行文本中的字符索引，用于鼠标精确定位
size_t HitTestTextPos(const std::wstring& text, float px, float fontSize);
