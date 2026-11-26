#pragma once

#include <functional>
#include <string>
#include <tuple>
#include <vector>

#include "app/Config.h"
#include "app/Theme.h"
#include "render/GlassSurfaceWindow.h"
#include "shell/IconExtractor.h"

class CompositionHost;
class GraphicsDevice;

struct SettingsCallbacks {
    std::function<void(const DockConfig& updated, bool persist)> onConfigChanged;
    std::function<void()> onOpenConfigFile;
    std::function<void()> onRestoreDefaults;
    std::function<void()> onOpenControlCenter;
    std::function<void()> onOpenNotificationCenter;
    std::function<void()> onOpenLaunchpad;
    std::function<void()> onOpenSpotlight;
    std::function<void()> onOpenMissionControl;
    std::function<void()> onRestoreSystemTaskbar;
    std::function<void()> onRefreshWeather;
    std::function<void()> onAddDockItem;
    std::function<void()> onChooseMusicApp;
    std::function<void()> onResetMusicApp;
    std::function<void()> onChooseTrayEntryIcon;
    std::function<void()> onClearTrayEntryIcon;
    std::function<void(HWND settingsHwnd)> onMinimizeSettings;
};

// Windows 11 设置中心式 MacDock 设置窗口。
class SettingsWindow {
public:
    SettingsWindow() = default;
    SettingsWindow(const SettingsWindow&) = delete;
    SettingsWindow& operator=(const SettingsWindow&) = delete;
    ~SettingsWindow();

    void Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx,
                    SettingsCallbacks callbacks);
    void Show(const DockConfig& config, const Theme& theme, float dpiScale, int initialTab = -1);
    void Minimize();
    void Hide();
    void ApplyTheme(const Theme& theme);
    void SyncConfig(const DockConfig& config);
    void RefreshTextFormats();
    bool IsVisible() const { return m_visible; }
    bool IsWindowMinimized() const { return m_hwnd && ::IsIconic(m_hwnd) != FALSE; }
    HWND Hwnd() const { return m_hwnd; }

private:
    struct RectF {
        float x = 0.0f;
        float y = 0.0f;
        float w = 0.0f;
        float h = 0.0f;
        bool Contains(float px, float py) const {
            return px >= x && px <= x + w && py >= y && py <= y + h;
        }
    };

    enum class ControlKind { TrafficBtn, TabBtn, Slider, Toggle, Segment, ActionBtn, TextInput };

    struct ControlItem {
        ControlKind kind = ControlKind::Toggle;
        int id = 0;
        std::wstring label;
        RectF rect{};
        RectF interactiveRect{};
        float minVal = 0.0f;
        float maxVal = 1.0f;
        float step = 0.0f;
        int segmentIndex = 0;
        bool primary = false;
        bool fixedSidebar = false;
    };

    struct InfoLine {
        std::wstring text;
        float yDip = 0.0f;
        bool dim = true;
    };

    struct PageInfo {
        const wchar_t* title = L"";
        const wchar_t* subtitle = L"";
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void BuildLayout();
    void CenterOnCurrentMonitor();
    void RedrawContent();
    void ActivatePage(int page);
    void OpenLaunchpad();
    void OpenSpotlight();
    void OpenMissionControl();
    float GetSliderValue(int id) const;
    void SetSliderValue(int id, float value, bool persist);
    bool GetToggleValue(int id) const;
    void ToggleItem(int id);
    bool IsWidgetTypeActive(const std::wstring& type) const;
    void ToggleWidgetType(const std::wstring& type);
    int GetSegmentSelected(int id) const;
    void SelectSegment(int id, int segIndex);
    std::wstring FormatSliderValue(int id, float value) const;
    void UpdateSliderFromDipX(int controlIdx, float dipX, bool persist);
    int HitTestControl(float dipX, float dipY) const;
    std::wstring GetTextValue(int id) const;
    void SetTextValue(int id, const std::wstring& value);
    void CommitTextInput();

    HWND m_hwnd = nullptr;
    GraphicsDevice* m_gfx = nullptr;
    GlassSurfaceWindow m_glass;
    SettingsCallbacks m_callbacks;

    winrt::com_ptr<IDWriteTextFormat> m_pageTitleFmt;
    winrt::com_ptr<IDWriteTextFormat> m_pageSubtitleFmt;
    winrt::com_ptr<IDWriteTextFormat> m_sectionFmt;
    winrt::com_ptr<IDWriteTextFormat> m_labelFmt;
    winrt::com_ptr<IDWriteTextFormat> m_valueFmt;
    winrt::com_ptr<IDWriteTextFormat> m_centerFmt;
    winrt::com_ptr<IDWriteTextFormat> m_tabFmt;
    winrt::com_ptr<IDWriteTextFormat> m_captionFmt;

    bool m_visible = false;
    bool m_autoStart = false;
    IconBitmap m_trayPreviewIcon;
    int m_activeTab = 0;  // 0=外观, 1=Dock, 2=通知, 3=窗口, 4=小组件, 5=快捷键
    Theme m_theme{};
    DockConfig m_config{};
    float m_dpiScale = 1.0f;

    float m_panelW = 1040.0f;
    float m_panelH = 720.0f;
    float m_sidebarW = 252.0f;
    float m_shadowPad = 12.0f;
    float m_scrollDip = 0.0f;
    float m_maxScrollDip = 0.0f;

    RectF m_trayPreviewRect{};
    std::vector<RectF> m_cardRects;
    std::vector<std::pair<std::wstring, float>> m_sectionHeaders;
    std::vector<InfoLine> m_infoLines;
    std::vector<ControlItem> m_controls;

    int m_hoverCtrl = -1;
    int m_activeSliderCtrl = -1;
    int m_activeTextCtrl = -1;
    std::wstring m_textBuffer;
};
