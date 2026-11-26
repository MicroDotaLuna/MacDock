#pragma once

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "app/Theme.h"
#include "render/GlassSurfaceWindow.h"
#include "shell/IconExtractor.h"
#include "shell/WindowTracker.h"
#include "ui/MissionControlLayout.h"

class CompositionHost;
class GraphicsDevice;

// Windows 11 Fluent 调度中心：
// 全屏中性 Mica/Acrylic 蒙版、圆角窗口卡片、实时 DWM 缩略图与清晰标题层级。
// 保留窗口激活/关闭、Esc 返回及台前调度开关。
class MissionControlWindow {
public:
    struct Callbacks {
        std::function<void(HWND)> onActivateWindow;
        std::function<void(HWND)> onCloseWindow;
        std::function<void()> onToggleStageManager;
        std::function<bool()> isStageManagerEnabled;
    };

    MissionControlWindow() = default;
    MissionControlWindow(const MissionControlWindow&) = delete;
    MissionControlWindow& operator=(const MissionControlWindow&) = delete;
    ~MissionControlWindow();

    void Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx, Callbacks callbacks);
    void Toggle(const std::vector<TrackedApp>& apps, HMONITOR monitor, float dpiScale, const Theme& theme);
    void Hide();
    bool IsVisible() const { return m_visible; }

private:
    struct TileEntry {
        TrackedWindow win;
        std::wstring appName;
        IconBitmap appIcon;
        HTHUMBNAIL thumb = nullptr;
        MissionTileRect rect{};
        float closeCx = 0.0f;
        float closeCy = 0.0f;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void UnregisterThumbnails();
    void Redraw();
    int HitTestTile(float dipX, float dipY, bool& outHitClose) const;

    HWND m_hwnd = nullptr;
    GlassSurfaceWindow m_glass;
    Callbacks m_callbacks;
    winrt::com_ptr<IDWriteTextFormat> m_headerFmt;
    winrt::com_ptr<IDWriteTextFormat> m_subtitleFmt;
    winrt::com_ptr<IDWriteTextFormat> m_titleFmt;
    winrt::com_ptr<IDWriteTextFormat> m_pillFmt;

    Theme m_theme{};
    float m_dpiScale = 1.0f;
    float m_widthDip = 1280.0f;
    float m_heightDip = 800.0f;
    bool m_visible = false;

    std::vector<TileEntry> m_tiles;
    std::unordered_map<std::wstring, IconBitmap> m_iconCache;
    int m_hoverIndex = -1;
    bool m_hoverClose = false;
    bool m_hoverStagePill = false;
    MissionTileRect m_stagePillRect{};
};
