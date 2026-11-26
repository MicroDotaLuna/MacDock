#pragma once

#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "app/Theme.h"
#include "render/GlassSurfaceWindow.h"
#include "shell/IconExtractor.h"
#include "shell/WindowTracker.h"
#include "stage/StageLogic.h"

class CompositionHost;
class GraphicsDevice;

// Windows 11 Fluent 台前调度侧栏：
// • 中性 Mica/Acrylic 底板、圆角窗口组卡片与细描边
// • 正面实时缩略图 + 轻量错位叠层，保留多窗口分组数量提示
// • 点击切换舞台，Shift+点击合并多应用做联合分屏舞台
// • 舞台内窗口自动避让左侧预览区，并保留贴边自动隐藏
class StageManager {
public:
    StageManager() = default;
    StageManager(const StageManager&) = delete;
    StageManager& operator=(const StageManager&) = delete;
    ~StageManager();

    void Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx);
    void Configure(bool enabled, bool autoHide, int maxGroups, HMONITOR monitor, float dpiScale,
                   const Theme& theme, bool menuBarVisible, bool useMacIcons = true);
    void ApplyTheme(const Theme& theme);
    void UpdateApps(const std::vector<TrackedApp>& apps);
    void ActivateAppGroup(const std::wstring& appKey, bool addToStage = false);
    void CheckAutoHide();
    void RestoreAllManagedWindows();

    bool IsEnabled() const { return m_enabled; }
    bool WasRecentlyMinimizedByStage(HWND hwnd) const;
    static void EmergencyRestoreWindows();

private:
    struct GroupCard {
        std::wstring appKey;
        std::wstring appName;
        std::wstring exePath;
        std::wstring aumid;
        std::vector<HWND> hwnds;
        IconBitmap windowSnap;
        IconBitmap backWindowSnap;
        IconBitmap appIcon;
        float xDip = 0.0f;
        float yDip = 0.0f;
        float wDip = 156.0f;
        float hDip = 124.0f;
    };

    static LRESULT CALLBACK StripWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK TriggerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    LRESULT HandleStripMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleTriggerMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void CaptureLiveStageSnapshots();
    void NudgeActiveStageWindowsAwayFromStrip();
    void RebuildCards();
    void ApplyStageVisibility();
    void Redraw();
    void UpdateStripPlacement();
    int HitTestCard(float lx, float ly) const;

    HWND m_stripHwnd = nullptr;
    HWND m_triggerHwnd = nullptr;
    GlassSurfaceWindow m_glass;
    GraphicsDevice* m_gfx = nullptr;

    winrt::com_ptr<IDWriteTextFormat> m_badgeFmt;
    winrt::com_ptr<IDWriteTextFormat> m_tipFmt;
    winrt::com_ptr<IDWriteTextFormat> m_labelFmt;

    bool m_enabled = false;
    bool m_autoHide = true;
    bool m_useMacIcons = true;
    int m_maxGroups = 4;
    bool m_menuBarVisible = true;
    HMONITOR m_monitor = nullptr;
    float m_dpiScale = 1.0f;
    Theme m_theme{};
    int m_winW = 190;
    int m_winH = 560;

    bool m_stripHiddenByAutoHide = false;
    bool m_pointerOverStrip = false;
    int m_hoverIndex = -1;

    StageSelectionLogic m_logic;
    std::vector<TrackedApp> m_apps;
    std::vector<GroupCard> m_cards;
    std::unordered_map<HWND, IconBitmap> m_liveWindowSnapshots;
    std::unordered_map<std::wstring, IconBitmap> m_iconCache;
    std::unordered_set<HWND> m_minimizedByUs;
    std::unordered_map<HWND, ULONGLONG> m_recentlyMinimizedByStageMs;
    ULONGLONG m_lastCaptureMs = 0;
    ULONGLONG m_activationGraceUntilMs = 0;
    std::wstring m_pendingActiveKey;
};
