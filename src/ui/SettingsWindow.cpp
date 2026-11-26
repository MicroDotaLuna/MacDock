#include "pch.h"

#include "core/MathUtil.h"
#include "render/CompositionHost.h"
#include "render/GraphicsDevice.h"
#include "render/LiquidGlass.h"
#include "shell/AutoStart.h"
#include "shell/Launcher.h"
#include "shell/IconExtractor.h"
#include "shell/MediaSession.h"
#include "ui/MacIcons.h"
#include "ui/SettingsWindow.h"

#include <commdlg.h>

#ifndef DWMWA_USE_HOSTBACKDROPBRUSH
#define DWMWA_USE_HOSTBACKDROPBRUSH 17
#endif

namespace {

constexpr wchar_t kSettingsClass[] = L"MacDockSettingsWindow";

constexpr int kCtrlClose = 1;
constexpr int kCtrlMinimize = 2;
constexpr int kCtrlZoomCenter = 3;
constexpr int kCtrlTabBase = 10;

constexpr int kCtrlIconSize = 101;
constexpr int kCtrlMagnification = 102;
constexpr int kCtrlCornerRadius = 103;
constexpr int kCtrlBlurRadius = 104;
constexpr int kCtrlGlassOpacity = 105;
constexpr int kCtrlStageMaxGroups = 106;
constexpr int kCtrlMenuBarWidth = 107;
constexpr int kCtrlMenuBarHeight = 108;
constexpr int kCtrlTrayIconSize = 109;
constexpr int kCtrlTrayIconCorner = 110;
constexpr int kCtrlTrayCustomScale = 111;
constexpr int kCtrlTrayCustomCorner = 112;

constexpr int kCtrlDockPosition = 201;
constexpr int kCtrlTaskbarMode = 202;
constexpr int kCtrlStageShortcut = 203;
constexpr int kCtrlWeatherCity = 204;
constexpr int kCtrlDockTheme = 205;
constexpr int kCtrlIndicatorStyle = 206;
constexpr int kCtrlIslandStyle = 207;
constexpr int kCtrlLaunchpadShortcut = 208;
constexpr int kCtrlSpotlightShortcut = 209;
constexpr int kCtrlThemeMode = 210;
constexpr int kCtrlUseCustomColor = 211;

constexpr int kCtrlFollowMonitor = 301;
constexpr int kCtrlSmartHide = 302;
constexpr int kCtrlHideFullscreen = 303;
constexpr int kCtrlShowUnpinned = 304;
constexpr int kCtrlShowDownloads = 305;
constexpr int kCtrlShowRecycle = 306;
constexpr int kCtrlWindowPreview = 307;
constexpr int kCtrlMinimizeAnim = 308;
constexpr int kCtrlBounce = 309;
constexpr int kCtrlTooltip = 310;
constexpr int kCtrlStageEnabled = 311;
constexpr int kCtrlStageAutoHide = 312;
constexpr int kCtrlReplaceAltTab = 322;
constexpr int kCtrlMenuBarEnabled = 313;
constexpr int kCtrlMenuBarReserve = 314;
constexpr int kCtrlWidgetsEnabled = 315;
constexpr int kCtrlGlobalHotkeys = 316;
constexpr int kCtrlHotCorners = 317;
constexpr int kCtrlAutoStart = 318;
constexpr int kCtrlNotifBanners = 323;
constexpr int kCtrlShowLaunchpad = 324;
constexpr int kCtrlShowDockMusic = 325;
constexpr int kCtrlShowDockTray = 326;
constexpr int kCtrlShowDockPower = 327;
constexpr int kCtrlUseMacIcons = 328;
constexpr int kCtrlWidgetClock = 330;
constexpr int kCtrlWidgetWeather = 331;
constexpr int kCtrlWidgetCalendar = 332;
constexpr int kCtrlWidgetSysmon = 333;
constexpr int kCtrlWidgetNote = 334;
constexpr int kCtrlWidgetBattery = 335;
constexpr int kCtrlWidgetMusic = 336;
constexpr int kCtrlWidgetPomodoro = 337;
constexpr int kCtrlIslandEnabled = 340;
constexpr int kCtrlIslandNotifs = 341;
constexpr int kCtrlSuppressNativeToast = 342;
constexpr int kCtrlMenuBarSinglePinned = 343;
constexpr int kCtrlTrayUploadIcon = 344;
constexpr int kCtrlTrayClearIcon = 345;
constexpr int kCtrlMenuBarAutoHide = 346;
constexpr int kCtrlMenuBarSmartHide = 347;
constexpr int kCtrlUseWhiteSurIcons = 348;

constexpr int kCtrlOpenControlCenter = 401;
constexpr int kCtrlOpenNotifCenter = 402;
constexpr int kCtrlOpenWifiSettings = 403;
constexpr int kCtrlOpenLaunchpad = 404;
constexpr int kCtrlOpenMissionControl = 405;
constexpr int kCtrlOpenConfig = 406;
constexpr int kCtrlRestoreDefaults = 407;
constexpr int kCtrlRestoreTaskbar = 408;
constexpr int kCtrlRestoreNativeAltTab = 409;
constexpr int kCtrlResetWidgets = 410;
constexpr int kCtrlRefreshWeather = 411;
constexpr int kCtrlAddDockItem = 412;
constexpr int kCtrlChooseMusicApp = 413;
constexpr int kCtrlResetMusicApp = 414;
constexpr int kCtrlOpenSpotlight = 415;
constexpr int kCtrlCityInput = 416;
constexpr int kCtrlAppearanceColor = 417;
constexpr int kCtrlVolumeStep = 418;
constexpr int kCtrlThemeSchedule = 419;
constexpr int kCtrlThemeLightTime = 420;
constexpr int kCtrlThemeDarkTime = 421;

constexpr int kPageCount = 7;

D2D1_COLOR_F Color(uint8_t r, uint8_t g, uint8_t b, float alpha = 1.0f) {
    return D2D1::ColorF(r / 255.0f, g / 255.0f, b / 255.0f, alpha);
}

void FillRounded(ID2D1DeviceContext* ctx, const D2D1_RECT_F& rect, float radius,
                 ID2D1Brush* brush) {
    ctx->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush);
}

void DrawRounded(ID2D1DeviceContext* ctx, const D2D1_RECT_F& rect, float radius,
                 ID2D1Brush* brush, float stroke) {
    ctx->DrawRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush, stroke);
}

std::wstring CityDisplayName(const std::wstring& city) {
    if (city == L"Beijing") return L"北京";
    if (city == L"Shanghai") return L"上海";
    if (city == L"Shenzhen") return L"深圳";
    if (city == L"Guangzhou") return L"广州";
    return city.empty() ? L"自动定位" : city;
}

std::wstring FormatClockMinutes(int minutes) {
    const int clamped = std::clamp(minutes, 0, 1439);
    wchar_t buf[16]{};
    swprintf_s(buf, L"%02d:%02d", clamped / 60, clamped % 60);
    return buf;
}

bool ParseClockMinutes(const std::wstring& text, int& outMinutes) {
    std::wstring s;
    s.reserve(text.size());
    for (wchar_t c : text) {
        if (c == L'：') s.push_back(L':');
        else if (!iswspace(c)) s.push_back(c);
    }
    int h = -1;
    int m = -1;
    if (swscanf_s(s.c_str(), L"%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60) {
        outMinutes = h * 60 + m;
        return true;
    }
    if (s.size() == 4 && std::all_of(s.begin(), s.end(), [](wchar_t c) { return iswdigit(c) != 0; })) {
        const int hh = (s[0] - L'0') * 10 + (s[1] - L'0');
        const int mm = (s[2] - L'0') * 10 + (s[3] - L'0');
        if (hh < 24 && mm < 60) {
            outMinutes = hh * 60 + mm;
            return true;
        }
    }
    return false;
}

}  // namespace

SettingsWindow::~SettingsWindow() {
    if (m_hwnd) DestroyWindow(m_hwnd);
}

void SettingsWindow::Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx,
                                SettingsCallbacks callbacks) {
    m_callbacks = std::move(callbacks);
    m_gfx = &gfx;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpfnWndProc = &SettingsWindow::WndProc;
    wc.lpszClassName = kSettingsClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_APPWINDOW, kSettingsClass,
                             L"WIN DOCK 设置", WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, 0, 0, 1064, 744,
                             nullptr, nullptr, hInst, this);
    if (!m_hwnd) return;

    const BOOL enableBackdrop = TRUE;
    DwmSetWindowAttribute(m_hwnd, DWMWA_USE_HOSTBACKDROPBRUSH, &enableBackdrop, sizeof(enableBackdrop));
    m_glass.Attach(m_hwnd, host, gfx, true);
    BuildLayout();
}

