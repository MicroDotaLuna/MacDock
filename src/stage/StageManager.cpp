#include "pch.h"

#include "core/Log.h"
#include "core/MathUtil.h"
#include "render/CompositionHost.h"
#include "render/GraphicsDevice.h"
#include "shell/Launcher.h"
#include "stage/StageManager.h"
#include "ui/MacAppIcons.h"
#include "ui/WhiteSurIcons.h"

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif

namespace {

constexpr wchar_t kStageStripClass[] = L"MacDockStageManagerStrip";
constexpr wchar_t kStageTriggerClass[] = L"MacDockStageManagerTrigger";
constexpr float kShadowPad = 12.0f;
constexpr float kPanelPad = 10.0f;
constexpr float kPanelRadius = 10.0f;
constexpr float kCardW = 156.0f;
constexpr float kCardGap = 10.0f;
constexpr float kMinCardH = 92.0f;
constexpr float kMaxCardH = 124.0f;
constexpr float kStripFootprintDip = kPanelPad * 2.0f + kCardW + kShadowPad * 2.0f;
const D2D1_COLOR_F kAccent = D2D1::ColorF(0.0f, 120.0f / 255.0f, 215.0f / 255.0f, 1.0f);

std::mutex g_stageMutex;
std::vector<HWND> g_stageHiddenHwnds;

void SyncGlobalHiddenSet(const std::unordered_set<HWND>& hwnds) {
    std::lock_guard<std::mutex> lock(g_stageMutex);
    g_stageHiddenHwnds.assign(hwnds.begin(), hwnds.end());
}

IconBitmap CaptureWindowThumb(HWND hwnd, bool allowPrintWindow) {
    if (!hwnd || !IsWindow(hwnd) || IsIconic(hwnd) || !IsWindowVisible(hwnd)) return {};
    RECT wr{};
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &wr, sizeof(wr)))) {
        if (!GetWindowRect(hwnd, &wr)) return {};
    }
    const int srcW = wr.right - wr.left;
    const int srcH = wr.bottom - wr.top;
    if (srcW < 60 || srcH < 45) return {};

    constexpr int kMaxW = 280;
    const float scale = std::min(1.0f, static_cast<float>(kMaxW) / static_cast<float>(srcW));
    const int dstW = std::max(48, static_cast<int>(std::lround(srcW * scale)));
    const int dstH = std::max(36, static_cast<int>(std::lround(srcH * scale)));

    HDC scr = GetDC(nullptr);
    if (!scr) return {};

    BITMAPINFO bmiDst{};
    bmiDst.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmiDst.bmiHeader.biWidth = dstW;
    bmiDst.bmiHeader.biHeight = -dstH;
    bmiDst.bmiHeader.biPlanes = 1;
    bmiDst.bmiHeader.biBitCount = 32;
    bmiDst.bmiHeader.biCompression = BI_RGB;
    void* dstBits = nullptr;
    HDC hdcDst = CreateCompatibleDC(scr);
    HBITMAP hbmDst = CreateDIBSection(scr, &bmiDst, DIB_RGB_COLORS, &dstBits, nullptr, 0);
    if (!hdcDst || !hbmDst || !dstBits) {
        if (hbmDst) DeleteObject(hbmDst);
        if (hdcDst) DeleteDC(hdcDst);
        ReleaseDC(nullptr, scr);
        return {};
    }

    HGDIOBJ oldD = SelectObject(hdcDst, hbmDst);
    SetStretchBltMode(hdcDst, COLORONCOLOR);
    BOOL ok = FALSE;

    // 极速前台路径（< 1.2ms）：前台窗口直接屏幕 StretchBlt 拷贝，零卡顿
    const HWND fg = GetForegroundWindow();
    if (fg == hwnd || GetAncestor(fg, GA_ROOTOWNER) == hwnd) {
        ok = StretchBlt(hdcDst, 0, 0, dstW, dstH, scr, wr.left, wr.top, srcW, srcH, SRCCOPY);
    }

    if (!ok && allowPrintWindow) {
        HDC hdcSrc = CreateCompatibleDC(scr);
        HBITMAP hbmSrc = CreateCompatibleBitmap(scr, srcW, srcH);
        if (hdcSrc && hbmSrc) {
            HGDIOBJ oldS = SelectObject(hdcSrc, hbmSrc);
            ok = PrintWindow(hwnd, hdcSrc, PW_RENDERFULLCONTENT);
            if (!ok) ok = PrintWindow(hwnd, hdcSrc, 0);
            if (ok) {
                StretchBlt(hdcDst, 0, 0, dstW, dstH, hdcSrc, 0, 0, srcW, srcH, SRCCOPY);
            }
            SelectObject(hdcSrc, oldS);
        }
        if (hbmSrc) DeleteObject(hbmSrc);
        if (hdcSrc) DeleteDC(hdcSrc);
    }

    IconBitmap out;
    if (ok) {
        out.width = dstW;
        out.height = dstH;
        out.bgra.resize(static_cast<size_t>(dstW) * dstH * 4);
        std::memcpy(out.bgra.data(), dstBits, out.bgra.size());
    }

    SelectObject(hdcDst, oldD);
    DeleteObject(hbmDst);
    DeleteDC(hdcDst);
    ReleaseDC(nullptr, scr);
    return out;
}

