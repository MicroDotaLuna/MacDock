#include "pch.h"

#include "core/MathUtil.h"
#include "ui/MacIcons.h"

namespace {

winrt::com_ptr<ID2D1StrokeStyle> MakeRoundStroke(ID2D1DeviceContext* ctx) {
    winrt::com_ptr<ID2D1Factory> fac;
    ctx->GetFactory(fac.put());
    if (!fac) return nullptr;
    D2D1_STROKE_STYLE_PROPERTIES props = D2D1::StrokeStyleProperties(
        D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
    winrt::com_ptr<ID2D1StrokeStyle> style;
    fac->CreateStrokeStyle(&props, nullptr, 0, style.put());
    return style;
}

void DrawCircularArc(ID2D1DeviceContext* ctx, float cx, float cy, float r, float startDeg, float endDeg,
                     ID2D1Brush* brush, float strokeWidth, ID2D1StrokeStyle* style) {
    winrt::com_ptr<ID2D1Factory> fac;
    ctx->GetFactory(fac.put());
    if (!fac) return;
    winrt::com_ptr<ID2D1PathGeometry> geo;
    if (FAILED(fac->CreatePathGeometry(geo.put())) || !geo) return;
    winrt::com_ptr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(sink.put())) || !sink) return;

    const float a0 = startDeg * mathx::kPi / 180.0f;
    const float a1 = endDeg * mathx::kPi / 180.0f;
    const D2D1_POINT_2F p0{cx + std::cos(a0) * r, cy + std::sin(a0) * r};
    const D2D1_POINT_2F p1{cx + std::cos(a1) * r, cy + std::sin(a1) * r};

    sink->BeginFigure(p0, D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc(D2D1::ArcSegment(p1, D2D1::SizeF(r, r), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                  (endDeg - startDeg) > 180.0f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (SUCCEEDED(sink->Close())) {
        ctx->DrawGeometry(geo.get(), brush, strokeWidth, style);
    }
}

}  // namespace

void MacIcons::DrawWifi(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* activeBrush,
                        ID2D1Brush* dimBrush, int bars, bool disabled) {
    auto stroke = MakeRoundStroke(ctx);
    const float u = sizePx / 18.0f;
    const float dotY = cy + 5.2f * u;
    const float sw = std::max(1.25f, 1.65f * u);

    ID2D1Brush* baseB = disabled ? dimBrush : activeBrush;
    ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, dotY), 1.45f * u, 1.45f * u), baseB);

    const float radii[3] = {4.3f * u, 7.6f * u, 10.9f * u};
    for (int i = 0; i < 3; ++i) {
        ID2D1Brush* b = (!disabled && bars >= (i + 1)) ? activeBrush : dimBrush;
        DrawCircularArc(ctx, cx, dotY, radii[i], -134.0f, -46.0f, b, sw, stroke.get());
    }

    if (disabled) {
        ctx->DrawLine(D2D1::Point2F(cx - 6.8f * u, cy - 5.8f * u),
                      D2D1::Point2F(cx + 6.8f * u, cy + 6.2f * u), activeBrush, sw, stroke.get());
    }
}

void MacIcons::DrawBluetooth(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush,
                             bool disabled) {
    winrt::com_ptr<ID2D1Factory> fac;
    ctx->GetFactory(fac.put());
    if (!fac) return;
    auto stroke = MakeRoundStroke(ctx);
    const float u = sizePx / 18.0f;
    const float sw = std::max(1.25f, 1.55f * u);

    winrt::com_ptr<ID2D1PathGeometry> geo;
    if (SUCCEEDED(fac->CreatePathGeometry(geo.put())) && geo) {
        winrt::com_ptr<ID2D1GeometrySink> sink;
        if (SUCCEEDED(geo->Open(sink.put())) && sink) {
            // macOS SF 经典几何蓝牙符文：左下斜入 -> 右上尖 -> 顶中 -> 底中 -> 右下尖 -> 左上斜出
            sink->BeginFigure(D2D1::Point2F(cx - 4.0f * u, cy - 3.4f * u), D2D1_FIGURE_BEGIN_HOLLOW);
            const D2D1_POINT_2F pts[] = {
                D2D1::Point2F(cx + 4.0f * u, cy + 3.4f * u),
                D2D1::Point2F(cx - 0.2f * u, cy + 7.2f * u),
                D2D1::Point2F(cx - 0.2f * u, cy - 7.2f * u),
                D2D1::Point2F(cx + 4.0f * u, cy - 3.4f * u),
                D2D1::Point2F(cx - 4.0f * u, cy + 3.4f * u),
            };
            sink->AddLines(pts, ARRAYSIZE(pts));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            if (SUCCEEDED(sink->Close())) {
                ctx->DrawGeometry(geo.get(), brush, sw, stroke.get());
            }
        }
    }

    if (disabled) {
        ctx->DrawLine(D2D1::Point2F(cx - 6.5f * u, cy - 6.0f * u),
                      D2D1::Point2F(cx + 6.5f * u, cy + 6.0f * u), brush, sw, stroke.get());
    }
}

