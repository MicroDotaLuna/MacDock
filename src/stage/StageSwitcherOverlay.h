#pragma once

#include <functional>
#include <string>
#include <vector>

#include "app/Theme.h"
#include "render/GlassSurfaceWindow.h"
#include "shell/IconExtractor.h"
#include "shell/WindowTracker.h"

class CompositionHost;
class GraphicsDevice;

// Windows 11 Fluent 任务切换器：
// 中性 Mica/Acrylic 面板、圆角应用组卡片与实时 DWM 缩略图。
// 支持 Tab / Shift+Tab 正反循环、松开 Alt 提交、Esc 取消和鼠标选择。
class StageSwitcherOverlay {
public:
    using CommitCallback = std::function<void(const TrackedApp&)>;

    StageSwitcherOverlay() = default;
    StageSwitcherOverlay(const StageSwitcherOverlay&) = delete;
    StageSwitcherOverlay& operator=(const StageSwitcherOverlay&) = delete;
    ~StageSwitcherOverlay();

    void Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx, CommitCallback onCommit);

    // 首次按下打开切换器并选中下一个应用，重复按下循环前后切换。
    void Step(const std::vector<TrackedApp>& apps, bool reverse, HMONITOR monitor, float dpiScale,
              const Theme& theme);
    void Commit();
    void Cancel();
    bool IsVisible() const { return m_visible; }

private:
    struct CardSlot {
        TrackedApp app;
        IconBitmap appIcon;
        HTHUMBNAIL thumb = nullptr;
        float xDip = 0.0f;
        float yDip = 0.0f;
        float wDip = 196.0f;
        float hDip = 148.0f;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void UnregisterThumbnails();
    void UnregisterEscapeHotkey();
    void Redraw();
    int HitTestCard(float lx, float ly) const;

    HWND m_hwnd = nullptr;
    GlassSurfaceWindow m_glass;
    CommitCallback m_onCommit;

    winrt::com_ptr<IDWriteTextFormat> m_headerFmt;
    winrt::com_ptr<IDWriteTextFormat> m_titleFmt;
    winrt::com_ptr<IDWriteTextFormat> m_hintFmt;

    Theme m_theme{};
    float m_dpiScale = 1.0f;
    float m_panelW = 640.0f;
    float m_panelH = 240.0f;
    bool m_visible = false;
    bool m_escapeHotkeyRegistered = false;
    int m_selectedIndex = 0;
    std::vector<CardSlot> m_cards;
};
