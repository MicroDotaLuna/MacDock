#include "pch.h"

#include "core/MathUtil.h"
#include "render/CompositionHost.h"
#include "render/GraphicsDevice.h"
#include "stage/StageSwitcherOverlay.h"
#include "ui/WhiteSurIcons.h"

namespace {

constexpr wchar_t kSwitcherClass[] = L"MacDockStageSwitcher";
constexpr int kEscapeHotkeyId = 0x4D41;
constexpr float kShadowPad = 18.0f;
constexpr float kPanelRadius = 10.0f;
constexpr float kCardW = 192.0f;
constexpr float kCardH = 146.0f;
constexpr float kGap = 14.0f;
const D2D1_COLOR_F kAccent = D2D1::ColorF(0.0f, 120.0f / 255.0f, 215.0f / 255.0f, 1.0f);

float PanelTintAlpha(const Theme& theme) {
    if (!theme.transparency) return 0.96f;
    return theme.dark ? 0.80f : 0.84f;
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

StageSwitcherOverlay::~StageSwitcherOverlay() {
    UnregisterEscapeHotkey();
    UnregisterThumbnails();
    if (m_hwnd) DestroyWindow(m_hwnd);
}

void StageSwitcherOverlay::Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx,
                                      CommitCallback onCommit) {
    m_onCommit = std::move(onCommit);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpfnWndProc = &StageSwitcherOverlay::WndProc;
    wc.lpszClassName = kSwitcherClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kSwitcherClass, L"MacDockStageSwitcher", WS_POPUP, 0, 0, 680, 260, nullptr, nullptr, hInst, this);
    if (!m_hwnd) return;

    // targetTopmost=false，确保 DwmRegisterThumbnail 实时窗口缩略图可直接叠加渲染在卡片上
    m_glass.Attach(m_hwnd, host, gfx, false);
}

void StageSwitcherOverlay::UnregisterEscapeHotkey() {
    if (m_hwnd && m_escapeHotkeyRegistered) UnregisterHotKey(m_hwnd, kEscapeHotkeyId);
    m_escapeHotkeyRegistered = false;
}

void StageSwitcherOverlay::UnregisterThumbnails() {
    for (auto& c : m_cards) {
        if (c.thumb) {
            DwmUnregisterThumbnail(c.thumb);
            c.thumb = nullptr;
        }
    }
}

