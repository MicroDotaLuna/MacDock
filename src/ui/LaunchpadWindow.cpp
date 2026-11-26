#include "pch.h"

#include "core/MathUtil.h"
#include "core/StringUtil.h"
#include "render/CompositionHost.h"
#include "render/GraphicsDevice.h"
#include "shell/AppResolver.h"
#include "shell/Launcher.h"
#include "ui/ContextMenuWindow.h"
#include "ui/LaunchpadWindow.h"
#include "ui/WhiteSurIcons.h"

#ifndef DWMWA_USE_HOSTBACKDROPBRUSH
#define DWMWA_USE_HOSTBACKDROPBRUSH 17
#endif

namespace {

constexpr wchar_t kLaunchpadClass[] = L"MacDockLaunchpad";
constexpr int kCols = 5;
constexpr int kRows = 5;
constexpr int kPerPage = kCols * kRows;
constexpr int kPinnedCols = 6;
constexpr int kPinnedRows = 3;
constexpr int kPinnedPerPage = kPinnedCols * kPinnedRows;
constexpr UINT_PTR kTimerLpAnim = 901;
constexpr UINT_PTR kTimerLpCaret = 902;
constexpr UINT kMsgIconsUpdated = WM_APP + 71;

constexpr float kSearchBoxHDip = 40.0f;
constexpr float kCardGapDip = 10.0f;

D2D1_COLOR_F AccentColor(float alpha = 1.0f) {
    return D2D1::ColorF(0.0f, 120.0f / 255.0f, 215.0f / 255.0f, alpha);
}

D2D1_RECT_F SearchBoxRect(float widthDip) {
    const float boxW = std::min(widthDip < 760.0f ? widthDip - 48.0f : 560.0f,
                                std::max(240.0f, widthDip - 48.0f));
    return D2D1::RectF(24.0f, 20.0f, 24.0f + boxW, 20.0f + kSearchBoxHDip);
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
    const float radius = side * 0.22f;
    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 2; ++col) {
            const float x = left + col * (side + gap);
            const float y = top + row * (side + gap);
            ctx->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + side, y + side), radius, radius),
                                      brush, std::max(1.0f, sizePx * 0.055f));
        }
    }
}

bool IsNoiseAppName(const std::wstring& lowerName) {
    return lowerName.find(L"uninstall") != std::wstring::npos ||
           lowerName.find(L"卸载") != std::wstring::npos ||
           lowerName.find(L"readme") != std::wstring::npos ||
           lowerName.find(L"release notes") != std::wstring::npos ||
           lowerName.find(L"帮助文档") != std::wstring::npos;
}

void PopLastCodePoint(std::wstring& s) {
    if (s.empty()) return;
    if (s.size() >= 2 && s.back() >= 0xDC00 && s.back() <= 0xDFFF) {
        const wchar_t prev = s[s.size() - 2];
        if (prev >= 0xD800 && prev <= 0xDBFF) s.pop_back();
    }
    s.pop_back();
}

wchar_t GbkCharInitial(wchar_t wc) {
    if (wc >= L'a' && wc <= L'z') return wc;
    if (wc >= L'A' && wc <= L'Z') return static_cast<wchar_t>(wc - L'A' + L'a');
    if (wc >= L'0' && wc <= L'9') return wc;
    if (wc < 0x4E00 || wc > 0x9FA5) return 0;

    // 常见多音/二级汉字快捷纠偏
    if (wc == L'微') return L'w';
    if (wc == L'网') return L'w';
    if (wc == L'易') return L'y';
    if (wc == L'云') return L'y';
    if (wc == L'音') return L'y';
    if (wc == L'乐') return L'y';
    if (wc == L'浏') return L'l';
    if (wc == L'览') return L'l';

    char gbk[4]{};
    BOOL defUsed = FALSE;
    const int len = WideCharToMultiByte(936, 0, &wc, 1, gbk, sizeof(gbk), nullptr, &defUsed);
    if (len != 2 || defUsed) return 0;

    const unsigned char hi = static_cast<unsigned char>(gbk[0]);
    const unsigned char lo = static_cast<unsigned char>(gbk[1]);
    const int code = static_cast<int>(hi) * 256 + static_cast<int>(lo);

    struct Range {
        int lo;
        int hi;
        wchar_t ch;
    };
    static const Range kTable[] = {
        {0xB0A1, 0xB0C4, L'a'}, {0xB0C5, 0xB2C0, L'b'}, {0xB2C1, 0xB4ED, L'c'}, {0xB4EE, 0xB6E9, L'd'},
        {0xB6EA, 0xB7A1, L'e'}, {0xB7A2, 0xB8C0, L'f'}, {0xB8C1, 0xB9FD, L'g'}, {0xB9FE, 0xBBF6, L'h'},
        {0xBBF7, 0xBFA5, L'j'}, {0xBFA6, 0xC0AB, L'k'}, {0xC0AC, 0xC2E7, L'l'}, {0xC2E8, 0xC4C2, L'm'},
        {0xC4C3, 0xC5B5, L'n'}, {0xC5B6, 0xC5BD, L'o'}, {0xC5BE, 0xC6D9, L'p'}, {0xC6DA, 0xC8BA, L'q'},
        {0xC8BB, 0xC8F5, L'r'}, {0xC8F6, 0xCBF9, L's'}, {0xCBFA, 0xCDD9, L't'}, {0xCDDA, 0xCEF3, L'w'},
        {0xCEF4, 0xD1B8, L'x'}, {0xD1B9, 0xD4D0, L'y'}, {0xD4D1, 0xD7F9, L'z'},
    };
    for (const auto& r : kTable) {
        if (code >= r.lo && code <= r.hi) return r.ch;
    }
    return 0;
}

}  // namespace

std::wstring LaunchpadWindow::ExtractPinyinInitials(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size());
    for (wchar_t c : text) {
        const wchar_t ini = GbkCharInitial(c);
        if (ini != 0) out.push_back(ini);
    }
    return out;
}

LaunchpadWindow::~LaunchpadWindow() {
    m_shuttingDown.store(true);
    if (m_hwnd) {
        KillTimer(m_hwnd, kTimerLpAnim);
        KillTimer(m_hwnd, kTimerLpCaret);
        DestroyWindow(m_hwnd);
    }
    // 等待极短后台图标加载线程安全收尾
    for (int i = 0; i < 30 && m_bgLoading.load(); ++i) {
        Sleep(10);
    }
}

