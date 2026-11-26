#include "pch.h"

#include "core/MathUtil.h"
#include "core/StringUtil.h"
#include "render/CompositionHost.h"
#include "render/GraphicsDevice.h"
#include "render/LiquidGlass.h"
#include "shell/Launcher.h"
#include "shell/IconExtractor.h"
#include "shell/SystemControl.h"
#include "ui/ContextMenuWindow.h"
#include "ui/MacIcons.h"
#include "ui/MenuBarWindow.h"

#ifndef DWMWA_USE_HOSTBACKDROPBRUSH
#define DWMWA_USE_HOSTBACKDROPBRUSH 17
#endif

namespace {

constexpr wchar_t kMenuBarClass[] = L"MacDockMenuBar";
constexpr float kBarHeightDip = 28.0f;
constexpr UINT_PTR kTimerClock = 101;
constexpr UINT_PTR kTimerAutoHide = 102;
constexpr UINT kTopAppBarCallbackMsg = WM_APP + 31;
constexpr UINT kMsgWheelAdjust = WM_APP + 40;

std::wstring FormatMacClock() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    static const wchar_t* kDays[] = {L"周日", L"周一", L"周二", L"周三", L"周四", L"周五", L"周六"};
    const wchar_t* day = kDays[std::clamp<int>(st.wDayOfWeek, 0, 6)];
    wchar_t buf[64]{};
    swprintf_s(buf, L"%u月%u日 %s %02u:%02u", st.wMonth, st.wDay, day, st.wHour, st.wMinute);
    return buf;
}

}  // namespace

MenuBarWindow* MenuBarWindow::s_wheelInstance = nullptr;

MenuBarWindow::~MenuBarWindow() {
    Shutdown();
}

void MenuBarWindow::Shutdown() {
    UnregisterTopAppBar();
    UninstallWheelHook();
    m_levelHud.Shutdown();
    if (m_hwnd) {
        KillTimer(m_hwnd, kTimerClock);
        KillTimer(m_hwnd, kTimerAutoHide);
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
}

void MenuBarWindow::Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx,
                               ContextMenuWindow& contextMenu, Callbacks callbacks) {
    m_gfx = &gfx;
    m_contextMenu = &contextMenu;
    m_callbacks = std::move(callbacks);
    m_userProfile = UserProfile::LoadCurrentUser();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpfnWndProc = &MenuBarWindow::WndProc;
    wc.lpszClassName = kMenuBarClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kMenuBarClass, L"MacDockMenuBar", WS_POPUP, 0, 0, 1280, 28, nullptr, nullptr, hInst, this);
    if (!m_hwnd) return;

    const BOOL enableBackdrop = TRUE;
    DwmSetWindowAttribute(m_hwnd, DWMWA_USE_HOSTBACKDROPBRUSH, &enableBackdrop, sizeof(enableBackdrop));
    m_glass.Attach(m_hwnd, host, gfx, true);
    m_host = &host;
    m_levelHud.Initialize(hInst, host, gfx);
}