void StageSwitcherOverlay::Step(const std::vector<TrackedApp>& apps, bool reverse, HMONITOR monitor,
                                float dpiScale, const Theme& theme) {
    if (!m_hwnd) return;

    if (m_visible && !m_cards.empty()) {
        const int n = static_cast<int>(m_cards.size());
        m_selectedIndex = (m_selectedIndex + (reverse ? n - 1 : 1)) % n;
        Redraw();
        return;
    }

    UnregisterThumbnails();
    m_cards.clear();
    m_theme = theme;
    m_dpiScale = std::max(1.0f, dpiScale);

    std::vector<TrackedApp> list;
    for (const auto& a : apps) {
        if (!a.windows.empty()) list.push_back(a);
        if (list.size() >= 8) break;
    }
    if (list.empty()) return;

    HMONITOR mon = monitor ? monitor : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    const float monWDip = static_cast<float>(mi.rcWork.right - mi.rcWork.left) / m_dpiScale;

    const int maxCols = std::clamp(static_cast<int>((monWDip - 96.0f) / (kCardW + kGap)), 2, 5);
    const int count = static_cast<int>(list.size());
    const int cols = std::min(count, maxCols);
    const int rows = (count + cols - 1) / cols;

    m_panelW = 36.0f + cols * kCardW + (cols - 1) * kGap;
    m_panelH = 88.0f + rows * kCardH + (rows - 1) * kGap;

    m_glass.ConfigureCard(m_panelW, m_panelH, kShadowPad, kPanelRadius, m_dpiScale, m_theme, 28.0f,
                          PanelTintAlpha(m_theme));
    m_headerFmt =
        m_glass.CreateTextFormat(14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_titleFmt = m_glass.CreateTextFormat(12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_hintFmt = m_glass.CreateTextFormat(10.5f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_CENTER, true);

    const float padPx = m_glass.ShadowPadPx();
    for (int i = 0; i < count; ++i) {
        const int r = i / cols;
        const int c = i % cols;
        CardSlot slot;
        slot.app = list[i];
        slot.xDip = 18.0f + c * (kCardW + kGap);
        slot.yDip = 44.0f + r * (kCardH + kGap);
        slot.wDip = kCardW;
        slot.hDip = kCardH;

        HWND src = slot.app.PrimaryHwnd();
        const int iconPx = std::clamp(static_cast<int>(std::lround(28.0f * m_dpiScale)), 32, 96);
        if (!slot.app.exePath.empty()) {
            const std::wstring exeName = std::filesystem::path(slot.app.exePath).filename().wstring();
            slot.appIcon = WhiteSurIcons::TryGet(exeName, iconPx);
        }
        if (slot.appIcon.Empty() && src && IsWindow(src)) {
            slot.appIcon = IconExtractor::ExtractForWindow(src, slot.app.exePath, slot.app.aumid, iconPx);
        }
        if (src && IsWindow(src)) {
            if (SUCCEEDED(DwmRegisterThumbnail(m_hwnd, src, &slot.thumb)) && slot.thumb) {
                SIZE srcSize{};
                DwmQueryThumbnailSourceSize(slot.thumb, &srcSize);
                const float areaX = padPx + (slot.xDip + 8.0f) * m_dpiScale;
                const float areaY = padPx + (slot.yDip + 8.0f) * m_dpiScale;
                const float areaW = (slot.wDip - 16.0f) * m_dpiScale;
                const float areaH = (slot.hDip - 42.0f) * m_dpiScale;
                float dstW = areaW;
                float dstH = areaH;
                if (srcSize.cx > 0 && srcSize.cy > 0) {
                    const float ar = static_cast<float>(srcSize.cx) / static_cast<float>(srcSize.cy);
                    if (areaW / areaH > ar) {
                        dstH = areaH;
                        dstW = areaH * ar;
                    } else {
                        dstW = areaW;
                        dstH = areaW / ar;
                    }
                }
                const float ox = areaX + (areaW - dstW) * 0.5f;
                const float oy = areaY + (areaH - dstH) * 0.5f;
                DWM_THUMBNAIL_PROPERTIES props{};
                props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_OPACITY | DWM_TNP_VISIBLE |
                                DWM_TNP_SOURCECLIENTAREAONLY;
                props.rcDestination = {static_cast<LONG>(std::lround(ox)), static_cast<LONG>(std::lround(oy)),
                                       static_cast<LONG>(std::lround(ox + dstW)),
                                       static_cast<LONG>(std::lround(oy + dstH))};
                props.opacity = 248;
                props.fVisible = TRUE;
                props.fSourceClientAreaOnly = FALSE;
                DwmUpdateThumbnailProperties(slot.thumb, &props);
            }
        }
        m_cards.push_back(std::move(slot));
    }

    // 默认选中下一个窗口（与原生 Alt+Tab 习惯一致）
    m_selectedIndex = (m_cards.size() > 1) ? (reverse ? static_cast<int>(m_cards.size()) - 1 : 1) : 0;

    const int left = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - m_glass.WindowWidthPx()) / 2;
    const int top = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - m_glass.WindowHeightPx()) / 2;

    Redraw();
    SetWindowPos(m_hwnd, HWND_TOPMOST, left, top, m_glass.WindowWidthPx(), m_glass.WindowHeightPx(),
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    m_visible = true;
    UnregisterEscapeHotkey();
    m_escapeHotkeyRegistered = RegisterHotKey(m_hwnd, kEscapeHotkeyId, 0, VK_ESCAPE) != 0;
}

void StageSwitcherOverlay::Commit() {
    if (!m_visible) return;
    TrackedApp chosen;
    bool hasChosen = false;
    if (m_selectedIndex >= 0 && static_cast<size_t>(m_selectedIndex) < m_cards.size()) {
        chosen = m_cards[m_selectedIndex].app;
        hasChosen = true;
    }
    Cancel();
    if (hasChosen && m_onCommit) {
        m_onCommit(chosen);
    }
}

void StageSwitcherOverlay::Cancel() {
    UnregisterEscapeHotkey();
    if (!m_visible) return;
    m_visible = false;
    UnregisterThumbnails();
    m_cards.clear();
    ShowWindow(m_hwnd, SW_HIDE);
    m_glass.ReleaseSurfaces();
}

int StageSwitcherOverlay::HitTestCard(float lx, float ly) const {
    for (size_t i = 0; i < m_cards.size(); ++i) {
        const auto& c = m_cards[i];
        if (lx >= c.xDip && lx <= c.xDip + c.wDip && ly >= c.yDip && ly <= c.yDip + c.hDip) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void StageSwitcherOverlay::Redraw() {
    const float s = m_dpiScale;
    const float wPx = m_glass.CardWidthPx();
    const float hPx = m_glass.CardHeightPx();
    const float rPx = std::round(kPanelRadius * s);
    const float line = std::max(1.0f, std::round(1.0f * s));

    m_glass.DrawForeground([&](ID2D1DeviceContext* ctx) {
        ctx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

        winrt::com_ptr<ID2D1SolidColorBrush> panelStroke, cardBg, selectedBg, previewBg;
        winrt::com_ptr<ID2D1SolidColorBrush> accentB, textB, subB, iconBg;
        const D2D1_COLOR_F stroke = m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.10f)
                                                  : D2D1::ColorF(0, 0, 0, 0.075f);
        ctx->CreateSolidColorBrush(stroke, panelStroke.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(0.195f, 0.195f, 0.195f, 0.96f)
                                                : D2D1::ColorF(1, 1, 1, 0.94f),
                                   cardBg.put());
        ctx->CreateSolidColorBrush(D2D1::ColorF(0.0f, 120.0f / 255.0f, 215.0f / 255.0f, 0.10f),
                                   selectedBg.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(0.06f, 0.06f, 0.06f, 0.70f)
                                                : D2D1::ColorF(0, 0, 0, 0.035f),
                                   previewBg.put());
        ctx->CreateSolidColorBrush(kAccent, accentB.put());
        ctx->CreateSolidColorBrush(m_theme.tooltipText.ToD2D(), textB.put());
        D2D1_COLOR_F secondary = m_theme.tooltipText.ToD2D();
        secondary.a *= 0.64f;
        ctx->CreateSolidColorBrush(secondary, subB.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.10f)
                                                : D2D1::ColorF(0, 0, 0, 0.055f),
                                   iconBg.put());

        const float o = line * 0.5f;
        ctx->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(o, o, wPx - o, hPx - o), rPx - o, rPx - o),
                                  panelStroke.get(), line);
        ctx->DrawLine(D2D1::Point2F(18.0f * s, 43.5f * s),
                      D2D1::Point2F((m_panelW - 18.0f) * s, 43.5f * s), panelStroke.get(), line);

        ctx->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(20.0f * s, 16.0f * s, 23.0f * s, 30.0f * s),
                              1.5f * s, 1.5f * s),
            accentB.get());
        if (m_headerFmt) {
            const std::wstring header = L"任务切换  ·  " + std::to_wstring(m_cards.size()) + L" 个应用组";
            ctx->DrawTextW(header.c_str(), static_cast<UINT32>(header.size()), m_headerFmt.get(),
                           D2D1::RectF(32.0f * s, 9.0f * s, (m_panelW - 20.0f) * s, 37.0f * s),
                           textB.get());
        }

        for (size_t i = 0; i < m_cards.size(); ++i) {
            const auto& c = m_cards[i];
            const bool sel = static_cast<int>(i) == m_selectedIndex;
            const D2D1_RECT_F rc =
                D2D1::RectF(c.xDip * s, c.yDip * s, (c.xDip + c.wDip) * s, (c.yDip + c.hDip) * s);
            const float radius = 8.0f * s;
            ctx->FillRoundedRectangle(D2D1::RoundedRect(rc, radius, radius),
                                      sel ? selectedBg.get() : cardBg.get());
            ctx->DrawRoundedRectangle(D2D1::RoundedRect(rc, radius, radius),
                                      sel ? accentB.get() : panelStroke.get(), line);

            const D2D1_RECT_F preview = D2D1::RectF(rc.left + 8.0f * s, rc.top + 8.0f * s,
                                                    rc.right - 8.0f * s, rc.bottom - 42.0f * s);
            ctx->FillRoundedRectangle(D2D1::RoundedRect(preview, 5.0f * s, 5.0f * s), previewBg.get());
            ctx->DrawRoundedRectangle(D2D1::RoundedRect(preview, 5.0f * s, 5.0f * s), panelStroke.get(), line);

            const float iconSize = 22.0f * s;
            const D2D1_RECT_F iconRc = D2D1::RectF(rc.left + 12.0f * s, rc.bottom - 31.0f * s,
                                                   rc.left + 12.0f * s + iconSize, rc.bottom - 9.0f * s);
            if (!c.appIcon.Empty()) {
                DrawAppIcon(ctx, c.appIcon, iconRc);
            } else {
                ctx->FillRoundedRectangle(D2D1::RoundedRect(iconRc, 5.0f * s, 5.0f * s), iconBg.get());
                if (m_hintFmt && !c.app.displayName.empty()) {
                    const std::wstring initial = c.app.displayName.substr(0, 1);
                    ctx->DrawTextW(initial.c_str(), static_cast<UINT32>(initial.size()), m_hintFmt.get(),
                                   iconRc, textB.get());
                }
            }

            if (m_titleFmt) {
                std::wstring label = c.app.displayName;
                if (c.app.windows.size() > 1) {
                    label += L" (" + std::to_wstring(c.app.windows.size()) + L")";
                }
                ctx->DrawTextW(label.c_str(), static_cast<UINT32>(label.size()), m_titleFmt.get(),
                               D2D1::RectF(rc.left + 42.0f * s, rc.bottom - 32.0f * s,
                                           rc.right - 10.0f * s, rc.bottom - 6.0f * s),
                               textB.get());
            }
        }

        if (m_hintFmt) {
            const wchar_t* hint = L"Tab / Shift+Tab 切换  ·  松开 Alt 确认  ·  Esc 取消";
            ctx->DrawTextW(hint, static_cast<UINT32>(wcslen(hint)), m_hintFmt.get(),
                           D2D1::RectF(14.0f * s, (m_panelH - 30.0f) * s, (m_panelW - 14.0f) * s,
                                       (m_panelH - 8.0f) * s),
                           subB.get());
        }
    });
}

LRESULT CALLBACK StageSwitcherOverlay::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    StageSwitcherOverlay* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<StageSwitcherOverlay*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<StageSwitcherOverlay*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleMessage(hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT StageSwitcherOverlay::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        case WM_HOTKEY:
            if (wParam == kEscapeHotkeyId) {
                Cancel();
                return 0;
            }
            break;

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                Cancel();
                return 0;
            }
            break;

        case WM_MOUSEMOVE: {
            const float padDip = m_glass.ShadowPadPx() / m_dpiScale;
            const float lx = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale - padDip;
            const float ly = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale - padDip;
            const int hit = HitTestCard(lx, ly);
            if (hit >= 0 && hit != m_selectedIndex) {
                m_selectedIndex = hit;
                Redraw();
            }
            return 0;
        }

        case WM_LBUTTONUP: {
            const float padDip = m_glass.ShadowPadPx() / m_dpiScale;
            const float lx = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale - padDip;
            const float ly = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale - padDip;
            const int hit = HitTestCard(lx, ly);
            if (hit >= 0) {
                m_selectedIndex = hit;
                Commit();
            } else {
                Cancel();
            }
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
