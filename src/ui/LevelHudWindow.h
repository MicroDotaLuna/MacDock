#pragma once

#include "app/Theme.h"
#include "render/GlassSurfaceWindow.h"

class CompositionHost;
class GraphicsDevice;

// 顶部状态栏滚轮调节时，在图标正下方弹出的 Win11 风格小浮层：
// 图标 + 「音量 / 亮度」 + 百分比 + 进度条。
class LevelHudWindow {
public:
    LevelHudWindow() = default;
    LevelHudWindow(const LevelHudWindow&) = delete;
    LevelHudWindow& operator=(const LevelHudWindow&) = delete;
    ~LevelHudWindow();

    void Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx);
    void Show(const Theme& theme, float dpiScale, int anchorScreenX, int anchorBottomPx,
              bool brightness, int percent);
    void Hide();
    void Shutdown();

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    void Redraw();

    HWND m_hwnd = nullptr;
    CompositionHost* m_host = nullptr;
    GraphicsDevice* m_gfx = nullptr;
    GlassSurfaceWindow m_glass;
    Theme m_theme{};
    float m_dpiScale = 1.0f;
    bool m_brightness = false;
    int m_percent = 0;

    winrt::com_ptr<IDWriteTextFormat> m_titleFmt;
    winrt::com_ptr<IDWriteTextFormat> m_pctFmt;
    winrt::com_ptr<IDWriteTextFormat> m_iconFmt;
};