void MacIcons::DrawSun(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    auto stroke = MakeRoundStroke(ctx);
    const float u = sizePx / 18.0f;
    const float sw = std::max(1.25f, 1.55f * u);
    ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 3.6f * u, 3.6f * u), brush);
    for (int i = 0; i < 8; ++i) {
        const float a = static_cast<float>(i) * (mathx::kPi * 0.25f);
        const float r0 = 5.6f * u;
        const float r1 = 7.7f * u;
        ctx->DrawLine(D2D1::Point2F(cx + std::cos(a) * r0, cy + std::sin(a) * r0),
                      D2D1::Point2F(cx + std::cos(a) * r1, cy + std::sin(a) * r1), brush, sw, stroke.get());
    }
}

void MacIcons::DrawDisplay(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    auto stroke = MakeRoundStroke(ctx);
    const float u = sizePx / 18.0f;
    const float sw = std::max(1.25f, 1.5f * u);
    ctx->DrawRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(cx - 7.5f * u, cy - 6.2f * u, cx + 7.5f * u, cy + 3.2f * u), 2.0f * u,
                          2.0f * u),
        brush, sw);
    ctx->DrawLine(D2D1::Point2F(cx, cy + 3.4f * u), D2D1::Point2F(cx, cy + 6.2f * u), brush, sw,
                  stroke.get());
    ctx->DrawLine(D2D1::Point2F(cx - 3.6f * u, cy + 6.4f * u), D2D1::Point2F(cx + 3.6f * u, cy + 6.4f * u),
                  brush, sw, stroke.get());
}

void MacIcons::DrawNightShift(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    auto stroke = MakeRoundStroke(ctx);
    const float u = sizePx / 18.0f;
    const float sw = std::max(1.25f, 1.5f * u);
    // macOS 夜览标志：外太阳环 + 中心新月轮廓
    ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 4.0f * u, 4.0f * u), brush, sw);
    DrawCircularArc(ctx, cx + 1.1f * u, cy - 0.5f * u, 2.2f * u, 40.0f, 220.0f, brush, sw, stroke.get());
    for (int i = 0; i < 8; ++i) {
        const float a = static_cast<float>(i) * (mathx::kPi * 0.25f);
        ctx->DrawLine(D2D1::Point2F(cx + std::cos(a) * 6.0f * u, cy + std::sin(a) * 6.0f * u),
                      D2D1::Point2F(cx + std::cos(a) * 7.6f * u, cy + std::sin(a) * 7.6f * u), brush, sw,
                      stroke.get());
    }
}

void MacIcons::DrawTrueTone(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    auto stroke = MakeRoundStroke(ctx);
    const float u = sizePx / 18.0f;
    const float sw = std::max(1.2f, 1.45f * u);
    ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 4.8f * u, 4.8f * u), brush, sw);
    ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 2.1f * u, 2.1f * u), brush);
    for (int i = 0; i < 6; ++i) {
        const float a = static_cast<float>(i) * (mathx::kPi / 3.0f);
        ctx->DrawLine(D2D1::Point2F(cx + std::cos(a) * 6.5f * u, cy + std::sin(a) * 6.5f * u),
                      D2D1::Point2F(cx + std::cos(a) * 7.9f * u, cy + std::sin(a) * 7.9f * u), brush, sw,
                      stroke.get());
    }
}

