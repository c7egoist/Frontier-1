/*============================================================================================================================================
                                                         STARFIELDINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero Editor parity for Stars (Starfield) Inspector (4 tabs: Overview, Motion, Renderer, Baking + sliding PageCarousel)

#include "Engine/Editor/Inspectors/StarfieldInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Constants/MathConstants.h"
#include "Engine/Mathematics/ScalarMath.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier
{

namespace
{

constexpr uint32_t HeroDragControlId     = 7981u;
constexpr uint32_t PoleDialDragControlId = 7982u;

struct StarBakeOption
{
    uint32_t    WidthPx  = 1024u;
    uint32_t    HeightPx = 512u;
    const char* Label    = "1024 \xC3\x97 512";
    const char* SubLabel = "default";
    const char* SizeDesc = "2.0 MB \xC2\xB7 4 bytes a texel";
    const char* Texels   = "524,288";
};

constexpr std::array<StarBakeOption, 4u> kStarBakeOptions = {{
    {  512u,  256u, "512 \xC3\x97 256",   "512 KB",  "512 KB \xC2\xB7 4 bytes a texel", "131,072"   },
    { 1024u,  512u, "1024 \xC3\x97 512",  "default", "2.0 MB \xC2\xB7 4 bytes a texel", "524,288"   },
    { 2048u, 1024u, "2048 \xC3\x97 1024", "8.0 MB",  "8.0 MB \xC2\xB7 4 bytes a texel", "2,097,152" },
    { 4096u, 2048u, "4096 \xC3\x97 2048", "32 MB",   "32 MB \xC2\xB7 4 bytes a texel",  "8,388,608" },
}};

[[nodiscard]] float StarHash01(uint32_t Index, uint32_t Salt) noexcept
{
    const float X = std::sin(static_cast<float>(Index) * 127.1f + static_cast<float>(Salt) * 311.7f) * 43758.5453f;
    return X - std::floor(X);
}

[[nodiscard]] float ReferenceDensityFromMagnitude(float LimitingMagnitude) noexcept
{
    // Exact ProjectZero baseline: LimitingMagnitude 5.5 -> density 0.55 -> 4,004 stars & 1,682 naked-eye stars
    return std::clamp((LimitingMagnitude - 1.5f) / (4.0f / 0.55f), 0.02f, 1.0f);
}

[[nodiscard]] uint32_t ReferenceStarCount(float Density) noexcept
{
    const float Clamped = std::min(1.0f, std::max(0.02f, Density * 1.4f));
    return static_cast<uint32_t>(std::lround(5200.0f * Clamped));
}

[[nodiscard]] float ReferenceLimitingMagnitude(float Density, float Brightness) noexcept
{
    const float Count = static_cast<float>(std::max(1u, ReferenceStarCount(Density)));
    return 2.6f + (std::log(Count) / std::log(2.512f)) * 0.42f + std::log2(std::max(0.05f, Brightness)) * 0.35f;
}

[[nodiscard]] const char* ClassifySkyQuality(float RefLimitMag) noexcept
{
    if (RefLimitMag < 4.0f) return "City sky";
    if (RefLimitMag < 5.0f) return "Suburban sky";
    if (RefLimitMag < 5.8f) return "Rural sky";
    if (RefLimitMag < 6.4f) return "Dark sky";
    return "Desert sky";
}

void FormatCommaInteger(uint32_t Value, char* Buffer, std::size_t Capacity) noexcept
{
    if (Value >= 1000u)
    {
        std::snprintf(Buffer, Capacity, "%u,%03u", Value / 1000u, Value % 1000u);
    }
    else
    {
        std::snprintf(Buffer, Capacity, "%u", Value);
    }
}

void DrawSparkleBadgeGlyph(PixelSpace& Surface, Point2D Center, ColorRgba Ink) noexcept
{
    const auto DrawFourStar = [&](Point2D C, float Arm) noexcept
    {
        const float Waist = Arm * 0.28f;
        const std::array<Point2D, 8u> Pts = {{
            { C.X,         C.Y - Arm   },
            { C.X + Waist, C.Y - Waist },
            { C.X + Arm,   C.Y         },
            { C.X + Waist, C.Y + Waist },
            { C.X,         C.Y + Arm   },
            { C.X - Waist, C.Y + Waist },
            { C.X - Arm,   C.Y         },
            { C.X - Waist, C.Y - Waist },
        }};
        Surface.StrokePolyline(Pts, Ink, 1.2f, true);
    };
    DrawFourStar({ Center.X - 1.2f, Center.Y + 0.8f }, 4.6f);
    Surface.StrokeLine({ Center.X + 3.8f, Center.Y - 4.8f }, { Center.X + 3.8f, Center.Y - 1.6f }, Ink, 1.1f);
    Surface.StrokeLine({ Center.X + 2.2f, Center.Y - 3.2f }, { Center.X + 5.4f, Center.Y - 3.2f }, Ink, 1.1f);
}

void DrawPulseMotionGlyph(PixelSpace& Surface, Point2D Center, ColorRgba Ink) noexcept
{
    const std::array<Point2D, 6u> Wave = {{
        { Center.X - 5.5f, Center.Y        },
        { Center.X - 3.0f, Center.Y        },
        { Center.X - 1.3f, Center.Y - 4.5f },
        { Center.X + 1.2f, Center.Y + 4.5f },
        { Center.X + 2.9f, Center.Y        },
        { Center.X + 5.5f, Center.Y        },
    }};
    Surface.StrokePolyline(Wave, Ink, 1.35f, false);
}

void DrawBakeSparkleFrameIcon(PixelSpace& Surface, Point2D Center, ColorRgba Ink) noexcept
{
    const Rectangle2D Box { Center.X - 6.0f, Center.Y - 4.5f, 11.0f, 10.0f };
    Surface.StrokeRectangle(Box, Ink, 2.5f, 1.3f);
    Surface.FillRectangle({ Box.X + 3.5f, Box.Y + 3.0f, 4.0f, 4.0f }, ColorRgba{ Ink.Red, Ink.Green, Ink.Blue, 85u }, 1.0f);
    // Top-left sparkle
    const Point2D Sp { Center.X - 5.2f, Center.Y - 4.8f };
    Surface.FillRectangle({ Sp.X - 2.0f, Sp.Y - 2.0f, 4.5f, 4.5f }, ColorRgba{ 36u, 36u, 36u, 255u }, 0.0f);
    Surface.StrokeLine({ Sp.X, Sp.Y - 2.6f }, { Sp.X, Sp.Y + 2.6f }, Ink, 1.2f);
    Surface.StrokeLine({ Sp.X - 2.6f, Sp.Y }, { Sp.X + 2.6f, Sp.Y }, Ink, 1.2f);
}

void DrawUploadArrowIcon(PixelSpace& Surface, Point2D Center, ColorRgba Ink) noexcept
{
    Surface.StrokeLine({ Center.X, Center.Y + 4.5f }, { Center.X, Center.Y - 3.5f }, Ink, 1.4f);
    Surface.StrokeLine({ Center.X - 3.0f, Center.Y - 0.8f }, { Center.X, Center.Y - 3.8f }, Ink, 1.4f);
    Surface.StrokeLine({ Center.X + 3.0f, Center.Y - 0.8f }, { Center.X, Center.Y - 3.8f }, Ink, 1.4f);
    Surface.StrokeLine({ Center.X - 3.5f, Center.Y - 5.2f }, { Center.X + 3.5f, Center.Y - 5.2f }, Ink, 1.3f);
}

void DrawTrayDownloadIcon(PixelSpace& Surface, Point2D Center, float ScaleR, ColorRgba Ink) noexcept
{
    Surface.StrokeLine({ Center.X, Center.Y - ScaleR }, { Center.X, Center.Y + ScaleR * 0.35f }, Ink, 1.6f);
    Surface.StrokeLine({ Center.X - ScaleR * 0.55f, Center.Y - ScaleR * 0.15f }, { Center.X, Center.Y + ScaleR * 0.42f }, Ink, 1.6f);
    Surface.StrokeLine({ Center.X + ScaleR * 0.55f, Center.Y - ScaleR * 0.15f }, { Center.X, Center.Y + ScaleR * 0.42f }, Ink, 1.6f);
    Surface.StrokeLine({ Center.X - ScaleR * 0.82f, Center.Y + ScaleR * 0.85f }, { Center.X + ScaleR * 0.82f, Center.Y + ScaleR * 0.85f }, Ink, 1.6f);
}

void DrawRefreshIcon(PixelSpace& Surface, Point2D Center, float R, ColorRgba Ink) noexcept
{
    constexpr int Segs = 18;
    std::array<Point2D, Segs + 1> Arc {};
    for (int I = 0; I <= Segs; ++I)
    {
        const float A = -0.8f + (static_cast<float>(I) / static_cast<float>(Segs)) * 4.8f;
        Arc[static_cast<std::size_t>(I)] = { Center.X + std::cos(A) * R, Center.Y + std::sin(A) * R };
    }
    Surface.StrokePolyline(Arc, Ink, 1.45f, false);
    const Point2D Tip = Arc.front();
    Surface.StrokeLine(Tip, { Tip.X - 3.2f, Tip.Y - 0.8f }, Ink, 1.45f);
    Surface.StrokeLine(Tip, { Tip.X - 0.6f, Tip.Y + 3.0f }, Ink, 1.45f);
}

void DrawRightArrowGlyph(PixelSpace& Surface, Point2D LeftMid, float WidthPx, ColorRgba Ink) noexcept
{
    const Point2D RightMid { LeftMid.X + WidthPx, LeftMid.Y };
    Surface.StrokeLine(LeftMid, RightMid, Ink, 1.2f);
    Surface.StrokeLine({ RightMid.X - 3.0f, RightMid.Y - 2.6f }, RightMid, Ink, 1.2f);
    Surface.StrokeLine({ RightMid.X - 3.0f, RightMid.Y + 2.6f }, RightMid, Ink, 1.2f);
}

void RasterizeProceduralStarSky(
    std::vector<uint8_t>&                         Pixels,
    uint32_t                                      W,
    uint32_t                                      H,
    const GeometricRaster::StarfieldConfiguration& Stars,
    bool                                          EquirectBake)
{
    const float Density = ReferenceDensityFromMagnitude(Stars.LimitingMagnitude);
    const float Lim     = ReferenceLimitingMagnitude(Density, Stars.BrightnessMultiplier);
    const float Shift   = std::fmod(std::fmod(Stars.CelestialRotationDegrees, 360.0f) + 360.0f, 360.0f) / 360.0f;

    // 1. Deep night sky + tilted Milky Way galactic band + dark dust lanes
    const float CosTilt = std::cos(0.34f);
    const float SinTilt = std::sin(0.34f);
    const float HalfW   = static_cast<float>(W) * 0.5f;
    const float HalfH   = static_cast<float>(H) * 0.5f;

    for (uint32_t Y = 0u; Y < H; ++Y)
    {
        for (uint32_t X = 0u; X < W; ++X)
        {
            float R = 4.0f, G = 6.0f, B = 12.0f;
            if (Stars.EnableGalacticBand)
            {
                float BandDist = 0.0f;
                if (EquirectBake)
                {
                    const float U   = static_cast<float>(X) / static_cast<float>(W);
                    const float V   = static_cast<float>(Y) / static_cast<float>(H);
                    const float Gal = 0.5f + 0.28f * std::sin((U + Shift) * Constants::TauFloat - 1.1f);
                    BandDist        = std::fabs(V - Gal) / 0.22f;
                }
                else
                {
                    const float DX = static_cast<float>(X) - HalfW;
                    const float DY = static_cast<float>(Y) - HalfH;
                    const float RY = -DX * SinTilt + DY * CosTilt;
                    BandDist       = std::fabs(RY) / std::max(1.0f, static_cast<float>(H) * 0.42f);
                }

                if (BandDist < 1.0f)
                {
                    const float Falloff = std::pow(1.0f - BandDist, 2.2f);
                    const float Dust    = 1.0f - 0.36f * std::exp(-BandDist * BandDist * 42.0f);
                    R += 21.0f * Falloff * Dust;
                    G += 24.0f * Falloff * Dust;
                    B += 34.0f * Falloff * Dust;
                }
            }

            const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
            Pixels[Off + 0u] = Mathematics::QuantizeFloatToByte(R);
            Pixels[Off + 1u] = Mathematics::QuantizeFloatToByte(G);
            Pixels[Off + 2u] = Mathematics::QuantizeFloatToByte(B);
            Pixels[Off + 3u] = 255u;
        }
    }

    if (!Stars.StarfieldEnabled && !EquirectBake)
    {
        return;
    }

    // 2. Deterministic 900-star multi-spectral catalogue (cool #bcd4ff -> warm #ffd7ae)
    const uint32_t MaxStars = EquirectBake ? 1400u : 900u;
    const uint32_t ActiveN  = static_cast<uint32_t>(std::min<float>(
        static_cast<float>(MaxStars),
        std::round(static_cast<float>(MaxStars) * std::min(1.0f, std::max(0.02f, Density * 1.4f)))));
    const float TwinkleDepth = Stars.ScintillationEnabled ? std::clamp(Stars.ScintillationDepthPercent / 100.0f, 0.0f, 1.0f) : 0.0f;

    for (uint32_t I = 0u; I < ActiveN; ++I)
    {
        const float U    = StarHash01(I, 1u);
        const float V    = StarHash01(I, 2u);
        const float Mag  = 1.0f + std::pow(StarHash01(I, 3u), 0.55f) * 5.6f;
        const float Temp = StarHash01(I, 4u);
        const float Tw   = StarHash01(I, 5u);
        if (Mag > Lim) continue;
        if (!Stars.EnableBrightStarCatalog && Mag < 2.2f) continue;

        const float SX     = std::fmod(U + Shift, 1.0f) * static_cast<float>(W);
        const float SY     = V * static_cast<float>(H);
        const float Bright = std::pow(2.512f, Lim - Mag) / std::max(1.0f, std::pow(2.512f, Lim - 1.0f));
        const float TwMod  = 1.0f - TwinkleDepth * 0.45f * (0.5f + 0.5f * std::sin(Tw * 40.0f));
        const float Alpha  = std::clamp(Bright * Stars.BrightnessMultiplier * TwMod, 0.05f, 1.0f);
        const float Rad    = std::max(0.55f, Stars.PointSizeScale * (0.55f + Bright * 1.45f));

        // Cool (#bcd4ff = 188,212,255) -> Warm (#ffd7ae = 255,215,174)
        const float ColR = 188.0f + (255.0f - 188.0f) * Temp;
        const float ColG = 212.0f + (215.0f - 212.0f) * Temp;
        const float ColB = 255.0f + (174.0f - 255.0f) * Temp;

        const float Reach = (Rad > 1.35f) ? (Rad * 3.4f) : (Rad + 1.2f);
        const int   X0    = std::max(0, static_cast<int>(std::floor(SX - Reach)));
        const int   X1    = std::min(static_cast<int>(W) - 1, static_cast<int>(std::ceil(SX + Reach)));
        const int   Y0    = std::max(0, static_cast<int>(std::floor(SY - Reach)));
        const int   Y1    = std::min(static_cast<int>(H) - 1, static_cast<int>(std::ceil(SY + Reach)));

        for (int PY = Y0; PY <= Y1; ++PY)
        {
            for (int PX = X0; PX <= X1; ++PX)
            {
                const float D    = std::hypot(static_cast<float>(PX) + 0.5f - SX, static_cast<float>(PY) + 0.5f - SY);
                float       Gain = 0.0f;
                if (D <= Rad)
                {
                    Gain = Alpha;
                }
                else if (Rad > 1.35f && D <= Reach)
                {
                    const float T = 1.0f - (D - Rad) / std::max(0.5f, Reach - Rad);
                    Gain          = Alpha * 0.48f * T * T;
                }
                else if (D <= Rad + 0.8f)
                {
                    Gain = Alpha * std::max(0.0f, 1.0f - (D - Rad) / 0.8f);
                }
                if (Gain <= 1.0e-3f) continue;

                const std::size_t Off = (static_cast<std::size_t>(PY) * W + static_cast<std::size_t>(PX)) * 4u;
                Pixels[Off + 0u] = Mathematics::QuantizeFloatToByte(static_cast<float>(Pixels[Off + 0u]) + ColR * Gain);
                Pixels[Off + 1u] = Mathematics::QuantizeFloatToByte(static_cast<float>(Pixels[Off + 1u]) + ColG * Gain);
                Pixels[Off + 2u] = Mathematics::QuantizeFloatToByte(static_cast<float>(Pixels[Off + 2u]) + ColB * Gain);
            }
        }
    }
}

} // namespace

void StarfieldInspector::UpdateStarChartSurface(const GeometricRaster::StarfieldConfiguration& Stars)
{
    uint64_t Key = 0x57A41102ull;
    Key = InspectorPrimitives::MixRevisionU64(Key, Stars.StarfieldEnabled ? 1ull : 0ull);
    Key = InspectorPrimitives::MixRevisionU64(Key, Stars.ScintillationEnabled ? 1ull : 0ull);
    Key = InspectorPrimitives::MixRevisionU64(Key, Stars.EnableBrightStarCatalog ? 1ull : 0ull);
    Key = InspectorPrimitives::MixRevisionU64(Key, Stars.EnableGalacticBand ? 1ull : 0ull);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Stars.LimitingMagnitude);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Stars.BrightnessMultiplier);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Stars.PointSizeScale);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Stars.ScintillationDepthPercent);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Stars.CelestialRotationDegrees);

    constexpr uint32_t W = 544u;
    constexpr uint32_t H = 376u;
    StarChart.EnsureUpdated(Key, W, H, [&](std::vector<uint8_t>& Pixels)
    {
        RasterizeProceduralStarSky(Pixels, W, H, Stars, false);
    });
}

void StarfieldInspector::UpdateStarSheetSurface(
    const GeometricRaster::StarfieldConfiguration& Stars,
    uint32_t                                       ResolutionIndex,
    bool                                           EntryVisible)
{
    uint64_t Key = 0x57A44408ull ^ (EntryVisible ? 0x1ull : 0x0ull);
    Key = InspectorPrimitives::MixRevisionU64(Key, ResolutionIndex);
    Key = InspectorPrimitives::MixRevisionU64(Key, Stars.EnableBrightStarCatalog ? 1ull : 0ull);
    Key = InspectorPrimitives::MixRevisionU64(Key, Stars.EnableGalacticBand ? 1ull : 0ull);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Stars.LimitingMagnitude);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Stars.BrightnessMultiplier);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Stars.PointSizeScale);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Stars.CelestialRotationDegrees);

    constexpr uint32_t W = 512u;
    constexpr uint32_t H = 256u;
    StarSheetBake.EnsureUpdated(Key, W, H, [&](std::vector<uint8_t>& Pixels)
    {
        RasterizeProceduralStarSky(Pixels, W, H, Stars, true);
    });
}

float StarfieldInspector::Construct(
    PixelSpace&             Surface,
    float                   LeftX,
    float                   TopY,
    float                   InnerWidth,
    OutlinerRecordEntry&    Entry,
    StarfieldInstanceData&  Instance,
    const PaneInputReading& Input,
    bool&                   OutMutated,
    bool&                   OutPageSwitched)
{
    static constexpr std::array<const char*, 4u> Pages = {{ "Overview", "Motion", "Renderer", "Baking" }};
    const float CursorY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    auto& Stars = Instance.Stars;

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, CursorY, InnerWidth,
        static_cast<uint32_t>(Pages.size()),
        Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIndex, float PageLeftX, const PaneInputReading& PageInput) -> float
    {
        float         Y      = CursorY;
        const float   PadX   = InspectorMetrics::SectionPadX;
        const float   BodyX  = PageLeftX + PadX;
        const float   BodyW  = std::max(100.0f, InnerWidth - PadX * 2.0f);
        const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };

        if (PageIndex == 0u)
        {
            // ── TAB 1: OVERVIEW ──────────────────────────────────────────────────────────
            UpdateStarChartSurface(Stars);

            const float    Density     = ReferenceDensityFromMagnitude(Stars.LimitingMagnitude);
            const uint32_t TotalStars  = ReferenceStarCount(Density);
            const uint32_t NakedEye    = std::min(TotalStars, static_cast<uint32_t>(std::lround(static_cast<float>(TotalStars) * 0.42f)));
            const float    RefLimitMag = ReferenceLimitingMagnitude(Density, Stars.BrightnessMultiplier);
            const float    RefTwinkle  = Stars.ScintillationEnabled
                ? std::clamp(Stars.ScintillationDepthPercent * 0.015f, 0.0f, 1.0f)
                : 0.0f;
            const float    RotWrapped  = std::fmod(std::fmod(Stars.CelestialRotationDegrees, 360.0f) + 360.0f, 360.0f);

            // 1. Two-column .mp-duo stat cards ("Naked eye 1,682", "Full turn in 20 min")
            const float DuoGap = 8.0f;
            const float DuoW   = std::floor((InnerWidth - DuoGap) * 0.5f);
            const float DuoH   = 68.0f;
            const Rectangle2D LeftDuo  { PageLeftX, Y, DuoW, DuoH };
            const Rectangle2D RightDuo { PageLeftX + DuoW + DuoGap, Y, InnerWidth - DuoW - DuoGap, DuoH };

            for (const Rectangle2D& Card : { LeftDuo, RightDuo })
            {
                Surface.FillRectangle(Card, ColorRgba{ 27u, 27u, 29u, 255u }, 14.0f);
                Surface.StrokeRectangle(Card, ColorRgba{ 255u, 255u, 255u, 12u }, 14.0f, 1.0f);
            }

            // Left duo: Naked eye
            const Point2D BadgeL { LeftDuo.X + 20.0f, LeftDuo.Y + 20.0f };
            Surface.FillCircle(BadgeL, 10.0f, ColorRgba{ 26u, 52u, 36u, 255u });
            DrawSparkleBadgeGlyph(Surface, BadgeL, InspectorMetrics::QuickActiveGreen);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftDuo.X + 12.0f, LeftDuo.Y + 37.0f }, 9.8f, InspectorMetrics::MutedInk, "Naked");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftDuo.X + 12.0f, LeftDuo.Y + 49.0f }, 9.8f, InspectorMetrics::MutedInk, "eye");

            char NakedBuf[24]{};
            FormatCommaInteger(NakedEye, NakedBuf, sizeof(NakedBuf));
            const float NakedW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 23.0f, NakedBuf);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Light,
                { LeftDuo.Right() - 12.0f - NakedW, LeftDuo.Y + 35.0f },
                23.0f, ColorRgba{ 242u, 242u, 245u, 255u }, NakedBuf);

            // Right duo: Full turn in 20 min
            const Point2D BadgeR { RightDuo.X + 20.0f, RightDuo.Y + 20.0f };
            Surface.FillCircle(BadgeR, 10.0f, ColorRgba{ 46u, 30u, 50u, 255u });
            DrawPulseMotionGlyph(Surface, BadgeR, ColorRgba{ 208u, 140u, 232u, 255u });
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RightDuo.X + 12.0f, RightDuo.Y + 37.0f }, 9.8f, InspectorMetrics::MutedInk, "Full");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RightDuo.X + 12.0f, RightDuo.Y + 49.0f }, 9.8f, InspectorMetrics::MutedInk, "turn in");

            const float MinW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.0f, "min");
            const float Num20W = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 23.0f, "20");
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Light,
                { RightDuo.Right() - 12.0f - MinW - 2.0f - Num20W, RightDuo.Y + 35.0f },
                23.0f, ColorRgba{ 242u, 242u, 245u, 255u }, "20");
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular,
                { RightDuo.Right() - 12.0f - MinW, RightDuo.Y + 46.0f },
                11.0f, InspectorMetrics::MutedInk, "min");

            Y = LeftDuo.Bottom() + 12.0f;

            // 2. Hero sky field card (.mp-hero.st-hero, interactive sphere drag)
            const Rectangle2D HeroRect { PageLeftX, Y, InnerWidth, 188.0f };
            InspectorPrimitives::RegisterInteractiveRect(HeroRect);
            if (PageInput.PrimaryPointer.Enabled)
            {
                if (PageInput.PrimaryPointer.Pressed && HeroRect.Contains(Cursor) && ActiveDragId == 0u)
                {
                    ActiveDragId  = HeroDragControlId;
                    HeroDragLastX = Cursor.X;
                }
                if (ActiveDragId == HeroDragControlId)
                {
                    if (PageInput.PrimaryPointer.Down)
                    {
                        const float DX = (Cursor.X - HeroDragLastX) / std::max(60.0f, HeroRect.Width) * 360.0f;
                        if (std::fabs(DX) > 0.1f)
                        {
                            Stars.CelestialRotationDegrees = std::fmod(std::fmod(Stars.CelestialRotationDegrees - DX, 360.0f) + 360.0f, 360.0f);
                            HeroDragLastX = Cursor.X;
                            OutMutated    = true;
                        }
                    }
                    else
                    {
                        ActiveDragId = 0u;
                    }
                }
            }

            StarChart.Present(Surface, HeroRect, 18.0f, { 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Cover);
            Surface.StrokeRectangle(HeroRect, ColorRgba{ 255u, 255u, 255u, 20u }, 18.0f, 1.0f);

            // Meridian ticks along hero bottom edge
            for (int Deg = 0; Deg < 360; Deg += 30)
            {
                const float Frac = std::fmod((static_cast<float>(Deg) - RotWrapped) / 360.0f + 2.0f, 1.0f);
                const float TX   = HeroRect.X + 10.0f + Frac * (HeroRect.Width - 20.0f);
                const bool  Maj  = (Deg % 90) == 0;
                Surface.StrokeLine(
                    { TX, HeroRect.Bottom() - (Maj ? 9.0f : 6.0f) },
                    { TX, HeroRect.Bottom() - 3.0f },
                    ColorRgba{ 255u, 255u, 255u, 42u }, 1.0f);
            }

            // Hero bottom caption: "Dark sky" + "4,004 stars · 1.00 px · twinkle 0.45" + "MAG 6.4"
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Medium,
                { HeroRect.X + 12.0f, HeroRect.Bottom() - 40.0f },
                15.0f, ColorRgba{ 246u, 246u, 248u, 255u }, ClassifySkyQuality(RefLimitMag));

            char TotalBuf[20]{};
            FormatCommaInteger(TotalStars, TotalBuf, sizeof(TotalBuf));
            char SubLine[96]{};
            std::snprintf(SubLine, sizeof(SubLine), "%s stars \xC2\xB7 %.2f px \xC2\xB7 twinkle %.2f", TotalBuf, Stars.PointSizeScale, RefTwinkle);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular,
                { HeroRect.X + 12.0f, HeroRect.Bottom() - 20.0f },
                9.2f, ColorRgba{ 158u, 164u, 180u, 230u }, SubLine);

            char MagBadge[24]{};
            std::snprintf(MagBadge, sizeof(MagBadge), "MAG %.1f", RefLimitMag);
            const float MagBadgeW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 9.2f, MagBadge);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Medium,
                { HeroRect.Right() - 12.0f - MagBadgeW, HeroRect.Bottom() - 20.0f },
                9.2f, ColorRgba{ 196u, 202u, 218u, 235u }, MagBadge);

            Y = HeroRect.Bottom() + 12.0f;

            // 3. 4-pill .mp-rail row (STARS | LIMIT | SIZE | ROTATION)
            const float PillGap = 6.0f;
            const float PillW   = (InnerWidth - PillGap * 3.0f) / 4.0f;
            const float PillH   = 44.0f;
            char LimStr[16]{}, SizeStr[16]{}, RotStr[16]{};
            std::snprintf(LimStr,  sizeof(LimStr),  "%.1f",          RefLimitMag);
            std::snprintf(SizeStr, sizeof(SizeStr), "%.1f px",       Stars.PointSizeScale);
            std::snprintf(RotStr,  sizeof(RotStr),  "%.0f\xC2\xB0",  RotWrapped);

            const std::array<std::pair<const char*, const char*>, 4u> Pills = {{
                { TotalBuf, "STARS"    },
                { LimStr,   "LIMIT"    },
                { SizeStr,  "SIZE"     },
                { RotStr,   "ROTATION" },
            }};
            for (std::size_t I = 0u; I < Pills.size(); ++I)
            {
                const Rectangle2D PRect { PageLeftX + static_cast<float>(I) * (PillW + PillGap), Y, PillW, PillH };
                Surface.FillRectangle(PRect, ColorRgba{ 27u, 27u, 29u, 255u }, 12.0f);
                Surface.StrokeRectangle(PRect, ColorRgba{ 255u, 255u, 255u, 12u }, 12.0f, 1.0f);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Medium, { PRect.X + 9.0f, PRect.Y + 8.0f },
                    11.4f, ColorRgba{ 234u, 234u, 238u, 255u }, Pills[I].first);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { PRect.X + 9.0f, PRect.Y + 25.5f },
                    8.0f, InspectorMetrics::DimInk, Pills[I].second);
            }
            Y += PillH + 10.0f;

            // 4. Reference study note + subtle divider
            Y = InspectorPrimitives::ConstructWrappedParagraph(
                Surface, PageLeftX + 2.0f, Y, InnerWidth - 4.0f, 9.6f, 14.0f, InspectorMetrics::DimInk,
                "Reference study \xC2\xB7 star count, magnitude and drift are reference estimates, not the viewport catalogue.");
            Y += 8.0f;
            Surface.StrokeLine({ PageLeftX, Y }, { PageLeftX + InnerWidth, Y }, ColorRgba{ 255u, 255u, 255u, 14u }, 1.0f);
            Y += 16.0f;

            // 5. .inspector-inline-controls (14px horizontal inset matching x=48, w=244 in ProjectZero)
            const float InlineX = PageLeftX + 14.0f;
            const float InlineW = std::max(100.0f, InnerWidth - 28.0f);
            Y = InspectorPrimitives::ConstructScalarFieldRow(Surface, InlineX, Y, InlineW, 7901u, "Limiting magnitude", "mag",        "%.1f",  0.0f,   8.0f, Stars.LimitingMagnitude,        ActiveDragId, PageInput, OutMutated);
            Y = InspectorPrimitives::ConstructScalarFieldRow(Surface, InlineX, Y, InlineW, 7902u, "Brightness",         "\xC3\x97",   "%.2g",  0.0f,   4.0f, Stars.BrightnessMultiplier,     ActiveDragId, PageInput, OutMutated);
            Y = InspectorPrimitives::ConstructScalarFieldRow(Surface, InlineX, Y, InlineW, 7903u, "Point Size",         "\xC3\x97",   "%.2g",  0.4f,   3.0f, Stars.PointSizeScale,           ActiveDragId, PageInput, OutMutated);
            Y = InspectorPrimitives::ConstructScalarFieldRow(Surface, InlineX, Y, InlineW, 7904u, "Celestial rotation", "deg",        "%.0f",  0.0f, 360.0f, Stars.CelestialRotationDegrees, ActiveDragId, PageInput, OutMutated);
            Y = InspectorPrimitives::ConstructWrappedParagraph(
                Surface, InlineX, Y + 2.0f, InlineW, 11.2f, 16.4f, InspectorMetrics::MutedInk,
                "Updates the scene star field after sunset. Lobby skies use their own fixed background. Twinkle, bright catalogue, Milky Way and zodiacal light switches are saved drafts, not drawn by this preview.");
            Y += 14.0f;

            // 6. Quick controls (.world-quick-presence: 5 switches in 4-col grid -> 4 + 1)
            const std::array<InspectorQuickSwitchSpec, 5u> Quick = {{
                { "Star field",            InspectorSwitchSymbol::Stars,   Entry.VisibilityEnabled,       false },
                { "Twinkle",               InspectorSwitchSymbol::Twinkle, Stars.ScintillationEnabled,    false },
                { "Bright star catalogue", InspectorSwitchSymbol::Stars,   Stars.EnableBrightStarCatalog, false },
                { "Milky Way",             InspectorSwitchSymbol::Galaxy,  Stars.EnableGalacticBand,      false },
                { "Zodiacal light",        InspectorSwitchSymbol::Zodiac,  Stars.ZodiacalLightEnabled,    false },
            }};
            int32_t Clicked = -1;
            Y = InspectorPrimitives::ConstructWorldPresenceQuickControls(Surface, PageLeftX, Y, InnerWidth, Quick, PageInput, Clicked);
            if (Clicked == 0)      { Entry.VisibilityEnabled = !Entry.VisibilityEnabled; Stars.StarfieldEnabled = Entry.VisibilityEnabled; OutMutated = true; }
            else if (Clicked == 1) { Stars.ScintillationEnabled    = !Stars.ScintillationEnabled;    OutMutated = true; }
            else if (Clicked == 2) { Stars.EnableBrightStarCatalog = !Stars.EnableBrightStarCatalog; OutMutated = true; }
            else if (Clicked == 3) { Stars.EnableGalacticBand      = !Stars.EnableGalacticBand;      OutMutated = true; }
            else if (Clicked == 4) { Stars.ZodiacalLightEnabled    = !Stars.ZodiacalLightEnabled;    OutMutated = true; }

            Surface.StrokeLine({ PageLeftX, Y + 2.0f }, { PageLeftX + InnerWidth, Y + 2.0f }, ColorRgba{ 255u, 255u, 255u, 12u }, 1.0f);
            Y += 14.0f;

            // 7. Tags & Notes cards
            Y = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, Y, InnerWidth, Instance.Tags, PageInput, OutMutated);
            Y = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, Y, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
        }
        else if (PageIndex == 1u)
        {
            // ── TAB 2: MOTION ────────────────────────────────────────────────────────────
            // Card 1: Twinkle (h = 479)
            const Rectangle2D TwCard { PageLeftX, Y, InnerWidth, 479.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, TwCard, "Twinkle");

            char PctBuf[16]{};
            std::snprintf(PctBuf, sizeof(PctBuf), "%.0f", Stars.ScintillationDepthPercent);
            (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, TwCard.Y + 62.0f, PctBuf, "%", nullptr, 36.0f);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TwCard.Y + 116.5f }, 11.4f, InspectorMetrics::MutedInk, "Modulation depth");

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TwCard.Y + 148.0f }, 10.2f, InspectorMetrics::HeadingInk, "RELATIVE BRIGHTNESS");
            const float LsW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.2f, "LIVE SIGNAL");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - LsW, TwCard.Y + 148.0f }, 10.2f, InspectorMetrics::HeadingInk, "LIVE SIGNAL");

            // Instantaneous star pulse specimen
            const bool    LiveActive = Stars.ScintillationEnabled && Entry.VisibilityEnabled;
            const float   Depth01    = LiveActive ? std::clamp(Stars.ScintillationDepthPercent / 100.0f, 0.0f, 1.0f) : 0.0f;
            const int32_t InstPct    = static_cast<int32_t>(std::lround(100.0f - Depth01 * 28.0f));
            const Point2D StarC { BodyX + 38.0f, TwCard.Y + 190.0f };
            Surface.FillCircle(StarC, 19.0f, ColorRgba{ 165u, 154u, 204u, 20u });
            Surface.FillCircle(StarC, 10.0f, ColorRgba{ 195u, 186u, 228u, 46u });
            Surface.StrokeLine({ StarC.X - 9.0f, StarC.Y }, { StarC.X + 9.0f, StarC.Y }, ColorRgba{ 238u, 232u, 255u, 220u }, 1.15f);
            Surface.StrokeLine({ StarC.X, StarC.Y - 9.0f }, { StarC.X, StarC.Y + 9.0f }, ColorRgba{ 238u, 232u, 255u, 220u }, 1.15f);
            Surface.FillCircle(StarC, 2.2f, ColorRgba{ 255u, 255u, 255u, 255u });

            // Subtle dashed leader between star specimen & instantaneous readout
            InspectorPrimitives::ConstructDashedSegment(Surface, { StarC.X + 22.0f, StarC.Y - 4.0f }, { BodyX + 80.0f, StarC.Y - 4.0f }, ColorRgba{ 255u, 255u, 255u, 28u }, 2.0f, 3.0f, 1.0f);
            char InstBuf[16]{};
            std::snprintf(InstBuf, sizeof(InstBuf), "%d%%", InstPct);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + 86.0f, TwCard.Y + 178.0f }, 9.2f, InspectorMetrics::MutedInk, InstBuf);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + 86.0f, TwCard.Y + 192.0f }, 8.6f, InspectorMetrics::DimInk, "Instantaneous brightness");

            // Oscilloscope trace well (-4s .. -2s .. now)
            const Rectangle2D TraceBox { BodyX + 6.0f, TwCard.Y + 220.0f, BodyW - 12.0f, 54.0f };
            Surface.FillRectangle(TraceBox, ColorRgba{ 23u, 21u, 30u, 255u }, 9.0f);
            Surface.StrokeRectangle(TraceBox, ColorRgba{ 255u, 255u, 255u, 16u }, 9.0f, 1.0f);
            Surface.StrokeLine({ TraceBox.X + 6.0f, TraceBox.Center().Y }, { TraceBox.Right() - 6.0f, TraceBox.Center().Y }, ColorRgba{ 255u, 255u, 255u, 12u }, 1.0f);

            const float Amp   = Depth01 * 13.5f;
            constexpr int Steps = 64;
            Point2D Prev {};
            for (int I = 0; I <= Steps; ++I)
            {
                const float T  = static_cast<float>(I) / static_cast<float>(Steps);
                const float X  = TraceBox.X + 7.0f + T * (TraceBox.Width - 14.0f);
                const float W1 = std::sin(T * 18.0f * std::max(0.35f, Stars.ScintillationRateHertz) + 0.6f);
                const float W2 = std::cos(T * 8.5f * std::max(0.35f, Stars.ScintillationRateHertz) - 0.4f);
                const float PY = TraceBox.Y + 17.5f + (W1 * 0.62f + W2 * 0.30f) * Amp;
                const Point2D Pt { X, PY };
                if (I > 0) Surface.StrokeLine(Prev, Pt, ColorRgba{ 176u, 158u, 214u, 230u }, 1.35f);
                Prev = Pt;
            }
            Surface.FillCircle(Prev, 2.8f, ColorRgba{ 248u, 246u, 255u, 255u });

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TraceBox.X + 4.0f, TraceBox.Bottom() + 6.0f }, 8.4f, InspectorMetrics::DimInk, "-4s");
            const float MidW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.4f, "-2s");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TraceBox.Center().X - MidW * 0.5f, TraceBox.Bottom() + 6.0f }, 8.4f, InspectorMetrics::DimInk, "-2s");
            const float NowW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.4f, "now");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TraceBox.Right() - NowW - 2.0f, TraceBox.Bottom() + 6.0f }, 8.4f, InspectorMetrics::DimInk, "now");

            float FY = TwCard.Y + 312.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 7910u, "Twinkle depth", "%",  "%.0f", 0.0f, 100.0f, Stars.ScintillationDepthPercent, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 7911u, "Twinkle rate", "Hz", "%.2g", 0.2f,   3.0f, Stars.ScintillationRateHertz,    ActiveDragId, PageInput, OutMutated);
            Y = TwCard.Bottom() + InspectorMetrics::SectionGap;

            // Card 2: Celestial rotation (h = 419, interactive circumpolar constellation dial)
            const Rectangle2D RotCard { PageLeftX, Y, InnerWidth, 419.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, RotCard, "Celestial rotation");

            char RotBuf[16]{};
            std::snprintf(RotBuf, sizeof(RotBuf), "%.0f\xC2\xB0", Stars.CelestialRotationDegrees);
            (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, RotCard.Y + 62.0f, RotBuf, "", nullptr, 36.0f);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, RotCard.Y + 116.5f }, 11.4f, InspectorMetrics::MutedInk, "Rotate the field around the celestial pole");

            const Point2D DialC { RotCard.Center().X, RotCard.Y + 224.0f };
            const float   DialR = std::clamp(BodyW * 0.28f, 44.0f, 62.0f);
            const Rectangle2D DialHit { DialC.X - DialR - 14.0f, DialC.Y - DialR - 14.0f, (DialR + 14.0f) * 2.0f, (DialR + 14.0f) * 2.0f };
            InspectorPrimitives::RegisterInteractiveRect(DialHit);

            if (PageInput.PrimaryPointer.Enabled)
            {
                if (PageInput.PrimaryPointer.Pressed && DialHit.Contains(Cursor) && ActiveDragId == 0u)
                {
                    ActiveDragId = PoleDialDragControlId;
                }
                if (ActiveDragId == PoleDialDragControlId)
                {
                    if (PageInput.PrimaryPointer.Down)
                    {
                        const float DX = Cursor.X - DialC.X;
                        const float DY = Cursor.Y - DialC.Y;
                        if (DX * DX + DY * DY > 9.0f)
                        {
                            float Deg = std::atan2(DX, -DY) * Constants::RadToDegFloat;
                            if (Deg < 0.0f) Deg += 360.0f;
                            Stars.CelestialRotationDegrees = std::round(Deg);
                            OutMutated                     = true;
                        }
                    }
                    else
                    {
                        ActiveDragId = 0u;
                    }
                }
            }

            // Outer ring + 15-deg ticks + 2 inner dashed declination circles
            Surface.FillCircle(DialC, DialR, ColorRgba{ 24u, 24u, 28u, 255u });
            Surface.StrokeCircle(DialC, DialR, ColorRgba{ 255u, 255u, 255u, 36u }, 1.1f);
            for (int Deg = 0; Deg < 360; Deg += 15)
            {
                const float A  = static_cast<float>(Deg) * Constants::DegToRadFloat;
                const float R0 = (Deg % 90 == 0) ? (DialR - 5.5f) : (DialR - 3.0f);
                Surface.StrokeLine(
                    { DialC.X + std::sin(A) * R0,    DialC.Y - std::cos(A) * R0    },
                    { DialC.X + std::sin(A) * DialR, DialC.Y - std::cos(A) * DialR },
                    ColorRgba{ 255u, 255u, 255u, static_cast<uint8_t>((Deg % 90 == 0) ? 70u : 30u) }, 1.0f);
            }
            for (const float Frac : { 0.68f, 0.36f })
            {
                const float IR = DialR * Frac;
                for (int Seg = 0; Seg < 32; Seg += 2)
                {
                    const float A0 = static_cast<float>(Seg) / 32.0f * Constants::TauFloat;
                    const float A1 = static_cast<float>(Seg + 1) / 32.0f * Constants::TauFloat;
                    Surface.StrokeLine(
                        { DialC.X + std::cos(A0) * IR, DialC.Y + std::sin(A0) * IR },
                        { DialC.X + std::cos(A1) * IR, DialC.Y + std::sin(A1) * IR },
                        ColorRgba{ 255u, 255u, 255u, 22u }, 1.0f);
                }
            }

            // Cardinal degree labels: 0° / 90° / 180° / 270°
            const float W0   = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.4f, "0\xC2\xB0");
            const float W180 = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.4f, "180\xC2\xB0");
            const float W270 = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.4f, "270\xC2\xB0");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { DialC.X - W0 * 0.5f, DialC.Y - DialR - 17.0f }, 8.4f, InspectorMetrics::DimInk, "0\xC2\xB0");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { DialC.X + DialR + 8.0f, DialC.Y - 4.5f }, 8.4f, InspectorMetrics::DimInk, "90\xC2\xB0");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { DialC.X - W180 * 0.5f, DialC.Y + DialR + 7.0f }, 8.4f, InspectorMetrics::DimInk, "180\xC2\xB0");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { DialC.X - DialR - W270 - 8.0f, DialC.Y - 4.5f }, 8.4f, InspectorMetrics::DimInk, "270\xC2\xB0");

            // Rotating circumpolar constellation polygon + pole star + perimeter ring handle
            const float RotRad = Stars.CelestialRotationDegrees * Constants::DegToRadFloat;
            struct PolarStar { float AngleDeg; float RadiusFrac; float DotR; };
            static constexpr std::array<PolarStar, 7u> kConstellation = {{
                {  12.0f, 0.56f, 1.8f },
                {  62.0f, 0.44f, 2.1f },
                { 118.0f, 0.62f, 1.9f },
                { 170.0f, 0.72f, 2.3f },
                { 222.0f, 0.58f, 1.8f },
                { 312.0f, 0.48f, 2.0f },
                {  12.0f, 0.56f, 1.8f },
            }};
            std::array<Point2D, kConstellation.size()> StarPts {};
            for (std::size_t I = 0u; I < kConstellation.size(); ++I)
            {
                const float A = kConstellation[I].AngleDeg * Constants::DegToRadFloat + RotRad;
                const float R = DialR * kConstellation[I].RadiusFrac;
                StarPts[I]    = { DialC.X + std::sin(A) * R, DialC.Y - std::cos(A) * R };
            }
            Surface.StrokePolyline(StarPts, ColorRgba{ 164u, 168u, 206u, 105u }, 1.0f, false);
            for (std::size_t I = 0u; I + 1u < kConstellation.size(); ++I)
            {
                Surface.FillCircle(StarPts[I], kConstellation[I].DotR, ColorRgba{ 226u, 230u, 252u, 235u });
            }

            // Pole star + radial pointer + outer ring handle
            const Point2D Handle { DialC.X + std::sin(RotRad) * DialR, DialC.Y - std::cos(RotRad) * DialR };
            Surface.StrokeLine(DialC, Handle, ColorRgba{ 168u, 154u, 212u, 96u }, 1.1f);
            Surface.FillCircle(DialC, 2.4f, ColorRgba{ 244u, 244u, 255u, 245u });
            Surface.FillCircle(Handle, 5.2f, ColorRgba{ 36u, 32u, 48u, 255u });
            Surface.StrokeCircle(Handle, 5.2f, ColorRgba{ 188u, 168u, 236u, 240u }, 1.5f);

            const char* DialNote = "Drag the ring \xC2\xB7 celestial pole";
            const float DialNoteW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.6f, DialNote);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular,
                { DialC.X - DialNoteW * 0.5f, DialC.Y + DialR + 21.0f },
                8.6f, InspectorMetrics::DimInk, DialNote);

            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, RotCard.Y + 341.0f, BodyW, 7912u,
                "Celestial rotation", "deg", "%.0f", 0.0f, 360.0f,
                Stars.CelestialRotationDegrees, ActiveDragId, PageInput, OutMutated);
            Y = RotCard.Bottom() + InspectorMetrics::SectionGap;
        }
        else if (PageIndex == 2u)
        {
            // ── TAB 3: RENDERER ──────────────────────────────────────────────────────────
            // Card 1: Renderer scale (h = 341)
            const Rectangle2D RenCard { PageLeftX, Y, InnerWidth, 341.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, RenCard, "Renderer scale");
            float FY = RenCard.Y + 68.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 7920u, "Brightness", "\xC3\x97", "%.2g", 0.0f, 4.0f, Stars.BrightnessMultiplier, ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 7921u, "Point Size", "\xC3\x97", "%.2g", 0.4f, 3.0f, Stars.PointSizeScale,       ActiveDragId, PageInput, OutMutated);

            // Readout row 1: Loaded  —
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, FY + 4.0f }, 11.4f, InspectorMetrics::MutedInk, "Loaded");
            Surface.StrokeLine({ BodyX + BodyW - 10.0f, FY + 10.5f }, { BodyX + BodyW - 1.0f, FY + 10.5f }, InspectorMetrics::MutedInk, 1.3f);

            // Readout row 2: Sidereal Time [spec note badge]  —
            const float SidY = FY + 32.5f;
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, SidY }, 11.4f, InspectorMetrics::MutedInk, "Sidereal Time");
            const float SidW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.4f, "Sidereal Time");
            const Rectangle2D SpecBadge { BodyX + SidW + 6.0f, SidY + 1.5f, 9.0f, 11.0f };
            Surface.StrokeRectangle(SpecBadge, ColorRgba{ 168u, 168u, 172u, 145u }, 2.0f, 1.0f);
            Surface.StrokeLine({ SpecBadge.X + 2.2f, SpecBadge.Y + 4.0f }, { SpecBadge.Right() - 2.2f, SpecBadge.Y + 4.0f }, ColorRgba{ 168u, 168u, 172u, 145u }, 1.0f);
            Surface.StrokeLine({ SpecBadge.X + 2.2f, SpecBadge.Y + 7.0f }, { SpecBadge.Right() - 3.0f, SpecBadge.Y + 7.0f }, ColorRgba{ 168u, 168u, 172u, 145u }, 1.0f);
            if (PageInput.PrimaryPointer.Enabled && SpecBadge.Contains(Cursor))
            {
                InspectorPrimitives::QueueTooltip(SpecBadge, "Sidereal Time", "Readout not listed in the specification.");
            }
            Surface.StrokeLine({ BodyX + BodyW - 10.0f, SidY + 6.5f }, { BodyX + BodyW - 1.0f, SidY + 6.5f }, InspectorMetrics::MutedInk, 1.3f);

            (void)InspectorPrimitives::ConstructWrappedParagraph(
                Surface, BodyX, RenCard.Y + 271.0f, BodyW, 11.4f, 16.5f, InspectorMetrics::MutedInk,
                "The chart omits atmosphere and daylight extinction. The pole dial is a schematic.");
            Y = RenCard.Bottom() + InspectorMetrics::SectionGap;

            // Card 2: Zodiacal light (h = 207)
            const Rectangle2D ZodCard { PageLeftX, Y, InnerWidth, 207.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, ZodCard, "Zodiacal light");
            float ZY = ZodCard.Y + 65.0f;
            ZY = InspectorPrimitives::ConstructToggleFieldRow(Surface, BodyX, ZY, BodyW, "Zodiacal light", Stars.ZodiacalLightEnabled, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, ZY + 8.0f, BodyW, 7922u, "Zodiacal radiance", "\xC3\x97", "%.2g",
                0.0f, 4.0f, Stars.ZodiacalRadianceScale, ActiveDragId, PageInput, OutMutated,
                !Stars.ZodiacalLightEnabled);
            Y = ZodCard.Bottom() + InspectorMetrics::SectionGap;
        }
        else
        {
            // ── TAB 4: BAKING ────────────────────────────────────────────────────────────
            // Eyebrow: BAKING    Browser bake · the 3D viewport uses this
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { PageLeftX, Y + 2.0f }, 9.6f, InspectorMetrics::DimInk, "BAKING");
            const char* SubRight = "Browser bake \xC2\xB7 the 3D viewport uses this";
            const float SRW      = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.4f, SubRight);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { PageLeftX + InnerWidth - SRW, Y + 2.0f }, 9.4f, InspectorMetrics::DimInk, SubRight);
            Y += 34.0f;

            auto& BakeState = Instance.StarMapBake;
            const uint32_t OptIdx = std::min<uint32_t>(BakeState.ResolutionIndex, 3u);
            const auto&    Opt    = kStarBakeOptions[OptIdx];

            if (BakeState.SettingsOpen)
            {
                // State B: Bake settings face (matching tab-4-baking-settings / tab-4-baking-baked.png 1:1)
                const Rectangle2D Card { PageLeftX, Y, InnerWidth, 470.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, Card, "Star field bake");

                float SY = Card.Y + 66.0f;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { BodyX, SY }, 11.6f, ColorRgba{ 238u, 238u, 240u, 255u }, "Bake settings");
                const float BsW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 11.6f, "Bake settings");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BsW + 8.0f, SY + 0.5f }, 10.6f, InspectorMetrics::MutedInk, "Star map");
                SY += 28.0f;

                // 2x2 resolution grid
                const float GridGap = 8.0f;
                const float CellW   = std::floor((BodyW - GridGap) * 0.5f);
                const float CellH   = 44.0f;
                for (uint32_t I = 0u; I < 4u; ++I)
                {
                    const uint32_t Col = I % 2u;
                    const uint32_t Row = I / 2u;
                    const Rectangle2D Cell {
                        BodyX + static_cast<float>(Col) * (CellW + GridGap),
                        SY + static_cast<float>(Row) * (CellH + GridGap),
                        CellW, CellH
                    };
                    InspectorPrimitives::RegisterInteractiveRect(Cell);
                    const bool Selected = (OptIdx == I);
                    const bool Hovered  = PageInput.PrimaryPointer.Enabled && Cell.Contains(Cursor);
                    Surface.FillRectangle(
                        Cell,
                        Selected ? ColorRgba{ 54u, 45u, 30u, 255u } : (Hovered ? ColorRgba{ 42u, 42u, 45u, 255u } : ColorRgba{ 36u, 36u, 38u, 255u }),
                        9.0f);
                    Surface.StrokeRectangle(
                        Cell,
                        Selected ? ColorRgba{ 204u, 160u, 82u, 235u } : ColorRgba{ 255u, 255u, 255u, 18u },
                        9.0f, 1.1f);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Medium, { Cell.X + 10.0f, Cell.Y + 8.5f }, 10.8f,
                        Selected ? ColorRgba{ 246u, 214u, 152u, 255u } : ColorRgba{ 232u, 232u, 236u, 255u },
                        kStarBakeOptions[I].Label);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { Cell.X + 10.0f, Cell.Y + 25.0f }, 9.2f,
                        Selected ? ColorRgba{ 192u, 164u, 114u, 255u } : InspectorMetrics::DimInk,
                        kStarBakeOptions[I].SubLabel);

                    if (Hovered && PageInput.PrimaryPointer.Pressed)
                    {
                        BakeState.ResolutionIndex = I;
                        OutMutated                = true;
                    }
                }
                SY += CellH * 2.0f + GridGap + 12.0f;

                // Metadata details table box
                const Rectangle2D MetaBox { BodyX, SY, BodyW, 192.0f };
                Surface.FillRectangle(MetaBox, ColorRgba{ 29u, 29u, 31u, 255u }, 10.0f);
                Surface.StrokeRectangle(MetaBox, ColorRgba{ 255u, 255u, 255u, 16u }, 10.0f, 1.0f);

                const float KeyX = MetaBox.X + 10.0f;
                const float ValX = MetaBox.X + 82.0f;
                float       MY   = MetaBox.Y + 11.0f;
                const auto  DrawRow = [&](const char* KeyTxt, const char* Line1, const char* Line2 = nullptr)
                {
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { KeyX, MY + 1.0f }, 8.4f, InspectorMetrics::DimInk, KeyTxt);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX, MY }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, Line1);
                    MY += 16.0f;
                    if (Line2 != nullptr)
                    {
                        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX, MY - 1.0f }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, Line2);
                        MY += 15.0f;
                    }
                    MY += 4.0f;
                };

                DrawRow("RESOLUTION", Opt.Label);
                DrawRow("FORMAT",     "RGBA8 sRGB \xC2\xB7", "equirectangular, celestial");
                DrawRow("TEXELS",     Opt.Texels);
                DrawRow("SIZE",       Opt.SizeDesc);

                // X axis row with crisp vector arrow (never Unicode arrow!)
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { KeyX, MY + 1.0f }, 8.4f, InspectorMetrics::DimInk, "X");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX, MY }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, "Right ascension 0h");
                const float RaW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.0f, "Right ascension 0h");
                DrawRightArrowGlyph(Surface, { ValX + RaW + 4.0f, MY + 6.0f }, 8.0f, ColorRgba{ 196u, 196u, 202u, 255u });
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX + RaW + 16.0f, MY }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, "24h \xC2\xB7");
                char ColLine[32]{};
                std::snprintf(ColLine, sizeof(ColLine), "%u columns", Opt.WidthPx);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX, MY + 15.0f }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, ColLine);
                MY += 35.0f;

                // Y axis row with crisp vector arrow (wrapped cleanly onto 2nd line matching HTML)
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { KeyX, MY + 1.0f }, 8.4f, InspectorMetrics::DimInk, "Y");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX, MY }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, "Declination 90\xC2\xB0");
                const float DecW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.0f, "Declination 90\xC2\xB0");
                DrawRightArrowGlyph(Surface, { ValX + DecW + 4.0f, MY + 6.0f }, 8.0f, ColorRgba{ 196u, 196u, 202u, 255u });
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX + DecW + 16.0f, MY }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, "-90\xC2\xB0 \xC2\xB7");
                char RowLine[32]{};
                std::snprintf(RowLine, sizeof(RowLine), "%u rows", Opt.HeightPx);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX, MY + 15.0f }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, RowLine);

                // Cancel + gold Bake action buttons
                const float BtnY = MetaBox.Bottom() + 12.0f;
                const Rectangle2D ConfirmBtn { BodyX + BodyW - 72.0f, BtnY, 72.0f, 30.0f };
                const Rectangle2D CancelBtn  { ConfirmBtn.X - 8.0f - 58.0f, BtnY, 58.0f, 30.0f };
                InspectorPrimitives::RegisterInteractiveRect(CancelBtn);
                InspectorPrimitives::RegisterInteractiveRect(ConfirmBtn);
                const bool CancelHov  = PageInput.PrimaryPointer.Enabled && CancelBtn.Contains(Cursor);
                const bool ConfirmHov = PageInput.PrimaryPointer.Enabled && ConfirmBtn.Contains(Cursor);

                Surface.FillRectangle(CancelBtn, CancelHov ? ColorRgba{ 46u, 46u, 48u, 255u } : ColorRgba{ 36u, 36u, 38u, 255u }, 8.0f);
                Surface.StrokeRectangle(CancelBtn, ColorRgba{ 255u, 255u, 255u, 22u }, 8.0f, 1.0f);
                const float CanW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.6f, "Cancel");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { CancelBtn.Center().X - CanW * 0.5f, CancelBtn.Y + 8.5f }, 10.6f, InspectorMetrics::MutedInk, "Cancel");

                Surface.FillRectangle(ConfirmBtn, ConfirmHov ? ColorRgba{ 70u, 58u, 36u, 255u } : ColorRgba{ 58u, 48u, 30u, 255u }, 8.0f);
                Surface.StrokeRectangle(ConfirmBtn, ColorRgba{ 196u, 156u, 84u, 190u }, 8.0f, 1.0f);
                DrawBakeSparkleFrameIcon(Surface, { ConfirmBtn.X + 19.0f, ConfirmBtn.Center().Y }, ColorRgba{ 242u, 212u, 154u, 255u });
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { ConfirmBtn.X + 33.0f, ConfirmBtn.Y + 8.5f }, 10.8f, ColorRgba{ 246u, 218u, 164u, 255u }, "Bake");

                if (CancelHov && PageInput.PrimaryPointer.Pressed)
                {
                    BakeState.SettingsOpen = false;
                    OutMutated             = true;
                }
                else if (ConfirmHov && PageInput.PrimaryPointer.Pressed)
                {
                    BakeState.SettingsOpen = false;
                    BakeState.Baked        = true;
                    UpdateStarSheetSurface(Stars, OptIdx, Entry.VisibilityEnabled);
                    OutMutated             = true;
                }

                Y = Card.Bottom() + InspectorMetrics::SectionGap;
            }
            else if (!BakeState.Baked)
            {
                // State A: Unbaked default (0 uploads until explicit Bake confirmation!)
                const Rectangle2D Card { PageLeftX, Y, InnerWidth, 197.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, Card, "Star field bake");

                const float Gap   = 12.0f;
                const float HalfW = std::floor((BodyW - Gap) * 0.5f);
                const Rectangle2D Tile { BodyX, Card.Y + 62.0f, HalfW, 112.0f };
                Surface.FillRectangle(Tile, ColorRgba{ 30u, 30u, 30u, 255u }, 14.0f);
                Surface.StrokeRectangle(Tile, ColorRgba{ 255u, 255u, 255u, 16u }, 14.0f, 1.0f);

                const Rectangle2D Badge { Tile.Center().X - 18.0f, Tile.Y + 12.0f, 36.0f, 36.0f };
                Surface.FillRectangle(Badge, ColorRgba{ 46u, 46u, 46u, 255u }, 10.0f);
                DrawTrayDownloadIcon(Surface, Badge.Center(), 7.5f, ColorRgba{ 168u, 168u, 168u, 255u });

                const float L1W = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.2f, "Use baked");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Tile.Center().X - L1W * 0.5f, Tile.Y + 56.0f }, 11.2f, ColorRgba{ 196u, 196u, 194u, 255u }, "Use baked");
                const float L2W = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.2f, "image");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Tile.Center().X - L2W * 0.5f, Tile.Y + 70.0f }, 11.2f, ColorRgba{ 196u, 196u, 194u, 255u }, "image");
                const float StW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.4f, "UNAVAILABLE");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Tile.Center().X - StW * 0.5f, Tile.Bottom() - 16.0f }, 8.4f, InspectorMetrics::DimInk, "UNAVAILABLE");

                const float RightX = BodyX + HalfW + Gap;
                const Rectangle2D BakeBtn { RightX, Card.Y + 62.0f, BodyW - HalfW - Gap, 33.0f };
                const Rectangle2D LoadBtn { RightX, Card.Y + 103.0f, BodyW - HalfW - Gap, 33.0f };
                InspectorPrimitives::RegisterInteractiveRect(BakeBtn);
                InspectorPrimitives::RegisterInteractiveRect(LoadBtn);
                const bool BakeHov = PageInput.PrimaryPointer.Enabled && BakeBtn.Contains(Cursor);
                const bool LoadHov = PageInput.PrimaryPointer.Enabled && LoadBtn.Contains(Cursor);

                Surface.FillRectangle(BakeBtn, BakeHov ? ColorRgba{ 46u, 46u, 48u, 255u } : ColorRgba{ 36u, 36u, 36u, 255u }, 9.0f);
                Surface.StrokeRectangle(BakeBtn, ColorRgba{ 255u, 255u, 255u, 28u }, 9.0f, 1.0f);
                DrawBakeSparkleFrameIcon(Surface, { BakeBtn.Center().X - 18.0f, BakeBtn.Center().Y }, ColorRgba{ 230u, 230u, 232u, 255u });
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { BakeBtn.Center().X - 4.0f, BakeBtn.Y + 10.0f }, 11.2f, ColorRgba{ 236u, 236u, 238u, 255u }, "Bake");

                Surface.FillRectangle(LoadBtn, LoadHov ? ColorRgba{ 42u, 42u, 44u, 255u } : ColorRgba{ 35u, 35u, 35u, 255u }, 9.0f);
                Surface.StrokeRectangle(LoadBtn, ColorRgba{ 255u, 255u, 255u, 20u }, 9.0f, 1.0f);
                DrawUploadArrowIcon(Surface, { LoadBtn.Center().X - 31.0f, LoadBtn.Center().Y + 0.5f }, InspectorMetrics::MutedInk);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LoadBtn.Center().X - 19.0f, LoadBtn.Y + 10.0f }, 10.8f, InspectorMetrics::MutedInk, "Load image");

                char PlanBuf[48]{};
                std::snprintf(PlanBuf, sizeof(PlanBuf), "Not baked \xC2\xB7 %s", Opt.Label);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RightX, Card.Y + 152.0f }, 9.5f, InspectorMetrics::DimInk, PlanBuf);

                if (BakeHov && PageInput.PrimaryPointer.Pressed)
                {
                    BakeState.SettingsOpen = true;
                    OutMutated             = true;
                }

                Y = Card.Bottom() + InspectorMetrics::SectionGap;
            }
            else
            {
                // State C: Baked (equirectangular Right Ascension 0..24h x Declination +90..-90° celestial map)
                UpdateStarSheetSurface(Stars, OptIdx, Entry.VisibilityEnabled);

                const Rectangle2D Card { PageLeftX, Y, InnerWidth, 266.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, Card, "Star field bake");

                float BY = Card.Y + 64.0f;
                const Rectangle2D Pill { BodyX, BY, 64.0f, 24.0f };
                Surface.FillRectangle(Pill, ColorRgba{ 22u, 48u, 32u, 255u }, 12.0f);
                Surface.StrokeRectangle(Pill, ColorRgba{ 58u, 168u, 96u, 140u }, 12.0f, 1.0f);
                const std::array<Point2D, 3u> Check = {{
                    { Pill.X + 10.0f, Pill.Center().Y + 0.2f },
                    { Pill.X + 12.8f, Pill.Center().Y + 3.0f },
                    { Pill.X + 17.6f, Pill.Center().Y - 2.6f },
                }};
                Surface.StrokePolyline(Check, ColorRgba{ 118u, 232u, 152u, 255u }, 1.5f, false);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { Pill.X + 23.0f, Pill.Y + 5.5f }, 10.0f, ColorRgba{ 132u, 236u, 162u, 255u }, "Baked");

                if (PageInput.PrimaryPointer.Enabled && Pill.Contains(Cursor))
                {
                    const std::array<InspectorPrimitives::InspectorTooltipFact, 3u> Facts = {{
                        { "Map",        "Star map" },
                        { "Resolution", Opt.Label  },
                        { "Format",     "RGBA8 sRGB \xC2\xB7 equirectangular" },
                    }};
                    InspectorPrimitives::QueueFactTooltip(Pill, "Baked starfield map", Facts);
                }

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Pill.Right() + 8.0f, Pill.Y + 6.0f }, 10.0f, ColorRgba{ 146u, 148u, 152u, 255u }, Opt.Label);

                const Rectangle2D SaveBtn   { BodyX + BodyW - 24.0f, BY, 24.0f, 24.0f };
                const Rectangle2D RebakeBtn { SaveBtn.X - 5.0f - 24.0f, BY, 24.0f, 24.0f };
                InspectorPrimitives::RegisterInteractiveRect(RebakeBtn);
                InspectorPrimitives::RegisterInteractiveRect(SaveBtn);
                const bool RebakeHov = PageInput.PrimaryPointer.Enabled && RebakeBtn.Contains(Cursor);
                const bool SaveHov   = PageInput.PrimaryPointer.Enabled && SaveBtn.Contains(Cursor);

                Surface.FillRectangle(RebakeBtn, RebakeHov ? ColorRgba{ 44u, 45u, 49u, 255u } : ColorRgba{ 30u, 31u, 34u, 255u }, 7.0f);
                Surface.StrokeRectangle(RebakeBtn, ColorRgba{ 255u, 255u, 255u, 22u }, 7.0f, 1.0f);
                DrawRefreshIcon(Surface, RebakeBtn.Center(), 6.6f, ColorRgba{ 196u, 198u, 202u, 255u });

                Surface.FillRectangle(SaveBtn, SaveHov ? ColorRgba{ 44u, 45u, 49u, 255u } : ColorRgba{ 30u, 31u, 34u, 255u }, 7.0f);
                Surface.StrokeRectangle(SaveBtn, ColorRgba{ 255u, 255u, 255u, 22u }, 7.0f, 1.0f);
                DrawTrayDownloadIcon(Surface, SaveBtn.Center(), 6.4f, ColorRgba{ 196u, 198u, 202u, 255u });

                if (RebakeHov && PageInput.PrimaryPointer.Pressed)
                {
                    BakeState.SettingsOpen = true;
                    OutMutated             = true;
                }

                BY += 34.0f;
                const float AxisLeftW = 32.0f;
                const Rectangle2D ImgBox { BodyX + AxisLeftW, BY, std::max(80.0f, BodyW - AxisLeftW), 94.0f };
                StarSheetBake.Present(Surface, ImgBox, 10.0f, { 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Stretch);
                Surface.StrokeRectangle(ImgBox, ColorRgba{ 255u, 255u, 255u, 20u }, 10.0f, 1.0f);

                const ColorRgba AxisInk { 132u, 134u, 138u, 255u };
                static constexpr std::array<const char*, 5u> YLbls = {{ "90\xC2\xB0", "45\xC2\xB0", "0\xC2\xB0", "-45\xC2\xB0", "-90\xC2\xB0" }};
                for (std::size_t I = 0u; I < YLbls.size(); ++I)
                {
                    const float LY = ImgBox.Y + (ImgBox.Height - 10.0f) * (static_cast<float>(I) / 4.0f);
                    const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.4f, YLbls[I]);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ImgBox.X - 6.0f - LW, LY }, 8.4f, AxisInk, YLbls[I]);
                }
                static constexpr std::array<const char*, 5u> XLbls = {{ "0h", "6h", "12h", "18h", "24h" }};
                for (std::size_t I = 0u; I < XLbls.size(); ++I)
                {
                    const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.4f, XLbls[I]);
                    float TX = ImgBox.X + (static_cast<float>(I) / 4.0f) * ImgBox.Width - TW * 0.5f;
                    if (I == 0u) TX = ImgBox.X;
                    if (I + 1u == XLbls.size()) TX = ImgBox.Right() - TW;
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TX, ImgBox.Bottom() + 5.0f }, 8.4f, AxisInk, XLbls[I]);
                }

                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { BodyX, ImgBox.Bottom() + 21.0f }, 9.4f,
                    ColorRgba{ 138u, 140u, 144u, 255u }, "Point at the image to read it");

                Y = Card.Bottom() + InspectorMetrics::SectionGap;
            }
        }

        return Y;
    });
}

} // namespace Frontier
