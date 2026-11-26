<div align="center">

<img src="docs/images/og-cover.jpg" alt="WIN DOCK v3.2" width="100%" />

# WIN DOCK v3.2

**A native Windows 11-style desktop enhancement suite**

C++20 / Win32 / Direct3D 11 / Direct2D / Windows.UI.Composition. No Electron, no WebView, no external runtime.

[![Version](https://img.shields.io/badge/Version-v3.2.0-0A84FF?style=for-the-badge)](https://github.com/MicroDotaLuna/MacDock/releases/latest)
[![Platform](https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-5E5CE6?style=for-the-badge)](https://github.com/MicroDotaLuna/MacDock)
[![License](https://img.shields.io/badge/License-MIT-BF5AF2?style=for-the-badge)](LICENSE)

[GitHub repository](https://github.com/MicroDotaLuna/MacDock) · [Releases](https://github.com/MicroDotaLuna/MacDock/releases/latest) · [中文说明](README.md)

Based on the original MacDock repository by 爱运动的Cc: https://github.com/wanghcongcong-lulu/MacDock

</div>

---

## What it is

WIN DOCK brings the dock, top status bar, Launchpad and settings into one Windows 11-style interface. Theme color, opacity, blur and material are configured once and synchronized across all three main surfaces.

It is built on the native Windows graphics stack and keeps the Dynamic Island, live window previews, Stage Manager, desktop widgets and notification center. The red/yellow/green window-control feature has been removed.

---

## Dock

- Centered at the bottom of the screen with the Windows 11 Start logo.
- Pinned apps and running apps are kept separate; running unpinned apps no longer disappear unexpectedly.
- Clicking an inactive window activates it; clicking the active window minimizes it; minimized windows can be restored from the dock.
- Live window previews and a smooth minimize animation are supported.
- Right-side modules include music, downloads, system tray, power center and Recycle Bin. They can be reordered and given custom icons individually.
- The system tray and power icons are taken from the current Windows installation: the native notification icon for the tray and the Segoe Fluent Icons `PowerButton` glyph for power.
- Recycle Bin uses the Windows name instead of “Trash”.

---

## Top status bar

- Shows real background applications in their original colors, with collapse and pin controls.
- Status icons include Wi-Fi, Bluetooth, display, volume, battery, search, Control Center and clock.
- Scroll over volume or brightness to adjust it. A blue HUD appears below the icon and clearly says whether it is adjusting sound or display brightness. The volume step is configurable.
- Right-click a status icon to open the matching Windows settings page. The Sound panel can switch the default audio output device.
- Right-clicking a background app tries to open that application's real tray context menu. If the native taskbar is hidden, WIN DOCK falls back to its built-in menu.

---

## Appearance and settings

- Theme color, background opacity, blur strength and Mica / Acrylic / Solid materials apply to the dock, status bar and Launchpad together.
- The status bar supports rounded corners, configurable width and height, mouse-leave hiding and occlusion hiding.
- An optional schedule switches Windows between light and dark themes at custom times.
- The Dynamic Island is configured under Appearance and supports capsule and notch styles.
- Settings are organized into seven pages: Appearance, Dock, Status Bar, Notifications, Windows & Stage Manager, Desktop Widgets, and Launchpad & Shortcuts.

---

## Other features

- Launchpad opens in the center of the screen and supports app search, pinning and uninstalling.
- Spotlight supports English, Chinese and Pinyin-initial search plus live calculation.
- Stage Manager shows live window previews on the left and can replace `Alt + Tab`.
- Desktop widgets include clock, weather, calendar, system monitor, click-to-type note, battery health, music lyrics and Pomodoro timer.
- Notifications can be routed to the top-right corner or replace native bottom-right toasts.

---

## Shortcuts

| Shortcut | Function |
| --- | --- |
| `Alt + Space` | Open Launchpad |
| `Alt + Q` | Open Spotlight |
| `Alt + Tab` | Switch windows when Stage Manager replacement is enabled |

Launchpad, Spotlight and Stage Manager shortcuts can be changed in Settings.

---

## Build from source

Requirements: Windows 10 / 11 x64, Visual Studio 2022 or Build Tools, CMake 3.24+ and Ninja.

```powershell
# Build Release -> dist\MacDock.exe
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Clean

# Run tests
powershell -NoProfile -Command "ctest --test-dir build/Release --output-on-failure"

# Package installer and portable archive
powershell -ExecutionPolicy Bypass -File .\package_release.ps1 -Version 3.2.0 -Clean
```

---

## Structure

- `src/app/`: configuration, theme and scheduled theme switching
- `src/dock/`: dock, window tracking, previews and drag-and-drop
- `src/ui/`: status bar, Dynamic Island, Launchpad, settings and Control Center
- `src/render/`: Composition glass surfaces and drawing utilities
- `src/shell/`: icon extraction, system audio, tray bridge, launcher and taskbar control
- `installer/`: native installer
- `tests/`: layout tests

---

## Known limitations

- When WIN DOCK completely hides the native Windows taskbar, a third-party application cannot open its own tray context menu. WIN DOCK uses its built-in menu in that case, while “Open main window” still restores hidden windows.
- System icons are extracted at runtime from the current Windows resources and font; no Microsoft icon files are bundled.
- The icon-pack feature has been removed. The dock uses native Windows icons by default.

---

## License

MIT License.
