#include "pch.h"

#include "app/Config.h"
#include "core/Log.h"
#include "core/MathUtil.h"
#include "core/StringUtil.h"

using winrt::Windows::Data::Json::JsonArray;
using winrt::Windows::Data::Json::JsonObject;
using winrt::Windows::Data::Json::JsonValue;

namespace {

std::wstring ReadStringOr(const JsonObject& obj, std::wstring_view key, const std::wstring& def) {
    if (!obj.HasKey(key)) return def;
    const auto val = obj.Lookup(key);
    if (val.ValueType() == winrt::Windows::Data::Json::JsonValueType::String) {
        return std::wstring(val.GetString());
    }
    return def;
}

float ReadFloatOr(const JsonObject& obj, std::wstring_view key, float def, float lo, float hi) {
    if (!obj.HasKey(key)) return def;
    const auto val = obj.Lookup(key);
    if (val.ValueType() == winrt::Windows::Data::Json::JsonValueType::Number) {
        return mathx::Clamp(static_cast<float>(val.GetNumber()), lo, hi);
    }
    return def;
}

bool ReadBoolOr(const JsonObject& obj, std::wstring_view key, bool def) {
    if (!obj.HasKey(key)) return def;
    const auto val = obj.Lookup(key);
    if (val.ValueType() == winrt::Windows::Data::Json::JsonValueType::Boolean) {
        return val.GetBoolean();
    }
    return def;
}

void AppendIfValid(std::vector<DockItemConfig>& list, const std::wstring& name, const std::wstring& target,
                   const std::wstring& args = L"") {
    const std::wstring expanded = Str::ExpandEnv(target);
    const bool isProtocol = expanded.find(L':') != std::wstring::npos &&
                            (expanded.size() < 2 || expanded[1] != L':');
    if (isProtocol || GetFileAttributesW(expanded.c_str()) != INVALID_FILE_ATTRIBUTES) {
        list.push_back({name, target, args, L""});
    }
}

DockConfig CreateDefaultConfig() {
    DockConfig cfg;
    cfg.quickNote.clear();
    cfg.widgets = DockConfig::DefaultWidgets();

    AppendIfValid(cfg.pinned, L"访达 (资源管理器)", L"%WINDIR%\\explorer.exe");
    AppendIfValid(cfg.pinned, L"Microsoft Edge",
                  L"%ProgramFiles(x86)%\\Microsoft\\Edge\\Application\\msedge.exe");
    AppendIfValid(cfg.pinned, L"Google Chrome",
                  L"%ProgramFiles%\\Google\\Chrome\\Application\\chrome.exe");
    AppendIfValid(cfg.pinned, L"终端", L"%LOCALAPPDATA%\\Microsoft\\WindowsApps\\wt.exe");
    AppendIfValid(cfg.pinned, L"备忘录 (记事本)", L"%WINDIR%\\System32\\notepad.exe");
    AppendIfValid(cfg.pinned, L"计算器", L"shell:AppsFolder\\Microsoft.WindowsCalculator_8wekyb3d8bbwe!App");
    AppendIfValid(cfg.pinned, L"系统设置", L"ms-settings:");

    if (cfg.pinned.empty()) {
        cfg.pinned.push_back({L"访达 (资源管理器)", L"%WINDIR%\\explorer.exe", L"", L""});
        cfg.pinned.push_back({L"备忘录 (记事本)", L"%WINDIR%\\System32\\notepad.exe", L"", L""});
    }
    return cfg;
}

}  // namespace

std::vector<WidgetConfig> DockConfig::DefaultWidgets() {
    return {
        {L"clock_1", L"clock", 36.0f, 52.0f, true},
        {L"weather_1", L"weather", 300.0f, 52.0f, true},
        {L"calendar_1", L"calendar", 36.0f, 200.0f, false},
        {L"sysmon_1", L"sysmon", 300.0f, 216.0f, true},
        {L"note_1", L"note", 36.0f, 364.0f, true},
        {L"battery_1", L"battery", 300.0f, 364.0f, false},
        {L"music_1", L"music", 564.0f, 52.0f, false},
        {L"pomodoro_1", L"pomodoro", 564.0f, 216.0f, false},
    };
}

