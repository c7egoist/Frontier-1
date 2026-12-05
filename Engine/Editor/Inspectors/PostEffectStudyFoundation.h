/*============================================================================================================================================
                                                    POSTEFFECTSTUDYFOUNDATION.H
============================================================================================================================================*/
// 🧩 Shared Project Zero PostEffects.jsx / PostEffects.css study-card shell, SVG 320x172 coordinate mapper, and deterministic PCG hash

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>

namespace Frontier::PostEffectStudy
{

// Exact PCG integer hash matching PostEffects.jsx Random(A, B, C) -> [0, 1)
[[nodiscard]] inline float Random01(int32_t A, int32_t B = 0, int32_t C = 0) noexcept
{
    uint32_t N = (static_cast<uint32_t>(A) * 73856093u) ^
                 (static_cast<uint32_t>(B) * 19349663u) ^
                 (static_cast<uint32_t>(C) * 83492791u);
    N = N * 747796405u + 2891336453u;
    const uint32_t W = ((N >> ((N >> 28u) + 4u)) ^ N) * 277803737u;
    const uint32_t R = (W >> 22u) ^ W;
    return static_cast<float>(static_cast<double>(R) / 4294967296.0);
}

// Compact number formatter matching PostEffects.jsx Fixed(Amount, Digits)
[[nodiscard]] inline std::string FixedNumber(float Amount, int Digits = 2)
{
    if (!std::isfinite(Amount) || std::fabs(Amount) < 1.0e-6f) Amount = 0.0f;
    char Buf[32]{};
    std::snprintf(Buf, sizeof(Buf), "%.*f", std::clamp(Digits, 0, 6), static_cast<double>(Amount));
    std::string Out(Buf);
    if (Digits > 0 && Out.find('.') != std::string::npos)
    {
        while (!Out.empty() && Out.back() == '0') Out.pop_back();
        if (!Out.empty() && Out.back() == '.') Out.pop_back();
    }
    if (Out == "-0") Out = "0";
    return Out;
}

// Modulates color when effect is disabled (.effect-chart.is-off: opacity 0.45 + grayscale)
[[nodiscard]] inline ColorRgba ModulateActive(ColorRgba C, bool Active) noexcept
{
    if (Active) return C;
    const uint8_t Luma = static_cast<uint8_t>(std::clamp(
        0.299f * static_cast<float>(C.Red) + 0.587f * static_cast<float>(C.Green) + 0.114f * static_cast<float>(C.Blue),
        0.0f, 255.0f));
    const uint8_t Alpha = static_cast<uint8_t>(std::clamp(std::lround(static_cast<float>(C.Alpha) * 0.45f), 0l, 255l));
    return ColorRgba{ Luma, Luma, Luma, Alpha };
}

// Maps PostEffects.jsx viewBox="0 0 320 172" into the 1:1 .effect-chart inner canvas
struct SvgChartCanvas
{
    PixelSpace& Surface;
    Rectangle2D OuterWell {};
    Rectangle2D SvgBox    {};
    bool        Active    = true;

    [[nodiscard]] float X(float SvgX) const noexcept
    {
        return SvgBox.X + (SvgX / 320.0f) * SvgBox.Width;
    }
    [[nodiscard]] float Y(float SvgY) const noexcept
    {
        return SvgBox.Y + (SvgY / 172.0f) * SvgBox.Height;
    }
    [[nodiscard]] float W(float SvgW) const noexcept
    {
        return (SvgW / 320.0f) * SvgBox.Width;
    }
    [[nodiscard]] float H(float SvgH) const noexcept
    {
        return (SvgH / 172.0f) * SvgBox.Height;
    }
    [[nodiscard]] Point2D P(float SvgX, float SvgY) const noexcept
    {
        return { X(SvgX), Y(SvgY) };
    }
    [[nodiscard]] Rectangle2D Rect(float SvgX, float SvgY, float SvgW, float SvgH) const noexcept
    {
        return { X(SvgX), Y(SvgY), W(SvgW), H(SvgH) };
    }
    [[nodiscard]] ColorRgba Col(ColorRgba C) const noexcept
    {
        return ModulateActive(C, Active);
    }

