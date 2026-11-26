#include "pch.h"

#include "core/MathUtil.h"
#include "core/StringUtil.h"
#include "render/CompositionHost.h"
#include "render/GraphicsDevice.h"
#include "shell/AppResolver.h"
#include "shell/Launcher.h"
#include "shell/SystemAudio.h"
#include "shell/SystemControl.h"
#include "ui/SpotlightWindow.h"
#include "ui/WhiteSurIcons.h"

#ifndef DWMWA_USE_HOSTBACKDROPBRUSH
#define DWMWA_USE_HOSTBACKDROPBRUSH 17
#endif

namespace {

constexpr wchar_t kSpotlightClass[] = L"MacDockSpotlightWindow";
constexpr float kSpotW = 640.0f;
constexpr float kShadowPad = 16.0f;
constexpr float kHeaderH = 64.0f;
constexpr float kResultsTop = 72.0f;
constexpr float kRowPitch = 52.0f;
constexpr float kRowH = 48.0f;
constexpr float kCardRadius = 12.0f;

D2D1_COLOR_F AccentColor(float alpha = 1.0f) {
    return D2D1::ColorF(0.0f, 120.0f / 255.0f, 215.0f / 255.0f, alpha);
}

IconBitmap LoadAppIcon(const std::wstring& target, const std::wstring& name, bool useThemedIcons,
                       int iconPx) {
    if (useThemedIcons && WhiteSurIcons::IsAvailable()) {
        const auto identity = AppResolver::ResolveConfigTarget(target, name);
        if (!identity.exeNameLower.empty()) {
            if (IconBitmap bmp = WhiteSurIcons::TryGet(identity.exeNameLower, iconPx); !bmp.Empty()) {
                return bmp;
            }
        }
        if (IconBitmap bmp = WhiteSurIcons::TryGet(target, iconPx); !bmp.Empty()) return bmp;
    }
    return IconExtractor::Extract(target, iconPx);
}

void DrawSearchGlyph(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float radius = sizePx * 0.31f;
    const float stroke = std::max(1.0f, sizePx * 0.075f);
    ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx - sizePx * 0.08f, cy - sizePx * 0.08f), radius, radius),
                     brush, stroke);
    ctx->DrawLine(D2D1::Point2F(cx + sizePx * 0.16f, cy + sizePx * 0.16f),
                  D2D1::Point2F(cx + sizePx * 0.39f, cy + sizePx * 0.39f), brush, stroke);
}

void DrawAppGlyph(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float gap = sizePx * 0.16f;
    const float side = (sizePx - gap) * 0.5f;
    const float left = cx - sizePx * 0.5f;
    const float top = cy - sizePx * 0.5f;
    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 2; ++col) {
            const D2D1_RECT_F rc = D2D1::RectF(left + col * (side + gap), top + row * (side + gap),
                                                left + col * (side + gap) + side,
                                                top + row * (side + gap) + side);
            ctx->DrawRoundedRectangle(D2D1::RoundedRect(rc, side * 0.2f, side * 0.2f), brush,
                                      std::max(1.0f, sizePx * 0.06f));
        }
    }
}

void DrawWindowsGlyph(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float gap = sizePx * 0.12f;
    const float side = (sizePx - gap) * 0.5f;
    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 2; ++col) {
            const D2D1_RECT_F rc = D2D1::RectF(cx - sizePx * 0.5f + col * (side + gap),
                                                cy - sizePx * 0.5f + row * (side + gap),
                                                cx - sizePx * 0.5f + col * (side + gap) + side,
                                                cy - sizePx * 0.5f + row * (side + gap) + side);
            ctx->FillRoundedRectangle(D2D1::RoundedRect(rc, 1.0f, 1.0f), brush);
        }
    }
}

void DrawCalculatorGlyph(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float stroke = std::max(1.0f, sizePx * 0.065f);
    const D2D1_RECT_F body = D2D1::RectF(cx - sizePx * 0.36f, cy - sizePx * 0.44f,
                                          cx + sizePx * 0.36f, cy + sizePx * 0.44f);
    ctx->DrawRoundedRectangle(D2D1::RoundedRect(body, sizePx * 0.12f, sizePx * 0.12f), brush, stroke);
    ctx->DrawLine(D2D1::Point2F(cx - sizePx * 0.23f, cy - sizePx * 0.20f),
                  D2D1::Point2F(cx + sizePx * 0.23f, cy - sizePx * 0.20f), brush, stroke);
    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 2; ++col) {
            ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + (col - 0.5f) * sizePx * 0.24f,
                                                         cy + sizePx * (0.04f + row * 0.20f)),
                                            sizePx * 0.035f, sizePx * 0.035f),
                             brush);
        }
    }
}