float PanelTintAlpha(const Theme& theme) {
    if (!theme.transparency) return 0.96f;
    return theme.dark ? 0.78f : 0.82f;
}

D2D1_COLOR_F CardFill(const Theme& theme, bool hovered) {
    if (theme.dark) return D2D1::ColorF(hovered ? 0.235f : 0.195f, hovered ? 0.235f : 0.195f,
                                        hovered ? 0.235f : 0.195f, 0.96f);
    return D2D1::ColorF(hovered ? 0.995f : 1.0f, hovered ? 0.995f : 1.0f,
                        hovered ? 0.995f : 1.0f, hovered ? 0.98f : 0.94f);
}

D2D1_COLOR_F CardStroke(const Theme& theme) {
    return theme.dark ? D2D1::ColorF(1, 1, 1, 0.10f) : D2D1::ColorF(0, 0, 0, 0.075f);
}

void DrawWindowPreview(ID2D1DeviceContext* ctx, const IconBitmap& snap, const D2D1_RECT_F& rc,
                       float radius, float alpha = 1.0f) {
    if (snap.Empty() || rc.right <= rc.left || rc.bottom <= rc.top) return;

    winrt::com_ptr<ID2D1Factory> factory;
    ctx->GetFactory(factory.put());
    if (!factory) return;
    winrt::com_ptr<ID2D1RoundedRectangleGeometry> geometry;
    if (FAILED(factory->CreateRoundedRectangleGeometry(D2D1::RoundedRect(rc, radius, radius),
                                                       geometry.put())) ||
        !geometry) {
        return;
    }

    const auto props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
    winrt::com_ptr<ID2D1Bitmap1> bitmap;
    if (FAILED(ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(snap.width),
                                            static_cast<UINT32>(snap.height)),
                                snap.bgra.data(), static_cast<UINT32>(snap.width) * 4, props,
                                bitmap.put())) ||
        !bitmap) {
        return;
    }

    const float areaW = rc.right - rc.left;
    const float areaH = rc.bottom - rc.top;
    const float sourceAspect = static_cast<float>(snap.width) / static_cast<float>(snap.height);
    const float areaAspect = areaW / areaH;
    float dstW = areaW;
    float dstH = areaH;
    if (areaAspect > sourceAspect) {
        dstW = areaH * sourceAspect;
    } else {
        dstH = areaW / sourceAspect;
    }
    const D2D1_RECT_F dst = D2D1::RectF(rc.left + (areaW - dstW) * 0.5f,
                                        rc.top + (areaH - dstH) * 0.5f,
                                        rc.left + (areaW + dstW) * 0.5f,
                                        rc.top + (areaH + dstH) * 0.5f);

    winrt::com_ptr<ID2D1Layer> layer;
    ctx->CreateLayer(nullptr, layer.put());
    if (!layer) return;
    ctx->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), geometry.get()), layer.get());
    ctx->DrawBitmap(bitmap.get(), &dst, alpha, D2D1_INTERPOLATION_MODE_LINEAR);
    ctx->PopLayer();
}

void DrawAppIcon(ID2D1DeviceContext* ctx, const IconBitmap& icon, const D2D1_RECT_F& dst) {
    if (icon.Empty() || dst.right <= dst.left || dst.bottom <= dst.top) return;
    const auto props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    winrt::com_ptr<ID2D1Bitmap1> bitmap;
    if (SUCCEEDED(ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(icon.width),
                                                static_cast<UINT32>(icon.height)),
                                    icon.bgra.data(), static_cast<UINT32>(icon.width) * 4, props,
                                    bitmap.put())) &&
        bitmap) {
        ctx->DrawBitmap(bitmap.get(), &dst, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
    }
}

}  // namespace

StageManager::~StageManager() {
    RestoreAllManagedWindows();
    m_glass.ReleaseSurfaces();
    if (m_triggerHwnd) DestroyWindow(m_triggerHwnd);
    if (m_stripHwnd) DestroyWindow(m_stripHwnd);
}

void StageManager::EmergencyRestoreWindows() {
    std::vector<HWND> toRestore;
    {
        std::lock_guard<std::mutex> lock(g_stageMutex);
        toRestore.swap(g_stageHiddenHwnds);
    }
    for (HWND h : toRestore) {
        if (h && IsWindow(h) && IsIconic(h)) {
            ShowWindowAsync(h, SW_RESTORE);
        }
    }
}

