#pragma once

// ModalDialog.h - 通用 Direct2D 自绘模态对话框框架
// 主窗口调用 ShowXxxDialog 时构造具体对话框，由本框架负责窗口/渲染/消息分发。

#include "UIControls.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class ModalDialog {
public:
    // title: 标题；w/h: 客户区尺寸；modal: 是否模态（模态会禁用父窗口）
    ModalDialog(const std::wstring& title, int w, int h);
    virtual ~ModalDialog() = default;

    // 返回 IDOK / IDCANCEL
    INT_PTR DoModal(HWND parent);

    // 子类实现：在给定客户区尺寸下创建控件（用 AddControl）
    virtual void BuildControls(float w, float h) = 0;

protected:
    template <typename T, typename... Args>
    T* AddControl(Args&&... args) {
        m_controls.push_back(std::unique_ptr<UIControl>(new T(std::forward<Args>(args)...)));
        return static_cast<T*>(m_controls.back().get());
    }

    void SetResult(INT_PTR result) { m_result = result; }
    HWND Hwnd() const { return m_hwnd; }
    D2DRenderer& Renderer() { return m_renderer; }

    // 子类可重写以处理 OK 前的校验，返回 false 阻止关闭
    virtual bool Validate() { return true; }
    // OK 被点击时调用（校验通过后），子类在此读取控件值写回数据
    virtual void Apply() {}

    // 按钮文字（子类可覆盖，例如"覆盖"/"取消"）
    virtual const wchar_t* OkLabel() const { return L"确定"; }
    virtual const wchar_t* CancelLabel() const { return L"取消"; }
    // 是否显示取消按钮（成功提示框可只留确定）
    virtual bool ShowCancel() const { return true; }

private:
    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    void OnPaint();
    void LayoutButtons(float w, float h);

    std::wstring m_title;
    int m_width;
    int m_height;
    HWND m_hwnd = nullptr;
    HWND m_parent = nullptr;
    D2DRenderer m_renderer;
    std::vector<std::unique_ptr<UIControl>> m_controls;
    UIControl* m_focused = nullptr;
    INT_PTR m_result = IDCANCEL;
    bool m_done = false;
};
