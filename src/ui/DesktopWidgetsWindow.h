#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "app/Config.h"
#include "app/Theme.h"
#include "render/GlassSurfaceWindow.h"
#include "shell/MediaSession.h"
#include "shell/SystemAudio.h"
#include "shell/WeatherService.h"

class CompositionHost;
class ContextMenuWindow;
class GraphicsDevice;

// Windows 11 Fluent 桌面小组件管理器：
// 1. clock    - 指针表盘 + 数字时间双显时钟
// 2. weather  - 实时城市天气与温湿度
// 3. calendar - 可翻月当月日历
// 4. sysmon   - CPU / 内存实时进度监控
// 5. note     - 桌面便签（支持中英文/IME/粘贴实时编辑）
// 6. battery  - 电池电量圆环、电源状态与预计充满所需时间
// 7. music    - 封面/WhiteSur 应用图标、同步歌词与播放控制
// 8. pomodoro - 25:00 专注计时器（点击开始/暂停/重置）
class DesktopWidgetsWindow {
public:
    struct Callbacks {
        std::function<void(const std::wstring& id, float xDip, float yDip)> onWidgetMoved;
        std::function<void(const std::wstring& id)> onRemoveWidget;
        std::function<void()> onOpenWidgetManager;
        std::function<void(const std::wstring& note)> onNoteChanged;
        std::function<void()> onOpenMusicPlayer;
    };

    DesktopWidgetsWindow() = default;
    DesktopWidgetsWindow(const DesktopWidgetsWindow&) = delete;
    DesktopWidgetsWindow& operator=(const DesktopWidgetsWindow&) = delete;
    ~DesktopWidgetsWindow();

    void Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx, WeatherService& weather,
                    MediaSession& media, ContextMenuWindow& contextMenu, Callbacks callbacks);
    void Configure(bool enabled, const std::vector<WidgetConfig>& widgets, const std::wstring& weatherCity,
                   const std::wstring& quickNote, HMONITOR monitor, float dpiScale, const Theme& theme);
    void ApplyTheme(const Theme& theme);
    void SyncQuickNote(const std::wstring& quickNote);
    size_t ActiveWidgetCount() const;

private:
    struct WidgetInstance {
        DesktopWidgetsWindow* owner = nullptr;
        WidgetConfig cfg;
        HWND hwnd = nullptr;
        GlassSurfaceWindow glass;
        winrt::com_ptr<IDWriteTextFormat> bigFmt;
        winrt::com_ptr<IDWriteTextFormat> titleFmt;
        winrt::com_ptr<IDWriteTextFormat> bodyFmt;
        winrt::com_ptr<IDWriteTextFormat> smallFmt;
        winrt::com_ptr<IDWriteTextFormat> centerFmt;
        float widthDip = 248.0f;
        float heightDip = 148.0f;
        bool mouseDown = false;
        bool dragging = false;
        POINT pressScreenPt{};
        POINT dragOffset{};
        int calYear = 2026;
        int calMonth = 1;

        // 便签组件直接编辑状态
        bool editingNote = false;
        bool caretVisible = true;

        // 专注番茄钟状态
        bool pomoRunning = false;
        int pomoRemainSec = 25 * 60;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, WidgetInstance& w, UINT msg, WPARAM wParam, LPARAM lParam);

    void BeginEditNote(WidgetInstance& w);
    void EndEditNote(WidgetInstance& w);
    void DestroyAllInstances();
    void CreateInstance(const WidgetConfig& cfg);
    void RedrawWidget(WidgetInstance& w);

    HINSTANCE m_hInst = nullptr;
    CompositionHost* m_host = nullptr;
    GraphicsDevice* m_gfx = nullptr;
    WeatherService* m_weather = nullptr;
    MediaSession* m_media = nullptr;
    ContextMenuWindow* m_contextMenu = nullptr;
    Callbacks m_callbacks;

    SystemAudio m_sampler;
    SystemMetrics m_metrics{};
    BatteryInfo m_battery{};
    MediaSnapshot m_mediaSnap{};
    bool m_enabled = false;
    Theme m_theme{};
    float m_dpiScale = 1.0f;
    HMONITOR m_monitor = nullptr;
    int m_monLeftPx = 0;
    int m_monTopPx = 0;
    std::wstring m_weatherCity;
    std::wstring m_quickNote;

    // 音乐小组件缓存：媒体封面与 WhiteSur 播放器图标只在来源/DPI 变化时重新上传。
    std::wstring m_musicIconKey;
    winrt::com_ptr<ID2D1Bitmap1> m_musicIcon;
    uint32_t m_musicArtRevision = 0;
    winrt::com_ptr<ID2D1Bitmap1> m_musicArt;

    std::vector<std::unique_ptr<WidgetInstance>> m_instances;
};