size_t LaunchpadWindow::AppCount() const {
    std::lock_guard<std::mutex> lock(m_iconMutex);
    return m_allApps.size();
}

void LaunchpadWindow::InvalidateGpuIcons() {
    std::lock_guard<std::mutex> lock(m_iconMutex);
    for (auto& a : m_allApps) {
        a.gpuBitmap = nullptr;
    }
}

void LaunchpadWindow::Initialize(HINSTANCE hInst, CompositionHost& host, GraphicsDevice& gfx,
                                 ContextMenuWindow& contextMenu, Callbacks callbacks) {
    m_gfx = &gfx;
    m_contextMenu = &contextMenu;
    m_callbacks = std::move(callbacks);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpfnWndProc = &LaunchpadWindow::WndProc;
    wc.lpszClassName = kLaunchpadClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kLaunchpadClass,
                             L"MacDockLaunchpad", WS_POPUP, 0, 0, 800, 600, nullptr, nullptr, hInst, this);
    if (!m_hwnd) return;

    const BOOL enableBackdrop = TRUE;
    DwmSetWindowAttribute(m_hwnd, DWMWA_USE_HOSTBACKDROPBRUSH, &enableBackdrop, sizeof(enableBackdrop));
    m_glass.Attach(m_hwnd, host, gfx, true);
}

void LaunchpadWindow::EnsureAppsScanned(const std::vector<DockItemConfig>& pinned) {
    if (m_scanned) return;
    m_scanned = true;

    std::vector<AppEntry> scannedApps;
    std::unordered_set<std::wstring> seenNames;

    auto addApp = [&](const std::wstring& name, const std::wstring& target, const std::wstring& args) {
        if (name.empty() || target.empty()) return;
        const std::wstring lower = AppResolver::NormalizeLower(name);
        if (IsNoiseAppName(lower)) return;
        if (!seenNames.insert(lower).second) return;

        AppEntry e;
        e.name = name;
        e.nameLower = lower;
        e.pinyinInitials = ExtractPinyinInitials(name);
        e.target = target;
        e.args = args;
        const std::filesystem::path tp(Str::ExpandEnv(target));
        e.targetStemLower = AppResolver::NormalizeLower(tp.stem().wstring());
        scannedApps.push_back(std::move(e));
    };

    for (const auto& p : pinned) {
        addApp(p.name, p.target, p.args);
    }

    {
        winrt::com_ptr<IShellItem> appsFolder;
        if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr,
                                           IID_PPV_ARGS(appsFolder.put()))) &&
            appsFolder) {
            winrt::com_ptr<IEnumShellItems> enumerator;
            if (SUCCEEDED(appsFolder->BindToHandler(nullptr, BHID_EnumItems,
                                                    IID_PPV_ARGS(enumerator.put()))) &&
                enumerator) {
                PROPERTYKEY pkAumid{};
                pkAumid.fmtid = {0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}};
                pkAumid.pid = 5;

                winrt::com_ptr<IShellItem> child;
                ULONG fetched = 0;
                while (enumerator->Next(1, child.put(), &fetched) == S_OK && fetched == 1) {
                    PWSTR dispName = nullptr;
                    std::wstring name;
                    if (SUCCEEDED(child->GetDisplayName(SIGDN_NORMALDISPLAY, &dispName)) && dispName) {
                        name = dispName;
                        CoTaskMemFree(dispName);
                    }
                    std::wstring target;
                    winrt::com_ptr<IShellItem2> item2;
                    if (SUCCEEDED(child->QueryInterface(IID_PPV_ARGS(item2.put()))) && item2) {
                        PWSTR aumid = nullptr;
                        if (SUCCEEDED(item2->GetString(pkAumid, &aumid)) && aumid && *aumid) {
                            target = std::wstring(L"shell:AppsFolder\\") + aumid;
                            CoTaskMemFree(aumid);
                        }
                    }
                    if (!name.empty() && !target.empty()) {
                        addApp(name, target, L"");
                    }
                    child = nullptr;
                    if (scannedApps.size() >= 380) break;
                }
            }
        }
    }

    auto scanFolder = [&](REFKNOWNFOLDERID id) {
        const std::wstring dir = Str::KnownFolder(id);
        if (dir.empty()) return;
        std::error_code ec;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(
                 std::filesystem::path(dir), std::filesystem::directory_options::skip_permission_denied, ec)) {
            if (ec) break;
            if (!entry.is_regular_file(ec)) continue;
            const std::wstring ext = AppResolver::NormalizeLower(entry.path().extension().wstring());
            if (ext != L".lnk") continue;
            addApp(entry.path().stem().wstring(), entry.path().wstring(), L"");
            if (scannedApps.size() >= 480) break;
        }
    };

    scanFolder(FOLDERID_CommonPrograms);
    scanFolder(FOLDERID_Programs);

    std::sort(scannedApps.begin(), scannedApps.end(),
              [](const AppEntry& a, const AppEntry& b) { return a.nameLower < b.nameLower; });

    {
        std::lock_guard<std::mutex> lock(m_iconMutex);
        m_allApps = std::move(scannedApps);
    }

    StartBackgroundIconLoader();
}

void LaunchpadWindow::StartBackgroundIconLoader() {
    bool expected = false;
    if (!m_bgLoading.compare_exchange_strong(expected, true)) return;

    const HWND notifyHwnd = m_hwnd;
    std::thread([this, notifyHwnd]() {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        size_t idx = 0;
        uint32_t loadedGeneration = 0;
        while (!m_shuttingDown.load()) {
            std::wstring target, name;
            int iconPx = 0;
            bool useThemedIcons = false;
            {
                std::lock_guard<std::mutex> lock(m_iconMutex);
                if (loadedGeneration != m_iconGeneration) {
                    loadedGeneration = m_iconGeneration;
                    idx = 0;
                }
                if (idx >= m_allApps.size()) break;
                if (m_allApps[idx].iconReady) {
                    ++idx;
                    continue;
                }
                target = m_allApps[idx].target;
                name = m_allApps[idx].name;
                iconPx = m_iconSizePx;
                useThemedIcons = m_useMacIcons;
            }

            IconBitmap bmp = LoadAppIcon(target, name, useThemedIcons, iconPx);
            bool stored = false;
            {
                std::lock_guard<std::mutex> lock(m_iconMutex);
                if (idx < m_allApps.size() && loadedGeneration == m_iconGeneration &&
                    !m_allApps[idx].iconReady) {
                    m_allApps[idx].icon = std::move(bmp);
                    m_allApps[idx].iconReady = true;
                    stored = true;
                }
            }
            if (!stored) {
                // 主题、DPI 或图标开关在提取期间变化时丢弃旧结果，并按新代次重试。
                idx = 0;
                continue;
            }
            if ((idx % 12 == 11) && notifyHwnd && IsWindow(notifyHwnd)) {
                PostMessageW(notifyHwnd, kMsgIconsUpdated, 0, 0);
            }
            ++idx;
        }
        if (notifyHwnd && IsWindow(notifyHwnd) && !m_shuttingDown.load()) {
            PostMessageW(notifyHwnd, kMsgIconsUpdated, 1, 0);
        }
        CoUninitialize();
        {
            std::lock_guard<std::mutex> lock(m_iconMutex);
            const bool hasPendingIcons = std::any_of(
                m_allApps.begin(), m_allApps.end(), [](const AppEntry& app) { return !app.iconReady; });
            m_bgLoading.store(false);
            if (hasPendingIcons && !m_shuttingDown.load()) StartBackgroundIconLoader();
        }
    }).detach();
}

