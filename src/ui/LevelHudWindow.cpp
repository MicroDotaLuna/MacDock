#include "pch.h"

#include "core/MathUtil.h"
#include "render/CompositionHost.h"
#include "render/GraphicsDevice.h"
#include "render/LiquidGlass.h"
#include "ui/LevelHudWindow.h"

#ifndef DWMWA_USE_HOSTBACKDROPBRUSH
#define DWMWA_USE_HOSTBACKDROPBRUSH 17
#endif

namespace {
constexpr wchar_t kHudClass[] = L"MacDockLevelHud";
constexpr UINT_PTR kTimerHide = 1;
constexpr float kCardW = 178.0f;
constexpr float kCardH = 64.0f;
constexpr float kShadowPad = 10.0f;
}  // namespace

LevelHudWindow::~LevelHudWindow() { Shutdown(); }

void LevelHudWindow::Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx) {
    m_host = &host;
    m_gfx = &gfx;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpfnWndProc = &LevelHudWindow::WndProc;
    wc.lpszClassName = kHudClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kHudClass,
        L"MacDockLevelHud", WS_POPUP, 0, 0, 200, 84, nullptr, nullptr, hInst, this);
    if (!m_hwnd) return;

    const BOOL enableBackdrop = TRUE;
    DwmSetWindowAttribute(m_hwnd, DWMWA_USE_HOSTBACKDROPBRUSH, &enableBackdrop, sizeof(enableBackdrop));
    m_glass.Attach(m_hwnd, host, gfx, true);
}

void LevelHudWindow::Show(const Theme& theme, float dpiScale, int anchorScreenX, int anchorBottomPx,
                          bool brightness, int percent) {
    if (!m_hwnd) return;
    m_theme = theme;
    m_dpiScale = std::max(1.0f, dpiScale);
    m_brightness = brightness;
    m_percent = mathx::Clamp(percent, 0, 100);

    m_glass.ConfigureCard(kCardW, kCardH, kShadowPad, 16.0f, m_dpiScale, m_theme, 24.0f,
                          m_theme.dark ? 0.80f : 0.88f);

    if (!m_titleFmt) {
        m_titleFmt = m_glass.CreateTextFormat(11.5f, DWRITE_FONT_WEIGHT_MEDIUM,
                                              DWRITE_TEXT_ALIGNMENT_LEADING, true);
        m_pctFmt = m_glass.CreateTextFormat(17.0f, DWRITE_FONT_WEIGHT_BOLD,
                                            DWRITE_TEXT_ALIGNMENT_TRAILING, false);
        if (m_gfx && m_gfx->DWriteFactory()) {
            m_gfx->DWriteFactory()->CreateTextFormat(
                L"Segoe Fluent Icons", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL, 17.0f * m_dpiScale, L"", m_iconFmt.put());
            if (m_iconFmt) {
                m_iconFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                m_iconFmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            }
        }
    }

    const int winW = m_glass.WindowWidthPx();
    const int winH = m_glass.WindowHeightPx();
    const int padPx = static_cast<int>(m_glass.ShadowPadPx());
    int left = anchorScreenX - winW / 2;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromPoint(POINT{anchorScreenX, anchorBottomPx}, MONITOR_DEFAULTTONEAREST), &mi);
    left = std::clamp(left, static_cast<int>(mi.rcWork.left) + 4 - padPx,
                      static_cast<int>(mi.rcWork.right) - winW + padPx - 4);
    const int top = anchorBottomPx + static_cast<int>(6.0f * m_dpiScale) - padPx;
    SetWindowPos(m_hwnd, HWND_TOPMOST, left, top, winW, winH, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    Redraw();
    SetTimer(m_hwnd, kTimerHide, 1100, nullptr);
}

void LevelHudWindow::Hide() {
    if (!m_hwnd) return;
    KillTimer(m_hwnd, kTimerHide);
    ShowWindow(m_hwnd, SW_HIDE);
    m_glass.ReleaseSurfaces();
}

void LevelHudWindow::Shutdown() {
    if (m_hwnd) {
        KillTimer(m_hwnd, kTimerHide);
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
}

void LevelHudWindow::Redraw() {
    if (!m_hwnd) return;
    const float s = m_dpiScale;
    const float wPx = m_glass.CardWidthPx();
    const float hPx = m_glass.CardHeightPx();
    const float rPx = std::round(16.0f * s);

    m_glass.DrawForeground([&](ID2D1DeviceContext* ctx) {
        ctx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        LiquidGlass::DrawGlassShell(ctx, D2D1::RectF(0.0f, 0.0f, wPx, hPx), rPx, m_theme.dark, s);

        winrt::com_ptr<ID2D1SolidColorBrush> textB, subB, accentB, trackB, whiteB;
        ctx->CreateSolidColorBrush(m_theme.tooltipText.ToD2D(), textB.put());
        D2D1_COLOR_F sub = m_theme.tooltipText.ToD2D();
        sub.a *= 0.60f;
        ctx->CreateSolidColorBrush(sub, subB.put());
        ctx->CreateSolidColorBrush(D2D1::ColorF(0.0f, 0.47f, 0.84f, 0.98f), accentB.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.16f)
                                                : D2D1::ColorF(0, 0, 0, 0.10f), trackB.put());
        ctx->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.98f), whiteB.put());

        if (m_iconFmt) {
            const wchar_t glyph = m_brightness ? 0xE706 : 0xE767;
            const wchar_t text[2] = {glyph, L'\0'};
            ctx->DrawTextW(text, 1, m_iconFmt.get(),
                           D2D1::RectF(16.0f * s, 8.0f * s, 46.0f * s, 38.0f * s), accentB.get());
        }
        if (m_titleFmt) {
            const wchar_t* label = m_brightness ? L"显示器亮度" : L"声音";
            ctx->DrawTextW(label, static_cast<UINT32>(wcslen(label)), m_titleFmt.get(),
                           D2D1::RectF(48.0f * s, 10.0f * s, 120.0f * s, 32.0f * s), subB.get());
        }
        if (m_pctFmt) {
            const std::wstring pct = std::to_wstring(m_percent) + L"%";
            ctx->DrawTextW(pct.c_str(), static_cast<UINT32>(pct.size()), m_pctFmt.get(),
                           D2D1::RectF(110.0f * s, 8.0f * s, 164.0f * s, 36.0f * s), textB.get());
        }

        const D2D1_RECT_F track = D2D1::RectF(16.0f * s, 46.0f * s, 162.0f * s, 50.0f * s);
        ctx->FillRoundedRectangle(D2D1::RoundedRect(track, 2.0f * s, 2.0f * s), trackB.get());
        const float fillW = (track.right - track.left) * (static_cast<float>(m_percent) / 100.0f);
        if (fillW > 0.5f) {
            ctx->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(track.left, track.top, track.left + fillW, track.bottom),
                                  2.0f * s, 2.0f * s),
                accentB.get());
        }
        if (m_brightness) {
            ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(track.left + std::max(2.0f, fillW), 48.0f * s),
                                           3.0f * s, 3.0f * s),
                             whiteB.get());
        }
    });
}

LRESULT CALLBACK LevelHudWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    LevelHudWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<LevelHudWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<LevelHudWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleMessage(hwnd, msg, wParam, lParam)
                : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT LevelHudWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_TIMER:
            if (wParam == kTimerHide) {
                Hide();
                return 0;
            }
            break;
        case WM_DPICHANGED:
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, kTimerHide);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