void DrawMonitorGlyph(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float stroke = std::max(1.0f, sizePx * 0.065f);
    const D2D1_RECT_F screen = D2D1::RectF(cx - sizePx * 0.43f, cy - sizePx * 0.34f,
                                            cx + sizePx * 0.43f, cy + sizePx * 0.27f);
    ctx->DrawRoundedRectangle(D2D1::RoundedRect(screen, sizePx * 0.07f, sizePx * 0.07f), brush, stroke);
    ctx->DrawLine(D2D1::Point2F(cx, cy + sizePx * 0.27f),
                  D2D1::Point2F(cx, cy + sizePx * 0.43f), brush, stroke);
    ctx->DrawLine(D2D1::Point2F(cx - sizePx * 0.20f, cy + sizePx * 0.43f),
                  D2D1::Point2F(cx + sizePx * 0.20f, cy + sizePx * 0.43f), brush, stroke);
}

void DrawPanelsGlyph(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float stroke = std::max(1.0f, sizePx * 0.06f);
    for (int i = 0; i < 3; ++i) {
        const float w = sizePx * (0.24f + i * 0.035f);
        const float x = cx - sizePx * 0.42f + i * sizePx * 0.10f;
        const D2D1_RECT_F rc = D2D1::RectF(x, cy - sizePx * 0.36f + i * sizePx * 0.06f,
                                            x + w, cy + sizePx * 0.36f - i * sizePx * 0.04f);
        ctx->DrawRoundedRectangle(D2D1::RoundedRect(rc, sizePx * 0.05f, sizePx * 0.05f), brush, stroke);
    }
}

void DrawThemeGlyph(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float stroke = std::max(1.0f, sizePx * 0.065f);
    ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), sizePx * 0.36f, sizePx * 0.36f), brush, stroke);
    ctx->DrawLine(D2D1::Point2F(cx, cy - sizePx * 0.36f),
                  D2D1::Point2F(cx, cy + sizePx * 0.36f), brush, stroke);
}

void DrawSunGlyph(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float stroke = std::max(1.0f, sizePx * 0.065f);
    ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), sizePx * 0.20f, sizePx * 0.20f), brush, stroke);
    for (int i = 0; i < 8; ++i) {
        const float angle = static_cast<float>(i) * 3.14159265f / 4.0f;
        ctx->DrawLine(D2D1::Point2F(cx + std::cos(angle) * sizePx * 0.30f,
                                    cy + std::sin(angle) * sizePx * 0.30f),
                      D2D1::Point2F(cx + std::cos(angle) * sizePx * 0.43f,
                                    cy + std::sin(angle) * sizePx * 0.43f),
                      brush, stroke);
    }
}

void DrawSettingsGlyph(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float stroke = std::max(1.0f, sizePx * 0.065f);
    ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), sizePx * 0.25f, sizePx * 0.25f), brush, stroke);
    for (int i = 0; i < 8; ++i) {
        const float angle = static_cast<float>(i) * 3.14159265f / 4.0f;
        ctx->DrawLine(D2D1::Point2F(cx + std::cos(angle) * sizePx * 0.28f,
                                    cy + std::sin(angle) * sizePx * 0.28f),
                      D2D1::Point2F(cx + std::cos(angle) * sizePx * 0.43f,
                                    cy + std::sin(angle) * sizePx * 0.43f),
                      brush, stroke);
    }
}

void DrawLockGlyph(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float stroke = std::max(1.0f, sizePx * 0.065f);
    const D2D1_RECT_F body = D2D1::RectF(cx - sizePx * 0.31f, cy - sizePx * 0.02f,
                                          cx + sizePx * 0.31f, cy + sizePx * 0.40f);
    ctx->DrawRoundedRectangle(D2D1::RoundedRect(body, sizePx * 0.08f, sizePx * 0.08f), brush, stroke);
    ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy - sizePx * 0.10f),
                                    sizePx * 0.20f, sizePx * 0.24f),
                     brush, stroke);
}

void DrawTrashGlyph(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float stroke = std::max(1.0f, sizePx * 0.065f);
    const D2D1_RECT_F body = D2D1::RectF(cx - sizePx * 0.27f, cy - sizePx * 0.20f,
                                          cx + sizePx * 0.27f, cy + sizePx * 0.40f);
    ctx->DrawRoundedRectangle(D2D1::RoundedRect(body, sizePx * 0.06f, sizePx * 0.06f), brush, stroke);
    ctx->DrawLine(D2D1::Point2F(cx - sizePx * 0.35f, cy - sizePx * 0.28f),
                  D2D1::Point2F(cx + sizePx * 0.35f, cy - sizePx * 0.28f), brush, stroke);
    ctx->DrawLine(D2D1::Point2F(cx - sizePx * 0.12f, cy - sizePx * 0.38f),
                  D2D1::Point2F(cx + sizePx * 0.12f, cy - sizePx * 0.38f), brush, stroke);
}