    void TextLeft(float SvgX, float BaselineSvgY, const char* Text, ColorRgba Color = ColorRgba{ 122u, 122u, 122u, 255u }, float SizePx = 7.6f) const noexcept
    {
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { X(SvgX), Y(BaselineSvgY) - SizePx * 0.82f }, SizePx, Col(Color), Text);
    }

    void TextCenter(float SvgX, float BaselineSvgY, const char* Text, ColorRgba Color = ColorRgba{ 122u, 122u, 122u, 255u }, float SizePx = 7.6f) const noexcept
    {
        const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, SizePx, Text);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { X(SvgX) - TW * 0.5f, Y(BaselineSvgY) - SizePx * 0.82f }, SizePx, Col(Color), Text);
    }

    void TextRight(float SvgX, float BaselineSvgY, const char* Text, ColorRgba Color = ColorRgba{ 122u, 122u, 122u, 255u }, float SizePx = 7.6f) const noexcept
    {
        const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, SizePx, Text);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { X(SvgX) - TW, Y(BaselineSvgY) - SizePx * 0.82f }, SizePx, Col(Color), Text);
    }

    void DashedHLine(float SvgX1, float SvgX2, float SvgY, ColorRgba Color, float DashSvg = 2.0f, float GapSvg = 4.0f, float Thickness = 1.0f) const noexcept
    {
        const ColorRgba Ink = Col(Color);
        const float Step = std::max(1.0f, DashSvg + GapSvg);
        for (float S = SvgX1; S < SvgX2; S += Step)
        {
            const float E = std::min(SvgX2, S + DashSvg);
            Surface.StrokeLine(P(S, SvgY), P(E, SvgY), Ink, Thickness);
        }
    }

    void DashedVLine(float SvgX, float SvgY1, float SvgY2, ColorRgba Color, float DashSvg = 3.0f, float GapSvg = 3.0f, float Thickness = 1.0f) const noexcept
    {
        const ColorRgba Ink = Col(Color);
        const float Step = std::max(1.0f, DashSvg + GapSvg);
        for (float S = SvgY1; S < SvgY2; S += Step)
        {
            const float E = std::min(SvgY2, S + DashSvg);
            Surface.StrokeLine(P(SvgX, S), P(SvgX, E), Ink, Thickness);
        }
    }

    void Polyline(std::span<const Point2D> SvgPts, ColorRgba Color, float Thickness = 1.4f, bool Dashed = false) const noexcept
    {
        if (SvgPts.size() < 2u) return;
        const ColorRgba Ink = Col(Color);
        for (std::size_t I = 1u; I < SvgPts.size(); ++I)
        {
            if (Dashed && (I & 1u) == 0u) continue;
            Surface.StrokeLine(P(SvgPts[I - 1u].X, SvgPts[I - 1u].Y), P(SvgPts[I].X, SvgPts[I].Y), Ink, Thickness);
        }
    }

    void Axis(float SvgX1, float SvgX2, float SvgY, std::span<const std::pair<const char*, float>> Labels) const noexcept
    {
        Surface.StrokeLine(P(SvgX1, SvgY), P(SvgX2, SvgY), Col(ColorRgba{ 74u, 74u, 74u, 255u }), 1.0f);
        for (const auto& [Text, SvgX] : Labels)
        {
            TextCenter(SvgX, SvgY + 11.0f, Text);
        }
    }
};

struct ReadoutTileSpec
{
    const char* Label = "";
    const char* Value = "";
};