void LaunchpadWindow::Toggle(const std::vector<DockItemConfig>& pinned, HMONITOR monitor, float dpiScale,
                             const Theme& theme, bool useMacIcons) {
    if (m_visible) {
        Hide();
        return;
    }
    if (!m_hwnd) return;

    const bool themeChanged = m_theme.dark != theme.dark || m_theme.transparency != theme.transparency;
    const bool iconSourceChanged = useMacIcons != m_useMacIcons;
    const float nextDpiScale = std::max(1.0f, dpiScale);
    const int nextIconSizePx =
        mathx::Clamp(static_cast<int>(std::lround(96.0f * nextDpiScale)), 80, 160);
    const bool iconSizeChanged = nextIconSizePx != m_iconSizePx;
    {
        std::lock_guard<std::mutex> lock(m_iconMutex);
        m_useMacIcons = useMacIcons;
        m_iconSizePx = nextIconSizePx;
        if (themeChanged || iconSourceChanged || iconSizeChanged) {
            ++m_iconGeneration;
            for (auto& app : m_allApps) {
                app.gpuBitmap = nullptr;
                if (iconSourceChanged || iconSizeChanged) {
                    app.icon = {};
                    app.iconReady = false;
                }
            }
        }
    }

    m_theme = theme;
    m_dpiScale = nextDpiScale;
    m_query.clear();
    m_toastText.clear();
    m_page = 0;
    m_hoverCell = -1;
    m_hoverPinned = -1;
    m_searchFocused = true;
    m_caretBlinkOn = true;

    EnsureAppsScanned(pinned);
    if (!m_bgLoading.load()) StartBackgroundIconLoader();

    HMONITOR mon = monitor ? monitor : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    m_monLeftPx = mi.rcMonitor.left;
    m_monTopPx = mi.rcMonitor.top;
    const int monW = std::max(480, static_cast<int>(mi.rcMonitor.right - mi.rcMonitor.left));
    const int monH = std::max(360, static_cast<int>(mi.rcMonitor.bottom - mi.rcMonitor.top));
    const float panelWDip = std::min(1120.0f, std::max(720.0f, static_cast<float>(monW) / m_dpiScale - 80.0f));
    const float panelHDip = std::min(760.0f, std::max(520.0f, static_cast<float>(monH) / m_dpiScale - 80.0f));
    const int winW = static_cast<int>(std::lround(panelWDip * m_dpiScale));
    const int winH = static_cast<int>(std::lround(panelHDip * m_dpiScale));
    const int left = mi.rcMonitor.left + (monW - winW) / 2;
    const int top = mi.rcMonitor.top + (monH - winH) / 2;
    m_monLeftPx = left;
    m_monTopPx = top;
    m_widthDip = panelWDip;
    m_heightDip = panelHDip;

    // 居中启动器：与 Dock、顶部栏共用同一份 Theme（颜色/透明度/磨砂）。
    m_glass.ConfigureFullWindow(winW, winH, m_dpiScale, m_theme, m_theme.blurSigma,
                                m_theme.tint.a / 255.0f, m_theme.cornerRadius);
    m_titleFmt = m_glass.CreateTextFormat(20.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_metaFmt = m_glass.CreateTextFormat(11.5f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_searchFmt = m_glass.CreateTextFormat(13.5f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_labelFmt = m_glass.CreateTextFormat(12.0f, DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_TEXT_ALIGNMENT_CENTER, true);
    m_hintFmt = m_glass.CreateTextFormat(11.0f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_CENTER, true);

    m_openScale.Snap(0.97f);
    m_openScale.target = 1.0f;
    m_pageOffsetDip.Snap(0.0f);
    m_pageOffsetDip.target = 0.0f;

    RebuildFiltered();
    RebuildPageSlots();
    Redraw();

    SetWindowPos(m_hwnd, HWND_TOPMOST, left, top, winW, winH, SWP_SHOWWINDOW);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    SetTimer(m_hwnd, kTimerLpAnim, 16, nullptr);
    SetTimer(m_hwnd, kTimerLpCaret, 520, nullptr);
    m_visible = true;
}

void LaunchpadWindow::ApplyTheme(const Theme& theme) {
    m_theme = theme;
    if (!m_visible || !m_hwnd) return;
    const int winW = static_cast<int>(std::lround(m_widthDip * m_dpiScale));
    const int winH = static_cast<int>(std::lround(m_heightDip * m_dpiScale));
    m_glass.ConfigureFullWindow(winW, winH, m_dpiScale, m_theme, m_theme.blurSigma,
                                m_theme.tint.a / 255.0f, m_theme.cornerRadius);
    Redraw();
}

void LaunchpadWindow::Hide() {
    if (!m_visible) return;
    m_visible = false;
    m_suppressDeactivateHide = false;
    if (m_contextMenu && m_contextMenu->IsVisible()) m_contextMenu->Hide();
    KillTimer(m_hwnd, kTimerLpAnim);
    KillTimer(m_hwnd, kTimerLpCaret);
    ShowWindow(m_hwnd, SW_HIDE);
    m_pageSlots.clear();
    m_pinnedSlots.clear();
    // 重要：保留已提取的图标缓存与 GPU 纹理，下次按快捷键/点图标 0 毫秒瞬间秒开！
    m_glass.ReleaseSurfaces();
}

int LaunchpadWindow::TotalPages() const {
    if (m_filtered.empty()) return 1;
    return static_cast<int>((m_filtered.size() + kPerPage - 1) / kPerPage);
}

void LaunchpadWindow::RebuildFiltered() {
    m_filtered.clear();
    const std::wstring qLower = AppResolver::NormalizeLower(m_query);
    std::lock_guard<std::mutex> lock(m_iconMutex);
    for (size_t i = 0; i < m_allApps.size(); ++i) {
        const auto& a = m_allApps[i];
        if (qLower.empty() || a.nameLower.find(qLower) != std::wstring::npos ||
            a.targetStemLower.find(qLower) != std::wstring::npos ||
            (!a.pinyinInitials.empty() && a.pinyinInitials.find(qLower) != std::wstring::npos)) {
            m_filtered.push_back(i);
        }
    }
    m_page = std::clamp(m_page, 0, std::max(0, TotalPages() - 1));
}

void LaunchpadWindow::RebuildPageSlots() {
    m_pageSlots.clear();
    m_pinnedSlots.clear();
    m_hoverCell = -1;
    m_hoverPinned = -1;

    const int iconPx = mathx::Clamp(static_cast<int>(std::lround(96.0f * m_dpiScale)), 80, 160);
    auto ensureIcon = [&](size_t appIdx) {
        if (appIdx >= m_allApps.size()) return;
        std::lock_guard<std::mutex> lock(m_iconMutex);
        auto& app = m_allApps[appIdx];
        if (!app.iconReady) {
            app.icon = LoadAppIcon(app.target, app.name, m_useMacIcons, iconPx);
            app.iconReady = true;
        }
    };

    const bool startLayout = m_query.empty() && m_widthDip >= 900.0f;
    if (startLayout) {
        const float left = 28.0f;
        const float top = 122.0f;
        for (size_t i = 0; i < m_allApps.size() && m_pinnedSlots.size() < kPinnedPerPage; ++i) {
            if (!m_callbacks.isPinned || !m_callbacks.isPinned(m_allApps[i].target)) continue;
            ensureIcon(i);
            const size_t local = m_pinnedSlots.size();
            CellSlot slot;
            slot.appIndex = i;
            slot.xDip = left + static_cast<float>(local % kPinnedCols) * 55.0f;
            slot.yDip = top + static_cast<float>(local / kPinnedCols) * 78.0f;
            slot.wDip = 55.0f;
            slot.hDip = 76.0f;
            m_pinnedSlots.push_back(slot);
        }
    }

    const size_t start = static_cast<size_t>(m_page) * kPerPage;
    const size_t end = std::min(m_filtered.size(), start + kPerPage);
    const float gridLeft = startLayout ? 390.0f : 24.0f;
    const float gridRight = m_widthDip - 24.0f;
    const float gridTop = startLayout ? 122.0f : 84.0f;
    const float gridBottom = startLayout ? 76.0f : 70.0f;
    const float gridW = std::max(240.0f, gridRight - gridLeft);
    const float gridH = std::max(120.0f, m_heightDip - gridTop - gridBottom);
    const float cellW = gridW / static_cast<float>(kCols);
    const float cellH = gridH / static_cast<float>(kRows);

    for (size_t i = start; i < end; ++i) {
        const size_t appIdx = m_filtered[i];
        ensureIcon(appIdx);
        const size_t local = i - start;
        const int r = static_cast<int>(local) / kCols;
        const int c = static_cast<int>(local) % kCols;
        CellSlot slot;
        slot.appIndex = appIdx;
        slot.xDip = gridLeft + c * cellW;
        slot.yDip = gridTop + r * cellH;
        slot.wDip = cellW;
        slot.hDip = cellH;
        m_pageSlots.push_back(slot);
    }
}

void LaunchpadWindow::StepAnim() {
    if (!m_visible) return;
    const SpringParams sp = SpringParams::FromResponse(0.22f, 0.86f);
    bool anim = false;
    anim |= m_openScale.Step(0.016f, sp, 0.001f);
    anim |= m_pageOffsetDip.Step(0.016f, sp, 0.25f);
    Redraw();
    if (!anim) {
        KillTimer(m_hwnd, kTimerLpAnim);
    }
}

void LaunchpadWindow::Redraw() {
    const float s = m_dpiScale;
    const float line = std::max(1.0f, std::round(s));
    m_glass.DrawForeground([&](ID2D1DeviceContext* ctx) {
        ctx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

        winrt::com_ptr<ID2D1SolidColorBrush> textB, subB, searchBg, searchBorder, accentB, accentSoftB,
            cardB, cardHoverB, cardBorderB, cardHoverBorderB, dotB, iconTileB;
        D2D1_COLOR_F secondary = m_theme.tooltipText.ToD2D();
        secondary.a *= 0.68f;
        ctx->CreateSolidColorBrush(m_theme.tooltipText.ToD2D(), textB.put());
        ctx->CreateSolidColorBrush(secondary, subB.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.065f)
                                                : D2D1::ColorF(1, 1, 1, 0.74f),
                                   searchBg.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.14f)
                                                : D2D1::ColorF(0, 0, 0, 0.12f),
                                   searchBorder.put());
        ctx->CreateSolidColorBrush(AccentColor(), accentB.put());
        ctx->CreateSolidColorBrush(AccentColor(0.10f), accentSoftB.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.035f)
                                                : D2D1::ColorF(1, 1, 1, 0.56f),
                                   cardB.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.085f)
                                                : D2D1::ColorF(1, 1, 1, 0.80f),
                                   cardHoverB.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.11f)
                                                : D2D1::ColorF(0, 0, 0, 0.09f),
                                   cardBorderB.put());
        ctx->CreateSolidColorBrush(AccentColor(0.66f), cardHoverBorderB.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.24f)
                                                : D2D1::ColorF(0, 0, 0, 0.18f),
                                   dotB.put());
        ctx->CreateSolidColorBrush(m_theme.dark ? D2D1::ColorF(1, 1, 1, 0.075f)
                                                : D2D1::ColorF(0, 0, 0, 0.045f),
                                   iconTileB.put());

        const bool startLayout = m_query.empty() && m_widthDip >= 900.0f;
        if (m_titleFmt) {
            ctx->DrawTextW(startLayout ? L"已固定" : L"所有应用", startLayout ? 3 : 4, m_titleFmt.get(),
                           D2D1::RectF(28.0f * s, 76.0f * s,
                                       startLayout ? 350.0f * s : 390.0f * s, 112.0f * s),
                           textB.get());
        }
        if (startLayout && m_titleFmt) {
            ctx->DrawTextW(m_query.empty() ? L"所有应用" : L"搜索结果", 4, m_titleFmt.get(),
                           D2D1::RectF(390.0f * s, 76.0f * s, (m_widthDip - 28.0f) * s, 112.0f * s),
                           textB.get());
            ctx->DrawLine(D2D1::Point2F(370.0f * s, 82.0f * s),
                          D2D1::Point2F(370.0f * s, (m_heightDip - 70.0f) * s),
                          cardBorderB.get(), line);
        }
        if (m_metaFmt) {
            std::wstring meta = std::to_wstring(m_filtered.size()) + (m_query.empty() ? L" 个应用" : L" 个结果");
            if (TotalPages() > 1) {
                meta += L"  ·  第 " + std::to_wstring(m_page + 1) + L" / " + std::to_wstring(TotalPages()) + L" 页";
            }
            ctx->DrawTextW(meta.c_str(), static_cast<UINT32>(meta.size()), m_metaFmt.get(),
                           D2D1::RectF((startLayout ? 390.0f : 28.0f) * s, 112.0f * s,
                                       (m_widthDip - 28.0f) * s, 132.0f * s),
                           subB.get());
        }

        const D2D1_RECT_F searchRcDip = SearchBoxRect(m_widthDip);
        const D2D1_RECT_F searchRc = D2D1::RectF(searchRcDip.left * s, searchRcDip.top * s,
                                                  searchRcDip.right * s, searchRcDip.bottom * s);
        const D2D1_ROUNDED_RECT searchRR = D2D1::RoundedRect(searchRc, 8.0f * s, 8.0f * s);
        ctx->FillRoundedRectangle(searchRR, searchBg.get());
        ctx->DrawRoundedRectangle(searchRR, m_searchFocused ? accentB.get() : searchBorder.get(),
                                  (m_searchFocused ? 1.5f : 1.0f) * s);
        DrawSearchGlyph(ctx, (searchRcDip.left + 20.0f) * s,
                        (searchRcDip.top + kSearchBoxHDip * 0.5f) * s, 17.0f * s, subB.get());

        if (m_searchFmt) {
            std::wstring shown = m_query.empty() ? L"搜索应用（支持拼音首字母）"
                                                 : m_query + (m_searchFocused && m_caretBlinkOn ? L"|" : L"");
            ctx->DrawTextW(shown.c_str(), static_cast<UINT32>(shown.size()), m_searchFmt.get(),
                           D2D1::RectF((searchRcDip.left + 38.0f) * s, searchRc.top,
                                       (searchRcDip.right - 34.0f) * s, searchRc.bottom),
                           m_query.empty() ? subB.get() : textB.get());
        }
        if (!m_query.empty()) {
            const float cx = (searchRcDip.right - 18.0f) * s;
            const float cy = (searchRcDip.top + kSearchBoxHDip * 0.5f) * s;
            const float d = 3.2f * s;
            ctx->DrawLine(D2D1::Point2F(cx - d, cy - d), D2D1::Point2F(cx + d, cy + d), subB.get(), 1.4f * s);
            ctx->DrawLine(D2D1::Point2F(cx + d, cy - d), D2D1::Point2F(cx - d, cy + d), subB.get(), 1.4f * s);
        }

        const float gridTop = startLayout ? 122.0f : 84.0f;
        if (!m_toastText.empty() && m_hintFmt) {
            ctx->DrawTextW(m_toastText.c_str(), static_cast<UINT32>(m_toastText.size()), m_hintFmt.get(),
                           D2D1::RectF(28.0f * s, (gridTop - 26.0f) * s,
                                       (m_widthDip - 28.0f) * s, (gridTop - 4.0f) * s),
                           accentB.get());
        }

        // 2. 应用网格（整体缩放与翻页滑动变换 + GPU 纹理直绘，60-240Hz 零卡顿！）
        const float centerPxX = m_widthDip * 0.5f * s;
        const float centerPxY = m_heightDip * 0.5f * s;
        const float sc = m_openScale.value;
        const float slidePx = m_pageOffsetDip.value * s;
        ctx->SetTransform(D2D1::Matrix3x2F::Scale(sc, sc, D2D1::Point2F(centerPxX, centerPxY)) *
                          D2D1::Matrix3x2F::Translation(slidePx, 0.0f));

        const auto bmpProps = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));

        std::lock_guard<std::mutex> lock(m_iconMutex);
        for (size_t i = 0; i < m_pinnedSlots.size(); ++i) {
            const auto& slot = m_pinnedSlots[i];
            if (slot.appIndex >= m_allApps.size()) continue;
            auto& app = m_allApps[slot.appIndex];
            const bool hover = static_cast<int>(i) == m_hoverPinned;
            const D2D1_RECT_F card = D2D1::RectF((slot.xDip + 2.0f) * s, (slot.yDip + 2.0f) * s,
                                                  (slot.xDip + slot.wDip - 2.0f) * s,
                                                  (slot.yDip + slot.hDip - 2.0f) * s);
            ctx->FillRoundedRectangle(D2D1::RoundedRect(card, 8.0f * s, 8.0f * s),
                                      hover ? cardHoverB.get() : iconTileB.get());
            if (hover) {
                ctx->FillRoundedRectangle(D2D1::RoundedRect(card, 8.0f * s, 8.0f * s), accentSoftB.get());
            }
            const float iconSz = 36.0f * s;
            const float cx = (slot.xDip + slot.wDip * 0.5f) * s;
            const float iconTop = (slot.yDip + 8.0f) * s;
            if (!app.gpuBitmap && !app.icon.Empty()) {
                ctx->CreateBitmap(
                    D2D1::SizeU(static_cast<UINT32>(app.icon.width), static_cast<UINT32>(app.icon.height)),
                    app.icon.bgra.data(), static_cast<UINT32>(app.icon.width) * 4, bmpProps,
                    app.gpuBitmap.put());
            }
            if (app.gpuBitmap) {
                const D2D1_RECT_F dst = D2D1::RectF(cx - iconSz * 0.5f, iconTop,
                                                      cx + iconSz * 0.5f, iconTop + iconSz);
                ctx->DrawBitmap(app.gpuBitmap.get(), &dst, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
            } else {
                const D2D1_RECT_F tile = D2D1::RectF(cx - iconSz * 0.5f, iconTop,
                                                       cx + iconSz * 0.5f, iconTop + iconSz);
                ctx->FillRoundedRectangle(D2D1::RoundedRect(tile, 8.0f * s, 8.0f * s), cardB.get());
                DrawAppGlyph(ctx, cx, iconTop + iconSz * 0.5f, iconSz * 0.52f, subB.get());
            }
            if (m_labelFmt) {
                ctx->DrawTextW(app.name.c_str(), static_cast<UINT32>(app.name.size()), m_labelFmt.get(),
                               D2D1::RectF(card.left + 2.0f * s, (slot.yDip + 49.0f) * s,
                                           card.right - 2.0f * s, card.bottom - 3.0f * s),
                               textB.get());
            }
        }

        if (m_pageSlots.empty()) {
            const float panelW = std::min(420.0f, m_widthDip - 48.0f) * s;
            const float panelH = 142.0f * s;
            const D2D1_RECT_F panel = D2D1::RectF(centerPxX - panelW * 0.5f, centerPxY - panelH * 0.5f,
                                                   centerPxX + panelW * 0.5f, centerPxY + panelH * 0.5f);
            ctx->FillRoundedRectangle(D2D1::RoundedRect(panel, 12.0f * s, 12.0f * s), cardB.get());
            ctx->DrawRoundedRectangle(D2D1::RoundedRect(panel, 12.0f * s, 12.0f * s), cardBorderB.get(), line);
            DrawAppGlyph(ctx, centerPxX, centerPxY - 34.0f * s, 30.0f * s, subB.get());
            if (m_titleFmt) {
                ctx->DrawTextW(L"未找到应用", 5, m_titleFmt.get(),
                               D2D1::RectF(panel.left, centerPxY - 10.0f * s, panel.right,
                                           centerPxY + 22.0f * s),
                               textB.get());
            }
            if (m_hintFmt) {
                ctx->DrawTextW(L"尝试其他名称或拼音首字母", 12, m_hintFmt.get(),
                               D2D1::RectF(panel.left, centerPxY + 28.0f * s, panel.right,
                                           centerPxY + 52.0f * s),
                               subB.get());
            }
        }

        for (size_t i = 0; i < m_pageSlots.size(); ++i) {
            const auto& slot = m_pageSlots[i];
            if (slot.appIndex >= m_allApps.size()) continue;
            auto& app = m_allApps[slot.appIndex];
            const bool hover = static_cast<int>(i) == m_hoverCell;
            const bool pinned = m_callbacks.isPinned && m_callbacks.isPinned(app.target);

            const float inset = kCardGapDip * 0.5f;
            const D2D1_RECT_F card = D2D1::RectF((slot.xDip + inset) * s, (slot.yDip + inset) * s,
                                                  (slot.xDip + slot.wDip - inset) * s,
                                                  (slot.yDip + slot.hDip - inset) * s);
            const float cardRadius = 10.0f * s;
            ctx->FillRoundedRectangle(D2D1::RoundedRect(card, cardRadius, cardRadius),
                                      hover ? cardHoverB.get() : cardB.get());
            if (hover) {
                ctx->FillRoundedRectangle(D2D1::RoundedRect(card, cardRadius, cardRadius), accentSoftB.get());
            }
            ctx->DrawRoundedRectangle(D2D1::RoundedRect(card, cardRadius, cardRadius),
                                      hover ? cardHoverBorderB.get() : cardBorderB.get(), line);

            const float iconSzDip = std::clamp(slot.hDip * 0.43f, 28.0f, hover ? 52.0f : 48.0f);
            const float iconSz = iconSzDip * s;
            const float cx = (slot.xDip + slot.wDip * 0.5f) * s;
            const float iconY = (slot.yDip + inset + 10.0f - (hover ? 2.0f : 0.0f)) * s;

            if (!app.gpuBitmap && !app.icon.Empty()) {
                ctx->CreateBitmap(
                    D2D1::SizeU(static_cast<UINT32>(app.icon.width), static_cast<UINT32>(app.icon.height)),
                    app.icon.bgra.data(), static_cast<UINT32>(app.icon.width) * 4, bmpProps,
                    app.gpuBitmap.put());
            }
            if (app.gpuBitmap) {
                const D2D1_RECT_F dst = D2D1::RectF(cx - iconSz * 0.5f, iconY,
                                                      cx + iconSz * 0.5f, iconY + iconSz);
                ctx->DrawBitmap(app.gpuBitmap.get(), &dst, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
            } else {
                const D2D1_RECT_F tile = D2D1::RectF(cx - iconSz * 0.5f, iconY,
                                                       cx + iconSz * 0.5f, iconY + iconSz);
                ctx->FillRoundedRectangle(D2D1::RoundedRect(tile, 9.0f * s, 9.0f * s), iconTileB.get());
                DrawAppGlyph(ctx, cx, iconY + iconSz * 0.5f, iconSz * 0.52f, subB.get());
            }

            if (pinned) {
                ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(card.right - 11.0f * s, card.top + 11.0f * s),
                                                3.2f * s, 3.2f),
                                 accentB.get());
            }

            if (m_labelFmt) {
                const float labelTop = (slot.yDip + inset + 12.0f + iconSzDip + 5.0f) * s;
                const float labelBottom = card.bottom - 7.0f * s;
                if (labelBottom > labelTop) {
                    ctx->DrawTextW(app.name.c_str(), static_cast<UINT32>(app.name.size()), m_labelFmt.get(),
                                   D2D1::RectF(card.left + 7.0f * s, labelTop, card.right - 7.0f * s,
                                               labelBottom),
                                   textB.get());
                }
            }
        }

        ctx->SetTransform(D2D1::Matrix3x2F::Identity());

        const int pages = TotalPages();
        if (pages > 1) {
            const float gap = 15.0f * s;
            const float totalW = (pages - 1) * gap + 10.0f * s;
            const float dotsCenterDip = startLayout ? (390.0f + m_widthDip - 24.0f) * 0.5f
                                                    : m_widthDip * 0.5f;
            const float baseX = dotsCenterDip * s - totalW * 0.5f;
            const float dotY = (m_heightDip - 45.0f) * s;
            for (int p = 0; p < pages; ++p) {
                const float x = baseX + p * gap + (p == m_page ? 5.0f * s : 0.0f);
                if (p == m_page) {
                    const D2D1_ROUNDED_RECT active =
                        D2D1::RoundedRect(D2D1::RectF(x - 7.0f * s, dotY - 2.0f * s,
                                                       x + 7.0f * s, dotY + 2.0f * s),
                                         2.0f * s, 2.0f * s);
                    ctx->FillRoundedRectangle(active, accentB.get());
                } else {
                    ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, dotY), 2.2f * s, 2.2f), dotB.get());
                }
            }
        }

        if (m_hintFmt) {
            const wchar_t* hint = L"Enter 打开  ·  ← → 翻页  ·  右键更多操作";
            ctx->DrawTextW(hint, static_cast<UINT32>(wcslen(hint)), m_hintFmt.get(),
                           D2D1::RectF(0.0f, (m_heightDip - 28.0f) * s, m_widthDip * s,
                                       (m_heightDip - 6.0f) * s),
                           subB.get());
        }
    });
}

