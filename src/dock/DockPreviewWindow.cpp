#include "pch.h"

#include "core/MathUtil.h"
#include "dock/DockPreviewWindow.h"
#include "render/CompositionHost.h"
#include "render/GraphicsDevice.h"
#include "ui/WhiteSurIcons.h"

namespace {

constexpr wchar_t kPreviewClass[] = L"MacDockPreviewWindow";
constexpr float kShadowPad = 12.0f;
constexpr float kCardPad = 10.0f;
constexpr float kCardGap = 10.0f;
constexpr float kCardW = 212.0f;
constexpr float kCardH = 156.0f;
constexpr float kHeaderH = 26.0f;
constexpr float kCloseRadius = 6.5f;
constexpr float kPanelRadius = 12.0f;
constexpr float kPreviewRadius = 8.0f;
constexpr float kStrokeWidth = 1.0f;
constexpr float kBackdropBlur = 40.0f;

const D2D1_COLOR_F kAccent = D2D1::ColorF(0.0f, 120.0f / 255.0f, 215.0f / 255.0f, 1.0f);

std::wstring ExecutableNameForWindow(HWND hwnd) {
    DWORD pid = 0;
    if (!hwnd || !GetWindowThreadProcessId(hwnd, &pid) || !pid) return {};
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    std::wstring path(32768, L'\0');
    DWORD size = static_cast<DWORD>(path.size());
    const BOOL ok = QueryFullProcessImageNameW(process, 0, path.data(), &size);
    CloseHandle(process);
    if (!ok || !size) return {};
    path.resize(size);
    return std::filesystem::path(path).filename().wstring();
}

winrt::com_ptr<ID2D1Bitmap1> UploadPremultipliedBitmap(ID2D1DeviceContext* ctx, const IconBitmap& src) {
    winrt::com_ptr<ID2D1Bitmap1> bmp;
    if (src.Empty()) return bmp;
    const auto props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    if (FAILED(ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(src.width),
                                            static_cast<UINT32>(src.height)),
                                 src.bgra.data(), static_cast<UINT32>(src.width) * 4, props, bmp.put()))) {
        return {};
    }
    return bmp;
}

void DrawWindowGlyph(ID2D1DeviceContext* ctx, const D2D1_RECT_F& rect, ID2D1Brush* brush, float stroke) {
    const float side = rect.bottom - rect.top;
    const D2D1_ROUNDED_RECT shape = D2D1::RoundedRect(rect, side * 0.14f, side * 0.14f);
    ctx->DrawRoundedRectangle(shape, brush, stroke);
    ctx->DrawLine(D2D1::Point2F(rect.left, rect.top + side * 0.28f),
                  D2D1::Point2F(rect.right, rect.top + side * 0.28f), brush, stroke);
}

}  // namespace

DockPreviewWindow::~DockPreviewWindow() {
    UnregisterThumbnails();
    if (m_hwnd) DestroyWindow(m_hwnd);
}

void DockPreviewWindow::Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx,
                                   Callbacks callbacks) {
    m_callbacks = std::move(callbacks);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpfnWndProc = &DockPreviewWindow::WndProc;
    wc.lpszClassName = kPreviewClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                             kPreviewClass, L"MacDockPreview", WS_POPUP, 0, 0, 100, 100, nullptr, nullptr,
                             hInst, this);
    if (!m_hwnd) winrt::throw_last_error();

    // targetTopmost = false：使 DwmRegisterThumbnail 实时缩略图直接叠加绘制在 Acrylic 底板之上。
    m_glass.Attach(m_hwnd, host, gfx, false);
}

void DockPreviewWindow::UnregisterThumbnails() {
    for (auto& c : m_cards) {
        if (c.thumb) {
            DwmUnregisterThumbnail(c.thumb);
            c.thumb = nullptr;
        }
    }
    m_cards.clear();
}