void SettingsWindow::BuildLayout() {
    m_controls.clear();
    m_cardRects.clear();
    m_sectionHeaders.clear();
    m_infoLines.clear();
    m_trayPreviewRect = {};
    m_activeTextCtrl = -1;
    m_activeSliderCtrl = -1;
    m_hoverCtrl = -1;
    m_textBuffer.clear();

    const float contentTop = 153.0f;
    const float sidebarW = m_sidebarW;

    static const wchar_t* kTabs[kPageCount] = {
        L"外观",
        L"程序坞",
        L"状态栏",
        L"通知",
        L"窗口与台前调度",
        L"桌面小组件",
        L"启动台与快捷键",
    };

    const float winBtnSize = 40.0f;
    const float winBtnY = 4.0f;
    const float winBtnRight = m_panelW - 8.0f;
    m_controls.push_back({ControlKind::TrafficBtn, kCtrlMinimize, L"最小化",
                          {winBtnRight - winBtnSize * 3.0f, winBtnY, winBtnSize, winBtnSize},
                          {winBtnRight - winBtnSize * 3.0f, winBtnY, winBtnSize, winBtnSize},
                          0, 0, 0, 0, false, true});
    m_controls.push_back({ControlKind::TrafficBtn, kCtrlZoomCenter, L"居中",
                          {winBtnRight - winBtnSize * 2.0f, winBtnY, winBtnSize, winBtnSize},
                          {winBtnRight - winBtnSize * 2.0f, winBtnY, winBtnSize, winBtnSize},
                          0, 0, 0, 1, false, true});
    m_controls.push_back({ControlKind::TrafficBtn, kCtrlClose, L"关闭",
                          {winBtnRight - winBtnSize, winBtnY, winBtnSize, winBtnSize},
                          {winBtnRight - winBtnSize, winBtnY, winBtnSize, winBtnSize},
                          0, 0, 0, 2, false, true});

    const float navY = 164.0f;
    for (int i = 0; i < kPageCount; ++i) {
        const RectF rc{14.0f, navY + static_cast<float>(i) * 49.0f, sidebarW - 28.0f, 41.0f};
        m_controls.push_back({ControlKind::TabBtn, kCtrlTabBase + i, kTabs[i], rc, rc,
                              0, 0, 0, 0, false, true});
    }

    const float contentX = m_sidebarW + 38.0f;
    const float contentW = m_panelW - contentX - 42.0f;
    const float cardPad = 18.0f;
    const float rowPad = cardPad;
    float y = contentTop;

    auto addSpacer = [&](float h) { y += h; };
    auto addSection = [&](const wchar_t* title) {
        if (y > contentTop + 1.0f) addSpacer(10.0f);
        m_sectionHeaders.push_back({title, y});
        addSpacer(27.0f);
    };
    auto beginCard = [&]() -> float { return y; };
    auto endCard = [&](float startY) {
        m_cardRects.push_back({contentX, startY, contentW, y - startY});
        addSpacer(12.0f);
    };
    auto addToggle = [&](int id, const wchar_t* label, const wchar_t* description = L"") {
        const float rowH = description && description[0] ? 66.0f : 51.0f;
        const RectF row{contentX, y, contentW, rowH};
        const RectF sw{contentX + contentW - rowPad - 44.0f, y + (rowH - 24.0f) * 0.5f,
                       44.0f, 24.0f};
        m_controls.push_back({ControlKind::Toggle, id, label, row, sw});
        if (description && description[0]) {
            m_infoLines.push_back({description, y + 32.0f, true});
        }
        addSpacer(rowH);
    };
    auto addSlider = [&](int id, const wchar_t* label, float lo, float hi, float step) {
        const float rowH = 61.0f;
        const float valueW = 64.0f;
        const float trackX = contentX + rowPad;
        const float trackW = contentW - rowPad * 2.0f - valueW - 14.0f;
        const RectF row{contentX, y, contentW, rowH};
        m_controls.push_back({ControlKind::Slider, id, label, row,
                              {trackX, y + 35.0f, trackW, 18.0f}, lo, hi, step});
        addSpacer(rowH);
    };
    auto addSegments = [&](int id, const std::vector<const wchar_t*>& labels) {
        const float rowH = 52.0f;
        const float gap = 8.0f;
        const float segW = (contentW - rowPad * 2.0f - gap * static_cast<float>(labels.size() - 1)) /
                           static_cast<float>(labels.size());
        for (size_t i = 0; i < labels.size(); ++i) {
            const RectF r{contentX + rowPad + (segW + gap) * static_cast<float>(i),
                          y + 8.0f, segW, 35.0f};
            m_controls.push_back({ControlKind::Segment, id, labels[i], r, r, 0, 0, 0,
                                  static_cast<int>(i)});
        }
        addSpacer(rowH);
    };
    auto addActions = [&](const std::vector<std::tuple<int, const wchar_t*, bool>>& actions) {
        const float gap = 10.0f;
        const float btnW = (contentW - gap * static_cast<float>(actions.size() - 1)) /
                           static_cast<float>(actions.size());
        for (size_t i = 0; i < actions.size(); ++i) {
            const auto& [id, label, primary] = actions[i];
            const RectF r{contentX + (btnW + gap) * static_cast<float>(i), y, btnW, 37.0f};
            m_controls.push_back({ControlKind::ActionBtn, id, label, r, r, 0, 0, 0, 0, primary});
        }
        addSpacer(47.0f);
    };
    auto addTogglePair = [&](int id1, const wchar_t* label1, int id2, const wchar_t* label2) {
        constexpr float gap = 12.0f;
        const float half = (contentW - rowPad * 2.0f - gap) * 0.5f;
        constexpr float rowH = 51.0f;
        const float x1 = contentX + rowPad;
        const float x2 = x1 + half + gap;
        auto addOne = [&](float x, int id, const wchar_t* label) {
            const RectF row{x, y, half, rowH};
            const RectF sw{x + half - 44.0f, y + (rowH - 24.0f) * 0.5f, 44.0f, 24.0f};
            m_controls.push_back({ControlKind::Toggle, id, label, row, sw});
        };
        addOne(x1, id1, label1);
        addOne(x2, id2, label2);
        addSpacer(rowH);
    };

    if (m_activeTab == 0) {
        addSection(L"主题与颜色");
        float card = beginCard();
        addSegments(kCtrlThemeMode, {L"跟随系统", L"浅色", L"深色"});
        addToggle(kCtrlUseCustomColor, L"使用自定义底色", L"关闭时使用系统明暗主题的中性色");
        addActions({{kCtrlAppearanceColor, L"选择外观颜色…", true}});
        addSlider(kCtrlGlassOpacity, L"背景透明度", 0.15f, 0.85f, 0.02f);
        addSlider(kCtrlBlurRadius, L"磨砂模糊强度", 8.0f, 40.0f, 1.0f);
        addSegments(kCtrlDockTheme, {L"云母", L"亚克力", L"纯色"});
        m_infoLines.push_back({L"云母贴近系统同色底；亚克力更通透、磨砂更强；纯色完全不透明。", y, true});
        addSpacer(26.0f);
        endCard(card);

        addSection(L"主题定时切换");
        card = beginCard();
        addToggle(kCtrlThemeSchedule, L"按时间自动切换系统明暗主题",
                  L"到点后切换 Windows 系统浅色/深色模式；外观跟随系统时同步生效");
        {
            const RectF row{contentX, y, contentW, 62.0f};
            const RectF box{contentX + rowPad, y + 22.0f, 150.0f, 36.0f};
            m_controls.push_back({ControlKind::TextInput, kCtrlThemeLightTime, L"切换为浅色", row, box,
                                  0, 0, 0, 0, false, false});
            addSpacer(row.h);
        }
        {
            const RectF row{contentX, y, contentW, 62.0f};
            const RectF box{contentX + rowPad, y + 22.0f, 150.0f, 36.0f};
            m_controls.push_back({ControlKind::TextInput, kCtrlThemeDarkTime, L"切换为深色", row, box,
                                  0, 0, 0, 0, false, false});
            addSpacer(row.h);
        }
        m_infoLines.push_back({L"24 小时制，例如 07:00 / 19:00；两个时间相同则不切换。", y, true});
        addSpacer(26.0f);
        endCard(card);

        addSection(L"灵动岛");
        card = beginCard();
        addToggle(kCtrlIslandEnabled, L"启用灵动岛", L"显示实时音频、歌词、通知与悬停控制");
        addSegments(kCtrlIslandStyle, {L"灵动胶囊", L"刘海屏"});
        addToggle(kCtrlIslandNotifs, L"通知仅从灵动岛显示");
        endCard(card);
    } else if (m_activeTab == 1) {
        addSection(L"程序坞外观");
        float card = beginCard();
        addSlider(kCtrlIconSize, L"图标大小", 32.0f, 76.0f, 1.0f);
        addSlider(kCtrlMagnification, L"指针放大倍率", 1.0f, 2.2f, 0.05f);
        addSlider(kCtrlCornerRadius, L"底托圆角", 6.0f, 30.0f, 1.0f);
        addSegments(kCtrlIndicatorStyle, {L"圆点", L"胶囊", L"隐藏"});
        endCard(card);

        addSection(L"程序坞行为");
        card = beginCard();
        addSegments(kCtrlDockPosition, {L"底部", L"左侧", L"右侧"});
        addSegments(kCtrlTaskbarMode, {L"保留任务栏", L"避让工作区", L"隐藏任务栏"});
        addTogglePair(kCtrlFollowMonitor, L"随鼠标切换显示器", kCtrlSmartHide, L"窗口靠近时隐藏");
        addTogglePair(kCtrlHideFullscreen, L"全屏时隐藏", kCtrlBounce, L"启动弹跳动画");
        addTogglePair(kCtrlTooltip, L"显示名称提示", kCtrlShowDownloads, L"显示下载堆栈");
        addTogglePair(kCtrlShowRecycle, L"显示回收站", kCtrlShowLaunchpad, L"显示启动台");
        addTogglePair(kCtrlShowDockMusic, L"显示音乐与歌词", kCtrlShowDockTray, L"显示后台托盘");
        addToggle(kCtrlShowDockPower, L"显示电源中心");
        endCard(card);

        addSection(L"启动");
        card = beginCard();
        addToggle(kCtrlAutoStart, L"随 Windows 开机启动");
        endCard(card);

        addSection(L"应用与入口");
        addActions({{kCtrlAddDockItem, L"添加应用或文件…", true},
                    {kCtrlOpenLaunchpad, L"打开启动台", false},
                    {kCtrlOpenConfig, L"打开配置文件", false},
                    {kCtrlRestoreDefaults, L"恢复默认设置", false}});

        addSection(L"默认音乐播放器");
        card = beginCard();
        const std::wstring musicName =
            !m_config.preferredMusicAppName.empty()
                ? m_config.preferredMusicAppName
                : MediaSession::DetectInstalledMusicPlayerName(m_config.preferredMusicApp);
        m_infoLines.push_back({L"当前播放器：" + musicName, y + 16.0f, false});
        addSpacer(50.0f);
        endCard(card);
        addActions({{kCtrlChooseMusicApp, L"选择音乐应用…", true},
                    {kCtrlResetMusicApp, L"恢复自动识别", false}});
    } else if (m_activeTab == 2) {
        addSection(L"顶部状态栏");
        float card = beginCard();
        addTogglePair(kCtrlMenuBarEnabled, L"启用顶部状态栏", kCtrlMenuBarReserve, L"预留顶部工作区");
        addSlider(kCtrlMenuBarWidth, L"状态栏宽度", 40.0f, 100.0f, 1.0f);
        addSlider(kCtrlMenuBarHeight, L"状态栏高度", 22.0f, 64.0f, 1.0f);
        addSlider(kCtrlVolumeStep, L"音量滚轮步进", 0.01f, 0.20f, 0.01f);
        m_infoLines.push_back({L"指针停在音量图标上滚动时，每次改变的音量（1% ~ 20%）。", y, true});
        addSpacer(26.0f);
        addTogglePair(kCtrlMenuBarAutoHide, L"鼠标离开后隐藏", kCtrlMenuBarSmartHide, L"窗口遮挡时隐藏");
        addToggle(kCtrlMenuBarSinglePinned, L"仅保留单个固定应用");
        endCard(card);

        addSection(L"后台图标");
        card = beginCard();
        m_infoLines.push_back({L"顶部状态栏正在运行的后台应用图标；大小与圆角会立即生效。", y, true});
        addSpacer(26.0f);
        addSlider(kCtrlTrayIconSize, L"图标大小", 12.0f, 28.0f, 1.0f);
        addSlider(kCtrlTrayIconCorner, L"图标圆角", 0.0f, 10.0f, 1.0f);
        endCard(card);

        addSection(L"托盘入口图标");
        card = beginCard();
        m_infoLines.push_back({L"顶部“更多后台应用”入口图标；未设置时使用 Windows 默认样式。", y, true});
        addSpacer(26.0f);
        m_trayPreviewRect = {contentX + rowPad, y + 12.0f, 92.0f, 76.0f};
        m_infoLines.push_back({m_config.trayEntryCustomIcon.empty()
                                  ? L"当前：系统默认托盘图标"
                                  : L"当前：自定义托盘图标",
                              y + 22.0f, false});
        m_infoLines.push_back({L"缩放与圆角只作用于自定义图标。", y + 45.0f, true});
        addSpacer(96.0f);
        addActions({{kCtrlTrayUploadIcon, L"选择自定义图标…", true},
                    {kCtrlTrayClearIcon, L"恢复默认图标", false}});
        addSlider(kCtrlTrayCustomScale, L"自定义图标缩放", 0.4f, 2.0f, 0.05f);
        addSlider(kCtrlTrayCustomCorner, L"自定义图标圆角", 0.0f, 16.0f, 1.0f);
        endCard(card);
    } else if (m_activeTab == 3) {
        addSection(L"通知与系统");
        float card = beginCard();
        addToggle(kCtrlSuppressNativeToast, L"接管 Windows 原生通知");
        addToggle(kCtrlNotifBanners, L"显示顶部通知横幅");
        endCard(card);
        addActions({{kCtrlOpenControlCenter, L"打开控制中心", true},
                    {kCtrlOpenNotifCenter, L"打开通知中心", false},
                    {kCtrlOpenWifiSettings, L"打开 Wi-Fi 设置", false},
                    {kCtrlRestoreTaskbar, L"恢复 Windows 任务栏", false}});
    } else if (m_activeTab == 4) {
        addSection(L"窗口控制与动画");
        float card = beginCard();
        addToggle(kCtrlMinimizeAnim, L"启用平滑最小化动画");
        addToggle(kCtrlWindowPreview, L"悬停图标显示实时窗口预览", L"关闭后悬停程序坞图标不再弹出窗口缩略图");
        endCard(card);

        addSection(L"台前调度");
        card = beginCard();
        addToggle(kCtrlStageEnabled, L"启用台前调度");
        addToggle(kCtrlStageAutoHide, L"贴边或最大化时自动收起");
        addSlider(kCtrlStageMaxGroups, L"最多显示组数", 3.0f, 7.0f, 1.0f);
        addToggle(kCtrlReplaceAltTab, L"用台前调度替代 Alt+Tab");
        addSegments(kCtrlStageShortcut, {L"Alt+Tab", L"Ctrl+Alt+Tab", L"Alt+Q", L"Ctrl+Alt+S"});
        endCard(card);
        addActions({{kCtrlRestoreNativeAltTab, L"恢复原生 Alt+Tab", false},
                    {kCtrlOpenMissionControl, L"打开调度中心", true}});
    } else if (m_activeTab == 5) {
        addSection(L"桌面小组件");
        float card = beginCard();
        addToggle(kCtrlWidgetsEnabled, L"启用桌面小组件");
        addTogglePair(kCtrlWidgetClock, L"时钟", kCtrlWidgetWeather, L"天气");
        addTogglePair(kCtrlWidgetCalendar, L"月历", kCtrlWidgetSysmon, L"系统监控");
        addTogglePair(kCtrlWidgetNote, L"快捷便签", kCtrlWidgetBattery, L"电池健康");
        addTogglePair(kCtrlWidgetMusic, L"音乐与歌词", kCtrlWidgetPomodoro, L"专注番茄钟");
        endCard(card);

        addSection(L"天气位置");
        card = beginCard();
        addSegments(kCtrlWeatherCity, {L"自动定位", L"北京", L"上海", L"深圳", L"广州"});
        addSpacer(10.0f);
        {
            const RectF row{contentX, y, contentW, 62.0f};
            const RectF box{contentX + rowPad, y + 22.0f, contentW - rowPad * 2.0f, 36.0f};
            m_controls.push_back({ControlKind::TextInput, kCtrlCityInput, L"自定义城市", row, box,
                                  0, 0, 0, 0, false, false});
            addSpacer(row.h);
        }
        addSpacer(8.0f);
        m_infoLines.push_back({L"支持任意城市名，例如 杭州、成都、Tokyo；清空输入后自动定位。", y, true});
        addSpacer(30.0f);
        endCard(card);
        addActions({{kCtrlRefreshWeather, L"立即刷新天气", true},
                    {kCtrlResetWidgets, L"重置小组件布局", false}});
    } else {
        addSection(L"启动台与聚焦搜索");
        float card = beginCard();
        addToggle(kCtrlGlobalHotkeys, L"启用全局快捷键");
        m_infoLines.push_back({L"启动台快捷键", y, false});
        addSpacer(22.0f);
        addSegments(kCtrlLaunchpadShortcut,
                    {L"Alt+Space", L"Ctrl+Alt+L", L"Alt+A", L"Ctrl+Shift+Space", L"F4"});
        m_infoLines.push_back({L"聚焦搜索快捷键", y, false});
        addSpacer(22.0f);
        addSegments(kCtrlSpotlightShortcut, {L"Alt+Q", L"Ctrl+Alt+F", L"Alt+S"});
        endCard(card);
        addActions({{kCtrlOpenLaunchpad, L"打开启动台", true},
                    {kCtrlOpenSpotlight, L"打开聚焦搜索", false}});

        addSection(L"屏幕热角");
        card = beginCard();
        addToggle(kCtrlHotCorners, L"启用屏幕热角", L"左上角打开调度中心，右上角打开启动台");
        endCard(card);
        addActions({{kCtrlOpenMissionControl, L"打开调度中心", false}});
    }

    m_maxScrollDip = std::max(0.0f, y + 28.0f - contentTop);
    m_scrollDip = mathx::Clamp(m_scrollDip, 0.0f, m_maxScrollDip);
}