void StageManager::Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx) {
    m_gfx = &gfx;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    wc.lpfnWndProc = &StageManager::StripWndProc;
    wc.lpszClassName = kStageStripClass;
    RegisterClassExW(&wc);

    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpfnWndProc = &StageManager::TriggerWndProc;
    wc.lpszClassName = kStageTriggerClass;
    RegisterClassExW(&wc);

    m_stripHwnd = CreateWindowExW(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kStageStripClass, L"MacDockStageManager", WS_POPUP, 0, 0, 212, 560, nullptr, nullptr, hInst, this);
    m_triggerHwnd = CreateWindowExW(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kStageTriggerClass, L"MacDockStageTrigger", WS_POPUP, 0, 0, 5, 420, nullptr, nullptr, hInst, this);

    if (m_stripHwnd) {
        m_glass.Attach(m_stripHwnd, host, gfx, true);
    }
}

void StageManager::Configure(bool enabled, bool autoHide, int maxGroups, HMONITOR monitor, float dpiScale,
                             const Theme& theme, bool menuBarVisible, bool useMacIcons) {
    const bool wasEnabled = m_enabled;
    const bool iconSettingsChanged =
        m_useMacIcons != useMacIcons || std::fabs(m_dpiScale - std::max(1.0f, dpiScale)) > 0.01f;
    m_enabled = enabled;
    m_autoHide = autoHide;
    m_useMacIcons = useMacIcons;
    if (iconSettingsChanged) m_iconCache.clear();
    m_maxGroups = std::clamp(maxGroups, 3, 6);
    m_monitor = monitor;
    m_dpiScale = std::max(1.0f, dpiScale);
    m_theme = theme;
    m_menuBarVisible = menuBarVisible;

    if (!m_enabled) {
        if (wasEnabled) RestoreAllManagedWindows();
        m_glass.ReleaseSurfaces();
        if (m_stripHwnd) ShowWindow(m_stripHwnd, SW_HIDE);
        if (m_triggerHwnd) ShowWindow(m_triggerHwnd, SW_HIDE);
        return;
    }

    if (!wasEnabled) {
        m_stripHiddenByAutoHide = false;
        m_pointerOverStrip = false;
        m_lastCaptureMs = 0;
        if (!m_apps.empty()) {
            std::vector<std::wstring> keys;
            std::wstring fgKey;
            for (const auto& a : m_apps) {
                keys.push_back(a.key);
                if (a.HasForeground()) fgKey = a.key;
            }
            m_logic.SyncRunningKeys(keys, fgKey);
            CaptureLiveStageSnapshots();
            ApplyStageVisibility();
        }
    }
    RebuildCards();
    if (!wasEnabled) NudgeActiveStageWindowsAwayFromStrip();
    CheckAutoHide();
}

void StageManager::ApplyTheme(const Theme& theme) {
    m_theme = theme;
    m_glass.ApplyTheme(theme, PanelTintAlpha(theme));
    if (m_enabled && m_stripHwnd && !m_cards.empty()) Redraw();
}

bool StageManager::WasRecentlyMinimizedByStage(HWND hwnd) const {
    if (!hwnd) return false;
    auto it = m_recentlyMinimizedByStageMs.find(hwnd);
    if (it == m_recentlyMinimizedByStageMs.end()) return false;
    return (GetTickCount64() - it->second) < 1400;
}

void StageManager::RestoreAllManagedWindows() {
    for (HWND h : m_minimizedByUs) {
        if (h && IsWindow(h) && IsIconic(h)) {
            ShowWindowAsync(h, SW_RESTORE);
        }
    }
    m_minimizedByUs.clear();
    m_recentlyMinimizedByStageMs.clear();
    m_activationGraceUntilMs = 0;
    m_pendingActiveKey.clear();
    SyncGlobalHiddenSet(m_minimizedByUs);
}

void StageManager::CaptureLiveStageSnapshots() {
    if (!m_enabled) return;
    const ULONGLONG now = GetTickCount64();
    const bool allowBatchRefresh = (now - m_lastCaptureMs >= 1400);
    if (allowBatchRefresh) m_lastCaptureMs = now;

    for (const auto& app : m_apps) {
        for (const auto& w : app.windows) {
            if (!w.hwnd || !IsWindow(w.hwnd) || IsIconic(w.hwnd) || !IsWindowVisible(w.hwnd)) continue;
            const bool missing = (m_liveWindowSnapshots.find(w.hwnd) == m_liveWindowSnapshots.end());
            if (!missing && !allowBatchRefresh && !w.foreground) continue;
            // 仅对首次缺少缩略图的非前台窗口使用 PrintWindow，避免常规更新卡死主线程
            IconBitmap cap = CaptureWindowThumb(w.hwnd, missing);
            if (!cap.Empty()) {
                m_liveWindowSnapshots[w.hwnd] = std::move(cap);
            }
        }
    }
    for (auto it = m_liveWindowSnapshots.begin(); it != m_liveWindowSnapshots.end();) {
        if (!IsWindow(it->first)) it = m_liveWindowSnapshots.erase(it);
        else ++it;
    }
}