void DockPreviewWindow::Show(const std::wstring& appName, const std::vector<TrackedWindow>& windows,
                             int anchorScreenX, int anchorScreenY, const Theme& theme, float dpiScale) {
    if (!m_hwnd || windows.empty()) {
        Hide();
        return;
    }

    UnregisterThumbnails();
    m_appName = appName;
    m_theme = theme;
    m_dpiScale = std::max(1.0f, dpiScale);
    m_hoverCard = -1;
    m_hoverClose = false;

    const size_t count = std::min<size_t>(windows.size(), 5);
    const float panelW = kCardPad * 2.0f + static_cast<float>(count) * kCardW +
                         static_cast<float>(count > 1 ? count - 1 : 0) * kCardGap;
    const float panelH = kCardPad * 2.0f + kCardH;

    m_glass.ConfigureCard(panelW, panelH, kShadowPad, kPanelRadius, m_dpiScale, m_theme, kBackdropBlur,
                          m_theme.transparency ? (m_theme.dark ? 0.56f : 0.62f) : 0.96f);
    m_titleFmt = m_glass.CreateTextFormat(11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING);

    const int winW = m_glass.WindowWidthPx();
    const int winH = m_glass.WindowHeightPx();
    const int padPx = static_cast<int>(m_glass.ShadowPadPx());

    HMONITOR mon = MonitorFromPoint(POINT{anchorScreenX, anchorScreenY}, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);

    const int margin = static_cast<int>(8.0f * m_dpiScale);
    int left = anchorScreenX - winW / 2;
    int top = anchorScreenY - static_cast<int>(m_glass.CardHeightPx() + padPx) - static_cast<int>(10.0f * m_dpiScale);
    if (top + padPx < mi.rcMonitor.top + margin) {
        top = anchorScreenY - padPx + static_cast<int>(10.0f * m_dpiScale);
    }
    left = std::clamp(left, static_cast<int>(mi.rcMonitor.left + margin - padPx),
                      static_cast<int>(mi.rcMonitor.right - margin - m_glass.CardWidthPx() - padPx));

    SetWindowPos(m_hwnd, HWND_TOPMOST, left, top, winW, winH, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    m_visible = true;

    // 注册 DWM 实时窗口缩略图，按纵横比等比居中贴合卡片预览区域
    m_cards.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        CardSlot slot;
        slot.win = windows[i];
        slot.xDip = kCardPad + static_cast<float>(i) * (kCardW + kCardGap);
        slot.yDip = kCardPad;
        slot.wDip = kCardW;
        slot.hDip = kCardH;
        slot.closeCxDip = slot.xDip + slot.wDip - 12.0f;
        slot.closeCyDip = slot.yDip + kHeaderH * 0.5f;
        std::wstring exeName = ExecutableNameForWindow(slot.win.hwnd);
        if (exeName.empty()) exeName = m_appName + L".exe";
        const int iconPx = std::max(16, static_cast<int>(std::lround(16.0f * m_dpiScale)));
        slot.appIcon = WhiteSurIcons::TryGet(exeName, iconPx);

        if (IsWindow(slot.win.hwnd) && SUCCEEDED(DwmRegisterThumbnail(m_hwnd, slot.win.hwnd, &slot.thumb)) &&
            slot.thumb) {
            SIZE srcSz{16, 9};
            DwmQueryThumbnailSourceSize(slot.thumb, &srcSz);
            if (srcSz.cx <= 0) srcSz.cx = 16;
            if (srcSz.cy <= 0) srcSz.cy = 9;

            const float areaX = m_glass.ShadowPadPx() + (slot.xDip + 6.0f) * m_dpiScale;
            const float areaY = m_glass.ShadowPadPx() + (slot.yDip + kHeaderH + 2.0f) * m_dpiScale;
            const float areaW = (slot.wDip - 12.0f) * m_dpiScale;
            const float areaH = (slot.hDip - kHeaderH - 8.0f) * m_dpiScale;

            const float scale = std::min(areaW / static_cast<float>(srcSz.cx),
                                         areaH / static_cast<float>(srcSz.cy));
            const float drawW = std::max(1.0f, static_cast<float>(srcSz.cx) * scale);
            const float drawH = std::max(1.0f, static_cast<float>(srcSz.cy) * scale);
            const LONG dstL = static_cast<LONG>(std::lround(areaX + (areaW - drawW) * 0.5f));
            const LONG dstT = static_cast<LONG>(std::lround(areaY + (areaH - drawH) * 0.5f));

            DWM_THUMBNAIL_PROPERTIES props{};
            props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY |
                            DWM_TNP_SOURCECLIENTAREAONLY;
            props.rcDestination = {dstL, dstT, dstL + static_cast<LONG>(std::lround(drawW)),
                                   dstT + static_cast<LONG>(std::lround(drawH))};
            props.fVisible = TRUE;
            props.opacity = 255;
            props.fSourceClientAreaOnly = FALSE;
            DwmUpdateThumbnailProperties(slot.thumb, &props);
        }
        m_cards.push_back(std::move(slot));
    }

    Redraw();
}