void SettingsWindow::ActivatePage(int page) {
    if (page < 0 || page >= kPageCount || page == m_activeTab) return;
    m_activeTab = page;
    m_scrollDip = 0.0f;
    m_hoverCtrl = -1;
    m_activeSliderCtrl = -1;
    m_activeTextCtrl = -1;
    if (GetCapture() == m_hwnd) ReleaseCapture();
    BuildLayout();
    RedrawContent();
}

void SettingsWindow::CenterOnCurrentMonitor() {
    if (!m_hwnd) return;
    POINT pt{};
    GetCursorPos(&pt);
    const HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    const int width = m_glass.WindowWidthPx();
    const int height = m_glass.WindowHeightPx();
    const int workW = mi.rcWork.right - mi.rcWork.left;
    const int workH = mi.rcWork.bottom - mi.rcWork.top;
    const int left = mi.rcWork.left + (workW > width ? (workW - width) / 2 : 0);
    const int top = mi.rcWork.top + (workH > height ? (workH - height) / 2 : 0);
    SetWindowPos(m_hwnd, HWND_NOTOPMOST, left, top, width, height, SWP_SHOWWINDOW);
}

void SettingsWindow::Show(const DockConfig& config, const Theme& theme, float dpiScale, int initialTab) {
    if (!m_hwnd) return;
    if (IsIconic(m_hwnd)) ShowWindow(m_hwnd, SW_RESTORE);
    if (initialTab >= 0 && initialTab < kPageCount) m_activeTab = initialTab;
    m_scrollDip = 0.0f;
    m_config = config;
    m_trayPreviewIcon = m_config.trayEntryCustomIcon.empty()
                            ? IconBitmap{}
                            : IconExtractor::ExtractFileImage(m_config.trayEntryCustomIcon, 96);
    m_theme = theme;
    m_dpiScale = std::max(1.0f, dpiScale);
    m_autoStart = AutoStart::IsEnabled();
    m_hoverCtrl = -1;
    m_activeSliderCtrl = -1;
    m_activeTextCtrl = -1;
    m_textBuffer.clear();
    if (GetCapture() == m_hwnd) ReleaseCapture();
    if (!m_visible) {
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        if (GetMonitorInfoW(MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTOPRIMARY), &monitor)) {
            const int workW = monitor.rcWork.right - monitor.rcWork.left;
            const int workH = monitor.rcWork.bottom - monitor.rcWork.top;
            const float scale = std::min({m_dpiScale, workW / (m_panelW + m_shadowPad * 2.0f),
                                          workH / (m_panelH + m_shadowPad * 2.0f)});
            m_dpiScale = std::max(1.0f, scale);
        }
    }

    BuildLayout();
    m_glass.ConfigureCard(m_panelW, m_panelH, m_shadowPad, 10.0f, m_dpiScale, m_theme, 36.0f,
                          m_theme.dark ? 0.72f : 0.82f);

    RefreshTextFormats();
    RedrawContent();

    if (!m_visible) {
        CenterOnCurrentMonitor();
    } else {
        SetWindowPos(m_hwnd, HWND_NOTOPMOST, 0, 0, m_glass.WindowWidthPx(), m_glass.WindowHeightPx(),
                     SWP_NOMOVE | SWP_SHOWWINDOW);
    }
    SetForegroundWindow(m_hwnd);
    m_visible = true;
}

void SettingsWindow::RefreshTextFormats() {
    const auto makeFormat = [&](float size, DWRITE_FONT_WEIGHT weight,
                                DWRITE_TEXT_ALIGNMENT align, bool ellipsis = true) {
        winrt::com_ptr<IDWriteTextFormat> fmt;
        fmt = m_glass.CreateTextFormat(size, weight, align, ellipsis);
        return fmt;
    };
    m_pageTitleFmt = makeFormat(25.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING);
    m_pageSubtitleFmt = makeFormat(12.0f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING);
    m_sectionFmt = makeFormat(12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING);
    m_labelFmt = makeFormat(12.5f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING);
    m_valueFmt = makeFormat(11.5f, DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_TEXT_ALIGNMENT_TRAILING, false);
    m_centerFmt = makeFormat(11.5f, DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_TEXT_ALIGNMENT_CENTER);
    m_tabFmt = makeFormat(12.5f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING);
    m_captionFmt = makeFormat(11.0f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING);
}

void SettingsWindow::Minimize() {
    if (!m_hwnd || !m_visible) return;
    if (m_callbacks.onMinimizeSettings) {
        m_callbacks.onMinimizeSettings(m_hwnd);
    } else {
        ShowWindow(m_hwnd, SW_MINIMIZE);
    }
}

void SettingsWindow::Hide() {
    if (!m_visible) return;
    if (m_activeTextCtrl >= 0) CommitTextInput();
    m_visible = false;
    m_activeSliderCtrl = -1;
    if (GetCapture() == m_hwnd) ReleaseCapture();
    ShowWindow(m_hwnd, SW_HIDE);
    m_glass.ReleaseSurfaces();
}

void SettingsWindow::ApplyTheme(const Theme& theme) {
    m_theme = theme;
    if (!m_visible || !m_hwnd || IsIconic(m_hwnd)) return;
    m_glass.ApplyTheme(theme, theme.dark ? 0.72f : 0.82f);
    RedrawContent();
}

void SettingsWindow::SyncConfig(const DockConfig& config) {
    m_config = config;
    m_trayPreviewIcon = m_config.trayEntryCustomIcon.empty()
                            ? IconBitmap{}
                            : IconExtractor::ExtractFileImage(m_config.trayEntryCustomIcon, 96);
    m_autoStart = AutoStart::IsEnabled();
    if (m_visible && !IsIconic(m_hwnd)) {
        BuildLayout();
        RedrawContent();
    }
}

void SettingsWindow::OpenLaunchpad() {
    if (m_callbacks.onOpenLaunchpad) m_callbacks.onOpenLaunchpad();
}

void SettingsWindow::OpenSpotlight() {
    if (m_callbacks.onOpenSpotlight) m_callbacks.onOpenSpotlight();
}

void SettingsWindow::OpenMissionControl() {
    if (m_callbacks.onOpenMissionControl) m_callbacks.onOpenMissionControl();
}

float SettingsWindow::GetSliderValue(int id) const {
    switch (id) {
        case kCtrlIconSize: return m_config.iconSize;
        case kCtrlMagnification: return m_config.magnification;
        case kCtrlCornerRadius: return m_config.cornerRadius;
        case kCtrlBlurRadius: return m_config.blurRadius;
        case kCtrlGlassOpacity: return m_config.glassOpacity;
        case kCtrlStageMaxGroups: return static_cast<float>(m_config.stageManagerMaxGroups);
        case kCtrlMenuBarWidth: return m_config.menuBarWidthPercent;
        case kCtrlMenuBarHeight: return m_config.menuBarHeightDip;
        case kCtrlVolumeStep: return m_config.menuBarVolumeStep;
        case kCtrlTrayIconSize: return m_config.trayIconSize;
        case kCtrlTrayIconCorner: return m_config.trayIconCorner;
        case kCtrlTrayCustomScale: return m_config.trayCustomScale;
        case kCtrlTrayCustomCorner: return m_config.trayCustomCorner;
        default: return 0.0f;
    }
}