std::wstring DockConfig::ConfigPath() {
    return Str::RoamingDataDir() + L"\\config.json";
}

DockConfig DockConfig::LoadOrCreateDefault() {
    const std::wstring path = ConfigPath();
    std::ifstream ifs(std::filesystem::path(path), std::ios::binary);
    if (!ifs.is_open()) {
        DockConfig cfg = CreateDefaultConfig();
        cfg.Save();
        return cfg;
    }

    std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    ifs.close();
    if (raw.size() >= 3 && static_cast<uint8_t>(raw[0]) == 0xEF &&
        static_cast<uint8_t>(raw[1]) == 0xBB && static_cast<uint8_t>(raw[2]) == 0xBF) {
        raw.erase(0, 3);
    }

    JsonObject root{nullptr};
    if (!JsonObject::TryParse(Str::FromUtf8(raw), root)) {
        LOG(L"Config parse failed, falling back to default");
        return CreateDefaultConfig();
    }

    DockConfig cfg;
    const int loadedVersion = static_cast<int>(ReadFloatOr(root, L"configVersion", 4.0f, 1.0f, 100.0f));
    cfg.configVersion = 5;
    cfg.iconSize = ReadFloatOr(root, L"iconSize", cfg.iconSize, 28.0f, 96.0f);
    cfg.magnification = ReadFloatOr(root, L"magnification", cfg.magnification, 1.0f, 2.5f);
    cfg.sigmaIcons = ReadFloatOr(root, L"sigmaIcons", cfg.sigmaIcons, 0.8f, 3.0f);
    cfg.iconSpacing = ReadFloatOr(root, L"iconSpacing", cfg.iconSpacing, 2.0f, 24.0f);
    cfg.paddingX = ReadFloatOr(root, L"paddingX", cfg.paddingX, 4.0f, 32.0f);
    cfg.paddingY = ReadFloatOr(root, L"paddingY", cfg.paddingY, 4.0f, 24.0f);
    cfg.bottomMargin = ReadFloatOr(root, L"bottomMargin", cfg.bottomMargin, 0.0f, 64.0f);
    cfg.cornerRadius = ReadFloatOr(root, L"cornerRadius", cfg.cornerRadius, 4.0f, 36.0f);
    cfg.blurRadius = ReadFloatOr(root, L"blurRadius", cfg.blurRadius, 6.0f, 44.0f);
    cfg.glassOpacity = ReadFloatOr(root, L"glassOpacity", cfg.glassOpacity, 0.15f, 0.92f);
    cfg.springResponse = ReadFloatOr(root, L"springResponse", cfg.springResponse, 0.06f, 0.60f);
    cfg.springDamping = ReadFloatOr(root, L"springDamping", cfg.springDamping, 0.40f, 1.30f);
    cfg.separatorWidth = ReadFloatOr(root, L"separatorWidth", cfg.separatorWidth, 8.0f, 28.0f);
    cfg.tooltipDelayMs = ReadFloatOr(root, L"tooltipDelayMs", cfg.tooltipDelayMs, 0.0f, 800.0f);
    cfg.hideRevealDelayMs = ReadFloatOr(root, L"hideRevealDelayMs", cfg.hideRevealDelayMs, 0.0f, 1000.0f);

    cfg.dockTheme = ReadStringOr(root, L"dockTheme", cfg.dockTheme);
    if (cfg.dockTheme != L"mica" && cfg.dockTheme != L"acrylic" &&
        cfg.dockTheme != L"solid") {
        cfg.dockTheme = L"mica";
    }
    cfg.themeMode = ReadStringOr(root, L"themeMode", cfg.themeMode);
    if (cfg.themeMode != L"auto" && cfg.themeMode != L"light" && cfg.themeMode != L"dark") {
        cfg.themeMode = L"auto";
    }
    cfg.useCustomColor = ReadBoolOr(root, L"useCustomColor", cfg.useCustomColor);
    cfg.appearanceColor = static_cast<uint32_t>(ReadFloatOr(root, L"appearanceColor", 0xE6E6EC, 0.0f, 0xFFFFFF));
    if (cfg.appearanceColor == 0) {
        cfg.appearanceColor = 0xE6E6EC;
        cfg.useCustomColor = false;
    }
    cfg.indicatorStyle = ReadStringOr(root, L"indicatorStyle", cfg.indicatorStyle);
    if (cfg.indicatorStyle != L"dot" && cfg.indicatorStyle != L"pill" && cfg.indicatorStyle != L"none") {
        cfg.indicatorStyle = L"dot";
    }
    cfg.useMacSystemIcons = ReadBoolOr(root, L"useMacSystemIcons", cfg.useMacSystemIcons);
    cfg.useWhiteSurIcons = ReadBoolOr(root, L"useWhiteSurIcons", cfg.useWhiteSurIcons);
    if (loadedVersion < 5) {
        cfg.useMacSystemIcons = false;
        cfg.useWhiteSurIcons = false;
    }
    cfg.trayIconSize = ReadFloatOr(root, L"trayIconSize", cfg.trayIconSize, 12.0f, 28.0f);
    cfg.trayIconCorner = ReadFloatOr(root, L"trayIconCorner", cfg.trayIconCorner, 0.0f, 10.0f);
    cfg.trayEntryCustomIcon = ReadStringOr(root, L"trayEntryCustomIcon", L"");
    cfg.trayCustomScale = ReadFloatOr(root, L"trayCustomScale", cfg.trayCustomScale, 0.4f, 2.0f);
    cfg.trayCustomCorner = ReadFloatOr(root, L"trayCustomCorner", cfg.trayCustomCorner, 0.0f, 16.0f);
    cfg.themeScheduleEnabled = ReadBoolOr(root, L"themeScheduleEnabled", cfg.themeScheduleEnabled);
    cfg.themeLightMinutes = static_cast<int>(
        ReadFloatOr(root, L"themeLightMinutes", static_cast<float>(cfg.themeLightMinutes), 0.0f, 1439.0f));
    cfg.themeDarkMinutes = static_cast<int>(
        ReadFloatOr(root, L"themeDarkMinutes", static_cast<float>(cfg.themeDarkMinutes), 0.0f, 1439.0f));

    cfg.dockPosition = ReadStringOr(root, L"dockPosition", cfg.dockPosition);
    if (cfg.dockPosition != L"bottom" && cfg.dockPosition != L"left" && cfg.dockPosition != L"right") {
        cfg.dockPosition = L"bottom";
    }
    cfg.followMouseMonitor = ReadBoolOr(root, L"followMouseMonitor", cfg.followMouseMonitor);
    cfg.taskbarMode = ReadStringOr(root, L"taskbarMode", cfg.taskbarMode);
    if (cfg.taskbarMode != L"keep" && cfg.taskbarMode != L"hide" && cfg.taskbarMode != L"appbar") {
        cfg.taskbarMode = L"hide";
    }

    cfg.showLaunchpadIcon = ReadBoolOr(root, L"showLaunchpadIcon", cfg.showLaunchpadIcon);
    cfg.showDockMusic = ReadBoolOr(root, L"showDockMusic", cfg.showDockMusic);
    cfg.preferredMusicApp = ReadStringOr(root, L"preferredMusicApp", L"");
    cfg.preferredMusicAppName = ReadStringOr(root, L"preferredMusicAppName", L"");
    cfg.showDockTray = ReadBoolOr(root, L"showDockTray", cfg.showDockTray);
    cfg.showDockPower = ReadBoolOr(root, L"showDockPower", cfg.showDockPower);
    cfg.showRecycleBin = ReadBoolOr(root, L"showRecycleBin", cfg.showRecycleBin);
    cfg.showDownloadsStack = ReadBoolOr(root, L"showDownloadsStack", cfg.showDownloadsStack);
    cfg.downloadsStackPath = ReadStringOr(root, L"downloadsStackPath", L"");
    cfg.downloadsStackName = ReadStringOr(root, L"downloadsStackName", L"");
    if (root.HasKey(L"rightModules")) {
        const auto val = root.Lookup(L"rightModules");
        if (val.ValueType() == winrt::Windows::Data::Json::JsonValueType::Array) {
            std::vector<std::wstring> parsed;
            for (const auto& elem : val.GetArray()) {
                if (elem.ValueType() != winrt::Windows::Data::Json::JsonValueType::String) continue;
                const std::wstring id(elem.GetString());
                if ((id == L"music" || id == L"downloads" || id == L"tray" || id == L"power" ||
                     id == L"trash") &&
                    std::find(parsed.begin(), parsed.end(), id) == parsed.end()) {
                    parsed.push_back(id);
                }
            }
            for (const wchar_t* defId : {L"music", L"downloads", L"tray", L"power", L"trash"}) {
                if (std::find(parsed.begin(), parsed.end(), defId) == parsed.end()) {
                    parsed.push_back(defId);
                }
            }
            if (!parsed.empty()) cfg.rightModules = std::move(parsed);
        }
    }
    if (root.HasKey(L"moduleCustomIcons")) {
        const auto val = root.Lookup(L"moduleCustomIcons");
        if (val.ValueType() == winrt::Windows::Data::Json::JsonValueType::Object) {
            const JsonObject obj = val.GetObject();
            for (const wchar_t* id : {L"music", L"downloads", L"tray", L"power", L"trash"}) {
                const std::wstring pathStr = ReadStringOr(obj, id, L"");
                if (!pathStr.empty()) cfg.moduleCustomIcons[id] = pathStr;
            }
        }
    }
    cfg.showRunningUnpinned = ReadBoolOr(root, L"showRunningUnpinned", cfg.showRunningUnpinned);
    cfg.enableBounce = ReadBoolOr(root, L"enableBounce", cfg.enableBounce);
    cfg.enableTooltip = ReadBoolOr(root, L"enableTooltip", cfg.enableTooltip);
    cfg.enableWindowPreview = ReadBoolOr(root, L"enableWindowPreview", cfg.enableWindowPreview);
    cfg.enableMinimizeAnim = ReadBoolOr(root, L"enableMinimizeAnim", cfg.enableMinimizeAnim);
    cfg.smartHide = ReadBoolOr(root, L"smartHide", cfg.smartHide);
    cfg.hideOnFullscreen = ReadBoolOr(root, L"hideOnFullscreen", cfg.hideOnFullscreen);

    cfg.dynamicIslandEnabled = ReadBoolOr(root, L"dynamicIslandEnabled", cfg.dynamicIslandEnabled);
    cfg.islandStyle = ReadStringOr(root, L"islandStyle", cfg.islandStyle);
    if (cfg.islandStyle != L"capsule" && cfg.islandStyle != L"notch") {
        cfg.islandStyle = L"capsule";
    }
    cfg.islandNotifications = ReadBoolOr(root, L"islandNotifications", cfg.islandNotifications);

    cfg.stageManagerEnabled = ReadBoolOr(root, L"stageManagerEnabled", cfg.stageManagerEnabled);
    cfg.stageManagerAutoHide = ReadBoolOr(root, L"stageManagerAutoHide", cfg.stageManagerAutoHide);
    cfg.stageManagerMaxGroups =
        static_cast<int>(ReadFloatOr(root, L"stageManagerMaxGroups", 5.0f, 3.0f, 7.0f));
    cfg.replaceAltTabWithStage = ReadBoolOr(root, L"replaceAltTabWithStage", cfg.replaceAltTabWithStage);
    cfg.stageSwitcherHotkey = ReadStringOr(root, L"stageSwitcherHotkey", cfg.stageSwitcherHotkey);
    if (cfg.stageSwitcherHotkey != L"alt+tab" && cfg.stageSwitcherHotkey != L"ctrl+alt+tab" &&
        cfg.stageSwitcherHotkey != L"alt+q" && cfg.stageSwitcherHotkey != L"ctrl+alt+s") {
        cfg.stageSwitcherHotkey = L"alt+tab";
    }

    cfg.menuBarEnabled = ReadBoolOr(root, L"menuBarEnabled", cfg.menuBarEnabled);
    cfg.menuBarReserveTop = ReadBoolOr(root, L"menuBarReserveTop", cfg.menuBarReserveTop);
    cfg.menuBarWidthPercent = ReadFloatOr(root, L"menuBarWidthPercent", cfg.menuBarWidthPercent, 40.0f, 100.0f);
    cfg.menuBarHeightDip = ReadFloatOr(root, L"menuBarHeightDip", cfg.menuBarHeightDip, 22.0f, 64.0f);
    cfg.menuBarTrayCollapsed = ReadBoolOr(root, L"menuBarTrayCollapsed", cfg.menuBarTrayCollapsed);
    cfg.menuBarSinglePinned = ReadBoolOr(root, L"menuBarSinglePinned", cfg.menuBarSinglePinned);
    cfg.menuBarVolumeStep = ReadFloatOr(root, L"menuBarVolumeStep", cfg.menuBarVolumeStep, 0.01f, 0.20f);
    cfg.menuBarAutoHide = ReadBoolOr(root, L"menuBarAutoHide", cfg.menuBarAutoHide);
    cfg.menuBarSmartHide = ReadBoolOr(root, L"menuBarSmartHide", cfg.menuBarSmartHide);
    if (root.HasKey(L"pinnedTrayApps")) {
        const auto val = root.Lookup(L"pinnedTrayApps");
        if (val.ValueType() == winrt::Windows::Data::Json::JsonValueType::Array) {
            for (const auto& elem : val.GetArray()) {
                if (elem.ValueType() != winrt::Windows::Data::Json::JsonValueType::String) continue;
                const std::wstring s(elem.GetString());
                if (!s.empty() && std::find(cfg.pinnedTrayApps.begin(), cfg.pinnedTrayApps.end(), s) ==
                                      cfg.pinnedTrayApps.end()) {
                    cfg.pinnedTrayApps.push_back(s);
                }
            }
        }
    }
    cfg.showNotificationBanners = ReadBoolOr(root, L"showNotificationBanners", cfg.showNotificationBanners);
    cfg.suppressNativeToast = ReadBoolOr(root, L"suppressNativeToast", cfg.suppressNativeToast);

    cfg.desktopWidgetsEnabled = ReadBoolOr(root, L"desktopWidgetsEnabled", cfg.desktopWidgetsEnabled);
    cfg.weatherCity = ReadStringOr(root, L"weatherCity", L"");
    cfg.quickNote = ReadStringOr(root, L"quickNote", L"");
    if (cfg.quickNote.rfind(L"欢迎使用", 0) == 0 &&
        cfg.quickNote.find(L"直接点击本桌面便签") != std::wstring::npos) {
        cfg.quickNote.clear();
    }

    if (root.HasKey(L"widgets")) {
        const auto val = root.Lookup(L"widgets");
        if (val.ValueType() == winrt::Windows::Data::Json::JsonValueType::Array) {
            for (const auto& elem : val.GetArray()) {
                if (elem.ValueType() != winrt::Windows::Data::Json::JsonValueType::Object) continue;
                const JsonObject w = elem.GetObject();
                WidgetConfig wc;
                wc.id = ReadStringOr(w, L"id", L"");
                wc.type = ReadStringOr(w, L"type", L"clock");
                wc.x = ReadFloatOr(w, L"x", 40.0f, 0.0f, 3840.0f);
                wc.y = ReadFloatOr(w, L"y", 56.0f, 0.0f, 2160.0f);
                wc.enabled = ReadBoolOr(w, L"enabled", true);
                if (!wc.id.empty()) cfg.widgets.push_back(std::move(wc));
            }
        }
    }
    if (cfg.widgets.empty()) {
        cfg.widgets = DefaultWidgets();
    } else {
        // 自动补齐 v3.1 新增小组件类型（默认关闭，不影响已有排版）
        for (const auto& defW : DefaultWidgets()) {
            bool hasType = false;
            for (const auto& cur : cfg.widgets) {
                if (cur.type == defW.type) {
                    hasType = true;
                    break;
                }
            }
            if (!hasType) {
                WidgetConfig extra = defW;
                extra.enabled = false;
                cfg.widgets.push_back(std::move(extra));
            }
        }
    }

    cfg.enableGlobalHotkeys = ReadBoolOr(root, L"enableGlobalHotkeys", cfg.enableGlobalHotkeys);
    cfg.launchpadHotkey = ReadStringOr(root, L"launchpadHotkey", cfg.launchpadHotkey);
    if (cfg.launchpadHotkey != L"alt+space" && cfg.launchpadHotkey != L"ctrl+alt+l" &&
        cfg.launchpadHotkey != L"alt+a" && cfg.launchpadHotkey != L"ctrl+shift+space" &&
        cfg.launchpadHotkey != L"f4") {
        cfg.launchpadHotkey = L"alt+space";
    }
    cfg.spotlightHotkey = ReadStringOr(root, L"spotlightHotkey", cfg.spotlightHotkey);
    if (cfg.spotlightHotkey != L"alt+q" && cfg.spotlightHotkey != L"ctrl+alt+f" &&
        cfg.spotlightHotkey != L"alt+s") {
        cfg.spotlightHotkey = L"alt+q";
    }
    cfg.enableHotCorners = ReadBoolOr(root, L"enableHotCorners", cfg.enableHotCorners);

    if (root.HasKey(L"pinned")) {
        const auto val = root.Lookup(L"pinned");
        if (val.ValueType() == winrt::Windows::Data::Json::JsonValueType::Array) {
            for (const auto& elem : val.GetArray()) {
                if (elem.ValueType() != winrt::Windows::Data::Json::JsonValueType::Object) continue;
                const JsonObject item = elem.GetObject();
                const std::wstring target = ReadStringOr(item, L"target", L"");
                if (target.empty()) continue;
                DockItemConfig entry;
                entry.name = ReadStringOr(item, L"name", target);
                entry.target = target;
                entry.args = ReadStringOr(item, L"args", L"");
                entry.customIcon = ReadStringOr(item, L"customIcon", L"");
                cfg.pinned.push_back(std::move(entry));
            }
        }
    }

    if (cfg.pinned.empty()) {
        cfg.pinned = CreateDefaultConfig().pinned;
    }
    return cfg;
}

