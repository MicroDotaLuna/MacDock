<div align="center">

<img src="docs/images/og-cover.jpg" alt="WIN DOCK v3.2" width="100%" />

# WIN DOCK v3.2

**Windows 11 风格的原生桌面增强套件**

C++20 / Win32 / Direct3D 11 / Direct2D / Windows.UI.Composition。没有 Electron，没有 WebView，也没有额外运行时。

[![Version](https://img.shields.io/badge/Version-v3.2.0-0A84FF?style=for-the-badge)](https://github.com/MicroDotaLuna/MacDock/releases/latest)
[![Platform](https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-5E5CE6?style=for-the-badge)](https://github.com/MicroDotaLuna/MacDock)
[![License](https://img.shields.io/badge/License-MIT-BF5AF2?style=for-the-badge)](LICENSE)

[GitHub 仓库](https://github.com/MicroDotaLuna/MacDock) · [下载 Releases](https://github.com/MicroDotaLuna/MacDock/releases/latest) · [English README](README_EN.md)

本项目源自原作者 爱运动的Cc 的 [MacDock 仓库](https://github.com/wanghcongcong-lulu/MacDock)。

</div>

---

## 这是什么

WIN DOCK 把程序坞、顶部状态栏、启动台和设置中心统一成一套 Windows 11 风格界面。颜色、透明度、磨砂强度和材质设置一次，三处同步生效。

它基于原生 Windows 图形栈实现，保留了灵动岛、实时窗口预览、台前调度、桌面小组件和通知中心，同时去掉了红黄绿窗口按钮功能。

---

## 程序坞

- 屏幕底部居中，使用 Windows 11 开始徽标。
- 固定应用和正在运行的应用分开显示；运行中的未固定应用不会突然消失。
- 点击非活动窗口会把它呼出，再点一次当前活动窗口会最小化；最小化后的应用可以从图标恢复。
- 悬停显示实时窗口预览，最小化支持平滑动画。
- 右侧模块包括音乐、下载堆栈、系统托盘、电源中心和回收站，可以拖动排序，也可以单独换图标。
- 系统托盘和电源图标直接取当前 Windows 的系统资源：托盘用原生通知图标，电源用 Segoe Fluent Icons 的 `PowerButton` 字形。
- 回收站使用 Windows 称呼，不再叫“废纸篓”。

---

## 顶部状态栏

- 显示后台应用的原始彩色图标，可以折叠多余图标、固定常用应用到顶部。
- 状态区包含 Wi-Fi、蓝牙、显示器、音量、电池、搜索、控制中心和时钟。
- 鼠标停在音量或亮度图标上滚动即可调节；蓝底提示浮层出现在图标下方，并标明是在调“声音”还是“显示器亮度”。音量步进可以自己设置。
- 右键状态图标可以打开对应的 Windows 设置页；声音面板里可以直接切换默认输出设备。
- 右键后台应用时，优先调用该应用真正的托盘右键菜单；原生任务栏不可见时退回内置菜单。

---

## 外观与设置

- 主题颜色、背景透明度、磨砂强度和云母 / 亚克力 / 纯色材质同步作用于程序坞、状态栏和启动台。
- 状态栏支持圆角、宽度、高度、鼠标离开隐藏和窗口遮挡隐藏。
- 可以按自定义时间自动切换 Windows 明暗主题。
- 灵动岛放在“外观”页，支持胶囊和刘海屏两种形态。
- 设置中心按对象分成七页：外观、程序坞、状态栏、通知、窗口与台前调度、桌面小组件、启动台与快捷键。

---

## 其他功能

- 启动台在屏幕中央弹出，支持应用搜索、固定和卸载。
- Spotlight 支持中文、英文和拼音首字母搜索，也带实时计算。
- 台前调度显示左侧实时窗口预览，可以替代 `Alt + Tab`。
- 桌面小组件包括时钟、天气、月历、系统监控、快捷便签、电池健康、音乐歌词和番茄钟。
- 通知可以从右上角统一弹出，也可以接管 Windows 原生通知。

---

## 快捷键

| 快捷键 | 功能 |
| --- | --- |
| `Alt + Space` | 打开启动台 |
| `Alt + Q` | 打开 Spotlight |
| `Alt + Tab` | 台前调度替代模式开启时切换窗口 |

启动台、Spotlight 和台前调度快捷键都可以在设置里改。

---

## 从源码构建

需要 Windows 10 / 11 x64、Visual Studio 2022 或 Build Tools、CMake 3.24+ 和 Ninja。

```powershell
# 构建 Release，生成 dist\MacDock.exe
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Clean

# 运行测试
powershell -NoProfile -Command "ctest --test-dir build/Release --output-on-failure"

# 打包
powershell -ExecutionPolicy Bypass -File .\package_release.ps1 -Version 3.2.0 -Clean
```

---

## 结构

- `src/app/`：配置、主题、定时主题切换
- `src/dock/`：程序坞、窗口跟踪、预览和拖放
- `src/ui/`：状态栏、灵动岛、启动台、设置中心和控制中心
- `src/render/`：Composition 玻璃表面和绘制工具
- `src/shell/`：图标提取、系统音频、托盘桥接、启动器和任务栏控制
- `installer/`：原生安装程序
- `tests/`：布局测试

---

## 已知限制

- 如果 WIN DOCK 完全隐藏了 Windows 原生任务栏，第三方应用自己的托盘右键菜单无法被唤起；这种情况下会使用内置菜单，但“打开主界面”仍能唤起隐藏窗口。
- 系统图标在运行时从当前 Windows 资源和字体中提取，不随软件打包。
- 图标包功能已经移除，程序坞默认使用 Windows 原生图标。

---

## 协议

MIT License。