void SettingsWindow::SetSliderValue(int id, float value, bool persist) {
    switch (id) {
        case kCtrlIconSize: m_config.iconSize = value; break;
        case kCtrlMagnification: m_config.magnification = value; break;
        case kCtrlCornerRadius: m_config.cornerRadius = value; break;
        case kCtrlBlurRadius: m_config.blurRadius = value; break;
        case kCtrlGlassOpacity: m_config.glassOpacity = value; break;
        case kCtrlMenuBarWidth: m_config.menuBarWidthPercent = value; break;
        case kCtrlMenuBarHeight: m_config.menuBarHeightDip = value; break;
        case kCtrlVolumeStep: m_config.menuBarVolumeStep = value; break;
        case kCtrlTrayIconSize: m_config.trayIconSize = value; break;
        case kCtrlTrayIconCorner: m_config.trayIconCorner = value; break;
        case kCtrlTrayCustomScale: m_config.trayCustomScale = value; break;
        case kCtrlTrayCustomCorner: m_config.trayCustomCorner = value; break;
        case kCtrlStageMaxGroups:
            m_config.stageManagerMaxGroups = static_cast<int>(std::lround(value));
            break;
        default: return;
    }
    if (m_callbacks.onConfigChanged) m_callbacks.onConfigChanged(m_config, persist);
}

std::wstring SettingsWindow::FormatSliderValue(int id, float value) const {
    wchar_t buf[32]{};
    switch (id) {
        case kCtrlIconSize:
        case kCtrlCornerRadius:
        case kCtrlBlurRadius:
        case kCtrlMenuBarHeight:
        case kCtrlTrayIconSize:
        case kCtrlTrayIconCorner:
        case kCtrlTrayCustomCorner:
            swprintf_s(buf, L"%.0f px", value);
            break;
        case kCtrlMagnification:
        case kCtrlTrayCustomScale:
            swprintf_s(buf, L"%.2f×", value);
            break;
        case kCtrlGlassOpacity:
        case kCtrlMenuBarWidth:
            swprintf_s(buf, L"%.0f%%", value * (id == kCtrlGlassOpacity ? 100.0f : 1.0f));
            break;
        case kCtrlVolumeStep:
            swprintf_s(buf, L"%.0f%%", value * 100.0f);
            break;
        case kCtrlStageMaxGroups:
            swprintf_s(buf, L"%.0f 组", value);
            break;
        default:
            break;
    }
    return buf;
}

bool SettingsWindow::IsWidgetTypeActive(const std::wstring& type) const {
    for (const auto& widget : m_config.widgets) {
        if (widget.type == type && widget.enabled) return true;
    }
    return false;
}

void SettingsWindow::ToggleWidgetType(const std::wstring& type) {
    for (auto& widget : m_config.widgets) {
        if (widget.type == type) {
            widget.enabled = !widget.enabled;
            if (widget.enabled) m_config.desktopWidgetsEnabled = true;
            return;
        }
    }
    WidgetConfig widget;
    widget.id = type + L"_1";
    widget.type = type;
    widget.x = 36.0f + static_cast<float>(m_config.widgets.size() % 3) * 268.0f;
    widget.y = 56.0f + static_cast<float>(m_config.widgets.size() / 3) * 172.0f;
    widget.enabled = true;
    m_config.widgets.push_back(std::move(widget));
    m_config.desktopWidgetsEnabled = true;
}

bool SettingsWindow::GetToggleValue(int id) const {
    switch (id) {
        case kCtrlFollowMonitor: return m_config.followMouseMonitor;
        case kCtrlSmartHide: return m_config.smartHide;
        case kCtrlHideFullscreen: return m_config.hideOnFullscreen;
        case kCtrlShowUnpinned: return m_config.showRunningUnpinned;
        case kCtrlShowDownloads: return m_config.showDownloadsStack;
        case kCtrlShowRecycle: return m_config.showRecycleBin;
        case kCtrlWindowPreview: return m_config.enableWindowPreview;
        case kCtrlMinimizeAnim: return m_config.enableMinimizeAnim;
        case kCtrlBounce: return m_config.enableBounce;
        case kCtrlTooltip: return m_config.enableTooltip;
        case kCtrlUseMacIcons: return m_config.useMacSystemIcons;
        case kCtrlUseWhiteSurIcons: return m_config.useWhiteSurIcons;
        case kCtrlUseCustomColor: return m_config.useCustomColor;
        case kCtrlStageEnabled: return m_config.stageManagerEnabled;
        case kCtrlStageAutoHide: return m_config.stageManagerAutoHide;
        case kCtrlReplaceAltTab: return m_config.replaceAltTabWithStage;
        case kCtrlIslandEnabled: return m_config.dynamicIslandEnabled;
        case kCtrlIslandNotifs: return m_config.islandNotifications;
        case kCtrlSuppressNativeToast: return m_config.suppressNativeToast;
        case kCtrlMenuBarEnabled: return m_config.menuBarEnabled;
        case kCtrlMenuBarReserve: return m_config.menuBarReserveTop;
        case kCtrlMenuBarSinglePinned: return m_config.menuBarSinglePinned;
        case kCtrlMenuBarAutoHide: return m_config.menuBarAutoHide;
        case kCtrlMenuBarSmartHide: return m_config.menuBarSmartHide;
        case kCtrlNotifBanners: return m_config.showNotificationBanners;
        case kCtrlShowLaunchpad: return m_config.showLaunchpadIcon;
        case kCtrlShowDockMusic: return m_config.showDockMusic;
        case kCtrlShowDockTray: return m_config.showDockTray;
        case kCtrlShowDockPower: return m_config.showDockPower;
        case kCtrlWidgetsEnabled: return m_config.desktopWidgetsEnabled;
        case kCtrlWidgetClock: return IsWidgetTypeActive(L"clock");
        case kCtrlWidgetWeather: return IsWidgetTypeActive(L"weather");
        case kCtrlWidgetCalendar: return IsWidgetTypeActive(L"calendar");
        case kCtrlWidgetSysmon: return IsWidgetTypeActive(L"sysmon");
        case kCtrlWidgetNote: return IsWidgetTypeActive(L"note");
        case kCtrlWidgetBattery: return IsWidgetTypeActive(L"battery");
        case kCtrlWidgetMusic: return IsWidgetTypeActive(L"music");
        case kCtrlWidgetPomodoro: return IsWidgetTypeActive(L"pomodoro");
        case kCtrlGlobalHotkeys: return m_config.enableGlobalHotkeys;
        case kCtrlHotCorners: return m_config.enableHotCorners;
        case kCtrlThemeSchedule: return m_config.themeScheduleEnabled;
        case kCtrlAutoStart: return m_autoStart;
        default: return false;
    }
}

void SettingsWindow::ToggleItem(int id) {
    if (id == kCtrlAutoStart) {
        const bool next = !m_autoStart;
        if (AutoStart::SetEnabled(next)) m_autoStart = next;
        RedrawContent();
        return;
    }

    bool changed = true;
    switch (id) {
        case kCtrlFollowMonitor: m_config.followMouseMonitor = !m_config.followMouseMonitor; break;
        case kCtrlSmartHide: m_config.smartHide = !m_config.smartHide; break;
        case kCtrlHideFullscreen: m_config.hideOnFullscreen = !m_config.hideOnFullscreen; break;
        case kCtrlShowUnpinned: m_config.showRunningUnpinned = !m_config.showRunningUnpinned; break;
        case kCtrlShowDownloads: m_config.showDownloadsStack = !m_config.showDownloadsStack; break;
        case kCtrlShowRecycle: m_config.showRecycleBin = !m_config.showRecycleBin; break;
        case kCtrlBounce: m_config.enableBounce = !m_config.enableBounce; break;
        case kCtrlTooltip: m_config.enableTooltip = !m_config.enableTooltip; break;
        case kCtrlUseMacIcons: m_config.useMacSystemIcons = !m_config.useMacSystemIcons; break;
        case kCtrlUseWhiteSurIcons: m_config.useWhiteSurIcons = !m_config.useWhiteSurIcons; break;
        case kCtrlUseCustomColor: m_config.useCustomColor = !m_config.useCustomColor; break;
        case kCtrlIslandEnabled: m_config.dynamicIslandEnabled = !m_config.dynamicIslandEnabled; break;
        case kCtrlIslandNotifs: m_config.islandNotifications = !m_config.islandNotifications; break;
        case kCtrlSuppressNativeToast: m_config.suppressNativeToast = !m_config.suppressNativeToast; break;
        case kCtrlMenuBarEnabled: m_config.menuBarEnabled = !m_config.menuBarEnabled; break;
        case kCtrlMenuBarReserve: m_config.menuBarReserveTop = !m_config.menuBarReserveTop; break;
        case kCtrlMenuBarSinglePinned: m_config.menuBarSinglePinned = !m_config.menuBarSinglePinned; break;
        case kCtrlMenuBarAutoHide: m_config.menuBarAutoHide = !m_config.menuBarAutoHide; break;
        case kCtrlMenuBarSmartHide: m_config.menuBarSmartHide = !m_config.menuBarSmartHide; break;
        case kCtrlNotifBanners: m_config.showNotificationBanners = !m_config.showNotificationBanners; break;
        case kCtrlShowDockMusic: m_config.showDockMusic = !m_config.showDockMusic; break;
        case kCtrlShowDockTray: m_config.showDockTray = !m_config.showDockTray; break;
        case kCtrlShowDockPower: m_config.showDockPower = !m_config.showDockPower; break;
        case kCtrlGlobalHotkeys: m_config.enableGlobalHotkeys = !m_config.enableGlobalHotkeys; break;
        case kCtrlHotCorners: m_config.enableHotCorners = !m_config.enableHotCorners; break;
        case kCtrlThemeSchedule: m_config.themeScheduleEnabled = !m_config.themeScheduleEnabled; break;
        case kCtrlWindowPreview: m_config.enableWindowPreview = !m_config.enableWindowPreview; break;
        case kCtrlMinimizeAnim: m_config.enableMinimizeAnim = !m_config.enableMinimizeAnim; break;
        case kCtrlStageEnabled: m_config.stageManagerEnabled = !m_config.stageManagerEnabled; break;
        case kCtrlStageAutoHide: m_config.stageManagerAutoHide = !m_config.stageManagerAutoHide; break;
        case kCtrlReplaceAltTab: m_config.replaceAltTabWithStage = !m_config.replaceAltTabWithStage; break;
        case kCtrlShowLaunchpad: m_config.showLaunchpadIcon = !m_config.showLaunchpadIcon; break;
        case kCtrlWidgetsEnabled:
            m_config.desktopWidgetsEnabled = !m_config.desktopWidgetsEnabled;
            break;
        case kCtrlWidgetClock:
        case kCtrlWidgetWeather:
        case kCtrlWidgetCalendar:
        case kCtrlWidgetSysmon:
        case kCtrlWidgetNote:
        case kCtrlWidgetBattery:
        case kCtrlWidgetMusic:
        case kCtrlWidgetPomodoro: {
            static const wchar_t* kTypes[] = {
                L"clock", L"weather", L"calendar", L"sysmon",
                L"note", L"battery", L"music", L"pomodoro",
            };
            ToggleWidgetType(kTypes[id - kCtrlWidgetClock]);
            if (m_callbacks.onConfigChanged) m_callbacks.onConfigChanged(m_config, true);
            changed = false;
            break;
        }
        default:
            return;
    }
    if (changed && m_callbacks.onConfigChanged) m_callbacks.onConfigChanged(m_config, true);
    RedrawContent();
}