void MacIcons::DrawDarkMode(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    winrt::com_ptr<ID2D1Factory> fac;
    ctx->GetFactory(fac.put());
    if (!fac) return;
    const float u = sizePx / 18.0f;
    const float r = 6.8f * u;
    ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), brush, std::max(1.25f, 1.5f * u));

    // 右半实心填充（SF circle.lefthalf.filled）
    winrt::com_ptr<ID2D1PathGeometry> geo;
    if (SUCCEEDED(fac->CreatePathGeometry(geo.put())) && geo) {
        winrt::com_ptr<ID2D1GeometrySink> sink;
        if (SUCCEEDED(geo->Open(sink.put())) && sink) {
            sink->BeginFigure(D2D1::Point2F(cx, cy - r), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddArc(D2D1::ArcSegment(D2D1::Point2F(cx, cy + r), D2D1::SizeF(r, r), 0.0f,
                                          D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            if (SUCCEEDED(sink->Close())) {
                ctx->FillGeometry(geo.get(), brush);
            }
        }
    }
}

void MacIcons::DrawStageManager(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float u = sizePx / 18.0f;
    // 左侧 3 个叠放小缩略图块
    for (int i = 0; i < 3; ++i) {
        const float y = cy - 5.8f * u + i * 4.4f * u;
        ctx->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(cx - 7.5f * u, y, cx - 3.5f * u, y + 3.0f * u), 0.9f * u, 0.9f * u),
            brush);
    }
    // 右侧主窗口舞台
    ctx->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(cx - 1.5f * u, cy - 5.5f * u, cx + 7.5f * u, cy + 5.5f * u), 2.2f * u,
                          2.2f * u),
        brush);
}

void MacIcons::DrawSpeaker(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush,
                           ID2D1Brush* dimBrush, float level, bool muted) {
    winrt::com_ptr<ID2D1Factory> fac;
    ctx->GetFactory(fac.put());
    if (!fac) return;
    auto stroke = MakeRoundStroke(ctx);
    const float u = sizePx / 18.0f;
    const float sw = std::max(1.2f, 1.45f * u);

    // 实心 macOS SF 扬声器主体
    winrt::com_ptr<ID2D1PathGeometry> geo;
    if (SUCCEEDED(fac->CreatePathGeometry(geo.put())) && geo) {
        winrt::com_ptr<ID2D1GeometrySink> sink;
        if (SUCCEEDED(geo->Open(sink.put())) && sink) {
            const float xL = cx - 7.2f * u;
            sink->BeginFigure(D2D1::Point2F(xL, cy - 2.4f * u), D2D1_FIGURE_BEGIN_FILLED);
            const D2D1_POINT_2F pts[] = {
                D2D1::Point2F(xL + 3.2f * u, cy - 2.4f * u),
                D2D1::Point2F(xL + 7.2f * u, cy - 5.8f * u),
                D2D1::Point2F(xL + 7.2f * u, cy + 5.8f * u),
                D2D1::Point2F(xL + 3.2f * u, cy + 2.4f * u),
                D2D1::Point2F(xL, cy + 2.4f * u),
            };
            sink->AddLines(pts, ARRAYSIZE(pts));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            if (SUCCEEDED(sink->Close())) {
                ctx->FillGeometry(geo.get(), brush);
            }
        }
    }

    if (muted || level < 0.01f) {
        ctx->DrawLine(D2D1::Point2F(cx + 2.2f * u, cy - 2.8f * u),
                      D2D1::Point2F(cx + 6.8f * u, cy + 2.8f * u), dimBrush, sw, stroke.get());
        ctx->DrawLine(D2D1::Point2F(cx + 6.8f * u, cy - 2.8f * u),
                      D2D1::Point2F(cx + 2.2f * u, cy + 2.8f * u), dimBrush, sw, stroke.get());
    } else {
        const float originX = cx - 0.5f * u;
        const int waves = (level > 0.66f) ? 3 : ((level > 0.28f) ? 2 : 1);
        const float radii[3] = {3.2f * u, 5.6f * u, 8.0f * u};
        for (int i = 0; i < 3; ++i) {
            if (i < waves) {
                DrawCircularArc(ctx, originX, cy, radii[i], -42.0f, 42.0f, brush, sw, stroke.get());
            }
        }
    }
}

// 需求3: 精致系统托盘入口图标 —— macOS 控制台风格 2x2 圆点阵（四角朝向中心，视觉更轻盈）
void MacIcons::DrawTrayGrid(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float u = sizePx / 18.0f;
    const float sq = 4.6f * u;
    const float gap = 2.2f * u;
    const float rad = 1.5f * u;
    const float x0 = cx - sq - gap * 0.5f;
    const float y0 = cy - sq - gap * 0.5f;
    for (int r = 0; r < 2; ++r) {
        for (int c = 0; c < 2; ++c) {
            const float rx = x0 + c * (sq + gap);
            const float ry = y0 + r * (sq + gap);
            ctx->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(rx, ry, rx + sq, ry + sq), rad, rad), brush);
        }
    }
}

