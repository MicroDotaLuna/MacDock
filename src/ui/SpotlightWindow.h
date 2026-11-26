#pragma once

#include <functional>
#include <string>
#include <vector>

#include "app/Config.h"
#include "app/Theme.h"
#include "render/GlassSurfaceWindow.h"
#include "shell/IconExtractor.h"

class CompositionHost;
class GraphicsDevice;

// Windows 11 Fluent 搜索：
// • 中性 Acrylic 圆角卡片、细描边、清晰分组与 #0078D7 选中态
// • 保留中文 IME、应用检索、键盘选择、系统命令与网页搜索
// • 保留四则运算实时计算与 Enter 复制结果
// • 应用图标优先使用 WhiteSur，未命中回退系统图标，主题切换时清理 GPU 缓存
class SpotlightWindow {
public:
    struct Callbacks {
        std::function<void()> onToggleStageManager;
        std::function<void()> onToggleDarkTheme;
        std::function<void()> onToggleDesktopIcons;
        std::function<void()> onOpenPreferences;
        std::function<void()> onOpenLaunchpad;
    };

    SpotlightWindow() = default;
    SpotlightWindow(const SpotlightWindow&) = delete;
    SpotlightWindow& operator=(const SpotlightWindow&) = delete;
    ~SpotlightWindow();

    void Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx, Callbacks callbacks);
    void Toggle(const std::vector<DockItemConfig>& pinned, HMONITOR monitor, float dpiScale,
                const Theme& theme, bool useMacIcons);
    void Hide();
    bool IsVisible() const { return m_visible; }

    // 纯函数计算数学表达式（供单元测试验证）。
    static bool TryEvaluateMath(const std::wstring& expr, double& outValue);

private:
    struct ResultItem {
        int kind = 0;  // 0=App, 1=MathResult, 2=SystemCommand, 3=WebSearch
        std::wstring title;
        std::wstring subtitle;
        std::wstring payload;
        int cmdId = 0;
        IconBitmap icon;
        winrt::com_ptr<ID2D1Bitmap1> gpuBitmap;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void EnsureAppsIndexed(const std::vector<DockItemConfig>& pinned);
    void RebuildResults();
    void ReconfigureCardHeight();
    void Redraw();
    void ExecuteSelected(int index);
    int HitTestResult(float dipX, float dipY) const;

    HWND m_hwnd = nullptr;
    CompositionHost* m_host = nullptr;
    GraphicsDevice* m_gfx = nullptr;
    GlassSurfaceWindow m_glass;
    Callbacks m_callbacks;

    winrt::com_ptr<IDWriteTextFormat> m_inputFmt;
    winrt::com_ptr<IDWriteTextFormat> m_titleFmt;
    winrt::com_ptr<IDWriteTextFormat> m_mathFmt;
    winrt::com_ptr<IDWriteTextFormat> m_subFmt;
    winrt::com_ptr<IDWriteTextFormat> m_badgeFmt;

    HMONITOR m_monitor = nullptr;
    float m_dpiScale = 1.0f;
    Theme m_theme{};
    bool m_useMacIcons = true;
    bool m_visible = false;
    bool m_indexed = false;

    std::wstring m_query;
    int m_selectedIndex = 0;
    std::vector<DockItemConfig> m_appIndex;
    std::vector<ResultItem> m_results;
};