int SettingsWindow::GetSegmentSelected(int id) const {
    if (id == kCtrlThemeMode) {
        if (m_config.themeMode == L"light") return 1;
        if (m_config.themeMode == L"dark") return 2;
        return 0;
    }
    if (id == kCtrlDockTheme) {
        if (m_config.dockTheme == L"acrylic") return 1;
        if (m_config.dockTheme == L"solid") return 2;
        return 0;
    }
    if (id == kCtrlIndicatorStyle) {
        if (m_config.indicatorStyle == L"pill") return 1;
        if (m_config.indicatorStyle == L"none") return 2;
        return 0;
    }
    if (id == kCtrlIslandStyle) return m_config.islandStyle == L"notch" ? 1 : 0;
    if (id == kCtrlDockPosition) {
        if (m_config.dockPosition == L"left") return 1;
        if (m_config.dockPosition == L"right") return 2;
        return 0;
    }
    if (id == kCtrlTaskbarMode) {
        if (m_config.taskbarMode == L"appbar") return 1;
        if (m_config.taskbarMode == L"hide") return 2;
        return 0;
    }
    if (id == kCtrlStageShortcut) {
        if (m_config.stageSwitcherHotkey == L"ctrl+alt+tab") return 1;
        if (m_config.stageSwitcherHotkey == L"alt+q") return 2;
        if (m_config.stageSwitcherHotkey == L"ctrl+alt+s") return 3;
        return 0;
    }
    if (id == kCtrlWeatherCity) {
        if (m_config.weatherCity == L"Beijing") return 1;
        if (m_config.weatherCity == L"Shanghai") return 2;
        if (m_config.weatherCity == L"Shenzhen") return 3;
        if (m_config.weatherCity == L"Guangzhou") return 4;
        return m_config.weatherCity.empty() ? 0 : -1;
    }
    if (id == kCtrlLaunchpadShortcut) {
        if (m_config.launchpadHotkey == L"ctrl+alt+l") return 1;
        if (m_config.launchpadHotkey == L"alt+a") return 2;
        if (m_config.launchpadHotkey == L"ctrl+shift+space") return 3;
        if (m_config.launchpadHotkey == L"f4") return 4;
        return 0;
    }
    if (id == kCtrlSpotlightShortcut) {
        if (m_config.spotlightHotkey == L"ctrl+alt+f") return 1;
        if (m_config.spotlightHotkey == L"alt+s") return 2;
        return 0;
    }
    return 0;
}

void SettingsWindow::SelectSegment(int id, int segIndex) {
    bool changed = true;
    if (id == kCtrlThemeMode) {
        static const wchar_t* kModes[] = {L"auto", L"light", L"dark"};
        m_config.themeMode = kModes[std::clamp(segIndex, 0, 2)];
    } else if (id == kCtrlDockTheme) {
        static const wchar_t* kThemes[] = {L"mica", L"acrylic", L"solid"};
        m_config.dockTheme = kThemes[std::clamp(segIndex, 0, 2)];
    } else if (id == kCtrlIndicatorStyle) {
        static const wchar_t* kIndicators[] = {L"dot", L"pill", L"none"};
        m_config.indicatorStyle = kIndicators[std::clamp(segIndex, 0, 2)];
    } else if (id == kCtrlIslandStyle) {
        m_config.islandStyle = segIndex == 1 ? L"notch" : L"capsule";
    } else if (id == kCtrlDockPosition) {
        m_config.dockPosition = segIndex == 1 ? L"left" : (segIndex == 2 ? L"right" : L"bottom");
    } else if (id == kCtrlTaskbarMode) {
        m_config.taskbarMode = segIndex == 1 ? L"appbar" : (segIndex == 2 ? L"hide" : L"keep");
    } else if (id == kCtrlWeatherCity) {
        static const wchar_t* kCities[] = {L"", L"Beijing", L"Shanghai", L"Shenzhen", L"Guangzhou"};
        m_config.weatherCity = kCities[std::clamp(segIndex, 0, 4)];
    } else if (id == kCtrlLaunchpadShortcut) {
        static const wchar_t* kKeys[] = {L"alt+space", L"ctrl+alt+l", L"alt+a", L"ctrl+shift+space", L"f4"};
        m_config.launchpadHotkey = kKeys[std::clamp(segIndex, 0, 4)];
    } else if (id == kCtrlSpotlightShortcut) {
        static const wchar_t* kKeys[] = {L"alt+q", L"ctrl+alt+f", L"alt+s"};
        m_config.spotlightHotkey = kKeys[std::clamp(segIndex, 0, 2)];
    } else if (id == kCtrlStageShortcut) {
        static const wchar_t* kKeys[] = {L"alt+tab", L"ctrl+alt+tab", L"alt+q", L"ctrl+alt+s"};
        m_config.stageSwitcherHotkey = kKeys[std::clamp(segIndex, 0, 3)];
    } else {
        changed = false;
    }
    if (changed && m_callbacks.onConfigChanged) m_callbacks.onConfigChanged(m_config, true);
    if (changed && id == kCtrlWeatherCity && m_callbacks.onRefreshWeather) {
        m_callbacks.onRefreshWeather();
    }
    RedrawContent();
}

void SettingsWindow::UpdateSliderFromDipX(int controlIdx, float dipX, bool persist) {
    if (controlIdx < 0 || static_cast<size_t>(controlIdx) >= m_controls.size()) return;
    const auto& control = m_controls[controlIdx];
    const float ratio = mathx::Clamp(
        (dipX - control.interactiveRect.x) / std::max(1.0f, control.interactiveRect.w), 0.0f, 1.0f);
    float value = control.minVal + ratio * (control.maxVal - control.minVal);
    if (control.step > 0.0f) value = std::round(value / control.step) * control.step;
    value = mathx::Clamp(value, control.minVal, control.maxVal);
    SetSliderValue(control.id, value, persist);
    RedrawContent();
}

std::wstring SettingsWindow::GetTextValue(int id) const {
    if (id == kCtrlCityInput) return CityDisplayName(m_config.weatherCity);
    if (id == kCtrlThemeLightTime) return FormatClockMinutes(m_config.themeLightMinutes);
    if (id == kCtrlThemeDarkTime) return FormatClockMinutes(m_config.themeDarkMinutes);
    return {};
}

void SettingsWindow::SetTextValue(int id, const std::wstring& value) {
    if (id == kCtrlThemeLightTime || id == kCtrlThemeDarkTime) {
        int minutes = 0;
        if (!ParseClockMinutes(value, minutes)) return;
        if (id == kCtrlThemeLightTime) m_config.themeLightMinutes = minutes;
        else m_config.themeDarkMinutes = minutes;
        if (m_callbacks.onConfigChanged) m_callbacks.onConfigChanged(m_config, true);
        if (m_activeTextCtrl < 0) RedrawContent();
        return;
    }
    if (id != kCtrlCityInput) return;
    size_t begin = 0;
    while (begin < value.size() && iswspace(value[begin])) ++begin;
    size_t end = value.size();
    while (end > begin && iswspace(value[end - 1])) --end;
    const std::wstring trimmed = value.substr(begin, end - begin);
    if (trimmed.empty() || trimmed == L"自动定位") {
        SelectSegment(kCtrlWeatherCity, 0);
        return;
    }
    if (trimmed == L"北京") {
        SelectSegment(kCtrlWeatherCity, 1);
    } else if (trimmed == L"上海") {
        SelectSegment(kCtrlWeatherCity, 2);
    } else if (trimmed == L"深圳") {
        SelectSegment(kCtrlWeatherCity, 3);
    } else if (trimmed == L"广州") {
        SelectSegment(kCtrlWeatherCity, 4);
    } else {
        m_config.weatherCity = trimmed;
        if (m_callbacks.onConfigChanged) m_callbacks.onConfigChanged(m_config, true);
        if (m_callbacks.onRefreshWeather) m_callbacks.onRefreshWeather();
        RedrawContent();
    }
}

void SettingsWindow::CommitTextInput() {
    if (m_activeTextCtrl < 0) return;
    const int id = m_controls[static_cast<size_t>(m_activeTextCtrl)].id;
    m_activeTextCtrl = -1;
    SetTextValue(id, m_textBuffer);
    m_textBuffer.clear();
    RedrawContent();
}

int SettingsWindow::HitTestControl(float dipX, float dipY) const {
    const float lx = dipX - m_shadowPad;
    const float ly = dipY - m_shadowPad;
    if (lx < 0.0f || ly < 0.0f || lx > m_panelW || ly > m_panelH) return -1;

    for (size_t i = 0; i < m_controls.size(); ++i) {
        const auto& control = m_controls[i];
        const float testY = control.fixedSidebar ? ly : ly + m_scrollDip;
        if (!control.fixedSidebar && (ly < 8.0f || ly > m_panelH - 8.0f)) continue;
        const RectF& hitRect = control.kind == ControlKind::Toggle ? control.rect : control.interactiveRect;
        if (hitRect.Contains(lx, testY)) return static_cast<int>(i);
    }
    return -1;
}