void DrawWebGlyph(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float stroke = std::max(1.0f, sizePx * 0.06f);
    ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), sizePx * 0.40f, sizePx * 0.40f), brush, stroke);
    ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), sizePx * 0.18f, sizePx * 0.40f), brush, stroke);
    ctx->DrawLine(D2D1::Point2F(cx - sizePx * 0.39f, cy),
                  D2D1::Point2F(cx + sizePx * 0.39f, cy), brush, stroke);
}

void DrawResultGlyph(ID2D1DeviceContext* ctx, int kind, int cmdId, float cx, float cy, float sizePx,
                     ID2D1Brush* brush) {
    switch (kind) {
        case 0:
            DrawAppGlyph(ctx, cx, cy, sizePx, brush);
            break;
        case 1: {
            const float stroke = std::max(1.5f, sizePx * 0.09f);
            ctx->DrawLine(D2D1::Point2F(cx - sizePx * 0.36f, cy - sizePx * 0.14f),
                          D2D1::Point2F(cx + sizePx * 0.36f, cy - sizePx * 0.14f), brush, stroke);
            ctx->DrawLine(D2D1::Point2F(cx - sizePx * 0.36f, cy + sizePx * 0.14f),
                          D2D1::Point2F(cx + sizePx * 0.36f, cy + sizePx * 0.14f), brush, stroke);
            break;
        }
        case 2:
            switch (cmdId) {
                case 1: DrawMonitorGlyph(ctx, cx, cy, sizePx, brush); break;
                case 2: DrawPanelsGlyph(ctx, cx, cy, sizePx, brush); break;
                case 3: DrawThemeGlyph(ctx, cx, cy, sizePx, brush); break;
                case 4: DrawSunGlyph(ctx, cx, cy, sizePx, brush); break;
                case 5: DrawAppGlyph(ctx, cx, cy, sizePx, brush); break;
                case 6: DrawSettingsGlyph(ctx, cx, cy, sizePx, brush); break;
                case 7: DrawLockGlyph(ctx, cx, cy, sizePx, brush); break;
                case 8: DrawTrashGlyph(ctx, cx, cy, sizePx, brush); break;
                default: DrawWindowsGlyph(ctx, cx, cy, sizePx, brush); break;
            }
            break;
        default:
            DrawWebGlyph(ctx, cx, cy, sizePx, brush);
            break;
    }
}

// 轻量递归下降四则运算解析器（支持 +, -, *, /, %, 括号与小数）
struct MathParser {
    const std::wstring& s;
    size_t pos = 0;
    bool ok = true;
    bool hasOperator = false;

    void SkipWs() {
        while (pos < s.size() && (s[pos] == L' ' || s[pos] == L'\t')) ++pos;
    }

    double ParseExpr() {
        double v = ParseTerm();
        while (ok) {
            SkipWs();
            if (pos < s.size() && (s[pos] == L'+' || s[pos] == L'-')) {
                const wchar_t op = s[pos++];
                hasOperator = true;
                const double r = ParseTerm();
                v = (op == L'+') ? (v + r) : (v - r);
            } else {
                break;
            }
        }
        return v;
    }

    double ParseTerm() {
        double v = ParseFactor();
        while (ok) {
            SkipWs();
            if (pos < s.size() && (s[pos] == L'*' || s[pos] == L'/' || s[pos] == L'%' ||
                                   s[pos] == L'×' || s[pos] == L'÷')) {
                const wchar_t op = s[pos++];
                hasOperator = true;
                const double r = ParseFactor();
                if (op == L'*' || op == L'×') v *= r;
                else if (op == L'/' || op == L'÷') {
                    if (std::fabs(r) < 1e-12) {
                        ok = false;
                        return 0.0;
                    }
                    v /= r;
                } else {
                    if (std::fabs(r) < 1e-12) {
                        ok = false;
                        return 0.0;
                    }
                    v = std::fmod(v, r);
                }
            } else {
                break;
            }
        }
        return v;
    }

