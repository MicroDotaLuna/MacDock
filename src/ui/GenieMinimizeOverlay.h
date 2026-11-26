#pragma once

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

#include "shell/IconExtractor.h"

class CompositionHost;
class GraphicsDevice;

// Windows 11 Fluent 窗口收敛动画（保留 Genie 交互名称）：
// • 桌面快速 BitBlt 捕获（< 1.5ms，仅在被遮挡时回退 PrintWindow）+ D2D1_ALPHA_MODE_IGNORE（零 CPU 像素遍历）
// • 紧凑包围盒动态裁剪画布 + 0.68× 渲染分辨率硬件上采样，降低高分辨率屏幕填充带宽
// • 由 DockWindow::Step() 在 VSync 时钟上逐帧驱动，无独立 WM_TIMER
// • 异步 ShowWindowAsync 最小化并后置计时起点，细描边与 #0078D7 收束提示不改变捕获流程
class GenieMinimizeOverlay {
public:
    using WakeCallback = std::function<void()>;

    GenieMinimizeOverlay() = default;
    GenieMinimizeOverlay(const GenieMinimizeOverlay&) = delete;
    GenieMinimizeOverlay& operator=(const GenieMinimizeOverlay&) = delete;
    ~GenieMinimizeOverlay();

    void Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx, WakeCallback onWake = {});

    // 轻量级缓存当前前台可见窗口快照（采用 <1.5ms 快速 BitBlt，不阻塞主线程）。
    void CacheWindowSnapshot(HWND hwnd);

    // 捕获窗口画面（若已最小化则取最近缓存帧）并立即启动吸入目标屏幕坐标的窗口收敛动画。
    bool MinimizeWindowWithGenie(HWND hwnd, int targetScreenX, int targetScreenY, HMONITOR monitor);

    // 当检测到外部已触发最小化事件时，使用缓存帧播放吸入目标 Dock 坐标的收敛动画。
    bool PlayGenieForMinimizedHwnd(HWND hwnd, int targetScreenX, int targetScreenY, HMONITOR monitor);

    // 由 DockWindow::Step() 在 VSync 时钟上每帧推进，返回是否仍在播放动画。
    bool Step();

    bool IsAnimating() const { return m_active; }
    float LastAvgFrameMs() const { return m_lastAvgFrameMs; }

private:
    struct CachedSnap {
        IconBitmap bmp;
        RECT lastRect{};
        ULONGLONG tickMs = 0;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    static IconBitmap CaptureHwndFast(HWND hwnd, RECT& outRect, bool allowPrintWindowFallback);
    void StartAnimation(IconBitmap bmp, const RECT& srcScreenRect, int targetScreenX, int targetScreenY,
                        HMONITOR monitor, HWND hwndToMinimizeAfterCapture);
    void RenderFrame(float t);
    void StopAnimation();

    HWND m_hwnd = nullptr;
    CompositionHost* m_host = nullptr;
    GraphicsDevice* m_gfx = nullptr;
    WakeCallback m_onWake;

    wuc::Desktop::DesktopWindowTarget m_target{nullptr};
    wuc::ContainerVisual m_root{nullptr};
    wuc::SpriteVisual m_canvasVisual{nullptr};
    wuc::CompositionDrawingSurface m_surface{nullptr};
    winrt::com_ptr<ID2D1Bitmap1> m_frameGpuBmp;

    std::unordered_map<HWND, CachedSnap> m_cache;

    bool m_active = false;
    int m_boxLeft = 0;
    int m_boxTop = 0;
    int m_boxW = 640;
    int m_boxH = 480;
    int m_surfW = 480;
    int m_surfH = 360;
    float m_scaleX = 1.0f;
    float m_scaleY = 1.0f;

    RECT m_srcLocal{};
    float m_dstLocalX = 320.0f;
    float m_dstLocalY = 440.0f;
    LARGE_INTEGER m_qpcFreq{};
    LARGE_INTEGER m_startQpc{};
    float m_durationSec = 0.30f;

    // 帧耗时统计（用于验证零卡顿）
    int m_frameCount = 0;
    double m_frameMsAccum = 0.0;
    float m_lastAvgFrameMs = 0.0f;
};