// 需求3: 电源中心图标 —— macOS 电源符号（开口圆环 + 竖杆），纯矢量圆头描边
void MacIcons::DrawPower(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float u = sizePx / 18.0f;
    const float r = 6.2f * u;
    const float sw = std::max(1.3f, 1.7f * u);
    auto stroke = MakeRoundStroke(ctx);
    // 顶部开口圆环：从约 -55° 画到 235°（留顶部缺口）
    const float a0 = -55.0f * 3.14159265f / 180.0f;
    const float a1 = 235.0f * 3.14159265f / 180.0f;
    const int steps = 18;
    D2D1_POINT_2F prev = D2D1::Point2F(cx + r * cosf(a0), cy + r * sinf(a0));
    for (int i = 1; i <= steps; ++i) {
        const float a = a0 + (a1 - a0) * (static_cast<float>(i) / steps);
        const D2D1_POINT_2F cur = D2D1::Point2F(cx + r * cosf(a), cy + r * sinf(a));
        ctx->DrawLine(prev, cur, brush, sw, stroke.get());
        prev = cur;
    }
    // 中央竖杆
    ctx->DrawLine(D2D1::Point2F(cx, cy - 7.4f * u), D2D1::Point2F(cx, cy - 0.8f * u), brush, sw, stroke.get());
}
void MacIcons::DrawControlCenter(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush,
                                 ID2D1Brush* dimBrush) {
    const float u = sizePx / 18.0f;
    const float pw = 13.4f * u;
    const float ph = 5.4f * u;
    const float px = cx - pw * 0.5f;
    const float py1 = cy - 6.0f * u;
    const float py2 = cy + 0.8f * u;
    ctx->DrawRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(px, py1, px + pw, py1 + ph), ph * 0.5f, ph * 0.5f), brush,
        std::max(1.1f, 1.25f * u));
    ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(px + pw - ph * 0.5f, py1 + ph * 0.5f), 2.1f * u, 2.1f * u),
                     brush);
    ctx->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(px, py2, px + pw, py2 + ph), ph * 0.5f, ph * 0.5f), dimBrush);
    ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(px + ph * 0.5f, py2 + ph * 0.5f), 2.1f * u, 2.1f * u),
                     brush);
}

void MacIcons::DrawSearch(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    auto stroke = MakeRoundStroke(ctx);
    const float u = sizePx / 18.0f;
    const float sw = std::max(1.3f, 1.6f * u);
    ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 1.4f * u, cy - 1.4f * u), 4.8f * u, 4.8f * u), brush, sw);
    ctx->DrawLine(D2D1::Point2F(cx + 2.2f * u, cy + 2.2f * u), D2D1::Point2F(cx + 6.2f * u, cy + 6.2f * u),
                  brush, sw * 1.15f, stroke.get());
}

void MacIcons::DrawLock(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    auto stroke = MakeRoundStroke(ctx);
    const float u = sizePx / 14.0f;
    const float sw = std::max(1.1f, 1.35f * u);
    DrawCircularArc(ctx, cx, cy - 1.5f * u, 2.6f * u, -180.0f, 0.0f, brush, sw, stroke.get());
    ctx->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(cx - 4.0f * u, cy - 1.0f * u, cx + 4.0f * u, cy + 4.8f * u), 1.4f * u,
                          1.4f * u),
        brush);
}

void MacIcons::DrawChevron(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush,
                           bool right) {
    auto stroke = MakeRoundStroke(ctx);
    const float u = sizePx / 14.0f;
    const float sw = std::max(1.25f, 1.6f * u);
    const float dx = right ? 2.6f * u : -2.6f * u;
    ctx->DrawLine(D2D1::Point2F(cx - dx, cy - 4.2f * u), D2D1::Point2F(cx + dx, cy), brush, sw, stroke.get());
    ctx->DrawLine(D2D1::Point2F(cx + dx, cy), D2D1::Point2F(cx - dx, cy + 4.2f * u), brush, sw, stroke.get());
}