    double ParseFactor() {
        SkipWs();
        if (pos >= s.size()) {
            ok = false;
            return 0.0;
        }
        if (s[pos] == L'+') {
            ++pos;
            return ParseFactor();
        }
        if (s[pos] == L'-') {
            ++pos;
            hasOperator = true;
            return -ParseFactor();
        }
        if (s[pos] == L'(' || s[pos] == L'（') {
            ++pos;
            hasOperator = true;
            const double inner = ParseExpr();
            SkipWs();
            if (pos < s.size() && (s[pos] == L')' || s[pos] == L'）')) ++pos;
            else ok = false;
            return inner;
        }
        const size_t start = pos;
        bool dotSeen = false;
        while (pos < s.size() && ((s[pos] >= L'0' && s[pos] <= L'9') || (s[pos] == L'.' && !dotSeen))) {
            if (s[pos] == L'.') dotSeen = true;
            ++pos;
        }
        if (pos == start) {
            ok = false;
            return 0.0;
        }
        return _wtof(s.substr(start, pos - start).c_str());
    }
};

void CopyTextToClipboard(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* ptr = GlobalLock(hMem)) {
            std::memcpy(ptr, text.c_str(), bytes);
            GlobalUnlock(hMem);
            SetClipboardData(CF_UNICODETEXT, hMem);
        } else {
            GlobalFree(hMem);
        }
    }
    CloseClipboard();
}

void PopLastUtf16CodePoint(std::wstring& s) {
    if (s.empty()) return;
    if (s.size() >= 2 && s.back() >= 0xDC00 && s.back() <= 0xDFFF) {
        const wchar_t prev = s[s.size() - 2];
        if (prev >= 0xD800 && prev <= 0xDBFF) {
            s.pop_back();
        }
    }
    s.pop_back();
}

}  // namespace

bool SpotlightWindow::TryEvaluateMath(const std::wstring& expr, double& outValue) {
    outValue = 0.0;
    if (expr.size() < 2) return false;
    MathParser p{expr};
    const double val = p.ParseExpr();
    p.SkipWs();
    if (!p.ok || !p.hasOperator || p.pos != expr.size() || !std::isfinite(val)) return false;
    outValue = val;
    return true;
}

SpotlightWindow::~SpotlightWindow() {
    if (m_hwnd) DestroyWindow(m_hwnd);
}

void SpotlightWindow::Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx,
                                 Callbacks callbacks) {
    m_host = &host;
    m_gfx = &gfx;
    m_callbacks = std::move(callbacks);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpfnWndProc = &SpotlightWindow::WndProc;
    wc.lpszClassName = kSpotlightClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kSpotlightClass,
                             L"MacDockSpotlight", WS_POPUP, 0, 0, 620, 120, nullptr, nullptr, hInst, this);
    if (!m_hwnd) return;

    const BOOL enableBackdrop = TRUE;
    DwmSetWindowAttribute(m_hwnd, DWMWA_USE_HOSTBACKDROPBRUSH, &enableBackdrop, sizeof(enableBackdrop));
    m_glass.Attach(m_hwnd, host, gfx, true);
}

void SpotlightWindow::EnsureAppsIndexed(const std::vector<DockItemConfig>& pinned) {
    if (m_indexed) return;
    m_indexed = true;
    m_appIndex.clear();

    std::unordered_set<std::wstring> seen;
    for (const auto& p : pinned) {
        if (seen.insert(AppResolver::NormalizeLower(p.name)).second) {
            m_appIndex.push_back(p);
        }
    }

    for (REFKNOWNFOLDERID fid : {FOLDERID_CommonPrograms, FOLDERID_Programs}) {
        const std::wstring dir = Str::KnownFolder(fid);
        if (dir.empty()) continue;
        std::error_code ec;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(
                 std::filesystem::path(dir), std::filesystem::directory_options::skip_permission_denied, ec)) {
            if (ec) break;
            if (!entry.is_regular_file(ec)) continue;
            if (AppResolver::NormalizeLower(entry.path().extension().wstring()) != L".lnk") continue;
            const std::wstring name = entry.path().stem().wstring();
            const std::wstring lower = AppResolver::NormalizeLower(name);
            if (lower.find(L"uninstall") != std::wstring::npos || lower.find(L"卸载") != std::wstring::npos)
                continue;
            if (seen.insert(lower).second) {
                m_appIndex.push_back({name, entry.path().wstring(), L"", L""});
            }
            if (m_appIndex.size() >= 320) break;
        }
    }
}