bool DockConfig::Save() const {
    const std::wstring path = ConfigPath();
    const std::wstring dir = Str::ParentDirectory(path);
    if (!dir.empty()) SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);

    JsonObject root;
    root.Insert(L"configVersion", JsonValue::CreateNumberValue(5));
    root.Insert(L"iconSize", JsonValue::CreateNumberValue(iconSize));
    root.Insert(L"magnification", JsonValue::CreateNumberValue(magnification));
    root.Insert(L"sigmaIcons", JsonValue::CreateNumberValue(sigmaIcons));
    root.Insert(L"iconSpacing", JsonValue::CreateNumberValue(iconSpacing));
    root.Insert(L"paddingX", JsonValue::CreateNumberValue(paddingX));
    root.Insert(L"paddingY", JsonValue::CreateNumberValue(paddingY));
    root.Insert(L"bottomMargin", JsonValue::CreateNumberValue(bottomMargin));
    root.Insert(L"cornerRadius", JsonValue::CreateNumberValue(cornerRadius));
    root.Insert(L"blurRadius", JsonValue::CreateNumberValue(blurRadius));
    root.Insert(L"glassOpacity", JsonValue::CreateNumberValue(glassOpacity));
    root.Insert(L"springResponse", JsonValue::CreateNumberValue(springResponse));
    root.Insert(L"springDamping", JsonValue::CreateNumberValue(springDamping));
    root.Insert(L"separatorWidth", JsonValue::CreateNumberValue(separatorWidth));
    root.Insert(L"tooltipDelayMs", JsonValue::CreateNumberValue(tooltipDelayMs));
    root.Insert(L"hideRevealDelayMs", JsonValue::CreateNumberValue(hideRevealDelayMs));

    root.Insert(L"dockTheme", JsonValue::CreateStringValue(dockTheme));
    root.Insert(L"themeMode", JsonValue::CreateStringValue(themeMode));
    root.Insert(L"useCustomColor", JsonValue::CreateBooleanValue(useCustomColor));
    root.Insert(L"appearanceColor", JsonValue::CreateNumberValue(static_cast<double>(appearanceColor)));
    root.Insert(L"indicatorStyle", JsonValue::CreateStringValue(indicatorStyle));
    root.Insert(L"useMacSystemIcons", JsonValue::CreateBooleanValue(useMacSystemIcons));
    root.Insert(L"useWhiteSurIcons", JsonValue::CreateBooleanValue(useWhiteSurIcons));
    root.Insert(L"trayIconSize", JsonValue::CreateNumberValue(trayIconSize));
    root.Insert(L"trayIconCorner", JsonValue::CreateNumberValue(trayIconCorner));
    if (!trayEntryCustomIcon.empty()) root.Insert(L"trayEntryCustomIcon", JsonValue::CreateStringValue(trayEntryCustomIcon));
    root.Insert(L"trayCustomScale", JsonValue::CreateNumberValue(trayCustomScale));
    root.Insert(L"trayCustomCorner", JsonValue::CreateNumberValue(trayCustomCorner));
    root.Insert(L"themeScheduleEnabled", JsonValue::CreateBooleanValue(themeScheduleEnabled));
    root.Insert(L"themeLightMinutes", JsonValue::CreateNumberValue(themeLightMinutes));
    root.Insert(L"themeDarkMinutes", JsonValue::CreateNumberValue(themeDarkMinutes));

    root.Insert(L"dockPosition", JsonValue::CreateStringValue(dockPosition));
    root.Insert(L"followMouseMonitor", JsonValue::CreateBooleanValue(followMouseMonitor));
    root.Insert(L"taskbarMode", JsonValue::CreateStringValue(taskbarMode));

    root.Insert(L"showLaunchpadIcon", JsonValue::CreateBooleanValue(showLaunchpadIcon));
    root.Insert(L"showDockMusic", JsonValue::CreateBooleanValue(showDockMusic));
    root.Insert(L"preferredMusicApp", JsonValue::CreateStringValue(preferredMusicApp));
    root.Insert(L"preferredMusicAppName", JsonValue::CreateStringValue(preferredMusicAppName));
    root.Insert(L"showDockTray", JsonValue::CreateBooleanValue(showDockTray));
    root.Insert(L"showDockPower", JsonValue::CreateBooleanValue(showDockPower));
    root.Insert(L"showRecycleBin", JsonValue::CreateBooleanValue(showRecycleBin));
    root.Insert(L"showDownloadsStack", JsonValue::CreateBooleanValue(showDownloadsStack));
    if (!downloadsStackPath.empty()) {
        root.Insert(L"downloadsStackPath", JsonValue::CreateStringValue(downloadsStackPath));
    }
    if (!downloadsStackName.empty()) {
        root.Insert(L"downloadsStackName", JsonValue::CreateStringValue(downloadsStackName));
    }
    {
        JsonArray rmArr;
        for (const auto& id : rightModules) {
            rmArr.Append(JsonValue::CreateStringValue(id));
        }
        root.Insert(L"rightModules", rmArr);
    }
    if (!moduleCustomIcons.empty()) {
        JsonObject icoObj;
        for (const auto& kv : moduleCustomIcons) {
            if (!kv.second.empty()) icoObj.Insert(kv.first, JsonValue::CreateStringValue(kv.second));
        }
        root.Insert(L"moduleCustomIcons", icoObj);
    }
    root.Insert(L"showRunningUnpinned", JsonValue::CreateBooleanValue(showRunningUnpinned));
    root.Insert(L"enableBounce", JsonValue::CreateBooleanValue(enableBounce));
    root.Insert(L"enableTooltip", JsonValue::CreateBooleanValue(enableTooltip));
    root.Insert(L"enableWindowPreview", JsonValue::CreateBooleanValue(enableWindowPreview));
    root.Insert(L"enableMinimizeAnim", JsonValue::CreateBooleanValue(enableMinimizeAnim));
    root.Insert(L"smartHide", JsonValue::CreateBooleanValue(smartHide));
    root.Insert(L"hideOnFullscreen", JsonValue::CreateBooleanValue(hideOnFullscreen));

    root.Insert(L"dynamicIslandEnabled", JsonValue::CreateBooleanValue(dynamicIslandEnabled));
    root.Insert(L"islandStyle", JsonValue::CreateStringValue(islandStyle));
    root.Insert(L"islandNotifications", JsonValue::CreateBooleanValue(islandNotifications));

    root.Insert(L"stageManagerEnabled", JsonValue::CreateBooleanValue(stageManagerEnabled));
    root.Insert(L"stageManagerAutoHide", JsonValue::CreateBooleanValue(stageManagerAutoHide));
    root.Insert(L"stageManagerMaxGroups", JsonValue::CreateNumberValue(stageManagerMaxGroups));
    root.Insert(L"replaceAltTabWithStage", JsonValue::CreateBooleanValue(replaceAltTabWithStage));
    root.Insert(L"stageSwitcherHotkey", JsonValue::CreateStringValue(stageSwitcherHotkey));

    root.Insert(L"menuBarEnabled", JsonValue::CreateBooleanValue(menuBarEnabled));
    root.Insert(L"menuBarReserveTop", JsonValue::CreateBooleanValue(menuBarReserveTop));
    root.Insert(L"menuBarWidthPercent", JsonValue::CreateNumberValue(menuBarWidthPercent));
    root.Insert(L"menuBarHeightDip", JsonValue::CreateNumberValue(menuBarHeightDip));
    root.Insert(L"menuBarTrayCollapsed", JsonValue::CreateBooleanValue(menuBarTrayCollapsed));
    root.Insert(L"menuBarSinglePinned", JsonValue::CreateBooleanValue(menuBarSinglePinned));
    root.Insert(L"menuBarVolumeStep", JsonValue::CreateNumberValue(menuBarVolumeStep));
    root.Insert(L"menuBarAutoHide", JsonValue::CreateBooleanValue(menuBarAutoHide));
    root.Insert(L"menuBarSmartHide", JsonValue::CreateBooleanValue(menuBarSmartHide));
    {
        JsonArray ptArr;
        for (const auto& p : pinnedTrayApps) {
            if (!p.empty()) ptArr.Append(JsonValue::CreateStringValue(p));
        }
        root.Insert(L"pinnedTrayApps", ptArr);
    }
    root.Insert(L"showNotificationBanners", JsonValue::CreateBooleanValue(showNotificationBanners));
    root.Insert(L"suppressNativeToast", JsonValue::CreateBooleanValue(suppressNativeToast));

    root.Insert(L"desktopWidgetsEnabled", JsonValue::CreateBooleanValue(desktopWidgetsEnabled));
    root.Insert(L"weatherCity", JsonValue::CreateStringValue(weatherCity));
    root.Insert(L"quickNote", JsonValue::CreateStringValue(quickNote));

    JsonArray wArr;
    for (const auto& w : widgets) {
        JsonObject o;
        o.Insert(L"id", JsonValue::CreateStringValue(w.id));
        o.Insert(L"type", JsonValue::CreateStringValue(w.type));
        o.Insert(L"x", JsonValue::CreateNumberValue(w.x));
        o.Insert(L"y", JsonValue::CreateNumberValue(w.y));
        o.Insert(L"enabled", JsonValue::CreateBooleanValue(w.enabled));
        wArr.Append(o);
    }
    root.Insert(L"widgets", wArr);

    root.Insert(L"enableGlobalHotkeys", JsonValue::CreateBooleanValue(enableGlobalHotkeys));
    root.Insert(L"launchpadHotkey", JsonValue::CreateStringValue(launchpadHotkey));
    root.Insert(L"spotlightHotkey", JsonValue::CreateStringValue(spotlightHotkey));
    root.Insert(L"enableHotCorners", JsonValue::CreateBooleanValue(enableHotCorners));

    JsonArray arr;
    for (const auto& p : pinned) {
        JsonObject item;
        item.Insert(L"name", JsonValue::CreateStringValue(p.name));
        item.Insert(L"target", JsonValue::CreateStringValue(p.target));
        if (!p.args.empty()) item.Insert(L"args", JsonValue::CreateStringValue(p.args));
        if (!p.customIcon.empty()) item.Insert(L"customIcon", JsonValue::CreateStringValue(p.customIcon));
        arr.Append(item);
    }
    root.Insert(L"pinned", arr);

    const std::string utf8 = Str::ToUtf8(root.Stringify());
    std::ofstream ofs(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;
    ofs.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
    return ofs.good();
}
