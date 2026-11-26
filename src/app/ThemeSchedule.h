#pragma once

namespace ThemeSchedule {

// now/light/dark 均为当天分钟数（0~1439）。light==dark 表示不切换。
inline bool IsDarkAt(int nowMinutes, int lightMinutes, int darkMinutes) {
    if (lightMinutes == darkMinutes) return false;
    if (lightMinutes < darkMinutes) {
        return nowMinutes < lightMinutes || nowMinutes >= darkMinutes;
    }
    // 深色窗口跨午夜：dark -> 次日 light
    return nowMinutes >= darkMinutes && nowMinutes < lightMinutes;
}

}  // namespace ThemeSchedule