void SpotlightWindow::Toggle(const std::vector<DockItemConfig>& pinned, HMONITOR monitor, float dpiScale,
                             const Theme& theme, bool useMacIcons) {
    if (m_visible) {
        Hide();
        return;
    }
    if (!m_hwnd) return;

    const bool themeChanged = m_theme.dark != theme.dark || m_theme.transparency != theme.transparency;
    const bool iconSourceChanged = useMacIcons != m_useMacIcons;
    if (themeChanged || iconSourceChanged) {
        for (auto& result : m_results) {
            result.icon = {};
            result.gpuBitmap = nullptr;
        }
    }
    m_monitor = monitor ? monitor : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    m_dpiScale = std::max(1.0f, dpiScale);
    m_theme = theme;
    m_useMacIcons = useMacIcons;
    m_query.clear();
    m_selectedIndex = 0;

    EnsureAppsIndexed(pinned);
    RebuildResults();
    ReconfigureCardHeight();
    Redraw();

    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    m_visible = true;
}

void SpotlightWindow::Hide() {
    if (!m_visible) return;
    m_visible = false;
    ShowWindow(m_hwnd, SW_HIDE);
    m_glass.ReleaseSurfaces();
}

void SpotlightWindow::RebuildResults() {
    m_results.clear();
    const std::wstring q = AppResolver::NormalizeLower(m_query);

    // 1. 数学表达式实时计算结果
    double mathVal = 0.0;
    if (!m_query.empty() && TryEvaluateMath(m_query, mathVal)) {
        wchar_t valBuf[64]{};
        if (std::fabs(mathVal - std::round(mathVal)) < 1e-9) {
            swprintf_s(valBuf, L"%.0f", mathVal);
        } else {
            swprintf_s(valBuf, L"%.6g", mathVal);
        }
        ResultItem r;
        r.kind = 1;
        r.title = std::wstring(L"= ") + valBuf;
        r.subtitle = L"计算结果 · 按 Enter 复制";
        r.payload = valBuf;
        m_results.push_back(std::move(r));
    }

    // 2. 内置快捷桌面命令
    struct SysCmd {
        int id;
        const wchar_t* title;
        const wchar_t* keywords;
        const wchar_t* sub;
    };
    static const SysCmd kCmds[] = {
        {1, L"显示或隐藏桌面图标", L"桌面图标 desktop icons clean 纯净", L"切换桌面图标的显示状态"},
        {2, L"开启或关闭台前调度", L"台前调度 stage manager 窗口", L"切换 Windows 窗口布局"},
        {3, L"切换深色或浅色主题", L"深色 浅色 dark light theme 夜间", L"同步切换系统与 MacDock 外观"},
        {4, L"开启或关闭护眼模式", L"夜览 护眼 色温 night shift", L"调整屏幕色温以减少蓝光"},
        {5, L"打开所有应用", L"启动台 launchpad 应用", L"查看、搜索与管理已安装应用"},
        {6, L"打开 WIN DOCK 设置", L"设置 偏好 preferences macdock", L"自定义程序坞、音乐与小组件"},
        {7, L"锁定屏幕", L"锁屏 lock screen", L"锁定当前 Windows 工作站"},
        {8, L"清空回收站", L"清空回收站 废纸篓 trash recycle", L"清理回收站中的文件"},
    };

    for (const auto& c : kCmds) {
        if (q.empty()) {
            if (m_results.size() < 4) {
                m_results.push_back({2, c.title, c.sub, L"", c.id, {}});
            }
        } else if (AppResolver::NormalizeLower(c.title).find(q) != std::wstring::npos ||
                   AppResolver::NormalizeLower(c.keywords).find(q) != std::wstring::npos) {
            m_results.push_back({2, c.title, c.sub, L"", c.id, {}});
        }
        if (m_results.size() >= 6) break;
    }

    // 3. 应用检索匹配
    if (!q.empty()) {
        const int icoPx = std::clamp(static_cast<int>(std::lround(36.0f * m_dpiScale)), 36, 96);
        for (const auto& app : m_appIndex) {
            if (m_results.size() >= 6) break;
            const std::wstring nl = AppResolver::NormalizeLower(app.name);
            const std::wstring tl = AppResolver::NormalizeLower(app.target);
            if (nl.find(q) != std::wstring::npos || tl.find(q) != std::wstring::npos) {
                ResultItem r;
                r.kind = 0;
                r.title = app.name;
                r.subtitle = L"应用程序 · 按 Enter 打开";
                r.payload = app.target;
                r.icon = LoadAppIcon(app.target, app.name, m_useMacIcons, icoPx);
                m_results.push_back(std::move(r));
            }
        }

        // 4. 网页搜索兜底项
        if (m_results.size() < 6) {
            ResultItem web;
            web.kind = 3;
            web.title = L"在浏览器中搜索「" + m_query + L"」";
            web.subtitle = L"网页搜索 · 使用默认浏览器";
            web.payload = m_query;
            m_results.push_back(std::move(web));
        }
    }

    m_selectedIndex = std::clamp(m_selectedIndex, 0, std::max(0, static_cast<int>(m_results.size()) - 1));
}