void StageManager::NudgeActiveStageWindowsAwayFromStrip() {
    if (!m_enabled || m_cards.empty() || m_stripHiddenByAutoHide) return;
    // 用户正在拖动窗口时绝不抢夺窗口位置！
    if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) return;

    HMONITOR mon = m_monitor ? m_monitor : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) return;

    const int safeLeft =
        mi.rcWork.left + static_cast<int>(std::ceil((kStripFootprintDip + 8.0f) * m_dpiScale));
    const int maxStageW = std::max(480, static_cast<int>(mi.rcWork.right - safeLeft - 14 * m_dpiScale));

    for (const auto& app : m_apps) {
        if (!m_logic.IsActive(app.key)) continue;
        for (const auto& w : app.windows) {
            if (!w.hwnd || !IsWindow(w.hwnd) || IsIconic(w.hwnd) || IsZoomed(w.hwnd)) continue;
            RECT wr{};
            if (!GetWindowRect(w.hwnd, &wr)) continue;
            if (wr.left < safeLeft && wr.left >= mi.rcMonitor.left - 16) {
                const int curW = std::min(static_cast<int>(wr.right - wr.left), maxStageW);
                const int curH = wr.bottom - wr.top;
                SetWindowPos(w.hwnd, nullptr, safeLeft, wr.top, curW, curH,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
    }
}

void StageManager::UpdateApps(const std::vector<TrackedApp>& apps) {
    m_apps = apps;
    if (!m_enabled) {
        // 台前调度关闭时只同步轻量逻辑键，绝不截图或干预任何窗口！
        std::vector<std::wstring> keys;
        keys.reserve(apps.size());
        std::wstring fgKey;
        for (const auto& a : apps) {
            keys.push_back(a.key);
            if (a.HasForeground()) fgKey = a.key;
        }
        m_logic.SyncRunningKeys(keys, fgKey);
        return;
    }

    CaptureLiveStageSnapshots();

    std::vector<std::wstring> keys;
    keys.reserve(apps.size());
    std::wstring fgKey;
    for (const auto& a : apps) {
        keys.push_back(a.key);
        if (a.HasForeground()) fgKey = a.key;
    }

    // 关键 Bug 修复：用户刚点击台前调度卡片切换舞台后的 900ms 宽限期内，锁定目标为活跃舞台，
    // 防止旧窗口的焦点残留或最小化事件把刚切出来的窗口又立刻最小化回去！
    const ULONGLONG now = GetTickCount64();
    if (now < m_activationGraceUntilMs && !m_pendingActiveKey.empty()) {
        if (fgKey == m_pendingActiveKey) {
            // 新舞台已成功获得前台焦点，可提前结束宽限
            m_activationGraceUntilMs = 0;
        } else {
            fgKey = m_pendingActiveKey;
        }
    }

    m_logic.SyncRunningKeys(keys, fgKey);
    ApplyStageVisibility();
    RebuildCards();
    CheckAutoHide();
}

void StageManager::ActivateAppGroup(const std::wstring& appKey, bool addToStage) {
    if (appKey.empty()) return;
    auto it = std::find_if(m_apps.begin(), m_apps.end(),
                           [&](const TrackedApp& a) { return a.key == appKey; });
    if (it == m_apps.end()) return;

    if (m_enabled) {
        // 进入切换宽限期，锁定目标舞台不被异步焦点事件反杀
        m_pendingActiveKey = appKey;
        m_activationGraceUntilMs = GetTickCount64() + 900;
        m_logic.ActivateGroup(appKey, addToStage);
    }

    // 先恢复并置顶新舞台窗口，再最小化后台窗口（杜绝画面闪退到桌面！）
    for (const auto& w : it->windows) {
        if (w.hwnd && IsWindow(w.hwnd)) {
            m_minimizedByUs.erase(w.hwnd);
            if (IsIconic(w.hwnd)) ShowWindowAsync(w.hwnd, SW_RESTORE);
            Launcher::ActivateWindow(w.hwnd);
        }
    }

    if (m_enabled) {
        ApplyStageVisibility();
        RebuildCards();
        NudgeActiveStageWindowsAwayFromStrip();
        CheckAutoHide();
    }
}

void StageManager::ApplyStageVisibility() {
    if (!m_enabled || m_apps.size() <= 1) return;

    const ULONGLONG now = GetTickCount64();

    // Pass 1：先恢复所有活跃舞台窗口
    for (const auto& app : m_apps) {
        if (!m_logic.IsActive(app.key)) continue;
        for (const auto& w : app.windows) {
            if (!w.hwnd || !IsWindow(w.hwnd)) continue;
            if (m_minimizedByUs.erase(w.hwnd) > 0 && IsIconic(w.hwnd)) {
                ShowWindowAsync(w.hwnd, SW_RESTORE);
            }
        }
    }

    // Pass 2：再将非活跃舞台的窗口收拢至左侧（同时标记给 Genie 跳过吸入动效）
    for (const auto& app : m_apps) {
        if (m_logic.IsActive(app.key)) continue;
        for (const auto& w : app.windows) {
            if (!w.hwnd || !IsWindow(w.hwnd)) continue;
            if (!IsIconic(w.hwnd) && IsWindowVisible(w.hwnd)) {
                if (m_liveWindowSnapshots.find(w.hwnd) == m_liveWindowSnapshots.end()) {
                    IconBitmap cap = CaptureWindowThumb(w.hwnd, true);
                    if (!cap.Empty()) m_liveWindowSnapshots[w.hwnd] = std::move(cap);
                }
                m_recentlyMinimizedByStageMs[w.hwnd] = now;
                ShowWindowAsync(w.hwnd, SW_MINIMIZE);
                m_minimizedByUs.insert(w.hwnd);
            }
        }
    }

    for (auto it = m_minimizedByUs.begin(); it != m_minimizedByUs.end();) {
        if (!*it || !IsWindow(*it)) it = m_minimizedByUs.erase(it);
        else ++it;
    }
    for (auto it = m_recentlyMinimizedByStageMs.begin(); it != m_recentlyMinimizedByStageMs.end();) {
        if (!IsWindow(it->first) || now - it->second > 4000) it = m_recentlyMinimizedByStageMs.erase(it);
        else ++it;
    }
    SyncGlobalHiddenSet(m_minimizedByUs);
}

void StageManager::RebuildCards() {
    m_cards.clear();
    m_hoverIndex = -1;

    if (!m_enabled || !m_stripHwnd || !m_gfx) return;

    const auto inactiveKeys = m_logic.InactiveGroups(m_maxGroups);
    std::vector<const TrackedApp*> groups;
    groups.reserve(inactiveKeys.size());
    for (const auto& key : inactiveKeys) {
        auto it = std::find_if(m_apps.begin(), m_apps.end(),
                               [&](const TrackedApp& a) { return a.key == key; });
        if (it != m_apps.end() && !it->windows.empty()) groups.push_back(&*it);
    }
    if (groups.empty()) {
        ShowWindow(m_stripHwnd, SW_HIDE);
        if (m_triggerHwnd) ShowWindow(m_triggerHwnd, SW_HIDE);
        return;
    }

    const int iconPx = std::clamp(static_cast<int>(std::lround(32.0f * m_dpiScale)), 32, 128);
    for (const auto* app : groups) {
        GroupCard card;
        card.appKey = app->key;
        card.appName = app->displayName;
        card.exePath = app->exePath;
        card.aumid = app->aumid;
        for (const auto& w : app->windows) {
            if (w.hwnd && IsWindow(w.hwnd)) card.hwnds.push_back(w.hwnd);
        }
        if (card.hwnds.empty()) continue;

        if (auto sIt = m_liveWindowSnapshots.find(card.hwnds[0]); sIt != m_liveWindowSnapshots.end()) {
            card.windowSnap = sIt->second;
        }
        if (card.hwnds.size() > 1) {
            if (auto bIt = m_liveWindowSnapshots.find(card.hwnds[1]); bIt != m_liveWindowSnapshots.end()) {
                card.backWindowSnap = bIt->second;
            }
        }

        auto icIt = m_iconCache.find(app->key);
        if (icIt == m_iconCache.end()) {
            IconBitmap icon;
            if (!app->exePath.empty()) {
                const std::wstring exeName = std::filesystem::path(app->exePath).filename().wstring();
                icon = WhiteSurIcons::TryGet(exeName, iconPx);
            }
            if (icon.Empty() && m_useMacIcons) {
                const std::wstring target =
                    !app->aumid.empty() ? (L"shell:AppsFolder\\" + app->aumid) : app->exePath;
                icon = MacAppIcons::TryRenderForTarget(target, app->displayName, iconPx);
            }
            if (icon.Empty()) {
                icon = IconExtractor::ExtractForWindow(card.hwnds[0], app->exePath, app->aumid, iconPx);
            }
            icIt = m_iconCache.emplace(app->key, std::move(icon)).first;
        }
        card.appIcon = icIt->second;
        m_cards.push_back(std::move(card));
    }

    if (m_cards.empty()) {
        ShowWindow(m_stripHwnd, SW_HIDE);
        if (m_triggerHwnd) ShowWindow(m_triggerHwnd, SW_HIDE);
        return;
    }

    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    const bool hasMonitor = GetMonitorInfoW(m_monitor ? m_monitor : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi) != 0;
    const float monitorHeightDip = hasMonitor
                                       ? static_cast<float>(mi.rcMonitor.bottom - mi.rcMonitor.top) / m_dpiScale
                                       : 900.0f;
    const float topOffsetDip = m_menuBarVisible ? 36.0f : 14.0f;
    const float availableHeightDip = std::max(240.0f, monitorHeightDip - topOffsetDip - 82.0f);
    const float count = static_cast<float>(m_cards.size());
    const float fittedCardH =
        (availableHeightDip - kPanelPad * 2.0f - kCardGap * (count - 1.0f)) / count;
    const float cardH = std::clamp(kMaxCardH, kMinCardH, fittedCardH);
    const float panelW = kPanelPad * 2.0f + kCardW;
    const float panelH = kPanelPad * 2.0f + count * cardH + (count - 1.0f) * kCardGap;

    for (size_t i = 0; i < m_cards.size(); ++i) {
        auto& card = m_cards[i];
        card.xDip = kPanelPad;
        card.yDip = kPanelPad + static_cast<float>(i) * (cardH + kCardGap);
        card.wDip = kCardW;
        card.hDip = cardH;
    }

    m_winW = std::max(120, static_cast<int>(std::ceil((panelW + kShadowPad * 2.0f) * m_dpiScale)));
    m_winH = std::max(120, static_cast<int>(std::ceil((panelH + kShadowPad * 2.0f) * m_dpiScale)));
    m_glass.ConfigureCard(panelW, panelH, kShadowPad, kPanelRadius, m_dpiScale, m_theme, 28.0f,
                          PanelTintAlpha(m_theme));

    if (m_gfx->DWriteFactory()) {
        m_badgeFmt = nullptr;
        m_tipFmt = nullptr;
        m_labelFmt = nullptr;
        m_gfx->DWriteFactory()->CreateTextFormat(L"Microsoft YaHei UI", nullptr, DWRITE_FONT_WEIGHT_BOLD,
                                                 DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                                 10.0f * m_dpiScale, L"zh-CN", m_badgeFmt.put());
        if (m_badgeFmt) {
            m_badgeFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_badgeFmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
        m_gfx->DWriteFactory()->CreateTextFormat(L"Microsoft YaHei UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                                 DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                                 10.5f * m_dpiScale, L"zh-CN", m_tipFmt.put());
        if (m_tipFmt) {
            m_tipFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_tipFmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            m_tipFmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
        m_gfx->DWriteFactory()->CreateTextFormat(L"Microsoft YaHei UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                                 DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                                 11.0f * m_dpiScale, L"zh-CN", m_labelFmt.put());
        if (m_labelFmt) {
            m_labelFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            m_labelFmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            m_labelFmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
    }

    Redraw();
    UpdateStripPlacement();
}

void StageManager::CheckAutoHide() {
    if (!m_enabled || !m_stripHwnd || m_cards.empty()) return;

    // 实时校验鼠标是否仍在左侧台前调度条区域内，避免触边唤出后悬停标志卡死
    if (m_pointerOverStrip && IsWindowVisible(m_stripHwnd)) {
        POINT curPt{};
        RECT stripRc{};
        if (GetCursorPos(&curPt) && GetWindowRect(m_stripHwnd, &stripRc)) {
            if (curPt.x > stripRc.right + static_cast<int>(18.0f * m_dpiScale) ||
                curPt.y < stripRc.top - 18 || curPt.y > stripRc.bottom + 18) {
                m_pointerOverStrip = false;
            }
        }
    }

    bool shouldHide = false;
    if (m_autoHide && !m_pointerOverStrip) {
        HMONITOR mon = m_monitor ? m_monitor : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(mon, &mi)) {
            const int leftZone =
                mi.rcWork.left + static_cast<int>(std::ceil((kStripFootprintDip + 8.0f) * m_dpiScale));
            for (const auto& app : m_apps) {
                if (!m_logic.IsActive(app.key)) continue;
                for (const auto& w : app.windows) {
                    if (!w.hwnd || !IsWindow(w.hwnd) || IsIconic(w.hwnd) || !IsWindowVisible(w.hwnd)) continue;
                    if (IsZoomed(w.hwnd)) {
                        shouldHide = true;
                        break;
                    }
                    RECT wr{};
                    if (GetWindowRect(w.hwnd, &wr) && wr.left < leftZone) {
                        shouldHide = true;
                        break;
                    }
                }
                if (shouldHide) break;
            }
        }
    }

    if (shouldHide != m_stripHiddenByAutoHide) {
        m_stripHiddenByAutoHide = shouldHide;
        UpdateStripPlacement();
    }
}

void StageManager::UpdateStripPlacement() {
    if (!m_stripHwnd || !m_enabled || m_cards.empty()) return;

    HMONITOR mon = m_monitor ? m_monitor : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);

    const int topOffset = static_cast<int>(std::lround((m_menuBarVisible ? 36.0f : 14.0f) * m_dpiScale));
    const int availH = (mi.rcMonitor.bottom - mi.rcMonitor.top) - topOffset - static_cast<int>(82.0f * m_dpiScale);
    const int stripY = mi.rcMonitor.top + topOffset + std::max(0, (availH - m_winH) / 2);
    const int stripX = mi.rcMonitor.left + static_cast<int>(std::lround(4.0f * m_dpiScale));

    if (m_stripHiddenByAutoHide) {
        ShowWindow(m_stripHwnd, SW_HIDE);
        if (m_triggerHwnd) {
            SetWindowPos(m_triggerHwnd, HWND_TOPMOST, mi.rcMonitor.left, stripY, 5, std::max(180, m_winH),
                         SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
    } else {
        if (m_triggerHwnd) ShowWindow(m_triggerHwnd, SW_HIDE);
        SetWindowPos(m_stripHwnd, HWND_TOPMOST, stripX, stripY, m_winW, m_winH,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
}

void StageManager::Redraw() {
    if (!m_enabled || m_cards.empty()) return;
    const float s = m_dpiScale;
    const float wPx = m_glass.CardWidthPx();
    const float hPx = m_glass.CardHeightPx();
    const float line = std::max(1.0f, std::round(s));

    m_glass.DrawForeground([&](ID2D1DeviceContext* ctx) {
        ctx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

        winrt::com_ptr<ID2D1SolidColorBrush> panelStroke, cardBg, cardHover, backBg, previewBg;
        winrt::com_ptr<ID2D1SolidColorBrush> accentB, textB, secondaryB, badgeBg, onAccentB, iconFallbackBg;
        ctx->CreateSolidColorBrush(CardStroke(m_theme), panelStroke.put());
        ctx->CreateSolidColorBrush(CardFill(m_theme, false), cardBg.put());
        ctx->CreateSolidColorBrush(CardFill(m_theme, true), cardHover.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(0.16f, 0.16f, 0.16f, 0.94f)
                                                : D2D1::ColorF(0.90f, 0.90f, 0.90f, 0.94f),
                                   backBg.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(0.08f, 0.08f, 0.08f, 0.72f)
                                                : D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.045f),
                                   previewBg.put());
        ctx->CreateSolidColorBrush(kAccent, accentB.put());
        ctx->CreateSolidColorBrush(m_theme.tooltipText.ToD2D(), textB.put());
        D2D1_COLOR_F secondary = m_theme.tooltipText.ToD2D();
        secondary.a *= 0.68f;
        ctx->CreateSolidColorBrush(secondary, secondaryB.put());
        ctx->CreateSolidColorBrush(kAccent, badgeBg.put());
        ctx->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), onAccentB.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.10f)
                                                : D2D1::ColorF(0, 0, 0, 0.055f),
                                   iconFallbackBg.put());

        const float panelInset = line * 0.5f;
        ctx->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(panelInset, panelInset, wPx - panelInset, hPx - panelInset),
                              kPanelRadius * s - panelInset, kPanelRadius * s - panelInset),
            panelStroke.get(), line);

        for (size_t i = 0; i < m_cards.size(); ++i) {
            const auto& c = m_cards[i];
            const bool hov = static_cast<int>(i) == m_hoverIndex;
            const float x = c.xDip * s;
            const float y = c.yDip * s;
            const float w = c.wDip * s;
            const float h = c.hDip * s;
            const D2D1_RECT_F rc = D2D1::RectF(x, y, x + w, y + h);
            const float radius = 8.0f * s;

            if (c.hwnds.size() > 1) {
                const D2D1_RECT_F backRc = D2D1::RectF(x + 5.0f * s, y - 3.0f * s,
                                                        x + w, y + h - 4.0f * s);
                ctx->FillRoundedRectangle(D2D1::RoundedRect(backRc, radius, radius), backBg.get());
                ctx->DrawRoundedRectangle(D2D1::RoundedRect(backRc, radius, radius), panelStroke.get(), line);
                const D2D1_RECT_F backPreview = D2D1::RectF(
                    backRc.left + 6.0f * s, backRc.top + 6.0f * s,
                    backRc.right - 6.0f * s, backRc.bottom - 30.0f * s);
                ctx->FillRoundedRectangle(D2D1::RoundedRect(backPreview, 5.0f * s, 5.0f * s),
                                          previewBg.get());
                ctx->DrawRoundedRectangle(D2D1::RoundedRect(backPreview, 5.0f * s, 5.0f * s),
                                          panelStroke.get(), line);
                DrawWindowPreview(ctx, c.backWindowSnap.Empty() ? c.windowSnap : c.backWindowSnap,
                                  backPreview, 5.0f * s, 0.78f);
            }

            ctx->FillRoundedRectangle(D2D1::RoundedRect(rc, radius, radius),
                                      hov ? cardHover.get() : cardBg.get());
            ctx->DrawRoundedRectangle(D2D1::RoundedRect(rc, radius, radius),
                                      hov ? accentB.get() : panelStroke.get(), line);
            if (hov) {
                ctx->FillRoundedRectangle(
                    D2D1::RoundedRect(D2D1::RectF(x + 2.0f * s, y + 18.0f * s,
                                                  x + 5.0f * s, y + h - 18.0f * s),
                                      1.5f * s, 1.5f * s),
                    accentB.get());
            }

            const D2D1_RECT_F preview = D2D1::RectF(x + 8.0f * s, y + 8.0f * s,
                                                    x + w - 8.0f * s, y + h - 44.0f * s);
            ctx->FillRoundedRectangle(D2D1::RoundedRect(preview, 5.0f * s, 5.0f * s), previewBg.get());
            ctx->DrawRoundedRectangle(D2D1::RoundedRect(preview, 5.0f * s, 5.0f * s), panelStroke.get(), line);
            if (!c.windowSnap.Empty()) {
                DrawWindowPreview(ctx, c.windowSnap, preview, 5.0f * s);
            } else if (m_tipFmt && !c.appName.empty()) {
                ctx->DrawTextW(c.appName.c_str(), static_cast<UINT32>(c.appName.size()), m_tipFmt.get(),
                               preview, secondaryB.get());
            }

            const float iconSize = 24.0f * s;
            const D2D1_RECT_F iconRc = D2D1::RectF(x + 10.0f * s, y + h - 32.0f * s,
                                                   x + 10.0f * s + iconSize, y + h - 8.0f * s);
            if (!c.appIcon.Empty()) {
                DrawAppIcon(ctx, c.appIcon, iconRc);
            } else {
                ctx->FillRoundedRectangle(D2D1::RoundedRect(iconRc, 5.0f * s, 5.0f * s),
                                          iconFallbackBg.get());
                if (m_badgeFmt && !c.appName.empty()) {
                    const std::wstring initial = c.appName.substr(0, 1);
                    ctx->DrawTextW(initial.c_str(), static_cast<UINT32>(initial.size()), m_badgeFmt.get(),
                                   iconRc, textB.get());
                }
            }

            const bool multi = c.hwnds.size() > 1;
            if (m_labelFmt && !c.appName.empty()) {
                ctx->DrawTextW(c.appName.c_str(), static_cast<UINT32>(c.appName.size()), m_labelFmt.get(),
                               D2D1::RectF(x + 40.0f * s, y + h - 34.0f * s,
                                           x + w - (multi ? 30.0f : 10.0f) * s, y + h - 6.0f * s),
                               textB.get());
            }

            if (multi && m_badgeFmt) {
                const float bx = x + w - 16.0f * s;
                const float by = y + h - 20.0f * s;
                const float br = 9.0f * s;
                ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(bx, by), br, br), badgeBg.get());
                const std::wstring count = std::to_wstring(c.hwnds.size());
                ctx->DrawTextW(count.c_str(), static_cast<UINT32>(count.size()), m_badgeFmt.get(),
                               D2D1::RectF(bx - br, by - br, bx + br, by + br), onAccentB.get());
            }
        }
    });
}

int StageManager::HitTestCard(float lx, float ly) const {
    for (size_t i = 0; i < m_cards.size(); ++i) {
        const auto& c = m_cards[i];
        if (lx >= c.xDip && lx <= c.xDip + c.wDip && ly >= c.yDip && ly <= c.yDip + c.hDip) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

LRESULT CALLBACK StageManager::StripWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    StageManager* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<StageManager*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<StageManager*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleStripMessage(hwnd, msg, wParam, lParam)
                : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK StageManager::TriggerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    StageManager* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<StageManager*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<StageManager*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleTriggerMessage(hwnd, msg, wParam, lParam)
                : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT StageManager::HandleTriggerMessage(HWND, UINT msg, WPARAM, LPARAM) {
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg == WM_MOUSEMOVE && m_stripHiddenByAutoHide) {
        m_pointerOverStrip = true;
        m_stripHiddenByAutoHide = false;
        UpdateStripPlacement();
        return 0;
    }
    return 0;
}

LRESULT StageManager::HandleStripMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        case WM_MOUSEMOVE: {
            if (!m_pointerOverStrip) {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&tme);
                m_pointerOverStrip = true;
            }
            const float padDip = m_glass.ShadowPadPx() / m_dpiScale;
            const float lx = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale - padDip;
            const float ly = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale - padDip;
            const int hit = HitTestCard(lx, ly);
            if (hit != m_hoverIndex) {
                m_hoverIndex = hit;
                Redraw();
            }
            return 0;
        }

        case WM_MOUSELEAVE:
            m_pointerOverStrip = false;
            if (m_hoverIndex != -1) {
                m_hoverIndex = -1;
                Redraw();
            }
            CheckAutoHide();
            return 0;

        case WM_LBUTTONUP: {
            const float padDip = m_glass.ShadowPadPx() / m_dpiScale;
            const float lx = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale - padDip;
            const float ly = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale - padDip;
            const int hit = HitTestCard(lx, ly);
            if (hit >= 0 && static_cast<size_t>(hit) < m_cards.size()) {
                const bool shiftHeld = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                ActivateAppGroup(m_cards[hit].appKey, shiftHeld);
            }
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