void DockPreviewWindow::Hide() {
    if (!m_visible) return;
    m_visible = false;
    m_pointerOver = false;
    m_hoverCard = -1;
    m_hoverClose = false;
    UnregisterThumbnails();
    ShowWindow(m_hwnd, SW_HIDE);
}

void DockPreviewWindow::Redraw() {
    const float s = m_dpiScale;
    const float wPx = m_glass.CardWidthPx();
    const float hPx = m_glass.CardHeightPx();
    const float rPx = std::round(kPanelRadius * s);
    const bool dark = m_theme.dark;

    m_glass.DrawForeground([&](ID2D1DeviceContext* ctx) {
        ctx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

        auto makeBrush = [&](D2D1_COLOR_F col) {
            winrt::com_ptr<ID2D1SolidColorBrush> br;
            ctx->CreateSolidColorBrush(col, br.put());
            return br;
        };

        auto panelBg = makeBrush(dark ? D2D1::ColorF(1, 1, 1, 0.025f)
                                      : D2D1::ColorF(1, 1, 1, 0.18f));
        auto panelBorder = makeBrush(dark ? D2D1::ColorF(1, 1, 1, 0.15f)
                                          : D2D1::ColorF(0, 0, 0, 0.13f));
        auto cardBg = makeBrush(dark ? D2D1::ColorF(1, 1, 1, 0.045f)
                                     : D2D1::ColorF(1, 1, 1, 0.24f));
        auto cardHover = makeBrush(D2D1::ColorF(kAccent.r, kAccent.g, kAccent.b,
                                                dark ? 0.10f : 0.06f));
        auto cardBorder = makeBrush(dark ? D2D1::ColorF(1, 1, 1, 0.11f)
                                         : D2D1::ColorF(0, 0, 0, 0.10f));
        auto accentBorder = makeBrush(kAccent);
        auto separator = makeBrush(dark ? D2D1::ColorF(1, 1, 1, 0.08f)
                                        : D2D1::ColorF(0, 0, 0, 0.07f));
        auto textBr = makeBrush(m_theme.tooltipText.ToD2D());
        auto closeMuted = makeBrush(dark ? D2D1::ColorF(1, 1, 1, 0.08f)
                                         : D2D1::ColorF(0, 0, 0, 0.05f));
        auto whiteBr = makeBrush(D2D1::ColorF(1, 1, 1, 1));

        // 中性 Mica/Acrylic 预览底板，保留 DWM 缩略图区域的透明叠加。
        const float inset = kStrokeWidth * s * 0.5f;
        const D2D1_ROUNDED_RECT panel = D2D1::RoundedRect(
            D2D1::RectF(inset, inset, wPx - inset, hPx - inset), rPx, rPx);
        ctx->FillRoundedRectangle(panel, panelBg.get());
        ctx->DrawRoundedRectangle(panel, panelBorder.get(), kStrokeWidth * s);

        for (size_t i = 0; i < m_cards.size(); ++i) {
            auto& c = m_cards[i];
            const bool hovered = (static_cast<int>(i) == m_hoverCard);
            const D2D1_RECT_F cardRect = D2D1::RectF(
                c.xDip * s, c.yDip * s, (c.xDip + c.wDip) * s, (c.yDip + c.hDip) * s);
            const D2D1_ROUNDED_RECT cr = D2D1::RoundedRect(cardRect, kPreviewRadius * s, kPreviewRadius * s);
            ctx->FillRoundedRectangle(cr, hovered ? cardHover.get() : cardBg.get());
            ctx->DrawRoundedRectangle(cr, hovered ? accentBorder.get() : cardBorder.get(), kStrokeWidth * s);
            if (c.win.foreground && !hovered) {
                D2D1_COLOR_F foregroundAccent = kAccent;
                foregroundAccent.a = 0.48f;
                auto foregroundBr = makeBrush(foregroundAccent);
                ctx->DrawRoundedRectangle(cr, foregroundBr.get(), kStrokeWidth * s);
            }
            ctx->DrawLine(D2D1::Point2F(cardRect.left, (c.yDip + kHeaderH) * s),
                          D2D1::Point2F(cardRect.right, (c.yDip + kHeaderH) * s),
                          separator.get(), kStrokeWidth * s);

            const D2D1_RECT_F iconRect = D2D1::RectF((c.xDip + 8.0f) * s, (c.yDip + 6.0f) * s,
                                                     (c.xDip + 22.0f) * s, (c.yDip + 20.0f) * s);
            if (!c.appIconGpu && !c.appIcon.Empty()) {
                c.appIconGpu = UploadPremultipliedBitmap(ctx, c.appIcon);
            }
            if (c.appIconGpu) {
                ctx->DrawBitmap(c.appIconGpu.get(), iconRect, 1.0f,
                                D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
            } else {
                DrawWindowGlyph(ctx, iconRect, textBr.get(), kStrokeWidth * s);
            }

            if (m_titleFmt) {
                const std::wstring& label = c.win.title.empty() ? m_appName : c.win.title;
                ctx->DrawTextW(label.c_str(), static_cast<UINT32>(label.size()), m_titleFmt.get(),
                               D2D1::RectF((c.xDip + 28.0f) * s, c.yDip * s,
                                           (c.xDip + c.wDip - 26.0f) * s, (c.yDip + kHeaderH) * s),
                               textBr.get());
            }

            // 关闭按钮使用强调色悬停态，命中半径保持不变。
            const bool closeHot = hovered && m_hoverClose;
            const float cx = c.closeCxDip * s;
            const float cy = c.closeCyDip * s;
            const float crPx = kCloseRadius * s;
            ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), crPx, crPx),
                             closeHot ? accentBorder.get() : closeMuted.get());
            if (hovered) {
                const float d = 2.6f * s;
                const auto glyph = closeHot ? whiteBr.get() : textBr.get();
                ctx->DrawLine(D2D1::Point2F(cx - d, cy - d), D2D1::Point2F(cx + d, cy + d), glyph,
                              1.2f * s);
                ctx->DrawLine(D2D1::Point2F(cx + d, cy - d), D2D1::Point2F(cx - d, cy + d), glyph,
                              1.2f * s);
            }
        }
    });
}