void MacIcons::DrawCheckmark(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    auto stroke = MakeRoundStroke(ctx);
    const float u = sizePx / 14.0f;
    const float sw = std::max(1.3f, 1.7f * u);
    ctx->DrawLine(D2D1::Point2F(cx - 4.2f * u, cy + 0.4f * u), D2D1::Point2F(cx - 1.2f * u, cy + 3.6f * u),
                  brush, sw, stroke.get());
    ctx->DrawLine(D2D1::Point2F(cx - 1.2f * u, cy + 3.6f * u), D2D1::Point2F(cx + 4.6f * u, cy - 3.4f * u),
                  brush, sw, stroke.get());
}

void MacIcons::DrawRefresh(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    auto stroke = MakeRoundStroke(ctx);
    const float u = sizePx / 16.0f;
    const float sw = std::max(1.2f, 1.45f * u);
    DrawCircularArc(ctx, cx, cy, 4.8f * u, -60.0f, 235.0f, brush, sw, stroke.get());
    ctx->DrawLine(D2D1::Point2F(cx + 2.4f * u, cy - 6.2f * u), D2D1::Point2F(cx + 4.8f * u, cy - 3.6f * u),
                  brush, sw, stroke.get());
    ctx->DrawLine(D2D1::Point2F(cx + 4.8f * u, cy - 3.6f * u), D2D1::Point2F(cx + 1.8f * u, cy - 2.6f * u),
                  brush, sw, stroke.get());
}

void MacIcons::DrawTaskbarGlyph(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float u = sizePx / 18.0f;
    const float sw = std::max(1.2f, 1.45f * u);
    ctx->DrawRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(cx - 7.2f * u, cy - 5.4f * u, cx + 7.2f * u, cy + 5.4f * u), 2.2f * u,
                          2.2f * u),
        brush, sw);
    ctx->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(cx - 4.8f * u, cy + 2.2f * u, cx + 4.8f * u, cy + 4.2f * u), 1.0f * u,
                          1.0f * u),
        brush);
}

void MacIcons::DrawMediaPrev(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    winrt::com_ptr<ID2D1Factory> fac;
    ctx->GetFactory(fac.put());
    if (!fac) return;
    const float u = sizePx / 18.0f;
    ctx->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(cx - 6.2f * u, cy - 5.0f * u, cx - 4.2f * u, cy + 5.0f * u), 0.9f * u,
                          0.9f * u),
        brush);
    winrt::com_ptr<ID2D1PathGeometry> geo;
    if (SUCCEEDED(fac->CreatePathGeometry(geo.put())) && geo) {
        winrt::com_ptr<ID2D1GeometrySink> sink;
        if (SUCCEEDED(geo->Open(sink.put())) && sink) {
            sink->BeginFigure(D2D1::Point2F(cx - 3.4f * u, cy), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(cx + 5.4f * u, cy - 5.2f * u));
            sink->AddLine(D2D1::Point2F(cx + 5.4f * u, cy + 5.2f * u));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            if (SUCCEEDED(sink->Close())) ctx->FillGeometry(geo.get(), brush);
        }
    }
}

void MacIcons::DrawMediaPlay(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    winrt::com_ptr<ID2D1Factory> fac;
    ctx->GetFactory(fac.put());
    if (!fac) return;
    const float u = sizePx / 18.0f;
    winrt::com_ptr<ID2D1PathGeometry> geo;
    if (SUCCEEDED(fac->CreatePathGeometry(geo.put())) && geo) {
        winrt::com_ptr<ID2D1GeometrySink> sink;
        if (SUCCEEDED(geo->Open(sink.put())) && sink) {
            sink->BeginFigure(D2D1::Point2F(cx - 4.0f * u, cy - 5.8f * u), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(cx + 5.8f * u, cy));
            sink->AddLine(D2D1::Point2F(cx - 4.0f * u, cy + 5.8f * u));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            if (SUCCEEDED(sink->Close())) ctx->FillGeometry(geo.get(), brush);
        }
    }
}

void MacIcons::DrawMediaPause(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    const float u = sizePx / 18.0f;
    ctx->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(cx - 4.8f * u, cy - 5.6f * u, cx - 1.4f * u, cy + 5.6f * u), 1.2f * u,
                          1.2f * u),
        brush);
    ctx->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(cx + 1.4f * u, cy - 5.6f * u, cx + 4.8f * u, cy + 5.6f * u), 1.2f * u,
                          1.2f * u),
        brush);
}