int LaunchpadWindow::HitTestCell(float dipX, float dipY) const {
    for (size_t i = 0; i < m_pageSlots.size(); ++i) {
        const auto& c = m_pageSlots[i];
        if (dipX >= c.xDip + 6.0f && dipX <= c.xDip + c.wDip - 6.0f && dipY >= c.yDip + 4.0f &&
            dipY <= c.yDip + c.hDip - 4.0f) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int LaunchpadWindow::HitTestPinned(float dipX, float dipY) const {
    for (size_t i = 0; i < m_pinnedSlots.size(); ++i) {
        const auto& c = m_pinnedSlots[i];
        if (dipX >= c.xDip + 2.0f && dipX <= c.xDip + c.wDip - 2.0f &&
            dipY >= c.yDip + 2.0f && dipY <= c.yDip + c.hDip - 2.0f) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool LaunchpadWindow::IsPointInSearchBox(float dipX, float dipY, bool& outHitClear) const {
    outHitClear = false;
    const D2D1_RECT_F box = SearchBoxRect(m_widthDip);
    if (dipX >= box.left && dipX <= box.right && dipY >= box.top && dipY <= box.bottom) {
        if (!m_query.empty() && dipX >= box.right - 34.0f) outHitClear = true;
        return true;
    }
    return false;
}

void LaunchpadWindow::ShowAppContextMenu(size_t appIdx, int screenX, int screenY) {
    if (!m_contextMenu) return;

    std::wstring name, target, args;
    {
        std::lock_guard<std::mutex> lock(m_iconMutex);
        if (appIdx >= m_allApps.size()) return;
        name = m_allApps[appIdx].name;
        target = m_allApps[appIdx].target;
        args = m_allApps[appIdx].args;
    }

    const bool pinned = m_callbacks.isPinned && m_callbacks.isPinned(target);
    std::vector<ContextMenuItem> menu = {
        {1, L"打开「" + name + L"」", true, false, false, false},
        {2, L"打开文件所在位置", true, false, false, false},
        ContextMenuItem::Separator(),
        {3, pinned ? L"从程序坞取消固定" : L"固定到程序坞", true, pinned, false, false},
        ContextMenuItem::Separator(),
        {4, L"卸载「" + name + L"」…", true, false, true, false},
    };

    // 弹出右键菜单时保持启动台开启，方便连续固定管理或直接选择卸载/打开位置
    m_suppressDeactivateHide = true;
    m_contextMenu->Show(screenX, screenY, menu, m_theme, m_dpiScale,
                        [this, name, target, args](int id) {
                            m_suppressDeactivateHide = false;
                            if (id == 1) {
                                Hide();
                                Launcher::Launch(target, args);
                            } else if (id == 2) {
                                Hide();
                                Launcher::OpenFileLocation(target);
                            } else if (id == 3 && m_callbacks.onTogglePin) {
                                const bool nowPin = m_callbacks.onTogglePin({name, target, args, L""});
                                m_toastText = nowPin ? (L"已固定「" + name + L"」到程序坞")
                                                     : (L"已从程序坞取消固定「" + name + L"」");
                                if (m_visible) {
                                    SetForegroundWindow(m_hwnd);
                                    SetFocus(m_hwnd);
                                    Redraw();
                                }
                            } else if (id == 4) {
                                Hide();
                                Launcher::UninstallApp(name, target, nullptr);
                            }
                        });
}

LRESULT CALLBACK LaunchpadWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    LaunchpadWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<LaunchpadWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<LaunchpadWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleMessage(hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT LaunchpadWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == kMsgIconsUpdated) {
        if (m_visible) Redraw();
        return 0;
    }

    switch (msg) {
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE && !m_suppressDeactivateHide) {
                Hide();
            }
            return 0;

        case WM_TIMER:
            if (wParam == kTimerLpAnim) {
                StepAnim();
            } else if (wParam == kTimerLpCaret && m_visible && m_searchFocused) {
                m_caretBlinkOn = !m_caretBlinkOn;
                Redraw();
            }
            return 0;

        case WM_IME_STARTCOMPOSITION: {
            if (HIMC himc = ImmGetContext(hwnd)) {
                COMPOSITIONFORM cf{};
                cf.dwStyle = CFS_POINT;
                const D2D1_RECT_F searchBox = SearchBoxRect(m_widthDip);
                cf.ptCurrentPos = {static_cast<LONG>((searchBox.left + 40.0f) * m_dpiScale),
                                   static_cast<LONG>((searchBox.bottom + 4.0f) * m_dpiScale)};
                ImmSetCompositionWindow(himc, &cf);
                ImmReleaseContext(hwnd, himc);
            }
            break;
        }

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                if (!m_query.empty()) {
                    m_query.clear();
                    m_page = 0;
                    m_hoverCell = -1;
                    RebuildFiltered();
                    RebuildPageSlots();
                    Redraw();
                } else {
                    Hide();
                }
                return 0;
            }
            if (wParam == VK_LEFT && m_page > 0) {
                --m_page;
                m_hoverCell = -1;
                m_pageOffsetDip.Snap(-96.0f);
                m_pageOffsetDip.target = 0.0f;
                RebuildPageSlots();
                SetTimer(hwnd, kTimerLpAnim, 16, nullptr);
                Redraw();
                return 0;
            }
            if (wParam == VK_RIGHT && m_page + 1 < TotalPages()) {
                ++m_page;
                m_hoverCell = -1;
                m_pageOffsetDip.Snap(96.0f);
                m_pageOffsetDip.target = 0.0f;
                RebuildPageSlots();
                SetTimer(hwnd, kTimerLpAnim, 16, nullptr);
                Redraw();
                return 0;
            }
            if (wParam == VK_RETURN && !m_pageSlots.empty()) {
                std::wstring target, args;
                {
                    std::lock_guard<std::mutex> lock(m_iconMutex);
                    const auto& app = m_allApps[m_pageSlots.front().appIndex];
                    target = app.target;
                    args = app.args;
                }
                Hide();
                Launcher::Launch(target, args);
                return 0;
            }
            if (wParam == VK_BACK && !m_query.empty()) {
                PopLastCodePoint(m_query);
                m_page = 0;
                m_hoverCell = -1;
                m_searchFocused = true;
                m_caretBlinkOn = true;
                RebuildFiltered();
                RebuildPageSlots();
                Redraw();
                return 0;
            }
            // 支持 Ctrl+V 粘贴应用名到启动台搜索框
            if (wParam == 'V' && (GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                if (OpenClipboard(hwnd)) {
                    if (HANDLE hData = GetClipboardData(CF_UNICODETEXT)) {
                        if (const auto* wtxt = static_cast<const wchar_t*>(GlobalLock(hData))) {
                            for (size_t i = 0; wtxt[i] && m_query.size() < 42; ++i) {
                                if (wtxt[i] >= 32 && wtxt[i] != L'\r' && wtxt[i] != L'\n') {
                                    m_query.push_back(wtxt[i]);
                                }
                            }
                            GlobalUnlock(hData);
                        }
                    }
                    CloseClipboard();
                    m_page = 0;
                    m_searchFocused = true;
                    RebuildFiltered();
                    RebuildPageSlots();
                    Redraw();
                }
                return 0;
            }
            break;

        case WM_CHAR: {
            const wchar_t ch = static_cast<wchar_t>(wParam);
            if (ch >= 32 && ch != 127 && m_query.size() < 42) {
                m_query.push_back(ch);
                m_page = 0;
                m_hoverCell = -1;
                m_searchFocused = true;
                m_caretBlinkOn = true;
                RebuildFiltered();
                RebuildPageSlots();
                Redraw();
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            const int next = std::clamp(m_page + (delta < 0 ? 1 : -1), 0, std::max(0, TotalPages() - 1));
            if (next != m_page) {
                const bool forward = (next > m_page);
                m_page = next;
                m_hoverCell = -1;
                m_pageOffsetDip.Snap(forward ? 92.0f : -92.0f);
                m_pageOffsetDip.target = 0.0f;
                RebuildPageSlots();
                SetTimer(hwnd, kTimerLpAnim, 16, nullptr);
                Redraw();
            }
            return 0;
        }

        case WM_MOUSEMOVE: {
            const float dipX = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale;
            const float dipY = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale;
            bool dummyClear = false;
            if (IsPointInSearchBox(dipX, dipY, dummyClear)) {
                SetCursor(LoadCursorW(nullptr, dummyClear ? IDC_HAND : IDC_IBEAM));
                if (m_hoverCell != -1 || m_hoverPinned != -1) {
                    m_hoverCell = -1;
                    m_hoverPinned = -1;
                    Redraw();
                }
                return 0;
            }
            const int hitPinned = HitTestPinned(dipX, dipY);
            const int hit = hitPinned >= 0 ? -1 : HitTestCell(dipX, dipY);
            SetCursor(LoadCursorW(nullptr, hitPinned >= 0 || hit >= 0 ? IDC_HAND : IDC_ARROW));
            if (hitPinned != m_hoverPinned || hit != m_hoverCell) {
                m_hoverPinned = hitPinned;
                m_hoverCell = hit;
                Redraw();
            }
            return 0;
        }

        case WM_RBUTTONUP: {
            const float dipX = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale;
            const float dipY = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale;
            const int hitPinned = HitTestPinned(dipX, dipY);
            if (hitPinned >= 0 && static_cast<size_t>(hitPinned) < m_pinnedSlots.size()) {
                POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ClientToScreen(hwnd, &pt);
                ShowAppContextMenu(m_pinnedSlots[hitPinned].appIndex, pt.x, pt.y);
                return 0;
            }
            const int hit = HitTestCell(dipX, dipY);
            if (hit >= 0 && static_cast<size_t>(hit) < m_pageSlots.size()) {
                POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ClientToScreen(hwnd, &pt);
                ShowAppContextMenu(m_pageSlots[hit].appIndex, pt.x, pt.y);
            }
            return 0;
        }

        case WM_LBUTTONUP: {
            if (m_contextMenu && m_contextMenu->IsVisible()) {
                m_contextMenu->Hide();
                m_suppressDeactivateHide = false;
                return 0;
            }

            const float dipX = static_cast<float>(GET_X_LPARAM(lParam)) / m_dpiScale;
            const float dipY = static_cast<float>(GET_Y_LPARAM(lParam)) / m_dpiScale;

            bool hitClear = false;
            if (IsPointInSearchBox(dipX, dipY, hitClear)) {
                m_searchFocused = true;
                m_caretBlinkOn = true;
                if (hitClear) {
                    m_query.clear();
                    m_page = 0;
                    RebuildFiltered();
                    RebuildPageSlots();
                }
                SetFocus(hwnd);
                Redraw();
                return 0;
            }

            const int hitPinned = HitTestPinned(dipX, dipY);
            if (hitPinned >= 0 && static_cast<size_t>(hitPinned) < m_pinnedSlots.size()) {
                std::wstring target, args;
                {
                    std::lock_guard<std::mutex> lock(m_iconMutex);
                    const auto& app = m_allApps[m_pinnedSlots[hitPinned].appIndex];
                    target = app.target;
                    args = app.args;
                }
                Hide();
                Launcher::Launch(target, args);
                return 0;
            }

            const int hit = HitTestCell(dipX, dipY);
            if (hit >= 0 && static_cast<size_t>(hit) < m_pageSlots.size()) {
                std::wstring target, args;
                {
                    std::lock_guard<std::mutex> lock(m_iconMutex);
                    const auto& app = m_allApps[m_pageSlots[hit].appIndex];
                    target = app.target;
                    args = app.args;
                }
                Hide();
                Launcher::Launch(target, args);
            } else {
                Hide();
            }
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
