/*============================================================================================================================================
                                                         HEIGHTFOGINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Height Fog Inspector (InspectorDepot/panels/fog.js + HeightFogVisual.jsx + FogCards.jsx + Inspectors.jsx)

#include "Engine/Editor/Inspectors/HeightFogInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

namespace Frontier
{

namespace
{

[[nodiscard]] float ComputeSigmaAtAltitude(float Density, float FalloffMeters, float AltitudeMeters) noexcept
{
    const float SafeFalloff = std::max(10.0f, FalloffMeters);
    return std::max(0.0f, Density) * std::exp(-std::max(0.0f, AltitudeMeters) / SafeFalloff);
}

[[nodiscard]] float ComputeVisibilityMeters(float Sigma) noexcept
{
    return (Sigma > 1.0e-9f) ? (3.912f / Sigma) : 1.0e9f;
}

// Exact fog.js exponential-squared reference model for Tab 1 Overview
[[nodiscard]] float ComputeExpSqTransmission(float Density, float DistanceMeters) noexcept
{
    const float Arg = std::max(0.0f, Density) * std::max(0.0f, DistanceMeters);
    return std::exp(-Arg * Arg);
}

[[nodiscard]] float ComputeExpSqSightRange(float Density) noexcept
{
    // sqrt(-ln(0.02)) = 1.97788348
    return (Density <= 1.0e-6f) ? 9999.0f : (1.97788348f / Density);
}

struct WmoCharacterInfo
{
    const char* Primary;
    const char* Secondary;
};

[[nodiscard]] WmoCharacterInfo ClassifyWmoFog(float SightMeters) noexcept
{
    if (SightMeters > 1000.0f) return { "Mist",     ""    };
    if (SightMeters > 500.0f)  return { "Light",    "fog" };
    if (SightMeters > 200.0f)  return { "Moderate", "fog" };
    if (SightMeters > 50.0f)   return { "Thick",    "fog" };
    return                            { "Dense",    "fog" };
}

void FormatDistanceText(float Meters, char* Buffer, std::size_t Capacity) noexcept
{
    if (!std::isfinite(Meters) || Meters > 1.0e8f)
    {
        std::snprintf(Buffer, Capacity, "clear");
    }
    else if (Meters >= 1000.0f)
    {
        if (Meters >= 10000.0f) std::snprintf(Buffer, Capacity, "%.0f km", Meters / 1000.0f);
        else                    std::snprintf(Buffer, Capacity, "%.1f km", Meters / 1000.0f);
    }
    else
    {
        std::snprintf(Buffer, Capacity, "%.0f m", std::round(Meters));
    }
}

// Evaluates exact FogLightStudy hill curve Y in [0..96] for local X in [0..146]:
// M0 74 Q 30 66 60 72 T 146 70
[[nodiscard]] float SampleLightStudyHillY(float LocalX) noexcept
{
    if (LocalX <= 60.0f)
    {
        const float T = std::clamp(LocalX / 60.0f, 0.0f, 1.0f);
        const float U = 1.0f - T;
        return U * U * 74.0f + 2.0f * U * T * 66.0f + T * T * 72.0f;
    }
    const float T = std::clamp((LocalX - 60.0f) / 86.0f, 0.0f, 1.0f);
    const float U = 1.0f - T;
    return U * U * 72.0f + 2.0f * U * T * 78.0f + T * T * 70.0f;
}

[[nodiscard]] uint8_t ClampChannel8(float Val) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(Val), 0l, 255l));
}

void ConstructDashedLine(PixelSpace& Surface, Point2D A, Point2D B, ColorRgba Ink, float DashLen, float GapLen, float Width = 1.0f) noexcept
{
    const float DX = B.X - A.X;
    const float DY = B.Y - A.Y;
    const float Len = std::sqrt(DX * DX + DY * DY);
    if (Len < 0.5f) return;
    const float UX = DX / Len, UY = DY / Len;
    float Pos = 0.0f;
    while (Pos < Len)
    {
        const float End = std::min(Len, Pos + DashLen);
        Surface.StrokeLine({ A.X + UX * Pos, A.Y + UY * Pos }, { A.X + UX * End, A.Y + UY * End }, Ink, Width);
        Pos += DashLen + GapLen;
    }
}

void ConstructSuperscriptMinusOne(PixelSpace& Surface, Point2D Origin, float FontSize, ColorRgba Ink, const char* Prefix, const char* Suffix = "") noexcept
{
    float X = Origin.X;
    if (Prefix != nullptr && Prefix[0] != '\0')
    {
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { X, Origin.Y }, FontSize, Ink, Prefix);
        X += WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, FontSize, Prefix);
    }
    const float SupSize = FontSize * 0.72f;
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { X, Origin.Y - FontSize * 0.14f }, SupSize, Ink, "-1");
    X += WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, SupSize, "-1");
    if (Suffix != nullptr && Suffix[0] != '\0')
    {
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { X, Origin.Y }, FontSize, Ink, Suffix);
    }
}

void DrawEyeBadge(PixelSpace& Surface, const Rectangle2D& Badge) noexcept
{
    Surface.FillRectangle(Badge, ColorRgba{ 45u, 168u, 152u, 38u }, 6.5f);
    const Point2D C = Badge.Center();
    const ColorRgba Ink { 88u, 214u, 190u, 255u };
    const std::array<Point2D, 7u> Upper = {{
        { C.X - 5.2f, C.Y }, { C.X - 3.0f, C.Y - 2.4f }, { C.X, C.Y - 3.2f },
        { C.X + 3.0f, C.Y - 2.4f }, { C.X + 5.2f, C.Y }, { C.X + 3.0f, C.Y + 2.4f },
        { C.X, C.Y + 3.2f },
    }};
    Surface.StrokePolyline(Upper, Ink, 1.1f, false);
    Surface.StrokeLine({ C.X, C.Y + 3.2f }, { C.X - 3.0f, C.Y + 2.4f }, Ink, 1.1f);
    Surface.StrokeLine({ C.X - 3.0f, C.Y + 2.4f }, { C.X - 5.2f, C.Y }, Ink, 1.1f);
    Surface.FillCircle(C, 1.45f, Ink);
}

void DrawFogBadge(PixelSpace& Surface, const Rectangle2D& Badge) noexcept
{
    Surface.FillRectangle(Badge, ColorRgba{ 45u, 168u, 152u, 38u }, 6.5f);
    const Point2D C = Badge.Center();
    const ColorRgba Ink { 88u, 214u, 190u, 255u };
    // Cloud cap + 2 horizontal mist bars matching ic('fog')
    Surface.StrokeCircle({ C.X, C.Y - 2.2f }, 2.2f, Ink, 1.1f);
    Surface.StrokeLine({ C.X - 4.4f, C.Y + 0.6f }, { C.X + 4.4f, C.Y + 0.6f }, Ink, 1.15f);
    Surface.StrokeLine({ C.X - 3.6f, C.Y + 3.0f }, { C.X + 3.6f, C.Y + 3.0f }, Ink, 1.15f);
}

} // namespace

void HeightFogInspector::UpdateLightStudySurfaces(const HeightFogInstanceData& Instance)
{
    const auto& Fog = Instance.HeightFog;
    const ColorRgba Tint = InspectorPrimitives::EncodeLinearRgbToSrgb8(Fog.HeightColour);
    uint64_t Key = 0x4F061167ull;
    Key = InspectorPrimitives::MixRevisionFloat(Key, Fog.SunScatterIntensity);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Fog.Density);
    Key = InspectorPrimitives::MixRevisionU64(Key, (static_cast<uint64_t>(Tint.Red) << 16u) | (static_cast<uint64_t>(Tint.Green) << 8u) | Tint.Blue);

    const float Scatter = std::max(0.0f, Fog.SunScatterIntensity);
    const float Haze    = std::clamp(Fog.Density / 0.05f, 0.15f, 1.0f);
    const float Glow    = std::clamp(Scatter / 2.0f, 0.0f, 1.0f);

    auto MixCol = [](float A, float B, float T) noexcept -> float { return A + (B - A) * T; };
    const float SkyR = MixCol(38.0f, static_cast<float>(Tint.Red),   0.55f * Haze);
    const float SkyG = MixCol(48.0f, static_cast<float>(Tint.Green), 0.55f * Haze);
    const float SkyB = MixCol(62.0f, static_cast<float>(Tint.Blue),  0.55f * Haze);
    const float LowR = MixCol(70.0f, static_cast<float>(Tint.Red),   0.85f * Haze);
    const float LowG = MixCol(80.0f, static_cast<float>(Tint.Green), 0.85f * Haze);
    const float LowB = MixCol(92.0f, static_cast<float>(Tint.Blue),  0.85f * Haze);
    const float HilR = MixCol(18.0f, static_cast<float>(Tint.Red),   0.30f * Haze);
    const float HilG = MixCol(20.0f, static_cast<float>(Tint.Green), 0.30f * Haze);
    const float HilB = MixCol(24.0f, static_cast<float>(Tint.Blue),  0.30f * Haze);
    const float MidR = MixCol(255.0f, static_cast<float>(Tint.Red),   0.40f);
    const float MidG = MixCol(236.0f, static_cast<float>(Tint.Green), 0.40f);
    const float MidB = MixCol(200.0f, static_cast<float>(Tint.Blue),  0.40f);

    const uint32_t W = 292u, H = 192u;
    auto RasterPanel = [&](bool TowardsSun, std::vector<uint8_t>& Pixels)
    {
        const float GlowRad   = 18.0f + 46.0f * Glow;
        const float DiscAlpha = std::clamp(1.0f - 0.6f * Haze, 0.0f, 1.0f);

        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            const float V      = (static_cast<float>(Y) + 0.5f) / static_cast<float>(H);
            const float LocalY = V * 96.0f;
            const float BgR    = MixCol(SkyR, LowR, V);
            const float BgG    = MixCol(SkyG, LowG, V);
            const float BgB    = MixCol(SkyB, LowB, V);

            for (uint32_t X = 0u; X < W; ++X)
            {
                const float LocalX = (static_cast<float>(X) + 0.5f) / static_cast<float>(W) * 146.0f;
                float R = BgR, G = BgG, B = BgB;

                if (TowardsSun)
                {
                    const float Dist = std::hypot(LocalX - 73.0f, LocalY - 58.0f);
                    const float U    = Dist / std::max(1.0f, GlowRad);
                    if (U < 1.0f)
                    {
                        float GR, GG, GB, GA;
                        if (U <= 0.4f)
                        {
                            const float T = U / 0.4f;
                            GR = MixCol(255.0f, MidR, T);
                            GG = MixCol(246.0f, MidG, T);
                            GB = MixCol(220.0f, MidB, T);
                            GA = MixCol(0.15f + 0.85f * Glow, 0.45f * Glow, T);
                        }
                        else
                        {
                            const float T = (U - 0.4f) / 0.6f;
                            GR = MixCol(MidR, 255.0f, T);
                            GG = MixCol(MidG, 255.0f, T);
                            GB = MixCol(MidB, 255.0f, T);
                            GA = MixCol(0.45f * Glow, 0.0f, T);
                        }
                        R = R * (1.0f - GA) + GR * GA;
                        G = G * (1.0f - GA) + GG * GA;
                        B = B * (1.0f - GA) + GB * GA;
                    }
                    const float Edge = std::clamp(5.2f - Dist, 0.0f, 1.0f) * DiscAlpha;
                    if (Edge > 0.0f)
                    {
                        R = R * (1.0f - Edge) + 255.0f * Edge;
                        G = G * (1.0f - Edge) + 251.0f * Edge;
                        B = B * (1.0f - Edge) + 239.0f * Edge;
                    }
                }

                const float HillEdge = SampleLightStudyHillY(LocalX);
                const float HillCov  = std::clamp((LocalY - HillEdge) * 1.6f + 0.5f, 0.0f, 1.0f);
                if (HillCov > 0.0f)
                {
                    R = R * (1.0f - HillCov) + HilR * HillCov;
                    G = G * (1.0f - HillCov) + HilG * HillCov;
                    B = B * (1.0f - HillCov) + HilB * HillCov;
                }

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampChannel8(R);
                Pixels[Off + 1u] = ClampChannel8(G);
                Pixels[Off + 2u] = ClampChannel8(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    };

    InspectorGpuBakeSpec SunSpec { InspectorGpuBakeMode::FogLayer, 2u, { Fog.Density, Fog.FalloffHeightMeters * 0.0025f, Fog.SunScatterIntensity, 0.0f } };
    TowardsSunPreview.EnsureUpdatedGpu(Key ^ 0x1111ull, W, H, SunSpec, [&](std::vector<uint8_t>& Px) { RasterPanel(true, Px); });
    SunSpec.Flags = 3u;
    AwayFromSunPreview.EnsureUpdatedGpu(Key ^ 0x2222ull, W, H, SunSpec, [&](std::vector<uint8_t>& Px) { RasterPanel(false, Px); });
}

float HeightFogInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, HeightFogInstanceData& Instance,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 3u> Pages = {{ "Overview", "Density", "Light" }};
    const float PageTopY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, PageTopY, InnerWidth, 3u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIndex, float PageLeftX, const PaneInputReading& PageInput) -> float
    {
        auto& Fog = Instance.HeightFog;
        const float PadX  = 24.0f;
        const float BodyX = PageLeftX + PadX;
        const float BodyW = std::max(100.0f, InnerWidth - PadX * 2.0f);
        const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };
        float CursorY = PageTopY;

        const float GroundSigma = ComputeSigmaAtAltitude(Fog.Density, Fog.FalloffHeightMeters, 0.0f);
        const float FalloffM    = std::max(10.0f, Fog.FalloffHeightMeters);
        const float GroundVisM  = ComputeVisibilityMeters(GroundSigma);

        if (PageIndex == 0u)
        {
            // ========================================================================================================
            // TAB 1: OVERVIEW — .mp-duo + .fg-vis + .mp-rail + .inspector-inline-controls + Quick + Tags + Notes
            // ========================================================================================================
            const float RefDensity = std::max(0.0f, Fog.Density);
            const float SightM     = ComputeExpSqSightRange(RefDensity);
            const int   Contrast50 = static_cast<int>(std::lround(ComputeExpSqTransmission(RefDensity, 50.0f) * 100.0f));
            const WmoCharacterInfo Wmo = ClassifyWmoFog(SightM);

            // 1. .mp-duo: "Contrast at 50 m" | "WMO character"
            const float DuoGap = 10.0f;
            const float DuoW   = (InnerWidth - DuoGap) * 0.5f;
            const float DuoH   = 84.0f;
            {
                const Rectangle2D LeftCard { PageLeftX, CursorY, DuoW, DuoH };
                Surface.FillRectangle(LeftCard, ColorRgba{ 26u, 27u, 28u, 255u }, 16.0f);
                Surface.StrokeRectangle(LeftCard, ColorRgba{ 255u, 255u, 255u, 14u }, 16.0f, 1.0f);
                DrawEyeBadge(Surface, { LeftCard.X + 12.0f, LeftCard.Y + 12.0f, 19.0f, 19.0f });
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftCard.X + 12.0f, LeftCard.Bottom() - 33.0f }, 10.0f, ColorRgba{ 138u, 142u, 146u, 255u }, "Contrast");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftCard.X + 12.0f, LeftCard.Bottom() - 20.5f }, 10.0f, ColorRgba{ 138u, 142u, 146u, 255u }, "at 50 m");

                char C50Buf[12]{};
                std::snprintf(C50Buf, sizeof(C50Buf), "%d", Contrast50);
                const float PctW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, "%");
                const float ValW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 23.0f, C50Buf);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { LeftCard.Right() - 12.0f - PctW - 2.0f - ValW, LeftCard.Bottom() - 33.0f }, 23.0f, ColorRgba{ 242u, 244u, 242u, 255u }, C50Buf);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftCard.Right() - 12.0f - PctW, LeftCard.Bottom() - 20.5f }, 10.5f, ColorRgba{ 138u, 142u, 146u, 255u }, "%");

                const Rectangle2D RightCard { LeftCard.Right() + DuoGap, CursorY, DuoW, DuoH };
                Surface.FillRectangle(RightCard, ColorRgba{ 26u, 27u, 28u, 255u }, 16.0f);
                Surface.StrokeRectangle(RightCard, ColorRgba{ 255u, 255u, 255u, 14u }, 16.0f, 1.0f);
                DrawFogBadge(Surface, { RightCard.X + 12.0f, RightCard.Y + 12.0f, 19.0f, 19.0f });
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RightCard.X + 12.0f, RightCard.Bottom() - 33.0f }, 10.0f, ColorRgba{ 138u, 142u, 146u, 255u }, "WMO");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RightCard.X + 12.0f, RightCard.Bottom() - 20.5f }, 10.0f, ColorRgba{ 138u, 142u, 146u, 255u }, "character");

                // Right-aligned WMO classification ("Thick" above "fog", scaled cleanly if "Moderate")
                const float PrimaryFont = (std::string_view(Wmo.Primary).size() > 6u) ? 17.5f : 22.0f;
                const float PW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, PrimaryFont, Wmo.Primary);
                if (Wmo.Secondary[0] != '\0')
                {
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Light, { RightCard.Right() - 11.0f - PW, RightCard.Y + 26.0f }, PrimaryFont,
                        ColorRgba{ 242u, 244u, 242u, 255u }, Wmo.Primary);
                    const float SW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.2f, Wmo.Secondary);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { RightCard.Right() - 11.0f - SW, RightCard.Bottom() - 20.5f }, 10.2f,
                        ColorRgba{ 138u, 142u, 146u, 255u }, Wmo.Secondary);
                }
                else
                {
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Light, { RightCard.Right() - 11.0f - PW, RightCard.Bottom() - 33.0f }, PrimaryFont,
                        ColorRgba{ 242u, 244u, 242u, 255u }, Wmo.Primary);
                }
            }
            CursorY += DuoH + 10.0f;

            // 2. .fg-vis: Visibility (CONTRAST TRANSMISSION · 0–400 M)
            const float ChartH  = TallVis ? 168.0f : 112.0f;
            const float VisCardH = 128.0f + ChartH + 14.0f;
            const Rectangle2D VC { PageLeftX, CursorY, InnerWidth, VisCardH };
            Surface.FillRectangle(VC, ColorRgba{ 26u, 27u, 28u, 255u }, InspectorMetrics::SectionRadius);
            Surface.StrokeRectangle(VC, InspectorMetrics::SectionBorder, InspectorMetrics::SectionRadius, 1.0f);

            const float VPad = 14.0f;
            const float VX   = PageLeftX + VPad;
            const float VW   = InnerWidth - VPad * 2.0f;

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { VX, VC.Y + 12.0f }, 17.5f, ColorRgba{ 234u, 235u, 233u, 255u }, "Visibility");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { VX, VC.Y + 33.0f }, 9.2f, InspectorMetrics::DimInk, "CONTRAST TRANSMISSION \xC2\xB7 0-400 M");

            const Rectangle2D ExpandBtn { VX + VW - 18.0f, VC.Y + 13.0f, 18.0f, 18.0f };
            InspectorPrimitives::RegisterInteractiveRect(ExpandBtn);
            {
                const Point2D Ec = ExpandBtn.Center();
                Surface.StrokeLine({ Ec.X - 3.5f, Ec.Y + 3.5f }, { Ec.X + 3.5f, Ec.Y - 3.5f }, ColorRgba{ 136u, 136u, 136u, 255u }, 1.2f);
                Surface.StrokeLine({ Ec.X - 1.0f, Ec.Y - 3.5f }, { Ec.X + 3.5f, Ec.Y - 3.5f }, ColorRgba{ 136u, 136u, 136u, 255u }, 1.2f);
                Surface.StrokeLine({ Ec.X + 3.5f, Ec.Y - 3.5f }, { Ec.X + 3.5f, Ec.Y + 1.0f }, ColorRgba{ 136u, 136u, 136u, 255u }, 1.2f);
            }
            if (ExpandBtn.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
            {
                TallVis    = !TallVis;
                OutMutated = true;
            }

            char SightNum[24]{};
            const char* SightUnit = "m";
            if (SightM >= 1000.0f)
            {
                std::snprintf(SightNum, sizeof(SightNum), "%.2f", SightM * 0.001f);
                SightUnit = "km";
            }
            else
            {
                std::snprintf(SightNum, sizeof(SightNum), "%.1f", SightM);
            }
            (void)InspectorPrimitives::ConstructMetricReadout(Surface, VX, VC.Y + 44.0f, SightNum, SightUnit, nullptr, 46.0f);

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { VX, VC.Y + 99.0f }, 9.4f, InspectorMetrics::DimInk, "SIGHT RANGE");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { VX + 72.0f, VC.Y + 98.0f }, 11.4f, InspectorMetrics::MutedInk, "2% contrast threshold");

            const Rectangle2D Plot { VX, VC.Y + 120.0f, VW, ChartH };
            InspectorPrimitives::RegisterInteractiveRect(Plot);
            const float LPad = 4.0f, RPad = 30.0f, TPad = 8.0f, BPad = 18.0f;
            auto PX = [&](float DistM) noexcept -> float { return Plot.X + LPad + (DistM / 400.0f) * (Plot.Width - LPad - RPad); };
            auto PY = [&](float Trans) noexcept -> float { return Plot.Y + TPad + (1.0f - std::clamp(Trans, 0.0f, 1.0f)) * (Plot.Height - TPad - BPad); };

            if (PageInput.PrimaryPointer.Enabled && PageInput.PrimaryPointer.Pressed && Plot.Contains(Cursor) && ActiveDragId == 0u)
            {
                ActiveDragId = 6100u;
            }
            if (ActiveDragId == 6100u)
            {
                if (PageInput.PrimaryPointer.Down)
                {
                    const float Frac = std::clamp((Cursor.X - (Plot.X + LPad)) / std::max(1.0f, Plot.Width - LPad - RPad), 0.0f, 1.0f);
                    const float NextD = std::round(Frac * 0.06f * 10000.0f) * 0.0001f;
                    if (std::fabs(NextD - Fog.Density) > 1.0e-5f)
                    {
                        Fog.Density = NextD;
                        OutMutated  = true;
                    }
                }
                else
                {
                    ActiveDragId = 0u;
                }
            }

            // Grid lines (2%, 25%, 50%, 75%, 100%)
            for (float TVal : { 0.02f, 0.25f, 0.50f, 0.75f, 1.00f })
            {
                const float Y = PY(TVal);
                const bool IsTwoPct = (TVal < 0.05f);
                ConstructDashedLine(
                    Surface, { PX(0.0f), Y }, { PX(400.0f), Y },
                    IsTwoPct ? ColorRgba{ 239u, 68u, 68u, 115u } : ColorRgba{ 255u, 255u, 255u, 18u },
                    IsTwoPct ? 3.0f : 2.0f, IsTwoPct ? 3.0f : 5.0f, 1.0f);
                char PctLbl[12]{};
                std::snprintf(PctLbl, sizeof(PctLbl), "%d%%", static_cast<int>(std::lround(TVal * 100.0f)));
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { PX(400.0f) + 5.0f, Y - 4.0f }, 8.5f, InspectorMetrics::DimInk, PctLbl);
            }

            // Filled area + curve
            const ColorRgba FogCol = InspectorPrimitives::EncodeLinearRgbToSrgb8(Fog.HeightColour);
            constexpr std::size_t Steps = 100u;
            std::array<Point2D, Steps + 1u> Curve{};
            const float FloorY = PY(0.0f);
            for (std::size_t I = 0u; I <= Steps; ++I)
            {
                const float D = static_cast<float>(I) * (400.0f / static_cast<float>(Steps));
                Curve[I] = { PX(D), PY(ComputeExpSqTransmission(Fog.Density, D)) };
            }
            for (std::size_t I = 0u; I < Steps; ++I)
            {
                const float AvgT = 0.5f * ((FloorY - Curve[I].Y) + (FloorY - Curve[I + 1u].Y)) / std::max(1.0f, FloorY - PY(1.0f));
                const uint8_t A  = static_cast<uint8_t>(std::clamp((0.04f + AvgT * 0.30f) * 255.0f, 4.0f, 96.0f));
                const std::array<Point2D, 4u> Quad = {{
                    Curve[I], Curve[I + 1u], { Curve[I + 1u].X, FloorY }, { Curve[I].X, FloorY }
                }};
                Surface.FillPolygon(Quad, FogCol.WithAlpha(A));
            }
            Surface.StrokePolyline(Curve, ColorRgba{ 240u, 242u, 244u, 232u }, 1.5f, false);

            // X-axis ticks (0, 100, 200 m, 300, 400) + white 2% threshold dot
            for (int TickIdx = 0; TickIdx < 5; ++TickIdx)
            {
                const float D = static_cast<float>(TickIdx * 100);
                char XLbl[16]{};
                if (TickIdx == 2) std::snprintf(XLbl, sizeof(XLbl), "200 m");
                else              std::snprintf(XLbl, sizeof(XLbl), "%d", TickIdx * 100);
                const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.5f, XLbl);
                float TX = PX(D) - LW * 0.5f;
                if (TickIdx == 0) TX = PX(D);
                else if (TickIdx == 4) TX = PX(D) - LW;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TX, Plot.Bottom() - 10.5f }, 8.5f, InspectorMetrics::DimInk, XLbl);
            }
            Surface.FillCircle({ PX(std::clamp(SightM, 0.0f, 400.0f)), PY(0.02f) }, 3.1f, ColorRgba{ 255u, 255u, 255u, 255u });

            CursorY = VC.Bottom() + 12.0f;

            // 3. .mp-rail (DENSITY, SIGHT, CEILING, SCATTER) + Reference study caption
            {
                char DenRail[16]{}, SightRail[16]{}, CeilRail[16]{}, ScatRail[16]{};
                std::snprintf(DenRail,   sizeof(DenRail),   "%.3f", Fog.Density);
                if (SightM >= 1000.0f) std::snprintf(SightRail, sizeof(SightRail), "%.1f km", SightM * 0.001f);
                else                   std::snprintf(SightRail, sizeof(SightRail), "%.0f m", std::round(SightM));
                std::snprintf(CeilRail,  sizeof(CeilRail),  "%.0f m", std::round(FalloffM));
                std::snprintf(ScatRail,  sizeof(ScatRail),  "%.2f", Fog.SunScatterIntensity);

                const std::array<std::pair<const char*, const char*>, 4u> Rail = {{
                    { DenRail,   "DENSITY" },
                    { SightRail, "SIGHT"   },
                    { CeilRail,  "CEILING" },
                    { ScatRail,  "SCATTER" },
                }};
                const float PillGap = 6.0f;
                const float PillW   = (InnerWidth - PillGap * 3.0f) * 0.25f;
                for (std::size_t RI = 0u; RI < 4u; ++RI)
                {
                    const Rectangle2D Pill { PageLeftX + static_cast<float>(RI) * (PillW + PillGap), CursorY, PillW, 46.0f };
                    Surface.FillRectangle(Pill, ColorRgba{ 22u, 23u, 25u, 255u }, 20.0f);
                    Surface.StrokeRectangle(Pill, ColorRgba{ 255u, 255u, 255u, 15u }, 20.0f, 1.0f);
                    WorkspaceAppearance::ConstructTruncatedText(
                        Surface, FontWeightClass::Medium, { Pill.X + 9.0f, Pill.Y + 7.0f }, Pill.Width - 14.0f, 12.8f,
                        ColorRgba{ 238u, 240u, 242u, 255u }, Rail[RI].first);
                    WorkspaceAppearance::ConstructTruncatedText(
                        Surface, FontWeightClass::Regular, { Pill.X + 9.0f, Pill.Y + 25.5f }, Pill.Width - 14.0f, 8.2f,
                        ColorRgba{ 122u, 124u, 128u, 255u }, Rail[RI].second);
                }
                CursorY += 54.0f;

                CursorY = InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, PageLeftX + 2.0f, CursorY, InnerWidth - 4.0f, 9.8f, 14.2f,
                    ColorRgba{ 133u, 137u, 133u, 255u },
                    "Reference study \xC2\xB7 source visibility uses exponential-squared fog; the scene uses a different extinction model.");
                CursorY += 14.0f;
            }

            // 4. .inspector-inline-controls: uncarded inline Density + Falloff Height sliders (14px inset)
            {
                const float InlineX = PageLeftX + 14.0f;
                const float InlineW = InnerWidth - 28.0f;
                CursorY = InspectorPrimitives::ConstructScalarFieldRow(Surface, InlineX, CursorY, InlineW, 6101u, "Density",        "1/m", "%.4g",  0.0f,    0.2f, Fog.Density,             ActiveDragId, PageInput, OutMutated);
                CursorY = InspectorPrimitives::ConstructScalarFieldRow(Surface, InlineX, CursorY, InlineW, 6102u, "Falloff Height", "m",   "%.0f", 10.0f, 3000.0f, Fog.FalloffHeightMeters, ActiveDragId, PageInput, OutMutated);
                CursorY += 6.0f;
            }

            // 5. .world-quick-presence: Enabled
            const std::array<InspectorQuickSwitchSpec, 1u> Quick = {{
                { "Enabled", InspectorSwitchSymbol::Fog, Entry.VisibilityEnabled, false },
            }};
            int32_t Clicked = -1;
            CursorY = InspectorPrimitives::ConstructWorldPresenceQuickControls(Surface, PageLeftX, CursorY, InnerWidth, Quick, PageInput, Clicked);
            if (Clicked == 0)
            {
                Entry.VisibilityEnabled = !Entry.VisibilityEnabled;
                Fog.Enabled             = Entry.VisibilityEnabled;
                OutMutated              = true;
            }

            // 6. Interactive Tags + Notes
            CursorY = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, CursorY, InnerWidth, Instance.Tags, PageInput, OutMutated);
            CursorY = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, CursorY, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
        }
        else if (PageIndex == 1u)
        {
            // ========================================================================================================
            // TAB 2: DENSITY — Density by altitude (HeightFogVisual.jsx + 3 readouts)
            // ========================================================================================================
            const Rectangle2D S { PageLeftX, CursorY, InnerWidth, 599.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, S, "Density by altitude");

            const float StatusY = S.Y + 69.0f;
            const ColorRgba DotCol = Entry.VisibilityEnabled ? ColorRgba{ 81u, 212u, 135u, 255u } : ColorRgba{ 211u, 113u, 113u, 255u };
            Surface.FillCircle({ BodyX + 3.0f, StatusY + 4.5f }, 3.0f, DotCol);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { BodyX + 13.0f, StatusY }, 9.0f, ColorRgba{ 143u, 150u, 145u, 255u },
                Entry.VisibilityEnabled ? "LIVE DENSITY PROFILE" : "AUTHORED PREVIEW");

            char FallRight[32]{};
            std::snprintf(FallRight, sizeof(FallRight), "%.0f m falloff", FalloffM);
            const float FRW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 9.5f, FallRight);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Medium, { BodyX + BodyW - FRW, StatusY }, 9.5f, ColorRgba{ 201u, 204u, 199u, 255u }, FallRight);

            char DenBuf[24]{};
            std::snprintf(DenBuf, sizeof(DenBuf), "%.4f", Fog.Density);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { BodyX, S.Y + 92.0f }, 35.0f, ColorRgba{ 226u, 228u, 223u, 255u }, DenBuf);
            const float DW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 35.0f, DenBuf);
            ConstructSuperscriptMinusOne(Surface, { BodyX + DW + 8.0f, S.Y + 110.0f }, 11.0f, ColorRgba{ 119u, 125u, 120u, 255u }, "m", " datum density");

            const Rectangle2D Plot { BodyX, S.Y + 141.0f, BodyW, 220.0f };
            InspectorPrimitives::RegisterInteractiveRect(Plot);
            Surface.FillRectangle(Plot, ColorRgba{ 25u, 25u, 25u, 255u }, 12.0f);
            Surface.StrokeRectangle(Plot, ColorRgba{ 255u, 255u, 255u, 11u }, 12.0f, 1.0f);

            const float SX = Plot.Width  / 300.0f;
            const float SY = Plot.Height / 210.0f;
            auto ToP = [&](float Vx, float Vy) noexcept -> Point2D { return { Plot.X + Vx * SX, Plot.Y + Vy * SY }; };
            auto AltToVx = [](float Alt) noexcept -> float { return 34.0f + (Alt / 3000.0f) * (286.0f - 34.0f); };
            auto DenToVy = [](float Den) noexcept -> float { return 174.0f - (std::clamp(Den, 0.0f, 0.2f) / 0.2f) * (174.0f - 20.0f); };

            if (Plot.Contains(Cursor) && PageInput.PrimaryPointer.Pressed && ActiveDragId == 0u) ActiveDragId = 6120u;
            if (ActiveDragId == 6120u && PageInput.PrimaryPointer.Down)
            {
                const float Vx = std::clamp((Cursor.X - Plot.X) / SX, 34.0f, 286.0f);
                const float Vy = std::clamp((Cursor.Y - Plot.Y) / SY, 20.0f, 174.0f);
                const float NextFalloff = std::round(10.0f + ((Vx - 34.0f) / (286.0f - 34.0f)) * 2990.0f);
                const float NextDensity = ((174.0f - Vy) / (174.0f - 20.0f)) * 0.2f;
                if (std::fabs(NextFalloff - Fog.FalloffHeightMeters) > 0.5f || std::fabs(NextDensity - Fog.Density) > 1.0e-4f)
                {
                    Fog.FalloffHeightMeters = NextFalloff;
                    Fog.Density             = NextDensity;
                    OutMutated              = true;
                }
            }
            else if (ActiveDragId == 6120u && !PageInput.PrimaryPointer.Down)
            {
                ActiveDragId = 0u;
            }

            static constexpr std::array<float, 5u> YVals = {{ 0.0f, 0.05f, 0.10f, 0.15f, 0.20f }};
            for (float Yv : YVals)
            {
                const float Vy = DenToVy(Yv);
                if (Yv > 0.0f) ConstructDashedLine(Surface, ToP(34.0f, Vy), ToP(286.0f, Vy), ColorRgba{ 255u, 255u, 255u, 18u }, 1.5f, 3.7f, 1.0f);
                else           Surface.StrokeLine(ToP(34.0f, Vy), ToP(286.0f, Vy), ColorRgba{ 255u, 255u, 255u, 24u }, 1.0f);

                char YLbl[12]{};
                if (Yv > 0.0f) std::snprintf(YLbl, sizeof(YLbl), "%.2f", Yv);
                else           std::snprintf(YLbl, sizeof(YLbl), "0");
                const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.5f, YLbl);
                const Point2D LP = ToP(28.0f, Vy);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LP.X - LW, LP.Y - 4.0f }, 7.5f, ColorRgba{ 150u, 157u, 153u, 255u }, YLbl);
            }

            static constexpr std::array<float, 4u> XVals = {{ 0.0f, 1000.0f, 2000.0f, 3000.0f }};
            for (float Xv : XVals)
            {
                const float Vx = AltToVx(Xv);
                Surface.StrokeLine(ToP(Vx, 20.0f), ToP(Vx, 174.0f), ColorRgba{ 255u, 255u, 255u, 11u }, 1.0f);
                char XLbl[12]{};
                if (Xv > 0.0f) std::snprintf(XLbl, sizeof(XLbl), "%.0f km", Xv / 1000.0f);
                else           std::snprintf(XLbl, sizeof(XLbl), "0 m");
                const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.5f, XLbl);
                const Point2D LP = ToP(Vx, 186.0f);
                float TX = LP.X - LW * 0.5f;
                if (Xv <= 0.0f)         TX = LP.X;
                else if (Xv >= 3000.0f) TX = LP.X - LW;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TX, LP.Y }, 7.5f, ColorRgba{ 150u, 157u, 153u, 255u }, XLbl);
            }

            const ColorRgba CurveCol = InspectorPrimitives::EncodeLinearRgbToSrgb8(Fog.HeightColour);
            std::array<Point2D, 61u> CurvePts{};
            const float BasePxY = ToP(34.0f, 174.0f).Y;
            for (std::size_t Idx = 0u; Idx < 61u; ++Idx)
            {
                const float Alt = static_cast<float>(Idx) * 50.0f;
                CurvePts[Idx] = ToP(AltToVx(Alt), DenToVy(ComputeSigmaAtAltitude(Fog.Density, FalloffM, Alt)));
            }
            const uint8_t FillA = Entry.VisibilityEnabled ? 72u : 46u;
            for (std::size_t Idx = 0u; Idx + 1u < 61u; ++Idx)
            {
                const std::array<Point2D, 4u> Quad = {{
                    CurvePts[Idx],
                    CurvePts[Idx + 1u],
                    { CurvePts[Idx + 1u].X, BasePxY },
                    { CurvePts[Idx].X,      BasePxY },
                }};
                Surface.FillPolygon(Quad, CurveCol.WithAlpha(FillA));
            }
            Surface.StrokePolyline(CurvePts, CurveCol, 1.5f, false);

            const float MarkVx = AltToVx(FalloffM);
            const float MarkVy = DenToVy(ComputeSigmaAtAltitude(Fog.Density, FalloffM, FalloffM));
            ConstructDashedLine(Surface, ToP(MarkVx, 20.0f), ToP(MarkVx, 174.0f), ColorRgba{ 255u, 255u, 255u, 107u }, 3.2f, 3.2f, 1.0f);
            const Point2D DotP = ToP(MarkVx, MarkVy);
            Surface.FillCircle(DotP, 4.4f, ColorRgba{ 17u, 19u, 21u, 255u });
            Surface.FillCircle(DotP, 3.2f, CurveCol);

            char MarkTxt[32]{};
            std::snprintf(MarkTxt, sizeof(MarkTxt), "37%% \xC2\xB7 %.0f m", FalloffM);
            const float MTW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.5f, MarkTxt);
            const Point2D MTP = ToP(std::min(282.0f, MarkVx + 8.0f), std::max(14.0f, MarkVy - 14.0f));
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular,
                { (MarkVx > 230.0f) ? (DotP.X - MTW - 6.0f) : MTP.X, MTP.Y },
                7.5f, ColorRgba{ 150u, 157u, 153u, 255u }, MarkTxt);

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, ToP(34.0f, 199.0f), 7.2f, ColorRgba{ 150u, 157u, 153u, 255u }, "DRAG POINT \xC2\xB7 DENSITY / FALLOFF");

            const float SubY = Plot.Bottom() + 12.0f;
            const float SubGap = 12.0f;
            const float SubW = (BodyW - SubGap) * 0.5f;
            const float SubH = 51.0f;
            const Rectangle2D BoxL { BodyX, SubY, SubW, SubH };
            const Rectangle2D BoxR { BodyX + SubW + SubGap, SubY, SubW, SubH };
            Surface.FillRectangle(BoxL, ColorRgba{ 24u, 25u, 24u, 255u }, 10.0f);
            Surface.FillRectangle(BoxR, ColorRgba{ 24u, 25u, 24u, 255u }, 10.0f);

            char At1Buf[24]{}, At2Buf[24]{};
            std::snprintf(At1Buf, sizeof(At1Buf), "%.4f m", ComputeSigmaAtAltitude(Fog.Density, FalloffM, FalloffM));
            std::snprintf(At2Buf, sizeof(At2Buf), "%.4f m", ComputeSigmaAtAltitude(Fog.Density, FalloffM, FalloffM * 2.0f));
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BoxL.X + 11.0f, BoxL.Y + 10.0f },  8.5f, ColorRgba{ 120u, 126u, 121u, 255u }, "AT FALLOFF HEIGHT");
            ConstructSuperscriptMinusOne(Surface, { BoxL.X + 11.0f, BoxL.Y + 26.5f }, 14.5f, ColorRgba{ 215u, 218u, 213u, 255u }, At1Buf);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BoxR.X + 11.0f, BoxR.Y + 10.0f },  8.5f, ColorRgba{ 120u, 126u, 121u, 255u }, "AT 2\xC3\x97 FALLOFF");
            ConstructSuperscriptMinusOne(Surface, { BoxR.X + 11.0f, BoxR.Y + 26.5f }, 14.5f, ColorRgba{ 215u, 218u, 213u, 255u }, At2Buf);

            float PY = BoxL.Bottom() + 14.0f;
            PY = InspectorPrimitives::ConstructWrappedParagraph(
                Surface, BodyX, PY, BodyW, 10.2f, 14.5f, ColorRgba{ 119u, 125u, 120u, 255u },
                "Drag the profile point to author the same Density and Falloff Height values used by Medium, Visibility and Beam Chamber.");

            float RY = PY + 12.0f;
            char Vis0[24]{}, VisF[24]{}, FallLbl[40]{}, UpBuf[32]{};
            FormatDistanceText(GroundVisM, Vis0, sizeof(Vis0));
            FormatDistanceText(ComputeVisibilityMeters(ComputeSigmaAtAltitude(Fog.Density, FalloffM, FalloffM)), VisF, sizeof(VisF));
            char FallTitleDist[24]{};
            FormatDistanceText(FalloffM, FallTitleDist, sizeof(FallTitleDist));
            std::snprintf(FallLbl, sizeof(FallLbl), "Visibility at %s", FallTitleDist);
            const float ZenithPct = std::exp(-Fog.Density * FalloffM) * 100.0f;
            std::snprintf(UpBuf, sizeof(UpBuf), "%.2g %% of the light", ZenithPct);

            auto ConstructReadoutRow = [&](const char* Lbl, const char* Val)
            {
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, RY }, 12.2f, ColorRgba{ 153u, 153u, 153u, 255u }, Lbl);
                const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 12.2f, Val);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - VW, RY }, 12.2f, ColorRgba{ 193u, 193u, 193u, 255u }, Val);
                RY += 28.5f;
            };
            ConstructReadoutRow("Visibility at 0 m", Vis0);
            ConstructReadoutRow(FallLbl, VisF);
            ConstructReadoutRow("Looking straight up", UpBuf);

            CursorY = S.Bottom() + InspectorMetrics::SectionGap;
        }
        else
        {
            // ========================================================================================================
            // TAB 3: LIGHT — Light in the fog (FogLightStudy + Sun Scatter + Colour)
            // ========================================================================================================
            UpdateLightStudySurfaces(Instance);

            const Rectangle2D S { PageLeftX, CursorY, InnerWidth, 391.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, S, "Light in the fog");

            char ScatNum[16]{};
            std::snprintf(ScatNum, sizeof(ScatNum), "%.2f", Fog.SunScatterIntensity);
            (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, S.Y + 65.0f, ScatNum, "\xC3\x97", nullptr, 35.0f);

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, S.Y + 117.0f }, 12.2f, InspectorMetrics::MutedInk, "Forward glow around the sun");

            const Rectangle2D StudyBox { BodyX, S.Y + 147.0f, BodyW, 82.9f };
            const float SX = StudyBox.Width  / 300.0f;
            const float SY = StudyBox.Height / 112.0f;

            const Rectangle2D LeftPanel  { StudyBox.X + 0.0f   * SX, StudyBox.Y, 146.0f * SX, 96.0f * SY };
            const Rectangle2D RightPanel { StudyBox.X + 154.0f * SX, StudyBox.Y, 146.0f * SX, 96.0f * SY };
            const float PanelR = 12.0f * SX;

            TowardsSunPreview.Present(Surface, LeftPanel, PanelR);
            AwayFromSunPreview.Present(Surface, RightPanel, PanelR);

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftPanel.X  + 8.0f * SX, LeftPanel.Y  + 6.0f * SY }, 7.0f, ColorRgba{ 244u, 246u, 248u, 240u }, "TOWARDS THE SUN");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RightPanel.X + 8.0f * SX, RightPanel.Y + 6.0f * SY }, 7.0f, ColorRgba{ 244u, 246u, 248u, 240u }, "AWAY FROM THE SUN");

            char GlowCap[32]{};
            std::snprintf(GlowCap, sizeof(GlowCap), "forward glow %.2f \xC3\x97", Fog.SunScatterIntensity);
            const float CapY = StudyBox.Y + 101.0f * SY;
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { StudyBox.X, CapY }, 7.4f, InspectorMetrics::MutedInk, GlowCap);
            const char* RightCap = "tinted by the fog colour";
            const float RCW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.4f, RightCap);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { StudyBox.Right() - RCW, CapY }, 7.4f, InspectorMetrics::MutedInk, RightCap);

            float FY = S.Y + 253.9f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6104u, "Sun Scatter", "x", "%.2g", 0.0f, 2.0f, Fog.SunScatterIntensity, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructColourFieldRow(Surface, BodyX, FY - 3.0f, BodyW, 6110u, "Colour", Fog.HeightColour, ActiveDragId, PageInput, OutMutated);

            CursorY = S.Bottom() + InspectorMetrics::SectionGap;
        }

        return CursorY;
    });
}

} // namespace Frontier