void SpotlightWindow::ReconfigureCardHeight() {
    const float hDip = m_results.empty() ? kHeaderH : kResultsTop + m_results.size() * kRowPitch + 12.0f;
    const float acrylicAlpha = m_theme.dark ? 0.58f : 0.72f;
    m_glass.ConfigureCard(kSpotW, hDip, kShadowPad, kCardRadius, m_dpiScale, m_theme, 30.0f, acrylicAlpha);
    m_inputFmt = m_glass.CreateTextFormat(17.5f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_titleFmt = m_glass.CreateTextFormat(13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_mathFmt = m_glass.CreateTextFormat(18.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_subFmt = m_glass.CreateTextFormat(11.0f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_badgeFmt = m_glass.CreateTextFormat(10.5f, DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_TEXT_ALIGNMENT_TRAILING, false);

    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(m_monitor, &mi);
    const int winW = m_glass.WindowWidthPx();
    const int winH = m_glass.WindowHeightPx();
    const int left = mi.rcMonitor.left + ((mi.rcMonitor.right - mi.rcMonitor.left) - winW) / 2;
    const int top = mi.rcMonitor.top + static_cast<int>((mi.rcMonitor.bottom - mi.rcMonitor.top) * 0.21f);
    SetWindowPos(m_hwnd, HWND_TOPMOST, left, top, winW, winH, SWP_SHOWWINDOW);
}

void SpotlightWindow::Redraw() {
    const float s = m_dpiScale;
    const float wPx = m_glass.CardWidthPx();
    const float hPx = m_glass.CardHeightPx();
    const float rPx = std::round(kCardRadius * s);
    const float line = std::max(1.0f, std::round(s));

    m_glass.DrawForeground([&](ID2D1DeviceContext* ctx) {
        ctx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

        winrt::com_ptr<ID2D1SolidColorBrush> outerB, textB, subB, sepB, accentB, whiteB, badgeB,
            selectedSubB, selectedTileB;
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.16f)
                                                : D2D1::ColorF(0, 0, 0, 0.14f),
                                   outerB.put());
        ctx->CreateSolidColorBrush(m_theme.tooltipText.ToD2D(), textB.put());
        D2D1_COLOR_F secondary = m_theme.tooltipText.ToD2D();
        secondary.a *= 0.62f;
        ctx->CreateSolidColorBrush(secondary, subB.put());
        ctx->CreateSolidColorBrush(
            m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.12f) : D2D1::ColorF(0, 0, 0, 0.09f), sepB.put());
        ctx->CreateSolidColorBrush(AccentColor(0.96f), accentB.put());
        ctx->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.98f), whiteB.put());
        ctx->CreateSolidColorBrush(
            m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.10f) : D2D1::ColorF(0, 0, 0, 0.06f), badgeB.put());
        ctx->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.82f), selectedSubB.put());
        ctx->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.16f), selectedTileB.put());

        const float o = line * 0.5f;
        ctx->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(o, o, wPx - o, hPx - o), rPx - o, rPx - o),
                                  outerB.get(), line);

        DrawSearchGlyph(ctx, 28.0f * s, kHeaderH * 0.5f * s, 20.0f * s, subB.get());
        if (m_inputFmt) {
            const std::wstring shown = m_query.empty() ? L"搜索应用和命令，或输入算式" : m_query + L"|";
            ctx->DrawTextW(shown.c_str(), static_cast<UINT32>(shown.size()), m_inputFmt.get(),
                           D2D1::RectF(52.0f * s, 8.0f * s, (kSpotW - 82.0f) * s, 56.0f * s),
                           m_query.empty() ? subB.get() : textB.get());
        }
        const D2D1_ROUNDED_RECT escRR = D2D1::RoundedRect(
            D2D1::RectF((kSpotW - 62.0f) * s, 21.0f * s, (kSpotW - 18.0f) * s, 43.0f * s),
            6.0f * s, 6.0f * s);
        ctx->FillRoundedRectangle(escRR, badgeB.get());
        if (m_badgeFmt) {
            ctx->DrawTextW(L"ESC", 3, m_badgeFmt.get(), escRR.rect, subB.get());
        }

        if (m_results.empty()) return;
        ctx->DrawLine(D2D1::Point2F(16.0f * s, kHeaderH * s),
                      D2D1::Point2F((kSpotW - 16.0f) * s, kHeaderH * s), sepB.get(), line);

        const auto bmpProps = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));

        for (size_t i = 0; i < m_results.size(); ++i) {
            auto& r = m_results[i];
            const bool selected = static_cast<int>(i) == m_selectedIndex;
            const float rowTop = kResultsTop + i * kRowPitch;
            const float ry = rowTop * s;
            if (i > 0 && r.kind != m_results[i - 1].kind) {
                ctx->DrawLine(D2D1::Point2F(20.0f * s, (rowTop - 2.0f) * s),
                              D2D1::Point2F((kSpotW - 20.0f) * s, (rowTop - 2.0f) * s), sepB.get(), line);
            }

            const D2D1_RECT_F rowRc = D2D1::RectF(12.0f * s, ry, (kSpotW - 12.0f) * s,
                                                   ry + kRowH * s);
            if (selected) {
                ctx->FillRoundedRectangle(D2D1::RoundedRect(rowRc, 8.0f * s, 8.0f * s), accentB.get());
            }

            const float iconX = 20.0f * s;
            const float iconY = ry + 8.0f * s;
            const float iconSz = 32.0f * s;
            if (!r.icon.Empty()) {
                if (!r.gpuBitmap) {
                    ctx->CreateBitmap(
                        D2D1::SizeU(static_cast<UINT32>(r.icon.width), static_cast<UINT32>(r.icon.height)),
                        r.icon.bgra.data(), static_cast<UINT32>(r.icon.width) * 4, bmpProps,
                        r.gpuBitmap.put());
                }
                if (r.gpuBitmap) {
                    const D2D1_RECT_F dst = D2D1::RectF(iconX, iconY, iconX + iconSz, iconY + iconSz);
                    ctx->DrawBitmap(r.gpuBitmap.get(), &dst, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
                }
            } else {
                const D2D1_RECT_F tile = D2D1::RectF(iconX, iconY, iconX + iconSz, iconY + iconSz);
                ctx->FillRoundedRectangle(D2D1::RoundedRect(tile, 8.0f * s, 8.0f * s),
                                          selected ? selectedTileB.get() : badgeB.get());
                DrawResultGlyph(ctx, r.kind, r.cmdId, iconX + iconSz * 0.5f, iconY + iconSz * 0.5f,
                                19.0f * s, selected ? whiteB.get() : textB.get());
            }

            const float textRight = (kSpotW - 92.0f) * s;
            if (m_titleFmt) {
                auto* format = r.kind == 1 && m_mathFmt ? m_mathFmt.get() : m_titleFmt.get();
                ctx->DrawTextW(r.title.c_str(), static_cast<UINT32>(r.title.size()), format,
                               D2D1::RectF(64.0f * s, ry + 3.0f * s, textRight, ry + 27.0f * s),
                               selected ? whiteB.get() : textB.get());
            }
            if (m_subFmt) {
                ctx->DrawTextW(r.subtitle.c_str(), static_cast<UINT32>(r.subtitle.size()), m_subFmt.get(),
                               D2D1::RectF(64.0f * s, ry + 26.0f * s, textRight, ry + 44.0f * s),
                               selected ? selectedSubB.get() : subB.get());
            }

            const wchar_t* badge = selected ? L"Enter" : (r.kind == 0 ? L"应用" : r.kind == 1 ? L"计算"
                                                          : r.kind == 2 ? L"命令" : L"网页");
            if (!selected) {
                const D2D1_ROUNDED_RECT badgeRR = D2D1::RoundedRect(
                    D2D1::RectF((kSpotW - 70.0f) * s, ry + 14.0f * s,
                                (kSpotW - 20.0f) * s, ry + 34.0f * s),
                    6.0f * s, 6.0f * s);
                ctx->FillRoundedRectangle(badgeRR, badgeB.get());
            }
            if (m_badgeFmt) {
                ctx->DrawTextW(badge, selected ? 5 : 2, m_badgeFmt.get(),
                               D2D1::RectF((kSpotW - 74.0f) * s, ry, (kSpotW - 20.0f) * s,
                                           ry + kRowH * s),
                               selected ? whiteB.get() : subB.get());
            }
        }
    });
}