void MenuBarWindow::Configure(bool enabled, bool reserveTop, HMONITOR monitor, float dpiScale,
                              const Theme& theme, bool trayCollapsed,
                               const std::vector<std::wstring>& pinnedTrayApps, float widthPercent,
                               float heightDip, float trayIconSize, float trayIconCorner,
                               float trayCustomScale, float trayCustomCorner) {
    m_enabled = enabled;
    m_reserveTop = reserveTop;
    m_monitor = monitor ? monitor : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    m_dpiScale = std::max(1.0f, dpiScale);
    m_theme = theme;
    m_trayCollapsed = trayCollapsed;
    m_pinnedTrayApps = pinnedTrayApps;
    m_widthPercent = mathx::Clamp(widthPercent, 40.0f, 100.0f);
    m_heightDip = mathx::Clamp(heightDip, 22.0f, 64.0f);
    m_trayIconSize = mathx::Clamp(trayIconSize, 12.0f, 28.0f);
    m_trayIconCorner = mathx::Clamp(trayIconCorner, 0.0f, 10.0f);
    m_trayCustomScale = mathx::Clamp(trayCustomScale, 0.4f, 2.0f);
    m_trayCustomCorner = mathx::Clamp(trayCustomCorner, 0.0f, 16.0f);

    if (!m_hwnd) return;

    if (!m_enabled) {
        KillTimer(m_hwnd, kTimerClock);
        UninstallWheelHook();
        m_levelHud.Hide();
        UnregisterTopAppBar();
        ShowWindow(m_hwnd, SW_HIDE);
        return;
    }

    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(m_monitor, &mi);
    m_monLeftPx = mi.rcMonitor.left;
    m_monTopPx = mi.rcMonitor.top;
    const int monitorW = std::max(320, static_cast<int>(mi.rcMonitor.right - mi.rcMonitor.left));
    m_widthPx = std::max(320, static_cast<int>(std::lround(monitorW * (m_widthPercent / 100.0f))));
    m_widthPx = std::min(m_widthPx, monitorW);
    m_barLeftPx = m_monLeftPx + (monitorW - m_widthPx) / 2;  // 百分比 <100 时居中
    m_heightPx = std::max(22, static_cast<int>(std::lround(m_heightDip * m_dpiScale)));
    m_widthDip = static_cast<float>(m_widthPx) / m_dpiScale;

    m_glass.ConfigureFullWindow(m_widthPx, m_heightPx, m_dpiScale, m_theme, m_theme.blurSigma,
                                m_theme.tint.a / 255.0f, m_theme.cornerRadius);
    m_boldFmt = m_glass.CreateTextFormat(12.5f, DWRITE_FONT_WEIGHT_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER, true);
    m_regFmt = m_glass.CreateTextFormat(12.5f, DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_TEXT_ALIGNMENT_CENTER, true);
    m_batInsideFmt =
        m_glass.CreateTextFormat(9.2f, DWRITE_FONT_WEIGHT_EXTRA_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER, false);
    m_smallBadgeFmt =
        m_glass.CreateTextFormat(9.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER, false);
    m_iconFmt = nullptr;
    if (m_gfx && m_gfx->DWriteFactory()) {
        m_gfx->DWriteFactory()->CreateTextFormat(
            L"Segoe Fluent Icons", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 15.0f * m_dpiScale, L"", m_iconFmt.put());
        if (m_iconFmt) {
            m_iconFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_iconFmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            m_iconFmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
    }

    SetWindowPos(m_hwnd, HWND_TOPMOST, m_barLeftPx, m_monTopPx, m_widthPx, m_heightPx,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);

    if (m_reserveTop) {
        RegisterTopAppBar();
    } else {
        UnregisterTopAppBar();
    }

    m_bgRefreshCounter = 0;
    RefreshStatus();
    // 需求6修复：ConfigureFullWindow 的 Resize 会清空前景表面；
    // 形态/尺寸切换(如灵动岛 capsule↔notch 触发全量重配)必须无条件重建并重绘，
    // 否则 RefreshStatus 的 changed 判定不命中时顶栏会留下一片空白。
    RebuildLayout();
    Redraw();
    SetTimer(m_hwnd, kTimerClock, 2000, nullptr);
    if (m_autoHide) SetTimer(m_hwnd, kTimerAutoHide, 120, nullptr);
}

void MenuBarWindow::SyncTrayPreferences(bool trayCollapsed, const std::vector<std::wstring>& pinnedTrayApps) {
    m_trayCollapsed = trayCollapsed;
    m_pinnedTrayApps = pinnedTrayApps;
    if (m_enabled) {
        RebuildLayout();
        Redraw();
    }
}

bool MenuBarWindow::IsTrayAppPinned(const std::wstring& pinKey) const {
    if (pinKey.empty()) return false;
    return std::find(m_pinnedTrayApps.begin(), m_pinnedTrayApps.end(), pinKey) != m_pinnedTrayApps.end();
}

void MenuBarWindow::SetTrayCustomIcon(const std::wstring& path) {
    m_trayCustomIcon = path.empty() ? IconBitmap{} : IconExtractor::ExtractFileImage(path, 48);
    if (m_enabled) Redraw();
}

void MenuBarWindow::ApplyVisibility() {
    if (!m_hwnd || !m_enabled) return;
    const bool shouldHide = m_autoHidden || m_occludedHidden;
    // 需求1: 隐藏时注销顶部 AppBar 预留区，释放工作区让最大化窗口真正覆盖顶部；
    //         恢复显示时若需要避让则重新注册。
    if (shouldHide) {
        UninstallWheelHook();
        m_levelHud.Hide();
        if (m_appBarRegistered) UnregisterTopAppBar();
    } else if (m_reserveTop && !m_appBarRegistered) {
        RegisterTopAppBar();
    }
    ShowWindow(m_hwnd, shouldHide ? SW_HIDE : SW_SHOW);
}

void MenuBarWindow::SetVolumeStep(float step) {
    m_volumeStep = mathx::Clamp(step, 0.01f, 0.20f);
}

void MenuBarWindow::InstallWheelHook() {
    if (m_wheelHook || !m_hwnd) return;
    s_wheelInstance = this;
    m_wheelHook = SetWindowsHookExW(WH_MOUSE_LL, &MenuBarWindow::WheelHookProc,
                                    GetModuleHandleW(nullptr), 0);
    if (!m_wheelHook) s_wheelInstance = nullptr;
}

void MenuBarWindow::UninstallWheelHook() {
    if (m_wheelHook) {
        UnhookWindowsHookEx(m_wheelHook);
        m_wheelHook = nullptr;
    }
    if (s_wheelInstance == this) s_wheelInstance = nullptr;
}

// 菜单栏是 WS_EX_NOACTIVATE 窗口，系统不会给它派发 WM_MOUSEWHEEL；指针停留在栏内期间
// 用低级鼠标钩子接管滚轮（离开即卸载），实现与 Windows 原生音量图标一致的滚轮调音。
LRESULT CALLBACK MenuBarWindow::WheelHookProc(int code, WPARAM wParam, LPARAM lParam) {
    MenuBarWindow* self = s_wheelInstance;
    if (code == HC_ACTION && self && wParam == WM_MOUSEWHEEL && self->m_enabled && self->m_hwnd &&
        IsWindowVisible(self->m_hwnd)) {
        const auto* mouse = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        RECT rc{};
        if (GetWindowRect(self->m_hwnd, &rc) && PtInRect(&rc, mouse->pt)) {
            POINT client = mouse->pt;
            ScreenToClient(self->m_hwnd, &client);
            const int hit = self->HitTest(static_cast<float>(client.x) / self->m_dpiScale);
            if (hit >= 0 && static_cast<size_t>(hit) < self->m_items.size()) {
                const BarItemId id = self->m_items[hit].id;
                if (id == BarItemId::Volume || id == BarItemId::Display) {
                    const int steps = static_cast<short>(HIWORD(mouse->mouseData)) > 0 ? 1 : -1;
                    PostMessageW(self->m_hwnd, kMsgWheelAdjust, static_cast<WPARAM>(id),
                                 static_cast<LPARAM>(steps));
                    return 1;
                }
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

void MenuBarWindow::AdjustFromWheel(BarItemId item, int steps) {
    if (item == BarItemId::Volume) {
        float level = m_volumeLevel;
        bool muted = m_volumeMuted;
        if (!SystemAudio::GetVolume(level, muted)) return;
        const float target = mathx::Clamp(level + m_volumeStep * static_cast<float>(steps), 0.0f, 1.0f);
        if (!SystemAudio::SetVolume(target)) return;
        m_volumeLevel = target;
        m_volumeMuted = false;
        ShowLevelHud(item, static_cast<int>(std::lround(target * 100.0f)));
    } else if (item == BarItemId::Display) {
        float brightness = 0.8f;
        if (!SystemControl::QueryHardwareBrightness(m_monitor, brightness)) return;
        const float target = mathx::Clamp(brightness + 0.04f * static_cast<float>(steps), 0.0f, 1.0f);
        if (!SystemControl::SetHardwareBrightness(m_monitor, target)) return;
        ShowLevelHud(item, static_cast<int>(std::lround(target * 100.0f)));
    }
}

void MenuBarWindow::ShowLevelHud(BarItemId item, int percent) {
    if (!m_host || !m_gfx) return;
    float centerX = -1.0f;
    for (const auto& it : m_items) {
        if (it.id == item) {
            centerX = m_barLeftPx + (it.xDip + it.wDip * 0.5f) * m_dpiScale;
            break;
        }
    }
    if (centerX < 0.0f) return;
    m_levelHud.Show(m_theme, m_dpiScale, static_cast<int>(std::lround(centerX)),
                    m_monTopPx + m_heightPx, item == BarItemId::Display, percent);
}

void MenuBarWindow::SetOccludedHide(bool occluded) {
    if (m_occludedHidden == occluded) return;
    m_occludedHidden = occluded;
    ApplyVisibility();
}

void MenuBarWindow::SetAutoHide(bool autoHide) {
    m_autoHide = autoHide;
    if (!m_hwnd) return;
    if (m_autoHide && m_enabled) {
        SetTimer(m_hwnd, kTimerAutoHide, 120, nullptr);
    } else {
        KillTimer(m_hwnd, kTimerAutoHide);
        m_autoHidden = false;
        ApplyVisibility();
    }
}

void MenuBarWindow::ApplyTheme(const Theme& theme) {
    m_theme = theme;
    if (!m_enabled || !m_hwnd) return;
    m_glass.ConfigureFullWindow(m_widthPx, m_heightPx, m_dpiScale, m_theme, m_theme.blurSigma,
                                m_theme.tint.a / 255.0f, m_theme.cornerRadius);
    Redraw();
}

void MenuBarWindow::SetActiveAppName(const std::wstring& appName) {
    const std::wstring next = appName.empty() ? L"此电脑" : appName;
    if (next == m_activeAppName) return;
    m_activeAppName = next;
    if (m_enabled) {
        RebuildLayout();
        Redraw();
    }
}

void MenuBarWindow::RefreshStatus() {
    const std::wstring newClock = FormatMacClock();
    const bool newWifi = SystemAudio::IsNetworkConnected();
    float newVol = m_volumeLevel;
    bool newMuted = m_volumeMuted;
    SystemAudio::GetVolume(newVol, newMuted);
    const BatteryInfo newBat = SystemAudio::QueryBattery();
    const size_t newUnread =
        m_callbacks.getUnreadNotificationCount ? m_callbacks.getUnreadNotificationCount() : 0;

    bool bgChanged = false;
    if (m_bgApps.empty() || (++m_bgRefreshCounter % 4 == 0)) {
        auto freshBg = TrayBridge::EnumerateBackgroundApps(64);
        if (freshBg.size() != m_bgApps.size()) {
            bgChanged = true;
        } else {
            for (size_t i = 0; i < freshBg.size(); ++i) {
                if (freshBg[i].exePath != m_bgApps[i].exePath) {
                    bgChanged = true;
                    break;
                }
            }
        }
        m_bgApps = std::move(freshBg);
    }

    const bool changed = bgChanged || (newClock != m_clockText) || (newWifi != m_wifiConnected) ||
                         (std::fabs(newVol - m_volumeLevel) > 0.02f) || (newMuted != m_volumeMuted) ||
                         (newBat.hasBattery != m_battery.hasBattery) ||
                         (newBat.percent != m_battery.percent) || (newBat.charging != m_battery.charging) ||
                         (newUnread != m_unreadNotifs);

    m_clockText = newClock;
    m_wifiConnected = newWifi;
    m_volumeLevel = newVol;
    m_volumeMuted = newMuted;
    m_battery = newBat;
    m_unreadNotifs = newUnread;

    if (m_enabled && (changed || m_items.empty())) {
        RebuildLayout();
        Redraw();
    }
}

void MenuBarWindow::RegisterTopAppBar() {
    if (!m_hwnd || !m_monitor) return;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(m_monitor, &mi)) return;

    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = m_hwnd;
    abd.uCallbackMessage = kTopAppBarCallbackMsg;
    if (!m_appBarRegistered) {
        if (!SHAppBarMessage(ABM_NEW, &abd)) return;
        m_appBarRegistered = true;
    }
    abd.uEdge = ABE_TOP;
    abd.rc = mi.rcMonitor;
    abd.rc.left = m_barLeftPx;
    abd.rc.right = m_barLeftPx + m_widthPx;
    abd.rc.bottom = abd.rc.top + m_heightPx;
    SHAppBarMessage(ABM_QUERYPOS, &abd);
    abd.rc.left = m_barLeftPx;
    abd.rc.right = m_barLeftPx + m_widthPx;
    abd.rc.bottom = abd.rc.top + m_heightPx;
    SHAppBarMessage(ABM_SETPOS, &abd);
}

void MenuBarWindow::UnregisterTopAppBar() {
    if (!m_appBarRegistered || !m_hwnd) return;
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = m_hwnd;
    SHAppBarMessage(ABM_REMOVE, &abd);
    m_appBarRegistered = false;
}

void MenuBarWindow::RebuildLayout() {
    m_items.clear();

    auto measureTextDip = [&](const std::wstring& txt, IDWriteTextFormat* fmt) -> float {
        if (!m_gfx || !fmt || txt.empty()) return 40.0f;
        winrt::com_ptr<IDWriteTextLayout> layout;
        if (SUCCEEDED(m_gfx->DWriteFactory()->CreateTextLayout(
                txt.c_str(), static_cast<UINT32>(txt.size()), fmt, 320.0f * m_dpiScale,
                kBarHeightDip * m_dpiScale, layout.put())) &&
            layout) {
            DWRITE_TEXT_METRICS tm{};
            layout->GetMetrics(&tm);
            return tm.width / m_dpiScale;
        }
        return static_cast<float>(txt.size()) * 11.0f;
    };

    // ---- 左侧账户与菜单项 ----
    float x = 8.0f;
    const std::wstring userLabel =
        m_userProfile.displayName.empty() ? L"Admin" : m_userProfile.displayName;
    const float userW = mathx::Clamp(measureTextDip(userLabel, m_boldFmt.get()) + 34.0f, 74.0f, 168.0f);
    m_items.push_back({BarItemId::Logo, -1, x, userW, userLabel});
    x += userW + 2.0f;

    const float appW = mathx::Clamp(measureTextDip(m_activeAppName, m_boldFmt.get()) + 20.0f, 54.0f, 180.0f);
    m_items.push_back({BarItemId::ActiveApp, -1, x, appW, m_activeAppName});
    x += appW + 2.0f;

    m_items.push_back({BarItemId::WindowMenu, -1, x, 46.0f, L"窗口"});
    x += 48.0f;

    m_items.push_back({BarItemId::GoMenu, -1, x, 46.0f, L"前往"});
    x += 48.0f;

    // ---- 右侧状态栏与白色单色后台托盘应用图标 ----
    float rx = m_widthDip - 8.0f;

    const float clockW = mathx::Clamp(measureTextDip(m_clockText, m_regFmt.get()) + 24.0f, 124.0f, 190.0f);
    rx -= clockW;
    m_items.push_back({BarItemId::Clock, -1, rx, clockW, m_clockText});
    rx -= 2.0f;

    rx -= 28.0f;
    m_items.push_back({BarItemId::ControlCenter, -1, rx, 28.0f, L""});
    rx -= 2.0f;

    rx -= 26.0f;
    m_items.push_back({BarItemId::Search, -1, rx, 26.0f, L""});
    rx -= 2.0f;

    if (m_battery.hasBattery) {
        const float batW = 46.0f;
        rx -= batW;
        m_items.push_back({BarItemId::Battery, -1, rx, batW, std::to_wstring(m_battery.percent)});
        rx -= 2.0f;
    }

    rx -= 26.0f;
    m_items.push_back({BarItemId::Volume, -1, rx, 26.0f, L""});
    rx -= 2.0f;

    rx -= 25.0f;
    m_items.push_back({BarItemId::Display, -1, rx, 25.0f, L""});
    rx -= 2.0f;

    rx -= 25.0f;
    m_items.push_back({BarItemId::Bluetooth, -1, rx, 25.0f, L""});
    rx -= 2.0f;

    rx -= 26.0f;
    m_items.push_back({BarItemId::Wifi, -1, rx, 26.0f, L""});
    rx -= 2.0f;

    rx -= 28.0f;
    m_items.push_back({BarItemId::TrayQuick, -1, rx, 28.0f, L"更多后台应用"});
    rx -= 3.0f;

    // 后台常驻应用分为「已固定在菜单栏」与「可收缩折叠」两组（类似 macOS Bartender / Hidden Bar）：
    // 1) 已固定项常驻在 2x2 托盘按钮左侧；
    // 2) 其左侧放置收缩/展开按钮 (‹ / ›)；
    // 3) 展开态下将全部未固定后台完整展开在收缩按钮左侧，收缩态则优雅收起！
    std::vector<int> pinnedIdx;
    std::vector<int> unpinnedIdx;
    for (size_t i = 0; i < m_bgApps.size(); ++i) {
        if (IsTrayAppPinned(m_bgApps[i].pinKey)) pinnedIdx.push_back(static_cast<int>(i));
        else unpinnedIdx.push_back(static_cast<int>(i));
    }

    const float bgSlot = mathx::Clamp(m_trayIconSize + 6.0f, 18.0f, 34.0f);
    const float leftStopX = x + 16.0f;
    for (int idx : pinnedIdx) {
        if (rx - bgSlot < leftStopX + 34.0f) break;
        rx -= bgSlot;
        m_items.push_back({BarItemId::BgApp, idx, rx, bgSlot, m_bgApps[idx].name});
        rx -= 1.5f;
    }

    m_hiddenBgCount = 0;
    if (!unpinnedIdx.empty()) {
        const float chevW = m_trayCollapsed ? 32.0f : 22.0f;
        if (rx - chevW >= leftStopX) {
            rx -= chevW;
            m_items.push_back({BarItemId::BgCollapse, -1, rx, chevW,
                               m_trayCollapsed ? L"展开后台图标" : L"收缩后台图标"});
            rx -= 2.5f;
        }

        if (m_trayCollapsed) {
            m_hiddenBgCount = unpinnedIdx.size();
        } else {
            for (int idx : unpinnedIdx) {
                if (rx - bgSlot < leftStopX) {
                    ++m_hiddenBgCount;
                    continue;
                }
                rx -= bgSlot;
                m_items.push_back({BarItemId::BgApp, idx, rx, bgSlot, m_bgApps[idx].name});
                rx -= 1.5f;
            }
        }
    }
}

void MenuBarWindow::Redraw() {
    const float s = m_dpiScale;
    const float wPx = static_cast<float>(m_widthPx);
    const float hPx = static_cast<float>(m_heightPx);
    const float line = std::max(1.0f, std::round(1.0f * s));

    m_glass.DrawForeground([&](ID2D1DeviceContext* ctx) {
        ctx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

        winrt::com_ptr<ID2D1SolidColorBrush> textB, dimB, hoverB, sepB, accentB, greenB, redB, ringB;
        ctx->CreateSolidColorBrush(
            m_theme.dark ? D2D1::ColorF(0.97f, 0.98f, 1.0f, 0.96f)
                         : D2D1::ColorF(0.08f, 0.08f, 0.10f, 0.94f),
            textB.put());
        ctx->CreateSolidColorBrush(
            m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.42f) : D2D1::ColorF(0, 0, 0, 0.42f), dimB.put());
        ctx->CreateSolidColorBrush(
            m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.17f) : D2D1::ColorF(0, 0, 0, 0.09f), hoverB.put());
        ctx->CreateSolidColorBrush(
            m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.14f) : D2D1::ColorF(0, 0, 0, 0.10f), sepB.put());
        ctx->CreateSolidColorBrush(D2D1::ColorF(0 / 255.0f, 120 / 255.0f, 215 / 255.0f, 0.98f), accentB.put());
        ctx->CreateSolidColorBrush(D2D1::ColorF(48 / 255.0f, 209 / 255.0f, 88 / 255.0f, 0.96f), greenB.put());
        ctx->CreateSolidColorBrush(D2D1::ColorF(1.0f, 69 / 255.0f, 58 / 255.0f, 0.96f), redB.put());
        ctx->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.45f), ringB.put());

        ctx->DrawLine(D2D1::Point2F(0.0f, hPx - line * 0.5f), D2D1::Point2F(wPx, hPx - line * 0.5f),
                      sepB.get(), line);

        const auto bmpProps = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        auto drawIconGlyph = [&](wchar_t glyph, ID2D1Brush* brush, float centerX, float centerY,
                                 float sizeDip) {
            if (!m_iconFmt) return;
            const float half = sizeDip * 0.5f * s;
            const wchar_t text[2] = {glyph, L'\0'};
            ctx->DrawTextW(text, 1, m_iconFmt.get(),
                           D2D1::RectF(centerX - half, centerY - half, centerX + half, centerY + half),
                           brush);
        };

        for (size_t i = 0; i < m_items.size(); ++i) {
            const auto& it = m_items[i];
            const float x0 = it.xDip * s;
            const float x1 = (it.xDip + it.wDip) * s;
            const float cx = (x0 + x1) * 0.5f;
            const float cy = hPx * 0.5f;

            if (static_cast<int>(i) == m_hoverIndex) {
                LiquidGlass::DrawGlassPill(
                    ctx, D2D1::RectF(x0 + 1.0f * s, 3.0f * s, x1 - 1.0f * s, hPx - 3.0f * s), 6.5f * s, true,
                    false, D2D1::ColorF(0, 0, 0, 0), m_theme.dark, s);
            }

            switch (it.id) {
                case BarItemId::Logo: {
                    const float avR = 8.5f * s;
                    const float avCx = x0 + 14.0f * s;
                    bool drewRealAvatar = false;
                    if (!m_userProfile.avatarBitmap.Empty()) {
                        winrt::com_ptr<ID2D1Bitmap1> bmp;
                        if (SUCCEEDED(ctx->CreateBitmap(
                                D2D1::SizeU(static_cast<UINT32>(m_userProfile.avatarBitmap.width),
                                            static_cast<UINT32>(m_userProfile.avatarBitmap.height)),
                                m_userProfile.avatarBitmap.bgra.data(),
                                static_cast<UINT32>(m_userProfile.avatarBitmap.width) * 4, bmpProps,
                                bmp.put())) &&
                            bmp) {
                            winrt::com_ptr<ID2D1BitmapBrush1> bb;
                            if (SUCCEEDED(ctx->CreateBitmapBrush(bmp.get(), bb.put())) && bb) {
                                const float dia = avR * 2.0f;
                                const float sx = dia / static_cast<float>(m_userProfile.avatarBitmap.width);
                                const float sy = dia / static_cast<float>(m_userProfile.avatarBitmap.height);
                                bb->SetTransform(D2D1::Matrix3x2F::Scale(sx, sy) *
                                                 D2D1::Matrix3x2F::Translation(avCx - avR, cy - avR));
                                bb->SetInterpolationMode1(D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
                                ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(avCx, cy), avR, avR), bb.get());
                                ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(avCx, cy), avR, avR),
                                                 ringB.get(), 0.9f * s);
                                drewRealAvatar = true;
                            }
                        }
                    }
                    if (!drewRealAvatar) {
                        ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(avCx, cy), avR, avR), accentB.get());
                    }
                    if (m_boldFmt) {
                        ctx->DrawTextW(it.text.c_str(), static_cast<UINT32>(it.text.size()), m_boldFmt.get(),
                                       D2D1::RectF(x0 + 25.0f * s, 0.0f, x1 - 4.0f * s, hPx), textB.get());
                    }
                    break;
                }

                case BarItemId::ActiveApp:
                    if (m_boldFmt) {
                        ctx->DrawTextW(it.text.c_str(), static_cast<UINT32>(it.text.size()), m_boldFmt.get(),
                                       D2D1::RectF(x0 + 4.0f * s, 0.0f, x1 - 4.0f * s, hPx), textB.get());
                    }
                    break;

                case BarItemId::WindowMenu:
                case BarItemId::GoMenu:
                    if (m_regFmt) {
                        ctx->DrawTextW(it.text.c_str(), static_cast<UINT32>(it.text.size()), m_regFmt.get(),
                                       D2D1::RectF(x0 + 2.0f * s, 0.0f, x1 - 2.0f * s, hPx), textB.get());
                    }
                    break;

                case BarItemId::BgApp: {
                    // 恢复系统后台应用原始彩色高清图标（告别模糊白底！）
                    if (it.bgIndex >= 0 && static_cast<size_t>(it.bgIndex) < m_bgApps.size()) {
                        const auto& app = m_bgApps[it.bgIndex];
                        const auto& ico = !app.colorIcon.Empty() ? app.colorIcon
                                                                 : (m_theme.dark ? app.monoWhiteIcon : app.monoDarkIcon);
                        if (!ico.Empty()) {
                            winrt::com_ptr<ID2D1Bitmap1> bmp;
                            if (SUCCEEDED(ctx->CreateBitmap(
                                    D2D1::SizeU(static_cast<UINT32>(ico.width),
                                                static_cast<UINT32>(ico.height)),
                                    ico.bgra.data(), static_cast<UINT32>(ico.width) * 4, bmpProps,
                                    bmp.put())) &&
                                bmp) {
                                const float sz = m_trayIconSize * s;
                                const D2D1_RECT_F dst =
                                    D2D1::RectF(cx - sz * 0.5f, cy - sz * 0.5f, cx + sz * 0.5f, cy + sz * 0.5f);
                                const float radius = mathx::Clamp(m_trayIconCorner, 0.0f, 10.0f) * s;
                                if (radius > 0.01f) {
                                    winrt::com_ptr<ID2D1Factory> icoFactory;
                                    ctx->GetFactory(icoFactory.put());
                                    winrt::com_ptr<ID2D1RoundedRectangleGeometry> icoGeo;
                                    if (icoFactory && SUCCEEDED(icoFactory->CreateRoundedRectangleGeometry(
                                            D2D1::RoundedRect(dst, radius, radius), icoGeo.put()))) {
                                        ctx->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), icoGeo.get()),
                                                       nullptr);
                                        ctx->DrawBitmap(bmp.get(), &dst, 1.0f,
                                                        D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
                                        ctx->PopLayer();
                                    }
                                } else {
                                    ctx->DrawBitmap(bmp.get(), &dst, 1.0f,
                                                    D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
                                }
                            }
                        }
                    }
                    break;
                }

                case BarItemId::BgCollapse: {
                    // Bartender 风格液态玻璃收缩/展开胶囊（‹ 展开全部 / › 收缩非固定项）
                    const D2D1_RECT_F pillRc =
                        D2D1::RectF(x0 + 1.0f * s, 5.0f * s, x1 - 1.0f * s, hPx - 5.0f * s);
                    LiquidGlass::DrawGlassPill(ctx, pillRc, 6.0f * s, static_cast<int>(i) == m_hoverIndex,
                                               false, D2D1::ColorF(0, 0, 0, 0), m_theme.dark, s);
                    const float ax = m_trayCollapsed ? (x0 + 8.0f * s) : cx;
                    const float dir = m_trayCollapsed ? -1.0f : 1.0f;
                    const float d = 3.2f * s;
                    ctx->DrawLine(D2D1::Point2F(ax - dir * d * 0.5f, cy - d),
                                  D2D1::Point2F(ax + dir * d * 0.5f, cy), textB.get(), 1.5f * s);
                    ctx->DrawLine(D2D1::Point2F(ax + dir * d * 0.5f, cy),
                                  D2D1::Point2F(ax - dir * d * 0.5f, cy + d), textB.get(), 1.5f * s);
                    if (m_trayCollapsed && m_hiddenBgCount > 0 && m_smallBadgeFmt) {
                        const std::wstring cnt = std::to_wstring(m_hiddenBgCount);
                        ctx->DrawTextW(cnt.c_str(), static_cast<UINT32>(cnt.size()), m_smallBadgeFmt.get(),
                                       D2D1::RectF(x0 + 12.0f * s, 4.0f * s, x1 - 2.0f * s, hPx - 4.0f * s),
                                       textB.get());
                    }
                    break;
                }

                case BarItemId::Clock:
                    if (m_regFmt) {
                        ctx->DrawTextW(it.text.c_str(), static_cast<UINT32>(it.text.size()), m_regFmt.get(),
                                       D2D1::RectF(x0 + 2.0f * s, 0.0f,
                                                   x1 - (m_unreadNotifs > 0 ? 10.0f : 2.0f) * s, hPx),
                                       textB.get());
                    }
                    if (m_unreadNotifs > 0) {
                        ctx->FillEllipse(
                            D2D1::Ellipse(D2D1::Point2F(x1 - 6.0f * s, cy), 3.0f * s, 3.0f * s), redB.get());
                    }
                    break;

                case BarItemId::TrayQuick: {
                    // Windows 11 自绘托盘状态指示器：自定义图标或 ^ 上箭头 + 隐藏数角标
                    const bool hasHidden = m_trayCollapsed && m_hiddenBgCount > 0;
                    if (!m_trayCustomIcon.Empty()) {
                        winrt::com_ptr<ID2D1Bitmap1> bmp;
                        const auto& ico = m_trayCustomIcon;
                        if (SUCCEEDED(ctx->CreateBitmap(D2D1::SizeU(ico.width, ico.height), ico.bgra.data(),
                                                       static_cast<UINT32>(ico.width) * 4, bmpProps, bmp.put())) && bmp) {
                            const float sz = 16.0f * s * m_trayCustomScale;
                            const D2D1_RECT_F dst = D2D1::RectF(cx - sz * 0.5f, cy - sz * 0.5f, cx + sz * 0.5f, cy + sz * 0.5f);
                            if (m_trayCustomCorner > 0.01f) {
                                winrt::com_ptr<ID2D1Factory> icoFactory;
                                ctx->GetFactory(icoFactory.put());
                                winrt::com_ptr<ID2D1RoundedRectangleGeometry> icoGeo;
                                if (icoFactory && SUCCEEDED(icoFactory->CreateRoundedRectangleGeometry(
                                        D2D1::RoundedRect(dst, m_trayCustomCorner * s, m_trayCustomCorner * s), icoGeo.put()))) {
                                    ctx->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), icoGeo.get()), nullptr);
                                    ctx->DrawBitmap(bmp.get(), &dst, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
                                    ctx->PopLayer();
                                }
                            } else {
                                ctx->DrawBitmap(bmp.get(), &dst, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
                            }
                        }
                    } else {
                        drawIconGlyph(0xE71D, hasHidden ? accentB.get() : textB.get(), cx, cy, 17.0f * s);
                    }
                    break;
                }

                case BarItemId::Wifi:
                    drawIconGlyph(0xE701, m_wifiConnected ? textB.get() : dimB.get(), cx, cy, 17.0f * s);
                    break;

                case BarItemId::Bluetooth:
                    drawIconGlyph(0xE702, textB.get(), cx, cy, 17.0f * s);
                    break;

                case BarItemId::Display:
                    drawIconGlyph(0xE7F4, textB.get(), cx, cy, 17.0f * s);
                    break;

                case BarItemId::Volume: {
                    const int level = static_cast<int>(std::lround(m_volumeLevel * 100.0f));
                    const wchar_t glyph = m_volumeMuted || level <= 0
                                              ? 0xE74F
                                              : (level <= 33 ? 0xE993 : (level <= 66 ? 0xE994 : 0xE995));
                    drawIconGlyph(glyph, m_volumeMuted ? dimB.get() : textB.get(), cx, cy, 17.0f * s);
                    break;
                }

                case BarItemId::Battery: {
                    const int level = std::clamp(m_battery.percent / 10, 0, 10);
                    const wchar_t batteryGlyph =
                        static_cast<wchar_t>((m_battery.charging ? 0xE85B : 0xE850) + level);
                    ID2D1Brush* batteryBrush =
                        m_battery.charging ? greenB.get() : (m_battery.percent <= 20 ? redB.get() : textB.get());
                    drawIconGlyph(batteryGlyph, batteryBrush, cx - 9.0f * s, cy, 18.0f * s);
                    if (m_batInsideFmt) {
                        ctx->DrawTextW(it.text.c_str(), static_cast<UINT32>(it.text.size()),
                                       m_batInsideFmt.get(),
                                       D2D1::RectF(cx + 1.0f * s, cy - 8.0f * s, cx + 23.0f * s,
                                                   cy + 8.0f * s),
                                       batteryBrush);
                    }
                    break;
                }

                case BarItemId::Search:
                    drawIconGlyph(0xE721, textB.get(), cx, cy, 16.0f * s);
                    break;

                case BarItemId::ControlCenter:
                    drawIconGlyph(0xE713, textB.get(), cx, cy, 17.0f * s);
                    break;

                default:
                    break;
            }
        }
    });
}

