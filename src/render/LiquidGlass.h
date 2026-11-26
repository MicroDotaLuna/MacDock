#pragma once

#include <d2d1_1.h>
#include <winrt/base.h>

#include <algorithm>
#include <cmath>

// Windows 11 Fluent 共享绘制助手：
// • 中性 1px 描边（CardStroke / ControlStroke），去除 macOS 液态玻璃的对角线菲涅耳棱镜折射
// • 亚克力卡片采用极低透明度的中性填充 + 轻微顶部高光，符合 Fluent 的层次感而非厚玻璃体积感
// • 交互态用系统强调色（由调用方传入 accent）与低饱和中性灰，杜绝蓝色折射渐层
namespace LiquidGlass {

inline void DrawGlassShell(ID2D1DeviceContext* ctx, const D2D1_RECT_F& rect, float radius, bool dark,
                           float dpiScale, bool accentFocus = false) {
    if (!ctx) return;
    const float w = rect.right - rect.left;
    const float h = rect.bottom - rect.top;
    if (w <= 2.0f || h <= 2.0f) return;

    const float r = std::min(radius, std::min(w, h) * 0.49f);
    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(rect, r, r);

    // Fluent: 极轻微顶部高光，仅暗示层次，不做厚玻璃聚光
    {
        const D2D1_GRADIENT_STOP sheenStops[2] = {
            {0.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, dark ? 0.05f : 0.16f)},
            {1.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.0f)},
        };
        winrt::com_ptr<ID2D1GradientStopCollection> col;
        if (SUCCEEDED(ctx->CreateGradientStopCollection(sheenStops, 2, col.put())) && col) {
            winrt::com_ptr<ID2D1LinearGradientBrush> sheen;
            if (SUCCEEDED(ctx->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties(D2D1::Point2F(rect.left, rect.top),
                                                        D2D1::Point2F(rect.left, rect.top + h * 0.5f)),
                    col.get(), sheen.put())) &&
                sheen) {
                ctx->FillRoundedRectangle(rr, sheen.get());
            }
        }
    }

    // Fluent: 中性 1px 描边，focus 时用强调色
    const float stroke = std::max(1.0f, (accentFocus ? 1.6f : 1.0f) * dpiScale);
    const float inset = stroke * 0.5f;
    const D2D1_ROUNDED_RECT rimRR = D2D1::RoundedRect(
        D2D1::RectF(rect.left + inset, rect.top + inset, rect.right - inset, rect.bottom - inset),
        std::max(1.0f, r - inset), std::max(1.0f, r - inset));

    winrt::com_ptr<ID2D1SolidColorBrush> rim;
    if (accentFocus) {
        ctx->CreateSolidColorBrush(D2D1::ColorF(0.0f, 120.0f / 255.0f, 215.0f / 255.0f, 0.95f), rim.put());
    } else {
        ctx->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, dark ? 0.16f : 0.10f), rim.put());
    }
    if (rim) ctx->DrawRoundedRectangle(rimRR, rim.get(), stroke);
}

// Fluent 交互胶囊/卡片：中性填充 + 强调色激活 + 极细描边
inline void DrawGlassPill(ID2D1DeviceContext* ctx, const D2D1_RECT_F& rect, float radius, bool hovered,
                          bool active, D2D1_COLOR_F accent, bool dark, float dpiScale) {
    if (!ctx) return;
    const float w = rect.right - rect.left;
    const float h = rect.bottom - rect.top;
    if (w <= 2.0f || h <= 2.0f) return;
    const float r = std::min(radius, std::min(w, h) * 0.5f);
    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(rect, r, r);

    if (active) {
        // Fluent AccentFill：纯强调色，轻微 hover 提亮
        const float lift = hovered ? 0.10f : 0.0f;
        const D2D1_COLOR_F fill = D2D1::ColorF(
            std::min(1.0f, accent.r + lift), std::min(1.0f, accent.g + lift),
            std::min(1.0f, accent.b + lift), 1.0f);
        winrt::com_ptr<ID2D1SolidColorBrush> b;
        ctx->CreateSolidColorBrush(fill, b.put());
        if (b) ctx->FillRoundedRectangle(rr, b.get());
    } else {
        // Fluent SubtleFill：低饱和中性灰
        const float a = dark ? (hovered ? 0.16f : 0.08f) : (hovered ? 0.10f : 0.045f);
        winrt::com_ptr<ID2D1SolidColorBrush> b;
        ctx->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, a), b.put());
        if (b) ctx->FillRoundedRectangle(rr, b.get());
    }

    // 极细中性描边
    const float sw = std::max(1.0f, 1.0f * dpiScale);
    const float ins = sw * 0.5f;
    winrt::com_ptr<ID2D1SolidColorBrush> rim;
    ctx->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, dark ? (active ? 0.0f : 0.10f) : (active ? 0.0f : 0.14f)),
                               rim.put());
    if (rim) {
        ctx->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(rect.left + ins, rect.top + ins, rect.right - ins, rect.bottom - ins),
                              std::max(1.0f, r - ins), std::max(1.0f, r - ins)),
            rim.get(), sw);
    }
}

inline void DrawGlassCard(ID2D1DeviceContext* ctx, const D2D1_RECT_F& rect, float radius, bool hovered,
                          bool dark, float dpiScale) {
    DrawGlassPill(ctx, rect, radius, hovered, false, D2D1::ColorF(0, 0, 0, 0), dark, dpiScale);
}

// Fluent 圆形交互按钮
inline void DrawGlassOrb(ID2D1DeviceContext* ctx, float cx, float cy, float radius, bool hovered, bool active,
                         D2D1_COLOR_F accent, bool dark, float dpiScale) {
    if (!ctx || radius <= 1.0f) return;
    const D2D1_ELLIPSE el = D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius);
    winrt::com_ptr<ID2D1SolidColorBrush> b;
    if (active) {
        const float lift = hovered ? 0.10f : 0.0f;
        ctx->CreateSolidColorBrush(
            D2D1::ColorF(std::min(1.0f, accent.r + lift), std::min(1.0f, accent.g + lift),
                         std::min(1.0f, accent.b + lift), 1.0f), b.put());
    } else {
        const float a = dark ? (hovered ? 0.16f : 0.08f) : (hovered ? 0.10f : 0.05f);
        ctx->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, a), b.put());
    }
    if (b) ctx->FillEllipse(el, b.get());

    const float sw = std::max(1.0f, 1.0f * dpiScale);
    winrt::com_ptr<ID2D1SolidColorBrush> rim;
    ctx->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, dark ? 0.14f : 0.16f), rim.put());
    if (rim) ctx->DrawEllipse(el, rim.get(), sw);
}

}  // namespace LiquidGlass