void MacIcons::DrawMediaNext(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush) {
    winrt::com_ptr<ID2D1Factory> fac;
    ctx->GetFactory(fac.put());
    if (!fac) return;
    const float u = sizePx / 18.0f;
    ctx->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(cx + 4.2f * u, cy - 5.0f * u, cx + 6.2f * u, cy + 5.0f * u), 0.9f * u,
                          0.9f * u),
        brush);
    winrt::com_ptr<ID2D1PathGeometry> geo;
    if (SUCCEEDED(fac->CreatePathGeometry(geo.put())) && geo) {
        winrt::com_ptr<ID2D1GeometrySink> sink;
        if (SUCCEEDED(geo->Open(sink.put())) && sink) {
            sink->BeginFigure(D2D1::Point2F(cx + 3.4f * u, cy), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(cx - 5.4f * u, cy - 5.2f * u));
            sink->AddLine(D2D1::Point2F(cx - 5.4f * u, cy + 5.2f * u));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            if (SUCCEEDED(sink->Close())) ctx->FillGeometry(geo.get(), brush);
        }
    }
}

void MacIcons::DrawDeviceIcon(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx, ID2D1Brush* brush,
                              int deviceKind) {
    auto stroke = MakeRoundStroke(ctx);
    const float u = sizePx / 18.0f;
    const float sw = std::max(1.2f, 1.5f * u);
    if (deviceKind == 0) {
        // 耳机 / 音频设备
        DrawCircularArc(ctx, cx, cy + 0.5f * u, 5.4f * u, -180.0f, 0.0f, brush, sw, stroke.get());
        ctx->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(cx - 6.8f * u, cy + 0.2f * u, cx - 3.6f * u, cy + 5.6f * u), 1.4f * u,
                              1.4f * u),
            brush);
        ctx->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(cx + 3.6f * u, cy + 0.2f * u, cx + 6.8f * u, cy + 5.6f * u), 1.4f * u,
                              1.4f * u),
            brush);
    } else if (deviceKind == 1) {
        // 键鼠外设
        ctx->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(cx - 4.4f * u, cy - 6.2f * u, cx + 4.4f * u, cy + 6.2f * u), 4.0f * u,
                              4.0f * u),
            brush, sw);
        ctx->DrawLine(D2D1::Point2F(cx, cy - 3.6f * u), D2D1::Point2F(cx, cy - 1.2f * u), brush, sw,
                      stroke.get());
    } else if (deviceKind == 2) {
        // 手机
        ctx->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(cx - 4.0f * u, cy - 6.6f * u, cx + 4.0f * u, cy + 6.6f * u), 1.6f * u,
                              1.6f * u),
            brush, sw);
        ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy + 4.4f * u), 0.9f * u, 0.9f * u), brush);
    } else {
        DrawBluetooth(ctx, cx, cy, sizePx, brush, false);
    }
}

// Win11 风格自绘托盘状态指示器：
//   ^ 形上箭头（展开隐藏托盘图标），左下角可选状态点（0=无，1=通知，2=活动）。
void MacIcons::DrawTrayIndicator(ID2D1DeviceContext* ctx, float cx, float cy, float sizePx,
                                 ID2D1Brush* brush, ID2D1Brush* accent, bool hasHidden, int statusLevel) {
    if (!ctx) return;
    const float u = sizePx / 18.0f;
    const float sw = std::max(1.2f, 1.6f * u);
    auto stroke = MakeRoundStroke(ctx);
    // 上箭头 chevron: 两条线组成 ^ ，位于中心略偏上
    const float ax = cx, ay = cy - 1.0f * u;
    const float arm = 3.6f * u;
    const float rise = 2.6f * u;
    ctx->DrawLine(D2D1::Point2F(ax - arm, ay + rise * 0.35f), D2D1::Point2F(ax, ay - rise), brush, sw, stroke.get());
    ctx->DrawLine(D2D1::Point2F(ax, ay - rise), D2D1::Point2F(ax + arm, ay + rise * 0.35f), brush, sw, stroke.get());
    // 有隐藏项时在下方加一条极短的横线（Fluent 语义：还有更多）
    if (hasHidden) {
        ctx->DrawLine(D2D1::Point2F(ax - 1.8f * u, ay + 3.0f * u), D2D1::Point2F(ax + 1.8f * u, ay + 3.0f * u),
                      brush, std::max(1.0f, 1.2f * u), stroke.get());
    }
    // 状态角标：右下角小圆点，用强调色
    if (statusLevel > 0 && accent) {
        const float r = (statusLevel >= 2 ? 2.2f : 1.6f) * u;
        ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 4.6f * u, cy + 4.2f * u), r, r), accent);
    }
}