int MenuBarWindow::HitTest(float dipX) const {
    for (size_t i = 0; i < m_items.size(); ++i) {
        if (dipX >= m_items[i].xDip && dipX <= m_items[i].xDip + m_items[i].wDip) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void MenuBarWindow::ShowLogoMenu(int screenX, int screenY) {
    if (!m_contextMenu) return;
    const bool tbHidden = m_callbacks.isNativeTaskbarHidden && m_callbacks.isNativeTaskbarHidden();
    const bool deskIcons = SystemControl::AreDesktopIconsVisible();
    const std::wstring acctTitle = L"关于 WIN DOCK (" + m_userProfile.displayName + L")";
    std::vector<ContextMenuItem> menu = {
        {1, acctTitle, true, false, false, false},
        {2, L"偏好设置…", true, false, false, false},
        ContextMenuItem::Separator(),
        {9, deskIcons ? L"隐藏桌面图标（纯净壁纸模式）" : L"恢复显示桌面图标", true, !deskIcons, false, false},
        {5, tbHidden ? L"恢复显示 Windows 任务栏" : L"隐藏 Windows 任务栏（防底部唤起）", true, tbHidden, false,
         false},
        {3, L"Windows 系统设置", true, false, false, false},
        {4, L"活动监视器 (任务管理器)", true, false, false, false},
        ContextMenuItem::Separator(),
        {6, L"锁定屏幕", true, false, false, false},
        {7, L"睡眠", true, false, false, false},
        {10, L"注销当前账户", true, false, false, false},
        {11, L"重新启动…", true, false, true, false},
        {12, L"关机…", true, false, true, false},
        ContextMenuItem::Separator(),
        {8, L"退出 WIN DOCK", true, false, true, false},
    };
    m_contextMenu->Show(screenX, screenY, menu, m_theme, m_dpiScale, [this](int id) {
        switch (id) {
            case 1:
                MessageBoxW(m_hwnd,
                            L"WIN DOCK — Windows 11 风格的原生桌面增强套件\n\n"
                            L"• 居中程序坞：固定应用、运行窗口、实时预览与一键最小化\n"
                            L"• 顶部状态栏：托盘、电池、控制中心与原生右键菜单\n"
                            L"• 统一外观：颜色、透明度、磨砂、Mica / Acrylic / 纯色三处同步\n"
                            L"• 灵动岛、启动器、台前调度、桌面小组件与通知中心\n"
                            L"• 原生 C++20 / Direct3D 11 / Direct2D / Composition，无 Electron\n\n"
                            L"版本 3.2 · 开发者：MicroDotaLuna",
                            L"关于 WIN DOCK", MB_OK | MB_ICONINFORMATION);
                break;
            case 2:
                if (m_callbacks.onOpenPreferences) m_callbacks.onOpenPreferences();
                break;
            case 3:
                Launcher::Launch(L"ms-settings:");
                break;
            case 4:
                Launcher::Launch(L"%WINDIR%\\System32\\Taskmgr.exe");
                break;
            case 5:
                if (m_callbacks.onToggleNativeTaskbar) m_callbacks.onToggleNativeTaskbar();
                break;
            case 6:
                SystemAudio::LockScreen();
                break;
            case 7:
                SystemAudio::SleepSystem();
                break;
            case 8:
                if (m_callbacks.onQuit) m_callbacks.onQuit();
                break;
            case 9:
                if (m_callbacks.onToggleDesktopIcons) m_callbacks.onToggleDesktopIcons();
                else SystemControl::ToggleDesktopIcons();
                break;
            case 10:
                if (MessageBoxW(m_hwnd, L"确定要注销当前 Windows 登录账户吗？", L"注销确认",
                                MB_YESNO | MB_ICONQUESTION) == IDYES) {
                    SystemAudio::SignOutUser();
                }
                break;
            case 11:
                if (MessageBoxW(m_hwnd, L"确定要立即重新启动电脑吗？未保存的工作可能会丢失。", L"重新启动",
                                MB_YESNO | MB_ICONWARNING) == IDYES) {
                    SystemAudio::RestartSystem();
                }
                break;
            case 12:
                if (MessageBoxW(m_hwnd, L"确定要立即关闭电脑吗？未保存的工作可能会丢失。", L"关机确认",
                                MB_YESNO | MB_ICONWARNING) == IDYES) {
                    SystemAudio::ShutdownSystem();
                }
                break;
        }
    });
}

void MenuBarWindow::ShowAppMenu(int screenX, int screenY) {
    if (!m_contextMenu) return;
    HWND fg = m_callbacks.getForegroundWindow ? m_callbacks.getForegroundWindow() : nullptr;
    const bool hasFg = (fg && IsWindow(fg));
    std::vector<ContextMenuItem> menu = {
        {1, L"最小化当前窗口", hasFg, false, false, false},
        {2, L"关闭当前窗口", hasFg, false, true, false},
        ContextMenuItem::Separator(),
        {3, L"WIN DOCK 设置…", true, false, false, false},
    };
    m_contextMenu->Show(screenX, screenY, menu, m_theme, m_dpiScale, [this, fg](int id) {
        if (id == 1 && fg) Launcher::MinimizeWindow(fg);
        else if (id == 2 && fg) PostMessageW(fg, WM_CLOSE, 0, 0);
        else if (id == 3 && m_callbacks.onOpenPreferences) m_callbacks.onOpenPreferences();
    });
}

void MenuBarWindow::ShowWindowMenu(int screenX, int screenY) {
    if (!m_contextMenu) return;
    HWND fg = m_callbacks.getForegroundWindow ? m_callbacks.getForegroundWindow() : nullptr;
    const bool hasFg = (fg && IsWindow(fg));
    const bool stageOn = m_callbacks.isStageManagerEnabled && m_callbacks.isStageManagerEnabled();
    std::vector<ContextMenuItem> menu = {
        {1, L"窗口居中", hasFg, false, false, false},
        {2, L"贴靠左半屏", hasFg, false, false, false},
        {3, L"贴靠右半屏", hasFg, false, false, false},
        {4, L"最大化", hasFg, false, false, false},
        {5, L"最小化", hasFg, false, false, false},
        ContextMenuItem::Separator(),
        {6, L"台前调度 (Stage Manager)", true, stageOn, false, false},
        {7, L"调度中心 (Mission Control)", true, false, false, false},
    };
    m_contextMenu->Show(screenX, screenY, menu, m_theme, m_dpiScale, [this, fg](int id) {
        if (id == 1 && fg) Launcher::TileWindow(fg, 0);
        else if (id == 2 && fg) Launcher::TileWindow(fg, 1);
        else if (id == 3 && fg) Launcher::TileWindow(fg, 2);
        else if (id == 4 && fg) Launcher::TileWindow(fg, 3);
        else if (id == 5 && fg) Launcher::MinimizeWindow(fg);
        else if (id == 6 && m_callbacks.onToggleStageManager) m_callbacks.onToggleStageManager();
        else if (id == 7 && m_callbacks.onToggleMissionControl) m_callbacks.onToggleMissionControl();
    });
}

void MenuBarWindow::ShowGoMenu(int screenX, int screenY) {
    if (!m_contextMenu) return;
    std::vector<ContextMenuItem> menu = {
        {1, L"启动台 (Launchpad)", true, false, false, false},
        {11, L"Spotlight 聚焦搜索 (Alt+Q)", true, false, false, false},
        ContextMenuItem::Separator(),
        {2, L"桌面", true, false, false, false},
        {3, L"文档", true, false, false, false},
        {4, L"下载", true, false, false, false},
        {5, L"此电脑", true, false, false, false},
        {6, L"回收站", true, false, false, false},
    };
    m_contextMenu->Show(screenX, screenY, menu, m_theme, m_dpiScale, [this](int id) {
        switch (id) {
            case 1:
                if (m_callbacks.onToggleLaunchpad) m_callbacks.onToggleLaunchpad();
                break;
            case 11:
                if (m_callbacks.onToggleSpotlight) m_callbacks.onToggleSpotlight();
                break;
            case 2:
                Launcher::Launch(Str::KnownFolder(FOLDERID_Desktop));
                break;
            case 3:
                Launcher::Launch(Str::KnownFolder(FOLDERID_Documents));
                break;
            case 4:
                Launcher::Launch(Str::KnownFolder(FOLDERID_Downloads));
                break;
            case 5:
                Launcher::Launch(L"shell:MyComputerFolder");
                break;
            case 6:
                Launcher::Launch(L"shell:RecycleBinFolder");
                break;
        }
    });
}

void MenuBarWindow::HandleItemClick(const BarHitItem& item, bool rightClick) {
    const float anchorCenterDipX = item.xDip + item.wDip * 0.5f;
    const int anchorX = m_barLeftPx + static_cast<int>(std::lround(anchorCenterDipX * m_dpiScale));
    const int anchorY = m_monTopPx + m_heightPx + static_cast<int>(std::lround(4.0f * m_dpiScale));

    switch (item.id) {
        case BarItemId::Logo:
            ShowLogoMenu(anchorX, anchorY);
            break;
        case BarItemId::ActiveApp:
            ShowAppMenu(anchorX, anchorY);
            break;
        case BarItemId::WindowMenu:
            ShowWindowMenu(anchorX, anchorY);
            break;
        case BarItemId::GoMenu:
            ShowGoMenu(anchorX, anchorY);
            break;
        case BarItemId::BgApp:
            if (item.bgIndex >= 0 && static_cast<size_t>(item.bgIndex) < m_bgApps.size()) {
                const auto bgCopy = m_bgApps[item.bgIndex];
                if (rightClick) {
                    // 优先弹出应用自己的真实托盘右键菜单；托盘不可见时回退到内置菜单
                    if (TrayBridge::ShowRealTrayContextMenu(bgCopy)) break;
                    const bool pinned = IsTrayAppPinned(bgCopy.pinKey);
                    HMENU menu = CreatePopupMenu();
                    if (!menu) return;
                    const std::wstring pinLabel =
                        pinned ? L"取消固定到菜单栏（收缩时隐藏）" : L"固定到顶部菜单栏（收缩时常驻）";
                    const std::wstring openLabel = L"打开 / 切换到「" + bgCopy.name + L"」";
                    const std::wstring exitLabel = L"退出「" + bgCopy.name + L"」";
                    AppendMenuW(menu, MF_STRING | (pinned ? MF_CHECKED : 0), 4, pinLabel.c_str());
                    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                    AppendMenuW(menu, MF_STRING, 1, openLabel.c_str());
                    AppendMenuW(menu, MF_STRING, 2, L"打开文件所在位置");
                    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                    AppendMenuW(menu, MF_STRING | (bgCopy.pid != 0 ? MF_ENABLED : MF_GRAYED), 3,
                                exitLabel.c_str());
                    POINT pt{};
                    GetCursorPos(&pt);
                    SetForegroundWindow(m_hwnd);
                    const UINT cmd = TrackPopupMenuEx(
                        menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, m_hwnd, nullptr);
                    DestroyMenu(menu);
                    PostMessageW(m_hwnd, WM_NULL, 0, 0);
                    if (cmd == 4) {
                        if (m_callbacks.onTogglePinTrayApp) m_callbacks.onTogglePinTrayApp(bgCopy.pinKey);
                    } else if (cmd == 1) {
                        TrayBridge::ActivateOrLaunchBackgroundApp(bgCopy);
                    } else if (cmd == 2) {
                        Launcher::OpenFileLocation(bgCopy.exePath);
                    } else if (cmd == 3 && bgCopy.pid != 0) {
                        Launcher::ForceQuitProcesses({bgCopy.pid});
                        m_bgRefreshCounter = 3;
                        RefreshStatus();
                    }
                } else {
                    TrayBridge::ActivateOrLaunchBackgroundApp(bgCopy);
                }
            }
            break;
        case BarItemId::BgCollapse:
            m_trayCollapsed = !m_trayCollapsed;
            if (m_callbacks.onSetTrayCollapsed) m_callbacks.onSetTrayCollapsed(m_trayCollapsed);
            RebuildLayout();
            Redraw();
            break;
        case BarItemId::TrayQuick:
            if (rightClick) {
                if (m_callbacks.onToggleNativeTaskbar) m_callbacks.onToggleNativeTaskbar();
            } else if (m_callbacks.onOpenTrayDrawer) {
                m_callbacks.onOpenTrayDrawer(anchorX, anchorY);
            }
            break;
        case BarItemId::Wifi:
            if (rightClick) {
                Launcher::Launch(L"ms-settings:network-wifi");
            } else if (m_callbacks.onOpenControlPanel) {
                m_callbacks.onOpenControlPanel(ControlPanelMode::Wifi, anchorX);
            }
            break;
        case BarItemId::Bluetooth:
            if (rightClick) {
                Launcher::Launch(L"ms-settings:bluetooth");
            } else if (m_callbacks.onOpenControlPanel) {
                m_callbacks.onOpenControlPanel(ControlPanelMode::Bluetooth, anchorX);
            }
            break;
        case BarItemId::Display:
            if (rightClick) {
                Launcher::Launch(L"ms-settings:display");
            } else if (m_callbacks.onOpenControlPanel) {
                m_callbacks.onOpenControlPanel(ControlPanelMode::Display, anchorX);
            }
            break;
        case BarItemId::Volume:
            if (rightClick) {
                SystemAudio::SetMute(!m_volumeMuted);
                RefreshStatus();
            } else if (m_callbacks.onOpenControlPanel) {
                m_callbacks.onOpenControlPanel(ControlPanelMode::Sound, anchorX);
            }
            break;
        case BarItemId::Battery:
            if (m_callbacks.onOpenControlPanel) {
                m_callbacks.onOpenControlPanel(ControlPanelMode::Battery, anchorX);
            }
            break;
        case BarItemId::Search:
            if (m_callbacks.onToggleSpotlight) m_callbacks.onToggleSpotlight();
            else if (m_callbacks.onToggleLaunchpad) m_callbacks.onToggleLaunchpad();
            break;
        case BarItemId::ControlCenter:
            if (m_callbacks.onOpenControlPanel) {
                m_callbacks.onOpenControlPanel(ControlPanelMode::Main, anchorX);
            }
            break;
        case BarItemId::Clock:
            if (m_callbacks.onToggleNotificationCenter) m_callbacks.onToggleNotificationCenter(m_barLeftPx + m_widthPx);
            break;
        default:
            break;
    }
}

LRESULT CALLBACK MenuBarWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    MenuBarWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<MenuBarWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MenuBarWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleMessage(hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT MenuBarWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        case WM_TIMER:
            if (wParam == kTimerClock) {
                RefreshStatus();
            } else if (wParam == kTimerAutoHide && m_autoHide && m_enabled) {
                POINT pt{};
                GetCursorPos(&pt);
                const bool nearTop = pt.y >= m_monTopPx && pt.y <= m_monTopPx + m_heightPx + 6 &&
                                     pt.x >= m_barLeftPx && pt.x <= m_barLeftPx + m_widthPx;
                if (nearTop && m_autoHidden) {
                    m_autoHidden = false;
                    ApplyVisibility();
                } else if (!nearTop && !m_autoHidden && m_hoverIndex < 0) {
                    m_autoHidden = true;
                    ApplyVisibility();
                }
            }
            return 0;

        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
            if (!m_wheelHook) InstallWheelHook();
            const float dipX = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale;
            const int hit = HitTest(dipX);
            if (hit != m_hoverIndex) {
                m_hoverIndex = hit;
                Redraw();
            }
            return 0;
        }

        case WM_MOUSELEAVE:
            UninstallWheelHook();
            if (m_hoverIndex != -1) {
                m_hoverIndex = -1;
                Redraw();
            }
            return 0;

        case WM_LBUTTONUP:
        case WM_RBUTTONUP: {
            const float dipX = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale;
            const int hit = HitTest(dipX);
            if (hit >= 0 && static_cast<size_t>(hit) < m_items.size()) {
                const BarHitItem itemCopy = m_items[hit];
                HandleItemClick(itemCopy, msg == WM_RBUTTONUP);
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(hwnd, &pt);
            const int hit = HitTest(static_cast<float>(pt.x) / m_dpiScale);
            if (hit >= 0 && static_cast<size_t>(hit) < m_items.size()) {
                const int steps = GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? 1 : -1;
                AdjustFromWheel(m_items[hit].id, steps);
            }
            return 0;
        }

        default:
            if (msg == kMsgWheelAdjust) {
                AdjustFromWheel(static_cast<BarItemId>(wParam), static_cast<int>(lParam));
                return 0;
            }
            if (msg == kTopAppBarCallbackMsg && wParam == ABN_POSCHANGED && m_appBarRegistered) {
                RegisterTopAppBar();
                return 0;
            }
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