// Shared 392px .effect-study card shell matching PostEffects.jsx + PostEffects.css 1:1
template <typename ChartFn>
inline float ConstructEffectStudyCard(
    PixelSpace&                       Surface,
    float                             PageLeftX,
    float                             TopY,
    float                             InnerWidth,
    bool                              Active,
    const char*                       StudyTitle,
    const char*                       MetricNumber,
    const char*                       MetricUnit,
    const std::array<ReadoutTileSpec, 3u>& Readouts,
    const char*                       LeadCaption,
    float&                            InOutDragTarget,
    float                             DragLow,
    float                             DragHigh,
    bool&                             InOutDragging,
    const PaneInputReading&           PageInput,
    bool&                             OutMutated,
    ChartFn&&                         DrawChart)
{
    const float PadX  = InspectorMetrics::SectionPadX;
    const float BodyX = PageLeftX + PadX;
    const float BodyW = std::max(100.0f, InnerWidth - PadX * 2.0f);
    const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };

    const Rectangle2D StudyCard { PageLeftX, TopY, InnerWidth, 392.0f };
    InspectorPrimitives::ConstructSectionSurface(
        Surface, StudyCard, StudyTitle,
        Active ? "Authored values" : "Effect disabled",
        InspectorMetrics::MutedInk);

    (void)InspectorPrimitives::ConstructMetricReadout(
        Surface, BodyX, StudyCard.Y + 54.0f, MetricNumber, MetricUnit, nullptr, 42.0f);

    // .effect-chart well (border-radius: 18px; background: #161616; border: 1px solid #ffffff0a; padding: 8px 6px 4px)
    const Rectangle2D Well { BodyX - 4.0f, StudyCard.Y + 109.0f, BodyW + 8.0f, 152.0f };
    InspectorPrimitives::RegisterInteractiveRect(Well);
    Surface.FillRectangle(Well, ColorRgba{ 22u, 22u, 22u, 255u }, 16.0f);
    Surface.StrokeRectangle(Well, ColorRgba{ 255u, 255u, 255u, 10u }, 16.0f, 1.0f);

    const Rectangle2D SvgBox { Well.X + 6.0f, Well.Y + 8.0f, std::max(40.0f, Well.Width - 12.0f), std::max(40.0f, Well.Height - 12.0f) };

    if (Well.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
    {
        InOutDragging = true;
    }
    if (InOutDragging)
    {
        if (PageInput.PrimaryPointer.Down)
        {
            const float Ratio = std::clamp((Cursor.X - SvgBox.X) / std::max(1.0f, SvgBox.Width), 0.0f, 1.0f);
            const float Step  = (DragHigh - DragLow > 20.0f) ? 1.0f : 0.01f;
            const float Snapped = std::clamp(std::round((DragLow + Ratio * (DragHigh - DragLow)) / Step) * Step, DragLow, DragHigh);
            if (std::fabs(Snapped - InOutDragTarget) > 1.0e-4f)
            {
                InOutDragTarget = Snapped;
                OutMutated      = true;
            }
        }
        else
        {
            InOutDragging = false;
        }
    }

    SvgChartCanvas Canvas { Surface, Well, SvgBox, Active };
    DrawChart(Canvas);

    // .effect-readouts (3 tiles, gap 6px, height 54px, radius 14px, background #232323)
    const float KpiY   = Well.Bottom() + 12.0f;
    const float KpiGap = 6.0f;
    const float KpiW   = std::floor((BodyW - KpiGap * 2.0f) / 3.0f);
    for (uint32_t Ki = 0u; Ki < 3u; ++Ki)
    {
        const Rectangle2D Tile { BodyX + static_cast<float>(Ki) * (KpiW + KpiGap), KpiY, KpiW, 54.0f };
        Surface.FillRectangle(Tile, ColorRgba{ 35u, 35u, 35u, 255u }, 13.0f);
        std::string UpperLabel(Readouts[Ki].Label != nullptr ? Readouts[Ki].Label : "");
        for (char& Ch : UpperLabel)
        {
            if (Ch >= 'a' && Ch <= 'z') Ch = static_cast<char>(Ch - 'a' + 'A');
        }
        WorkspaceAppearance::ConstructTruncatedText(
            Surface, FontWeightClass::Regular, { Tile.X + 10.0f, Tile.Y + 10.0f }, Tile.Width - 16.0f, 8.4f,
            ColorRgba{ 111u, 111u, 111u, 255u }, UpperLabel.c_str());
        WorkspaceAppearance::ConstructTruncatedText(
            Surface, FontWeightClass::Light, { Tile.X + 10.0f, Tile.Y + 26.5f }, Tile.Width - 16.0f, 15.2f,
            ColorRgba{ 240u, 240u, 240u, 255u }, Readouts[Ki].Value);
    }

    char NoteLine[240]{};
    std::snprintf(NoteLine, sizeof(NoteLine), "%s. Diagram of the authored values; not the native renderer.", LeadCaption);
    (void)InspectorPrimitives::ConstructWrappedParagraph(
        Surface, BodyX, KpiY + 63.0f, BodyW, 10.0f, 13.5f, ColorRgba{ 111u, 111u, 111u, 255u }, NoteLine);

    return StudyCard.Bottom() + InspectorMetrics::SectionGap;
}

} // namespace Frontier::PostEffectStudy