int DockPreviewWindow::HitTestCard(float localDipX, float localDipY, bool& outHitClose) const {
    outHitClose = false;
    for (size_t i = 0; i < m_cards.size(); ++i) {
        const auto& c = m_cards[i];
        if (localDipX >= c.xDip && localDipX <= c.xDip + c.wDip && localDipY >= c.yDip &&
            localDipY <= c.yDip + c.hDip) {
            const float dx = localDipX - c.closeCxDip;
            const float dy = localDipY - c.closeCyDip;
            outHitClose = (dx * dx + dy * dy <= (kCloseRadius + 3.0f) * (kCloseRadius + 3.0f));
            return static_cast<int>(i);
        }
    }
    return -1;
}

LRESULT CALLBACK DockPreviewWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    DockPreviewWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<DockPreviewWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<DockPreviewWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleMessage(hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT DockPreviewWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        case WM_MOUSEMOVE: {
            if (!m_pointerOver) {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&tme);
                m_pointerOver = true;
            }
            const float lx = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale - kShadowPad;
            const float ly = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale - kShadowPad;
            bool hitClose = false;
            const int hit = HitTestCard(lx, ly, hitClose);
            if (hit != m_hoverCard || hitClose != m_hoverClose) {
                m_hoverCard = hit;
                m_hoverClose = hitClose;
                Redraw();
            }
            return 0;
        }

        case WM_MOUSELEAVE:
            m_pointerOver = false;
            m_hoverCard = -1;
            m_hoverClose = false;
            if (m_callbacks.onPointerLeave) m_callbacks.onPointerLeave();
            return 0;

        case WM_LBUTTONUP: {
            const float lx = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale - kShadowPad;
            const float ly = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale - kShadowPad;
            bool hitClose = false;
            const int hit = HitTestCard(lx, ly, hitClose);
            if (hit >= 0 && static_cast<size_t>(hit) < m_cards.size()) {
                const HWND target = m_cards[hit].win.hwnd;
                if (hitClose) {
                    if (m_callbacks.onCloseWindow) m_callbacks.onCloseWindow(target);
                    Hide();
                } else {
                    Hide();
                    if (m_callbacks.onActivateWindow) m_callbacks.onActivateWindow(target);
                }
            }
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