void SettingsWindow::RedrawContent() {
    const float s = m_dpiScale;
    const float wPx = m_glass.CardWidthPx();
    const float hPx = m_glass.CardHeightPx();
    const float line = std::max(1.0f, std::round(s));
    const float sidePx = m_sidebarW * s;
    const float titleX = m_sidebarW + 38.0f;

    static const PageInfo kPages[kPageCount] = {
        {L"外观", L"主题、颜色、透明度、磨砂、图标主题与灵动岛"},
        {L"程序坞", L"设置程序坞的外观、位置、行为与内置模块"},
        {L"状态栏", L"设置顶部状态栏、后台图标与托盘入口"},
        {L"通知", L"管理通知接管、横幅与系统入口"},
        {L"窗口与台前调度", L"配置窗口动画与台前调度"},
        {L"桌面小组件", L"选择要在桌面上显示的小组件和天气位置"},
        {L"启动台与快捷键", L"设置启动台、聚焦搜索和全局快捷键"},
    };
    const PageInfo& page = kPages[std::clamp(m_activeTab, 0, kPageCount - 1)];

    m_glass.DrawForeground([&](ID2D1DeviceContext* ctx) {
        ctx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

        winrt::com_ptr<ID2D1SolidColorBrush> windowBg, captionBg, sideBg, cardBg, border, text,
            secondary, tertiary, accent, accentHover, onAccent, controlBg, controlHover,
            track, white, red, shadow;
        const bool dark = m_theme.dark;
        const D2D1_COLOR_F base = dark ? Color(32, 32, 32) : Color(243, 243, 243);
        const D2D1_COLOR_F layer = dark ? Color(45, 45, 45) : Color(255, 255, 255);
        const D2D1_COLOR_F controlColor = dark ? Color(58, 58, 58) : Color(251, 251, 251);
        const D2D1_COLOR_F hover = dark ? Color(68, 68, 68) : Color(246, 246, 246);
        const D2D1_COLOR_F stroke = dark ? Color(255, 255, 255, 0.075f) : Color(0, 0, 0, 0.065f);
        const D2D1_COLOR_F label = dark ? Color(255, 255, 255, 0.94f) : Color(28, 28, 28, 0.94f);
        const D2D1_COLOR_F muted = dark ? Color(255, 255, 255, 0.61f) : Color(0, 0, 0, 0.61f);
        const D2D1_COLOR_F faint = dark ? Color(255, 255, 255, 0.35f) : Color(0, 0, 0, 0.35f);
        const D2D1_COLOR_F accentColor = Color(0, 120, 215);
        ctx->CreateSolidColorBrush(base, windowBg.put());
        ctx->CreateSolidColorBrush(dark ? Color(30, 30, 30, 0.97f) : Color(250, 250, 250, 0.97f),
                                   captionBg.put());
        ctx->CreateSolidColorBrush(dark ? Color(38, 38, 38, 0.93f) : Color(238, 238, 238, 0.94f),
                                   sideBg.put());
        ctx->CreateSolidColorBrush(layer, cardBg.put());
        ctx->CreateSolidColorBrush(stroke, border.put());
        ctx->CreateSolidColorBrush(label, text.put());
        ctx->CreateSolidColorBrush(muted, secondary.put());
        ctx->CreateSolidColorBrush(faint, tertiary.put());
        ctx->CreateSolidColorBrush(accentColor, accent.put());
        ctx->CreateSolidColorBrush(Color(20, 134, 229), accentHover.put());
        ctx->CreateSolidColorBrush(Color(255, 255, 255), onAccent.put());
        ctx->CreateSolidColorBrush(controlColor, controlBg.put());
        ctx->CreateSolidColorBrush(hover, controlHover.put());
        ctx->CreateSolidColorBrush(dark ? Color(255, 255, 255, 0.12f) : Color(0, 0, 0, 0.10f), track.put());
        ctx->CreateSolidColorBrush(Color(255, 255, 255), white.put());
        ctx->CreateSolidColorBrush(Color(197, 15, 31), red.put());
        ctx->CreateSolidColorBrush(Color(0, 0, 0, dark ? 0.16f : 0.07f), shadow.put());

        ctx->FillRectangle(D2D1::RectF(0, 0, wPx, hPx), windowBg.get());
        ctx->FillRectangle(D2D1::RectF(0, 0, sidePx, hPx), sideBg.get());
        ctx->FillRectangle(D2D1::RectF(sidePx, 0, wPx, 48.0f * s), captionBg.get());
        ctx->DrawLine(D2D1::Point2F(sidePx, 0), D2D1::Point2F(sidePx, hPx), border.get(), line);
        ctx->DrawLine(D2D1::Point2F(0, 48.0f * s), D2D1::Point2F(wPx, 48.0f * s), border.get(), line);
        ctx->DrawLine(D2D1::Point2F(sidePx, 133.0f * s), D2D1::Point2F(wPx, 133.0f * s),
                      border.get(), line);

        if (m_captionFmt) {
            ctx->DrawTextW(L"WIN DOCK", 8, m_captionFmt.get(),
                           D2D1::RectF(24.0f * s, 0, sidePx, 48.0f * s), secondary.get());
        }
        if (m_pageTitleFmt) {
            ctx->DrawTextW(page.title, static_cast<UINT32>(wcslen(page.title)), m_pageTitleFmt.get(),
                           D2D1::RectF(titleX * s, 55.0f * s, (m_panelW - 38.0f) * s, 94.0f * s), text.get());
        }
        if (m_pageSubtitleFmt) {
            ctx->DrawTextW(page.subtitle, static_cast<UINT32>(wcslen(page.subtitle)), m_pageSubtitleFmt.get(),
                           D2D1::RectF(titleX * s, 98.0f * s, (m_panelW - 38.0f) * s, 125.0f * s), secondary.get());
        }

        for (size_t i = 0; i < m_controls.size(); ++i) {
            const auto& control = m_controls[i];
            if (!control.fixedSidebar) continue;
            const bool hovered = static_cast<int>(i) == m_hoverCtrl;
            if (control.kind == ControlKind::TrafficBtn) {
                const D2D1_RECT_F br = D2D1::RectF(control.rect.x * s, control.rect.y * s,
                                                   (control.rect.x + control.rect.w) * s,
                                                   (control.rect.y + control.rect.h) * s);
                ID2D1Brush* fill = hovered ? controlHover.get() : controlBg.get();
                if (hovered && control.id == kCtrlClose) fill = red.get();
                FillRounded(ctx, br, 4.0f * s, fill);
                const float cx = (br.left + br.right) * 0.5f;
                const float cy = (br.top + br.bottom) * 0.5f;
                const float d = 4.0f * s;
                ID2D1Brush* glyph = hovered && control.id == kCtrlClose ? onAccent.get() : text.get();
                if (control.id == kCtrlMinimize) {
                    ctx->DrawLine(D2D1::Point2F(cx - d, cy), D2D1::Point2F(cx + d, cy), glyph, 1.1f * s);
                } else if (control.id == kCtrlZoomCenter) {
                    ctx->DrawRectangle(D2D1::RectF(cx - d, cy - d, cx + d, cy + d), glyph, 1.0f * s);
                } else {
                    ctx->DrawLine(D2D1::Point2F(cx - d, cy - d), D2D1::Point2F(cx + d, cy + d), glyph, 1.1f * s);
                    ctx->DrawLine(D2D1::Point2F(cx + d, cy - d), D2D1::Point2F(cx - d, cy + d), glyph, 1.1f * s);
                }
            } else if (control.kind == ControlKind::TabBtn) {
                const bool active = control.id - kCtrlTabBase == m_activeTab;
                const D2D1_RECT_F rr = D2D1::RectF(control.rect.x * s, control.rect.y * s,
                                                   (control.rect.x + control.rect.w) * s,
                                                   (control.rect.y + control.rect.h) * s);
                if (active || hovered) FillRounded(ctx, rr, 5.0f * s, controlHover.get());
                if (active) {
                    ctx->FillRoundedRectangle(
                        D2D1::RoundedRect(D2D1::RectF(control.rect.x * s, control.rect.y * s,
                                                      (control.rect.x + 3.0f) * s,
                                                      (control.rect.y + control.rect.h) * s),
                                          1.5f * s, 1.5f * s),
                        accent.get());
                }
                const float iconX = (control.rect.x + 25.0f) * s;
                const float iconY = (control.rect.y + control.rect.h * 0.5f) * s;
                const float iconSize = 16.0f * s;
                ID2D1Brush* iconBrush = active ? accent.get() : secondary.get();
                switch (control.id - kCtrlTabBase) {
                    case 0:
                        ctx->DrawRoundedRectangle(D2D1::RoundedRect(
                            D2D1::RectF(iconX - iconSize * 0.55f, iconY - iconSize * 0.36f,
                                        iconX + iconSize * 0.55f, iconY + iconSize * 0.36f),
                            2.5f * s, 2.5f * s), iconBrush, 1.25f * s);
                        for (int dot = -1; dot <= 1; ++dot) {
                            ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(iconX + dot * 5.0f * s, iconY),
                                                           1.25f * s, 1.25f * s), iconBrush);
                        }
                        break;
                    case 1:
                        ctx->FillRoundedRectangle(D2D1::RoundedRect(
                            D2D1::RectF(iconX - iconSize * 0.58f, iconY - iconSize * 0.23f,
                                        iconX + iconSize * 0.58f, iconY + iconSize * 0.23f),
                            iconSize * 0.23f, iconSize * 0.23f), iconBrush);
                        ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(iconX, iconY), 2.1f * s, 2.1f * s),
                                         sideBg.get());
                        break;
                    case 2:
                        ctx->FillRoundedRectangle(D2D1::RoundedRect(
                            D2D1::RectF(iconX - 7.0f * s, iconY - 6.0f * s, iconX + 7.0f * s,
                                        iconY - 3.0f * s),
                            1.2f * s, 1.2f * s), iconBrush);
                        for (int dot = -1; dot <= 1; ++dot) {
                            ctx->FillEllipse(D2D1::Ellipse(
                                D2D1::Point2F(iconX + dot * 4.2f * s, iconY + 2.0f * s),
                                1.3f * s, 1.3f * s), iconBrush);
                        }
                        break;
                    case 3:
                        ctx->DrawLine(D2D1::Point2F(iconX - 6.0f * s, iconY - 5.0f * s),
                                      D2D1::Point2F(iconX - 1.0f * s, iconY), iconBrush, 1.3f * s);
                        ctx->DrawLine(D2D1::Point2F(iconX - 1.0f * s, iconY),
                                      D2D1::Point2F(iconX + 7.0f * s, iconY + 5.0f * s), iconBrush, 1.3f * s);
                        ctx->DrawLine(D2D1::Point2F(iconX - 6.0f * s, iconY + 5.0f * s),
                                      D2D1::Point2F(iconX - 1.0f * s, iconY), iconBrush, 1.3f * s);
                        break;
                    case 4:
                        MacIcons::DrawStageManager(ctx, iconX, iconY, iconSize, iconBrush);
                        break;
                    case 5:
                        for (int row = 0; row < 2; ++row) {
                            for (int col = 0; col < 2; ++col) {
                                ctx->DrawRoundedRectangle(D2D1::RoundedRect(
                                    D2D1::RectF(iconX - 7.0f * s + col * 8.0f * s,
                                                iconY - 7.0f * s + row * 8.0f * s,
                                                iconX - 1.0f * s + col * 8.0f * s,
                                                iconY - 1.0f * s + row * 8.0f * s),
                                    1.5f * s, 1.5f * s), iconBrush, 1.1f * s);
                            }
                        }
                        break;
                    default:
                        MacIcons::DrawSearch(ctx, iconX, iconY, iconSize, iconBrush);
                        break;
                }
                if (m_tabFmt) {
                    ctx->DrawTextW(control.label.c_str(), static_cast<UINT32>(control.label.size()),
                                   m_tabFmt.get(),
                                   D2D1::RectF((control.rect.x + 43.0f) * s, control.rect.y * s,
                                               (control.rect.x + control.rect.w - 8.0f) * s,
                                               (control.rect.y + control.rect.h) * s),
                                   active ? text.get() : secondary.get());
                }
            }
        }

        if (m_captionFmt) {
            ctx->DrawTextW(L"Windows 11 风格", 13, m_captionFmt.get(),
                           D2D1::RectF(24.0f * s, (m_panelH - 40.0f) * s, sidePx,
                                       (m_panelH - 16.0f) * s), tertiary.get());
        }

        const float viewportTop = 144.0f * s;
        const float viewportBottom = hPx;
        const float contentViewportH = m_panelH - 154.0f;
        const float yOff = -m_scrollDip;
        ctx->PushAxisAlignedClip(D2D1::RectF(sidePx + line, viewportTop, wPx - 14.0f * s, viewportBottom),
                                 D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

        for (const auto& rc : m_cardRects) {
            const D2D1_RECT_F card = D2D1::RectF(rc.x * s, (rc.y + yOff) * s,
                                                 (rc.x + rc.w) * s, (rc.y + rc.h + yOff) * s);
            FillRounded(ctx, D2D1::RectF(card.left + 1.5f * s, card.top + 2.0f * s,
                                         card.right + 1.5f * s, card.bottom + 2.0f * s),
                        8.0f * s, shadow.get());
            FillRounded(ctx, card, 8.0f * s, cardBg.get());
            DrawRounded(ctx, card, 8.0f * s, border.get(), line);
        }

        for (const auto& [heading, headingY] : m_sectionHeaders) {
            if (m_sectionFmt) {
                ctx->DrawTextW(heading.c_str(), static_cast<UINT32>(heading.size()), m_sectionFmt.get(),
                               D2D1::RectF(titleX * s, (headingY + yOff) * s,
                                           m_panelW * s - 36.0f * s, (headingY + 24.0f + yOff) * s),
                               text.get());
            }
        }

        for (const auto& info : m_infoLines) {
            if (!m_captionFmt) continue;
            const float left = info.text.rfind(L"当前播放器：", 0) == 0 ? titleX + 124.0f : titleX + 18.0f;
            ctx->DrawTextW(info.text.c_str(), static_cast<UINT32>(info.text.size()), m_captionFmt.get(),
                           D2D1::RectF(left * s, (info.yDip + yOff) * s,
                                       (m_panelW - 36.0f) * s, (info.yDip + 21.0f + yOff) * s),
                           info.dim ? secondary.get() : text.get());
        }

        if (m_trayPreviewRect.w > 0.0f) {
            const RectF& preview = m_trayPreviewRect;
            const D2D1_RECT_F card = D2D1::RectF(preview.x * s, (preview.y + yOff) * s,
                                                 (preview.x + preview.w) * s,
                                                 (preview.y + preview.h + yOff) * s);
            FillRounded(ctx, card, 8.0f * s, controlBg.get());
            DrawRounded(ctx, card, 8.0f * s, border.get(), line);
            const float baseSize = 48.0f * s * m_config.trayCustomScale;
            const float cx = (card.left + card.right) * 0.5f;
            const float cy = (card.top + card.bottom) * 0.5f;
            if (!m_trayPreviewIcon.Empty()) {
                winrt::com_ptr<ID2D1Bitmap1> bitmap;
                const auto& image = m_trayPreviewIcon;
                if (SUCCEEDED(ctx->CreateBitmap(
                        D2D1::SizeU(image.width, image.height), image.bgra.data(),
                        static_cast<UINT32>(image.width) * 4,
                        D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)),
                        bitmap.put())) && bitmap) {
                    const D2D1_RECT_F dst = D2D1::RectF(cx - baseSize * 0.5f, cy - baseSize * 0.5f,
                                                        cx + baseSize * 0.5f, cy + baseSize * 0.5f);
                    const float radius = m_config.trayCustomCorner * s * m_config.trayCustomScale;
                    if (radius > 0.5f) {
                        winrt::com_ptr<ID2D1Factory> factory;
                        ctx->GetFactory(factory.put());
                        winrt::com_ptr<ID2D1RoundedRectangleGeometry> geometry;
                        if (factory && SUCCEEDED(factory->CreateRoundedRectangleGeometry(
                                D2D1::RoundedRect(dst, radius, radius), geometry.put()))) {
                            ctx->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), geometry.get()), nullptr);
                            ctx->DrawBitmap(bitmap.get(), dst, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
                            ctx->PopLayer();
                        }
                    } else {
                        ctx->DrawBitmap(bitmap.get(), dst, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
                    }
                }
            } else {
                MacIcons::DrawTrayGrid(ctx, cx, cy, baseSize, accent.get());
            }
        }

        for (size_t i = 0; i < m_controls.size(); ++i) {
            const auto& control = m_controls[i];
            if (control.fixedSidebar) continue;
            const bool hovered = static_cast<int>(i) == m_hoverCtrl;
            ID2D1Brush* labelBrush = text.get();

            if (control.kind == ControlKind::Slider) {
                const float value = GetSliderValue(control.id);
                const float ratio = mathx::Clamp((value - control.minVal) /
                                                 std::max(0.0001f, control.maxVal - control.minVal), 0.0f, 1.0f);
                if (m_labelFmt) {
                    ctx->DrawTextW(control.label.c_str(), static_cast<UINT32>(control.label.size()),
                                   m_labelFmt.get(),
                                   D2D1::RectF((control.rect.x + 18.0f) * s, (control.rect.y + yOff) * s,
                                               (control.rect.x + control.rect.w - 88.0f) * s,
                                               (control.rect.y + 31.0f + yOff) * s), labelBrush);
                }
                const float tx0 = control.interactiveRect.x * s;
                const float tx1 = (control.interactiveRect.x + control.interactiveRect.w) * s;
                const float ty = (control.interactiveRect.y + 9.0f + yOff) * s;
                const float thickness = 4.0f * s;
                const float knobX = tx0 + (tx1 - tx0) * ratio;
                FillRounded(ctx, D2D1::RectF(tx0, ty - thickness * 0.5f, tx1, ty + thickness * 0.5f),
                            thickness * 0.5f, track.get());
                if (ratio > 0.001f) {
                    FillRounded(ctx, D2D1::RectF(tx0, ty - thickness * 0.5f, knobX, ty + thickness * 0.5f),
                                thickness * 0.5f, accent.get());
                }
                const float radius = (hovered || static_cast<int>(i) == m_activeSliderCtrl ? 8.0f : 7.0f) * s;
                ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, ty), radius, radius), white.get());
                ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, ty), radius, radius),
                                 border.get(), 0.8f * s);
                if (m_valueFmt) {
                    const std::wstring valueText = FormatSliderValue(control.id, value);
                    ctx->DrawTextW(valueText.c_str(), static_cast<UINT32>(valueText.size()), m_valueFmt.get(),
                                   D2D1::RectF(tx1 + 6.0f * s, (control.rect.y + 30.0f + yOff) * s,
                                               (control.rect.x + control.rect.w - 18.0f) * s,
                                               (control.rect.y + 52.0f + yOff) * s),
                                   secondary.get());
                }
            } else if (control.kind == ControlKind::Toggle) {
                const bool on = GetToggleValue(control.id);
                if (m_labelFmt) {
                    ctx->DrawTextW(control.label.c_str(), static_cast<UINT32>(control.label.size()),
                                   m_labelFmt.get(),
                                   D2D1::RectF((control.rect.x + 18.0f) * s, (control.rect.y + yOff) * s,
                                               (control.interactiveRect.x - 12.0f) * s,
                                               (control.rect.y + control.rect.h * 0.55f + yOff) * s),
                                   labelBrush);
                }
                const float sx = control.interactiveRect.x * s;
                const float sy = (control.interactiveRect.y + yOff) * s;
                const float sw = control.interactiveRect.w * s;
                const float sh = control.interactiveRect.h * s;
                ID2D1Brush* fill = on ? (hovered ? accentHover.get() : accent.get())
                                      : (hovered ? controlHover.get() : track.get());
                FillRounded(ctx, D2D1::RectF(sx, sy, sx + sw, sy + sh), sh * 0.5f, fill);
                DrawRounded(ctx, D2D1::RectF(sx, sy, sx + sw, sy + sh), sh * 0.5f,
                            on ? accent.get() : border.get(), line);
                const float pad = 3.0f * s;
                const float knobR = (sh - pad * 2.0f) * 0.5f;
                const float knobX = on ? sx + sw - pad - knobR : sx + pad + knobR;
                ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, sy + sh * 0.5f), knobR, knobR),
                                 white.get());
            } else if (control.kind == ControlKind::Segment) {
                const bool selected = GetSegmentSelected(control.id) == control.segmentIndex;
                const D2D1_RECT_F sr = D2D1::RectF(control.rect.x * s, (control.rect.y + yOff) * s,
                                                   (control.rect.x + control.rect.w) * s,
                                                   (control.rect.y + control.rect.h + yOff) * s);
                ID2D1Brush* fill = selected ? (hovered ? accentHover.get() : accent.get())
                                            : (hovered ? controlHover.get() : controlBg.get());
                FillRounded(ctx, sr, 4.0f * s, fill);
                DrawRounded(ctx, sr, 4.0f * s, selected ? accent.get() : border.get(), line);
                if (m_centerFmt) {
                    ctx->DrawTextW(control.label.c_str(), static_cast<UINT32>(control.label.size()),
                                   m_centerFmt.get(), sr, selected ? onAccent.get() : text.get());
                }
            } else if (control.kind == ControlKind::ActionBtn) {
                const D2D1_RECT_F br = D2D1::RectF(control.rect.x * s, (control.rect.y + yOff) * s,
                                                   (control.rect.x + control.rect.w) * s,
                                                   (control.rect.y + control.rect.h + yOff) * s);
                FillRounded(ctx, br, 4.0f * s, hovered ? controlHover.get() : controlBg.get());
                DrawRounded(ctx, br, 4.0f * s, hovered ? secondary.get() : border.get(), line);
                ctx->FillRectangle(D2D1::RectF(br.left + 1.0f * s, br.top + 1.0f * s,
                                               br.left + 3.0f * s, br.bottom - 1.0f * s),
                                   control.primary ? accent.get() : cardBg.get());
                if (m_centerFmt) {
                    ctx->DrawTextW(control.label.c_str(), static_cast<UINT32>(control.label.size()),
                                   m_centerFmt.get(), br, text.get());
                }
            } else if (control.kind == ControlKind::TextInput) {
                const bool focused = static_cast<int>(i) == m_activeTextCtrl;
                const D2D1_RECT_F ir = D2D1::RectF(control.interactiveRect.x * s,
                                                   (control.interactiveRect.y + yOff) * s,
                                                   (control.interactiveRect.x + control.interactiveRect.w) * s,
                                                   (control.interactiveRect.y + control.interactiveRect.h + yOff) * s);
                FillRounded(ctx, ir, 4.0f * s, controlBg.get());
                DrawRounded(ctx, ir, 4.0f * s, focused ? accent.get() : border.get(), focused ? 1.5f * s : line);
                if (m_labelFmt) {
                    const bool labelAbove = control.interactiveRect.y > control.rect.y + 4.0f;
                    const D2D1_RECT_F labelRect =
                        labelAbove
                            ? D2D1::RectF((control.rect.x + 18.0f) * s, (control.rect.y + yOff) * s,
                                          (control.rect.x + control.rect.w - 18.0f) * s,
                                          (control.interactiveRect.y + yOff - 2.0f) * s)
                            : D2D1::RectF(control.rect.x * s, (control.rect.y + yOff) * s,
                                          control.interactiveRect.x * s,
                                          (control.rect.y + control.rect.h + yOff) * s);
                    ctx->DrawTextW(control.label.c_str(), static_cast<UINT32>(control.label.size()),
                                   m_labelFmt.get(), labelRect, secondary.get());
                }
                const std::wstring shown = focused ? m_textBuffer : GetTextValue(control.id);
                IDWriteTextFormat* format = m_valueFmt.get();
                if (format) {
                    format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                    ctx->DrawTextW(shown.c_str(), static_cast<UINT32>(shown.size()), format,
                                   D2D1::RectF(ir.left + 11.0f * s, ir.top, ir.right - 11.0f * s, ir.bottom),
                                   text.get());
                    format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                }
                if (focused && m_gfx && format && !shown.empty()) {
                    winrt::com_ptr<IDWriteTextLayout> layout;
                    const float maxWidth = ir.right - ir.left - 22.0f * s;
                    if (SUCCEEDED(m_gfx->DWriteFactory()->CreateTextLayout(
                            shown.c_str(), static_cast<UINT32>(shown.size()), format,
                            maxWidth, ir.bottom - ir.top, layout.put())) && layout) {
                        float offsetX = 0.0f;
                        float offsetY = 0.0f;
                        DWRITE_HIT_TEST_METRICS metrics{};
                        if (SUCCEEDED(layout->HitTestTextPosition(static_cast<UINT32>(shown.size()), FALSE,
                                                                  &offsetX, &offsetY, &metrics)) &&
                            offsetX < maxWidth) {
                            const float caretX = ir.left + 11.0f * s + offsetX;
                            ctx->FillRectangle(D2D1::RectF(caretX, ir.top + 8.0f * s,
                                                           caretX + 1.0f * s, ir.bottom - 8.0f * s),
                                               accent.get());
                        }
                    }
                }
            }
        }

        if (m_maxScrollDip > 2.0f) {
            const float trackX = wPx - 10.0f * s;
            const float trackW = 5.0f * s;
            const float trackTop = viewportTop + 8.0f * s;
            const float trackH = viewportBottom - trackTop - 12.0f * s;
            const float thumbRatio = contentViewportH / (contentViewportH + m_maxScrollDip);
            const float thumbH = std::max(40.0f * s, trackH * thumbRatio);
            const float thumbY = trackTop + (trackH - thumbH) *
                                 mathx::Clamp(m_scrollDip / m_maxScrollDip, 0.0f, 1.0f);
            FillRounded(ctx, D2D1::RectF(trackX - 1.0f * s, trackTop, trackX + trackW + 1.0f * s,
                                         trackTop + trackH), trackW * 0.5f, controlBg.get());
            FillRounded(ctx, D2D1::RectF(trackX, thumbY, trackX + trackW, thumbY + thumbH),
                        trackW * 0.5f, tertiary.get());
        }

        ctx->PopAxisAlignedClip();
        LiquidGlass::DrawGlassShell(ctx, D2D1::RectF(0, 0, wPx, hPx), 10.0f * s, m_theme.dark, s);
    });
}

