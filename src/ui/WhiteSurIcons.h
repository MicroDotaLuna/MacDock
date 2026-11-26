#pragma once

#include <string>

#include "shell/IconExtractor.h"

// WhiteSur 图标主题适配层：
// 将常见 Windows 应用的可执行文件名映射到内嵌的 WhiteSur PNG 图标（macOS Big Sur 风格）。
// 由 Config.useWhiteSurIcons 控制是否启用；未命中映射时调用方回退到系统原始图标。
namespace WhiteSurIcons {

// 根据 exe 文件名（不含路径、大小写不敏感，可含 .exe）查找 WhiteSur 图标。
// 返回空 IconBitmap 表示未命中；命中时返回已按 desiredSizePx 缩放的预乘 BGRA 位图。
IconBitmap TryGet(const std::wstring& exeFileName, int desiredSizePx = 128);

// 是否启用了 WhiteSur 图标主题（供 UI 提示用，实际开关在 DockConfig）。
bool IsAvailable();

}  // namespace WhiteSurIcons