int SpotlightWindow::HitTestResult(float dipX, float dipY) const {
    if (dipX < 12.0f || dipX > kSpotW - 12.0f || dipY < kResultsTop) return -1;
    const int index = static_cast<int>((dipY - kResultsTop) / kRowPitch);
    if (index < 0 || static_cast<size_t>(index) >= m_results.size()) return -1;
    const float rowTop = kResultsTop + index * kRowPitch;
    return dipY <= rowTop + kRowH ? index : -1;
}

void SpotlightWindow::ExecuteSelected(int index) {
    if (index < 0 || static_cast<size_t>(index) >= m_results.size()) return;
    const ResultItem item = m_results[index];
    Hide();

    if (item.kind == 0) {
        Launcher::Launch(item.payload);
    } else if (item.kind == 1) {
        CopyTextToClipboard(m_hwnd, item.payload);
    } else if (item.kind == 2) {
        switch (item.cmdId) {
            case 1:
                if (m_callbacks.onToggleDesktopIcons) m_callbacks.onToggleDesktopIcons();
                else SystemControl::ToggleDesktopIcons();
                break;
            case 2:
                if (m_callbacks.onToggleStageManager) m_callbacks.onToggleStageManager();
                break;
            case 3:
                if (m_callbacks.onToggleDarkTheme) m_callbacks.onToggleDarkTheme();
                break;
            case 4:
                SystemControl::SetNightShiftEnabled(!SystemControl::IsNightShiftEnabled());
                break;
            case 5:
                if (m_callbacks.onOpenLaunchpad) m_callbacks.onOpenLaunchpad();
                break;
            case 6:
                if (m_callbacks.onOpenPreferences) m_callbacks.onOpenPreferences();
                break;
            case 7:
                SystemAudio::LockScreen();
                break;
            case 8:
                Launcher::EmptyRecycleBin(nullptr);
                break;
        }
    } else if (item.kind == 3) {
        Launcher::Launch(L"https://www.bing.com/search?q=" + item.payload);
    }
}