LRESULT CALLBACK SettingsWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SettingsWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<SettingsWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleMessage(hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT SettingsWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_DPICHANGED: {
            CommitTextInput();
            m_dpiScale = static_cast<float>(HIWORD(wParam)) / 96.0f;
            const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(hwnd, HWND_NOTOPMOST, suggested->left, suggested->top,
                         suggested->right - suggested->left, suggested->bottom - suggested->top,
                         SWP_NOACTIVATE);
            if (m_visible) {
                m_glass.ConfigureCard(m_panelW, m_panelH, m_shadowPad, 10.0f, m_dpiScale, m_theme, 36.0f,
                                      m_theme.dark ? 0.72f : 0.82f);
                RefreshTextFormats();
                RedrawContent();
            }
            return 0;
        }
        case WM_SIZE:
            if (wParam == SIZE_MINIMIZED && m_visible) CommitTextInput();
            if (wParam == SIZE_RESTORED && m_visible) RedrawContent();
            break;
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            mmi->ptMinTrackSize.x = static_cast<LONG>((m_panelW + m_shadowPad * 2.0f) * m_dpiScale);
            mmi->ptMinTrackSize.y = static_cast<LONG>((m_panelH + m_shadowPad * 2.0f) * m_dpiScale);
            return 0;
        }
        case WM_NCHITTEST: {
            POINT screenPt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(hwnd, &screenPt);
            const float dipX = static_cast<float>(screenPt.x) / m_dpiScale;
            const float dipY = static_cast<float>(screenPt.y) / m_dpiScale;
            const float lx = dipX - m_shadowPad;
            const float ly = dipY - m_shadowPad;
            if (lx < 0.0f || ly < 0.0f || lx >= m_panelW || ly >= m_panelH) return HTNOWHERE;
            if (HitTestControl(dipX, dipY) >= 0) return HTCLIENT;
            if (ly >= 0.0f && ly <= 48.0f && lx >= m_sidebarW && lx < m_panelW - 128.0f) {
                return HTCAPTION;
            }
            return HTCLIENT;
        }
        case WM_KEYDOWN:
            if (m_activeTextCtrl >= 0) {
                if (wParam == VK_RETURN) {
                    CommitTextInput();
                    SetFocus(hwnd);
                    return 0;
                }
                if (wParam == VK_ESCAPE) {
                    m_activeTextCtrl = -1;
                    m_textBuffer.clear();
                    RedrawContent();
                    return 0;
                }
                if (wParam == VK_BACK && !m_textBuffer.empty()) {
                    m_textBuffer.pop_back();
                    RedrawContent();
                }
                return 0;
            }
            if (wParam == VK_ESCAPE) {
                Hide();
                return 0;
            }
            break;
        case WM_CHAR:
            if (m_activeTextCtrl >= 0) {
                if (wParam >= 0x20 && wParam != 0x7F) {
                    m_textBuffer.push_back(static_cast<wchar_t>(wParam));
                    RedrawContent();
                }
                return 0;
            }
            break;
        case WM_IME_STARTCOMPOSITION:
        case WM_IME_ENDCOMPOSITION:
            return 0;
        case WM_IME_COMPOSITION:
            if (m_activeTextCtrl < 0) return 0;
            if (lParam & GCS_RESULTSTR) {
                m_textBuffer.clear();
                const HIMC imc = ImmGetContext(hwnd);
                if (imc) {
                    const int size = ImmGetCompositionStringW(imc, GCS_RESULTSTR, nullptr, 0);
                    if (size > 0) {
                        std::wstring result(static_cast<size_t>(size) / sizeof(wchar_t), L'\0');
                        ImmGetCompositionStringW(imc, GCS_RESULTSTR, result.data(), size);
                        result.resize(wcsnlen(result.c_str(), result.size()));
                        m_textBuffer = result;
                    }
                    ImmReleaseContext(hwnd, imc);
                }
                RedrawContent();
            }
            return 0;
        case WM_MOUSEWHEEL: {
            if (m_maxScrollDip > 0.5f) {
                const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                m_scrollDip = mathx::Clamp(m_scrollDip - static_cast<float>(delta) * 0.55f,
                                           0.0f, m_maxScrollDip);
                RedrawContent();
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            const float dipX = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale;
            const float dipY = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale;
            if (m_activeSliderCtrl >= 0) {
                UpdateSliderFromDipX(m_activeSliderCtrl, dipX - m_shadowPad, false);
                return 0;
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
            const int hit = HitTestControl(dipX, dipY);
            if (hit != m_hoverCtrl) {
                m_hoverCtrl = hit;
                RedrawContent();
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            if (m_hoverCtrl != -1) {
                m_hoverCtrl = -1;
                RedrawContent();
            }
            return 0;
        case WM_LBUTTONDOWN: {
            const float dipX = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale;
            const float dipY = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale;
            const int hit = HitTestControl(dipX, dipY);
            SetFocus(hwnd);
            if (m_activeTextCtrl >= 0 && hit != m_activeTextCtrl) CommitTextInput();
            if (hit >= 0 && m_controls[static_cast<size_t>(hit)].kind == ControlKind::TextInput) {
                m_activeTextCtrl = hit;
                m_textBuffer = GetTextValue(m_controls[static_cast<size_t>(hit)].id);
                RedrawContent();
                return 0;
            }
            if (hit >= 0 && m_controls[static_cast<size_t>(hit)].kind == ControlKind::Slider) {
                m_activeSliderCtrl = hit;
                SetCapture(hwnd);
                UpdateSliderFromDipX(hit, dipX - m_shadowPad, false);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            const float dipX = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale;
            const float dipY = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale;
            if (m_activeSliderCtrl >= 0) {
                const int sliderIndex = m_activeSliderCtrl;
                m_activeSliderCtrl = -1;
                if (GetCapture() == hwnd) ReleaseCapture();
                UpdateSliderFromDipX(sliderIndex, dipX - m_shadowPad, true);
                return 0;
            }
            const int hit = HitTestControl(dipX, dipY);
            if (hit < 0) return 0;
            const auto& control = m_controls[static_cast<size_t>(hit)];
            if (control.kind == ControlKind::TrafficBtn) {
                if (control.id == kCtrlClose) Hide();
                else if (control.id == kCtrlMinimize) Minimize();
                else if (control.id == kCtrlZoomCenter) CenterOnCurrentMonitor();
            } else if (control.kind == ControlKind::TabBtn) {
                ActivatePage(control.id - kCtrlTabBase);
            } else if (control.kind == ControlKind::Toggle) {
                ToggleItem(control.id);
            } else if (control.kind == ControlKind::Segment) {
                SelectSegment(control.id, control.segmentIndex);
            } else if (control.kind == ControlKind::ActionBtn) {
                switch (control.id) {
                    case kCtrlOpenControlCenter:
                        if (m_callbacks.onOpenControlCenter) m_callbacks.onOpenControlCenter();
                        break;
                    case kCtrlOpenNotifCenter:
                        if (m_callbacks.onOpenNotificationCenter) m_callbacks.onOpenNotificationCenter();
                        break;
                    case kCtrlOpenWifiSettings:
                        Launcher::Launch(L"ms-settings:network-wifi");
                        break;
                    case kCtrlOpenLaunchpad: OpenLaunchpad(); break;
                    case kCtrlOpenSpotlight: OpenSpotlight(); break;
                    case kCtrlOpenMissionControl: OpenMissionControl(); break;
                    case kCtrlOpenConfig:
                        if (m_callbacks.onOpenConfigFile) m_callbacks.onOpenConfigFile();
                        break;
                    case kCtrlRestoreDefaults:
                        if (m_callbacks.onRestoreDefaults) m_callbacks.onRestoreDefaults();
                        break;
                    case kCtrlRestoreTaskbar:
                        if (m_callbacks.onRestoreSystemTaskbar) m_callbacks.onRestoreSystemTaskbar();
                        break;
                    case kCtrlRestoreNativeAltTab:
                        m_config.replaceAltTabWithStage = false;
                        m_config.stageSwitcherHotkey = L"alt+tab";
                        if (m_callbacks.onConfigChanged) m_callbacks.onConfigChanged(m_config, true);
                        RedrawContent();
                        break;
                    case kCtrlResetWidgets:
                        m_config.widgets = DockConfig::DefaultWidgets();
                        m_config.desktopWidgetsEnabled = true;
                        if (m_callbacks.onConfigChanged) m_callbacks.onConfigChanged(m_config, true);
                        BuildLayout();
                        RedrawContent();
                        break;
                    case kCtrlRefreshWeather:
                        if (m_callbacks.onRefreshWeather) m_callbacks.onRefreshWeather();
                        break;
                    case kCtrlAddDockItem:
                        if (m_callbacks.onAddDockItem) m_callbacks.onAddDockItem();
                        break;
                    case kCtrlChooseMusicApp:
                        if (m_callbacks.onChooseMusicApp) m_callbacks.onChooseMusicApp();
                        break;
                    case kCtrlResetMusicApp:
                        if (m_callbacks.onResetMusicApp) m_callbacks.onResetMusicApp();
                        break;
                    case kCtrlAppearanceColor: {
                        COLORREF customColors[16]{};
                        const COLORREF current = RGB(
                            static_cast<BYTE>((m_config.appearanceColor >> 16) & 0xFF),
                            static_cast<BYTE>((m_config.appearanceColor >> 8) & 0xFF),
                            static_cast<BYTE>(m_config.appearanceColor & 0xFF));
                        CHOOSECOLORW cc{};
                        cc.lStructSize = sizeof(cc);
                        cc.hwndOwner = m_hwnd;
                        cc.rgbResult = current;
                        cc.lpCustColors = customColors;
                        cc.Flags = CC_FULLOPEN | CC_RGBINIT;
                        if (ChooseColorW(&cc)) {
                            m_config.appearanceColor =
                                (static_cast<uint32_t>(GetRValue(cc.rgbResult)) << 16) |
                                (static_cast<uint32_t>(GetGValue(cc.rgbResult)) << 8) |
                                static_cast<uint32_t>(GetBValue(cc.rgbResult));
                            m_config.useCustomColor = true;
                            if (m_callbacks.onConfigChanged) m_callbacks.onConfigChanged(m_config, true);
                            RedrawContent();
                        }
                        break;
                    }
                    case kCtrlTrayUploadIcon:
                        if (m_callbacks.onChooseTrayEntryIcon) m_callbacks.onChooseTrayEntryIcon();
                        break;
                    case kCtrlTrayClearIcon:
                        if (m_callbacks.onClearTrayEntryIcon) m_callbacks.onClearTrayEntryIcon();
                        break;
                }
            }
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
