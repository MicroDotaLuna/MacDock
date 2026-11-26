#include "pch.h"

#include "app/Theme.h"

namespace {

bool ReadPersonalizeDword(const wchar_t* name, DWORD fallback) {
    DWORD val = fallback;
    DWORD size = sizeof(val);
    const LSTATUS st = RegGetValueW(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        name,
        RRF_RT_REG_DWORD,
        nullptr,
        &val,
        &size);
    if (st != ERROR_SUCCESS) return fallback != 0;
    return val != 0;
}

bool IsHighContrastActive() {
    HIGHCONTRASTW hc{};
    hc.cbSize = sizeof(hc);
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) &&
           (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

}  // namespace

Theme Theme::Dark(bool transparency) {
    Theme t;
    t.dark = true;
    t.transparency = transparency;
    // Windows 11 Fluent (dark): Mica neutral dark gray + Acrylic low-saturation tint + subtle neutral border
    t.tint = {32, 32, 32, 122};
    t.solidTint = {32, 32, 32, 240};
    t.outerBorder = {255, 255, 255, 20};
    t.innerTop = {255, 255, 255, 40};
    t.innerBottom = {255, 255, 255, 14};
    t.separator = {255, 255, 255, 32};
    t.indicator = {0, 120, 215, 255};
    t.tooltipTint = {45, 45, 45, 150};
    t.tooltipSolidTint = {43, 43, 43, 242};
    t.tooltipBorder = {255, 255, 255, 28};
    t.tooltipText = {243, 243, 243, 255};
    t.noiseOpacity = transparency ? 0.004f : 0.0f;
    t.shadowOpacity = 0.20f;
    return t;
}

Theme Theme::Light(bool transparency) {
    Theme t;
    t.dark = false;
    t.transparency = transparency;
    // Windows 11 Fluent (light): Mica neutral light gray + Acrylic tint + 1px neutral border
    t.tint = {243, 243, 243, 180};
    t.solidTint = {249, 249, 249, 244};
    t.outerBorder = {0, 0, 0, 18};
    t.innerTop = {255, 255, 255, 140};
    t.innerBottom = {0, 0, 0, 10};
    t.separator = {0, 0, 0, 30};
    t.indicator = {0, 99, 177, 255};
    t.tooltipTint = {252, 252, 252, 180};
    t.tooltipSolidTint = {252, 252, 252, 244};
    t.tooltipBorder = {0, 0, 0, 24};
    t.tooltipText = {27, 27, 27, 255};
    t.noiseOpacity = transparency ? 0.003f : 0.0f;
    t.shadowOpacity = 0.12f;
    return t;
}

Theme Theme::Detect() {
    const bool lightApps = ReadPersonalizeDword(L"AppsUseLightTheme", 1);
    bool transparency = ReadPersonalizeDword(L"EnableTransparency", 1);
    if (IsHighContrastActive()) transparency = false;
    return lightApps ? Light(transparency) : Dark(transparency);
}

Theme Theme::WithGlassOpacity(float opacity) const {
    Theme copy = *this;
    const float clamped = std::clamp(opacity, 0.14f, 0.92f);
    copy.tint.a = static_cast<uint8_t>(std::lround(clamped * 255.0f));
    return copy;
}

Theme Theme::WithBlur(float blur) const {
    Theme copy = *this;
    copy.blurSigma = std::clamp(blur, 6.0f, 44.0f);
    return copy;
}

uint8_t Theme::MaskAlpha() const {
    const int base = static_cast<int>(tint.a);
    const int alpha = dark ? static_cast<int>(base * 0.95f) + 32
                           : static_cast<int>(base * 0.92f) + 26;
    return static_cast<uint8_t>(std::clamp(alpha, 72, 236));
}

Theme Theme::WithCustomColor(uint8_t r, uint8_t g, uint8_t b) const {
    Theme copy = *this;
    if (dark) {
        copy.tint.r = static_cast<uint8_t>((r * 22 + 32 * 78) / 100);
        copy.tint.g = static_cast<uint8_t>((g * 22 + 32 * 78) / 100);
        copy.tint.b = static_cast<uint8_t>((b * 22 + 32 * 78) / 100);
        copy.solidTint.r = static_cast<uint8_t>((r * 28 + 28 * 72) / 100);
        copy.solidTint.g = static_cast<uint8_t>((g * 28 + 28 * 72) / 100);
        copy.solidTint.b = static_cast<uint8_t>((b * 28 + 28 * 72) / 100);
    } else {
        copy.tint.r = static_cast<uint8_t>((r * 62 + 249 * 38) / 100);
        copy.tint.g = static_cast<uint8_t>((g * 62 + 249 * 38) / 100);
        copy.tint.b = static_cast<uint8_t>((b * 62 + 249 * 38) / 100);
        copy.solidTint.r = static_cast<uint8_t>((r * 55 + 252 * 45) / 100);
        copy.solidTint.g = static_cast<uint8_t>((g * 55 + 252 * 45) / 100);
        copy.solidTint.b = static_cast<uint8_t>((b * 55 + 252 * 45) / 100);
    }
    return copy;
}
