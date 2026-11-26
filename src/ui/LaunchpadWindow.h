#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "app/Config.h"
#include "app/Theme.h"
#include "core/Spring.h"
#include "render/GlassSurfaceWindow.h"
#include "shell/IconExtractor.h"

class CompositionHost;
class ContextMenuWindow;
class GraphicsDevice;

// Windows 11 Fluent 启动台：
// • 中性 Mica 全屏背景、圆角应用卡片、细描边与 #0078D7 强调色
// • 后台异步提取 WhiteSur 图标，未命中时回退系统图标，并常驻 GPU 纹理缓存
// • 保留中文 IME、中英文/拼音首字母搜索、键盘翻页与打开、分页及右键应用管理
// • 图标开关、主题或 DPI 变化时清理对应缓存，避免旧主题纹理复用
class LaunchpadWindow {
public:
    struct Callbacks {
        std::function<bool(const std::wstring& target)> isPinned;
        std::function<bool(const DockItemConfig& item)> onTogglePin;
    };

    LaunchpadWindow() = default;
    LaunchpadWindow(const LaunchpadWindow&) = delete;
    LaunchpadWindow& operator=(const LaunchpadWindow&) = delete;
    ~LaunchpadWindow();

    void Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx,
                    ContextMenuWindow& contextMenu, Callbacks callbacks);
    void Toggle(const std::vector<DockItemConfig>& pinned, HMONITOR monitor, float dpiScale,
                const Theme& theme, bool useMacIcons = true);
    void Hide();
    void ApplyTheme(const Theme& theme);
    void InvalidateGpuIcons();
    bool IsVisible() const { return m_visible; }
    size_t AppCount() const;

    // 提取中文字符串拼音首字母（支持 GB2312 常用汉字，供单元测试验证）。
    static std::wstring ExtractPinyinInitials(const std::wstring& text);

private:
    struct AppEntry {
        std::wstring name;
        std::wstring nameLower;
        std::wstring pinyinInitials;
        std::wstring targetStemLower;
        std::wstring target;
        std::wstring args;
        IconBitmap icon;
        winrt::com_ptr<ID2D1Bitmap1> gpuBitmap;
        bool iconReady = false;
    };

    struct CellSlot {
        size_t appIndex = 0;
        float xDip = 0.0f;
        float yDip = 0.0f;
        float wDip = 112.0f;
        float hDip = 112.0f;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void EnsureAppsScanned(const std::vector<DockItemConfig>& pinned);
    void StartBackgroundIconLoader();
    void RebuildFiltered();
    void RebuildPageSlots();
    void StepAnim();
    void Redraw();
    int HitTestCell(float dipX, float dipY) const;
    int HitTestPinned(float dipX, float dipY) const;
    bool IsPointInSearchBox(float dipX, float dipY, bool& outHitClear) const;
    void ShowAppContextMenu(size_t appIdx, int screenX, int screenY);
    int TotalPages() const;

    HWND m_hwnd = nullptr;
    GraphicsDevice* m_gfx = nullptr;
    ContextMenuWindow* m_contextMenu = nullptr;
    GlassSurfaceWindow m_glass;
    Callbacks m_callbacks;

    winrt::com_ptr<IDWriteTextFormat> m_titleFmt;
    winrt::com_ptr<IDWriteTextFormat> m_metaFmt;
    winrt::com_ptr<IDWriteTextFormat> m_searchFmt;
    winrt::com_ptr<IDWriteTextFormat> m_labelFmt;
    winrt::com_ptr<IDWriteTextFormat> m_hintFmt;

    mutable std::mutex m_iconMutex;
    std::atomic<bool> m_shuttingDown{false};
    std::atomic<bool> m_bgLoading{false};
    uint32_t m_iconGeneration = 0;
    int m_iconSizePx = 0;

    Theme m_theme{};
    float m_dpiScale = 1.0f;
    float m_widthDip = 1280.0f;
    float m_heightDip = 800.0f;
    int m_monLeftPx = 0;
    int m_monTopPx = 0;
    bool m_useMacIcons = true;
    bool m_visible = false;
    bool m_scanned = false;
    bool m_suppressDeactivateHide = false;

    bool m_searchFocused = true;
    bool m_caretBlinkOn = true;
    std::wstring m_query;
    std::wstring m_toastText;
    int m_page = 0;
    int m_hoverCell = -1;
    int m_hoverPinned = -1;

    Spring m_openScale{0.93f, 0.0f, 1.0f};
    Spring m_pageOffsetDip{0.0f, 0.0f, 0.0f};

    std::vector<AppEntry> m_allApps;
    std::vector<size_t> m_filtered;
    std::vector<CellSlot> m_pageSlots;
    std::vector<CellSlot> m_pinnedSlots;
};