LRESULT CALLBACK SpotlightWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SpotlightWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<SpotlightWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<SpotlightWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleMessage(hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT SpotlightWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) Hide();
            return 0;

        case WM_IME_STARTCOMPOSITION: {
            if (HIMC himc = ImmGetContext(hwnd)) {
                COMPOSITIONFORM cf{};
                cf.dwStyle = CFS_POINT;
                cf.ptCurrentPos = {static_cast<LONG>((kShadowPad + 56.0f) * m_dpiScale),
                                   static_cast<LONG>((kShadowPad + 48.0f) * m_dpiScale)};
                ImmSetCompositionWindow(himc, &cf);
                ImmReleaseContext(hwnd, himc);
            }
            break;
        }

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                if (!m_query.empty()) {
                    m_query.clear();
                    m_selectedIndex = 0;
                    RebuildResults();
                    ReconfigureCardHeight();
                    Redraw();
                } else {
                    Hide();
                }
                return 0;
            }
            if (wParam == VK_DOWN && !m_results.empty()) {
                m_selectedIndex = (m_selectedIndex + 1) % static_cast<int>(m_results.size());
                Redraw();
                return 0;
            }
            if (wParam == VK_UP && !m_results.empty()) {
                m_selectedIndex =
                    (m_selectedIndex - 1 + static_cast<int>(m_results.size())) % static_cast<int>(m_results.size());
                Redraw();
                return 0;
            }
            if (wParam == VK_RETURN) {
                ExecuteSelected(m_selectedIndex);
                return 0;
            }
            if (wParam == VK_BACK && !m_query.empty()) {
                PopLastUtf16CodePoint(m_query);
                m_selectedIndex = 0;
                RebuildResults();
                ReconfigureCardHeight();
                Redraw();
                return 0;
            }
            break;

        case WM_CHAR: {
            const wchar_t ch = static_cast<wchar_t>(wParam);
            if (ch >= 32 && ch != 127 && m_query.size() < 64) {
                m_query.push_back(ch);
                m_selectedIndex = 0;
                RebuildResults();
                ReconfigureCardHeight();
                Redraw();
            }
            return 0;
        }

        case WM_MOUSEMOVE: {
            const float padDip = m_glass.ShadowPadPx() / m_dpiScale;
            const float lx = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale - padDip;
            const float ly = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale - padDip;
            const int idx = HitTestResult(lx, ly);
            SetCursor(LoadCursorW(nullptr, idx >= 0 ? IDC_HAND : (ly < kHeaderH ? IDC_IBEAM : IDC_ARROW)));
            if (idx >= 0 && idx != m_selectedIndex) {
                m_selectedIndex = idx;
                Redraw();
            }
            return 0;
        }

        case WM_LBUTTONUP: {
            const float padDip = m_glass.ShadowPadPx() / m_dpiScale;
            const float lx = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale - padDip;
            const float ly = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale - padDip;
            const int idx = HitTestResult(lx, ly);
            if (idx >= 0) ExecuteSelected(idx);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
