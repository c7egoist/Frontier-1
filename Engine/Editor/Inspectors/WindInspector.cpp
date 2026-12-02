/*============================================================================================================================================
                                                            WINDINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Wind Inspector (InspectorDepot/panels/wind.js + Inspectors.jsx)

#include "Engine/Editor/Inspectors/WindInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace Frontier
{

namespace
{

struct BeaufortInfo
{
    int         Force;
    const char* TitleName;
    const char* LowerName;
    const char* LandEffect;
};

constexpr float DegToRadWind = Frontier::Constants::PiFloat / 180.0f;

[[nodiscard]] BeaufortInfo ClassifyBeaufort(float SpeedMs) noexcept
{
    struct Row
    {
        float       Cap;
        int         Force;
        const char* TitleName;
        const char* LowerName;
        const char* LandEffect;
    };
    static constexpr std::array<Row, 11u> Table = {{
        {  0.5f,  0, "Calm",            "calm",            "smoke rises straight up"         },
        {  1.5f,  1, "Light air",       "light air",       "smoke drifts"                    },
        {  3.3f,  2, "Light breeze",    "light breeze",    "leaves rustle"                   },
        {  5.5f,  3, "Gentle breeze",   "gentle breeze",   "flags stir, leaves move"         },
        {  7.9f,  4, "Moderate breeze", "moderate breeze", "dust lifts, small branches move" },
        { 10.7f,  5, "Fresh breeze",    "fresh breeze",    "small trees sway"                },
        { 13.8f,  6, "Strong breeze",   "strong breeze",   "large branches move"             },
        { 17.1f,  7, "Near gale",       "near gale",       "whole trees in motion"           },
        { 20.7f,  8, "Gale",            "gale",            "twigs break off"                 },
        { 24.4f,  9, "Strong gale",     "strong gale",     "slates lift"                     },
        { 28.4f, 10, "Storm",           "storm",           "trees uprooted"                  },
    }};
    for (const auto& R : Table)
    {
        if (SpeedMs < R.Cap)
        {
            return { R.Force, R.TitleName, R.LowerName, R.LandEffect };
        }
    }
    return { 11, "Violent storm", "violent storm", "structural damage" };
}

[[nodiscard]] const char* CompassRose16(float BearingDeg) noexcept
{
    static constexpr std::array<const char*, 16u> Dirs = {{
        "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
        "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"
    }};
    float Norm = std::fmod(BearingDeg, 360.0f);
    if (Norm < 0.0f) Norm += 360.0f;
    return Dirs[static_cast<std::size_t>(std::lround(Norm / 22.5f)) % 16u];
}

[[nodiscard]] float SampleGustMultiplier(float Phase, float GustStrength, float Turbulence) noexcept
{
    const float G1 = std::sin(Phase * 0.9f) * 0.6f
                   + std::sin(Phase * 2.3f + 1.7f) * 0.3f
                   + std::sin(Phase * 5.1f) * 0.1f;
    const float Noise = (std::sin(Phase * 17.3f) + std::sin(Phase * 29.7f + 2.1f)) * 0.5f;
    return 1.0f + GustStrength * (G1 * 0.55f) + Turbulence * Noise * 0.18f;
}

[[nodiscard]] float SampleCurl(float X, float Y, float T) noexcept
{
    return std::sin(X * 7.1f + T * 0.7f) * std::cos(Y * 6.3f - T * 0.5f)
         + 0.5f * std::sin(X * 13.7f - T * 1.1f) * std::cos(Y * 11.3f + T * 0.9f);
}

[[nodiscard]] uint8_t ClampWindByte(float V) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(V), 0l, 255l));
}

void DrawWindBadgeGlyph(PixelSpace& Surface, const Rectangle2D& Badge) noexcept
{
    Surface.FillRectangle(Badge, ColorRgba{ 45u, 168u, 152u, 38u }, 6.5f);
    const Point2D C = Badge.Center();
    const ColorRgba Ink { 88u, 214u, 190u, 255u };
    // Three stylized wind streamlines with curled hooks
    Surface.StrokeLine({ C.X - 4.5f, C.Y - 2.6f }, { C.X + 2.0f, C.Y - 2.6f }, Ink, 1.15f);
    Surface.StrokeCircle({ C.X + 2.8f, C.Y - 3.6f }, 1.1f, Ink, 1.05f);
    Surface.StrokeLine({ C.X - 5.0f, C.Y + 0.2f }, { C.X + 4.2f, C.Y + 0.2f }, Ink, 1.15f);
    Surface.StrokeLine({ C.X - 4.0f, C.Y + 3.0f }, { C.X + 1.4f, C.Y + 3.0f }, Ink, 1.15f);
    Surface.StrokeCircle({ C.X + 2.2f, C.Y + 4.0f }, 1.0f, Ink, 1.05f);
}

void ConstructWindDuoStatCard(
    PixelSpace& Surface, Rectangle2D Box,
    const char* Line1, const char* Line2,
    const char* ValStr, const char* UnitStr) noexcept
{
    Surface.FillRectangle(Box, ColorRgba{ 26u, 27u, 28u, 255u }, 16.0f);
    Surface.StrokeRectangle(Box, ColorRgba{ 255u, 255u, 255u, 14u }, 16.0f, 1.0f);

    DrawWindBadgeGlyph(Surface, { Box.X + 12.0f, Box.Y + 11.0f, 19.0f, 19.0f });

    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { Box.X + 12.0f, Box.Bottom() - 33.0f }, 10.2f,
        ColorRgba{ 138u, 142u, 146u, 255u }, Line1);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { Box.X + 12.0f, Box.Bottom() - 20.5f }, 10.2f,
        ColorRgba{ 138u, 142u, 146u, 255u }, Line2);

    const float UW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, UnitStr);
    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 24.0f, ValStr);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Light, { Box.Right() - 12.0f - UW - 2.5f - VW, Box.Bottom() - 34.0f }, 24.0f,
        ColorRgba{ 242u, 244u, 242u, 255u }, ValStr);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { Box.Right() - 12.0f - UW, Box.Bottom() - 21.0f }, 10.5f,
        ColorRgba{ 138u, 142u, 146u, 255u }, UnitStr);
}

void ConstructAnemoTile(
    PixelSpace& Surface, Rectangle2D Box,
    const char* ValueText, const char* UnitText, const char* LabelText) noexcept
{
    Surface.FillRectangle(Box, ColorRgba{ 25u, 25u, 25u, 255u }, 12.0f);

    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { Box.X + 12.0f, Box.Y + 10.0f }, 19.0f, ColorRgba{ 234u, 234u, 234u, 255u }, ValueText);
    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 19.0f, ValueText);
    if (UnitText != nullptr && UnitText[0] != '\0')
    {
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Box.X + 15.0f + VW, Box.Y + 17.5f }, 10.5f, InspectorMetrics::MutedInk, UnitText);
    }
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Box.X + 12.0f, Box.Bottom() - 17.0f }, 9.2f, InspectorMetrics::DimInk, LabelText);
}

void DrawDashedCircle(PixelSpace& Surface, Point2D Center, float Radius, ColorRgba Ink, uint32_t DashCount = 44u) noexcept
{
    for (uint32_t I = 0u; I < DashCount; ++I)
    {
        const float A0 = (static_cast<float>(I) + 0.15f) / static_cast<float>(DashCount) * Frontier::Constants::TauFloat;
        const float A1 = (static_cast<float>(I) + 0.52f) / static_cast<float>(DashCount) * Frontier::Constants::TauFloat;
        Surface.StrokeLine(
            { Center.X + std::cos(A0) * Radius, Center.Y + std::sin(A0) * Radius },
            { Center.X + std::cos(A1) * Radius, Center.Y + std::sin(A1) * Radius },
            Ink, 1.0f);
    }
}

} // namespace

void WindInspector::UpdateHeroFieldSurface(const WindInstanceData& Instance)
{
    const auto& Wind = Instance.Wind;
    uint64_t Key = 0x57494E445F4852ull;
    Key = InspectorPrimitives::MixRevisionFloat(Key, Wind.SpeedMetersPerSecond);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Wind.BearingDegrees);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Wind.Turbulence);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Wind.GustStrength);

    // 2x crisp 560 x 336 surface matching wind.js paintHero (#0a1014 -> #0d1a1b + 26px grid + 190 mint streaks)
    const uint32_t W = 560u, H = 336u;
    HeroFieldPreview.EnsureUpdated(Key, W, H, [&](std::vector<uint8_t>& Pixels)
    {
        // Background vertical gradient (#0a1014 -> #0d1a1b) + subtle 26px ground coordinate grid
        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            const float V = (static_cast<float>(Y) + 0.5f) / static_cast<float>(H);
            const float BgR = 10.0f + (13.0f - 10.0f) * V;
            const float BgG = 16.0f + (26.0f - 16.0f) * V;
            const float BgB = 20.0f + (27.0f - 20.0f) * V;
            const bool GridRow = ((Y % 52u) == 0u);

            for (uint32_t X = 0u; X < W; ++X)
            {
                const bool Grid = GridRow || ((X % 52u) == 0u);
                const float GA  = Grid ? 0.040f : 0.0f;
                const float R   = BgR * (1.0f - GA) + 255.0f * GA;
                const float G   = BgG * (1.0f - GA) + 255.0f * GA;
                const float B   = BgB * (1.0f - GA) + 255.0f * GA;
                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampWindByte(R);
                Pixels[Off + 1u] = ClampWindByte(G);
                Pixels[Off + 2u] = ClampWindByte(B);
                Pixels[Off + 3u] = 255u;
            }
        }

        // 190 deterministic mint-teal advection streaks matching wind.js paintHero
        const float Spd  = std::max(0.0f, Wind.SpeedMetersPerSecond);
        const float Norm = std::clamp(Spd / 30.0f, 0.0f, 1.0f);
        const float Turb = std::clamp(Wind.Turbulence, 0.0f, 1.0f);
        const float Ang  = (Wind.BearingDegrees + 180.0f - 90.0f) * DegToRadWind;
        const float UX   = std::cos(Ang);
        const float UY   = std::sin(Ang);
        const float LineRadius = 0.65f + Norm * 0.85f;

        auto BlendPixel = [&](int PX, int PY, float Alpha) noexcept
        {
            if (PX < 0 || PY < 0 || PX >= static_cast<int>(W) || PY >= static_cast<int>(H) || Alpha <= 0.002f) return;
            const std::size_t Off = (static_cast<std::size_t>(PY) * W + static_cast<std::size_t>(PX)) * 4u;
            const float A = std::clamp(Alpha, 0.0f, 0.72f);
            Pixels[Off + 0u] = ClampWindByte(static_cast<float>(Pixels[Off + 0u]) * (1.0f - A) + 137.0f * A);
            Pixels[Off + 1u] = ClampWindByte(static_cast<float>(Pixels[Off + 1u]) * (1.0f - A) + 224.0f * A);
            Pixels[Off + 2u] = ClampWindByte(static_cast<float>(Pixels[Off + 2u]) * (1.0f - A) + 196.0f * A);
        };

        for (uint32_t I = 0u; I < 165u; ++I)
        {
            const float RawU = static_cast<float>((I * 977u + 137u) % 1000u) / 1000.0f;
            // Bias streak density slightly upwind so the field visibly streams in from the incoming rim
            const float UpwindBias = (UX >= 0.0f) ? (RawU * RawU * 0.92f) : (1.0f - RawU * RawU * 0.92f);
            const float PXNorm = 0.35f * RawU + 0.65f * UpwindBias;
            const float PYNorm = static_cast<float>((I * 613u + 271u) % 1000u) / 1000.0f;
            const float Life   = static_cast<float>((I * 37u + 19u) % 100u) / 100.0f;
            const float Seed   = static_cast<float>((I * 131u + 53u) % 1000u) / 1000.0f;

            const float C   = SampleCurl(PXNorm, PYNorm, 1.35f) * Turb * 0.9f;
            const float CA  = std::cos(C * 0.9f);
            const float SA  = std::sin(C * 0.9f);
            const float DX  = UX * CA - UY * SA;
            const float DY  = UX * SA + UY * CA;
            const float Len = (12.0f + Norm * 54.0f) * (0.45f + Seed * 0.85f);
            const float HeadX = PXNorm * static_cast<float>(W);
            const float HeadY = PYNorm * static_cast<float>(H);
            const float TailX = HeadX - DX * Len;
            const float TailY = HeadY - DY * Len;
            const float PeakA = std::min(0.54f, (0.20f + Norm * 0.36f) * std::min(1.0f, Life * 2.0f));

            const int Steps = std::max(4, static_cast<int>(std::ceil(Len * 1.4f)));
            for (int S = 0; S <= Steps; ++S)
            {
                const float T   = static_cast<float>(S) / static_cast<float>(Steps);
                const float SX  = TailX + (HeadX - TailX) * T;
                const float SY  = TailY + (HeadY - TailY) * T;
                const float SA2 = PeakA * T;
                const int IX = static_cast<int>(std::floor(SX));
                const int IY = static_cast<int>(std::floor(SY));
                for (int OY = -1; OY <= 1; ++OY)
                {
                    for (int OX = -1; OX <= 1; ++OX)
                    {
                        const float Dist = std::hypot(static_cast<float>(IX + OX) + 0.5f - SX, static_cast<float>(IY + OY) + 0.5f - SY);
                        const float Cov  = std::clamp(LineRadius + 0.45f - Dist, 0.0f, 1.0f);
                        if (Cov > 0.0f) BlendPixel(IX + OX, IY + OY, SA2 * Cov * 0.58f);
                    }
                }
            }
        }

        // Apply bottom caption scrim AFTER streaks so "Moderate breeze" & 2-line subtitle read with crisp contrast
        for (uint32_t Y = static_cast<uint32_t>(H * 0.58f); Y < H; ++Y)
        {
            const float V     = (static_cast<float>(Y) + 0.5f) / static_cast<float>(H);
            const float Scrim = std::clamp((V - 0.58f) / 0.42f, 0.0f, 1.0f);
            const float Keep  = 1.0f - (Scrim * Scrim * 0.80f);
            for (uint32_t X = 0u; X < W; ++X)
            {
                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampWindByte(static_cast<float>(Pixels[Off + 0u]) * Keep + 8.0f * (1.0f - Keep));
                Pixels[Off + 1u] = ClampWindByte(static_cast<float>(Pixels[Off + 1u]) * Keep + 12.0f * (1.0f - Keep));
                Pixels[Off + 2u] = ClampWindByte(static_cast<float>(Pixels[Off + 2u]) * Keep + 14.0f * (1.0f - Keep));
            }
        }
    });
}

float WindInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, WindInstanceData& Instance,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 2u> Pages = {{ "Overview", "Air" }};
    const float PageTopY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, PageTopY, InnerWidth, 2u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIndex, float PageLeftX, const PaneInputReading& PageInput) -> float
    {
        auto& Wind        = Instance.Wind;
        const float PadX  = 24.0f;
        const float BodyX = PageLeftX + PadX;
        const float BodyW = std::max(100.0f, InnerWidth - PadX * 2.0f);
        const Point2D Cur { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };
        float CursorY     = PageTopY;

        if (PageIndex == 0u)
        {
            // ========================================================================================================
            // TAB 1: OVERVIEW — .mp-duo + .wf-hero + .wf-trace (Anemometer) + .mp-rail + Quick + Tags + Notes
            // ========================================================================================================
            UpdateHeroFieldSurface(Instance);

            const float MeanSpeed = std::max(0.0f, Wind.SpeedMetersPerSecond);
            const float GustAmp   = std::clamp(Wind.GustStrength, 0.0f, 1.0f);
            const float Turb      = std::clamp(Wind.Turbulence, 0.0f, 1.0f);

            // Precompute 240-sample 60-second anemometer trace matching InspectorDepot/panels/wind.js
            constexpr std::size_t SampleCount = 240u;
            std::array<float, SampleCount> Trace{};
            const float Rate  = 0.4f + Turb * 2.2f;
            const float Phase = 2.08f;
            float HiSpeed = MeanSpeed, LoSpeed = MeanSpeed;
            for (std::size_t I = 0u; I < SampleCount; ++I)
            {
                const float Ph = Phase - static_cast<float>(SampleCount - I) * 0.25f * Rate;
                const float V  = std::max(0.0f, MeanSpeed * SampleGustMultiplier(Ph, GustAmp, Turb));
                Trace[I] = V;
                HiSpeed  = std::max(HiSpeed, V);
                LoSpeed  = std::min(LoSpeed, V);
            }
            const float CurrentSpeed = Trace.back();
            const float GustFactor   = (MeanSpeed > 0.05f) ? (HiSpeed / MeanSpeed) : 1.0f;
            const BeaufortInfo Bf    = ClassifyBeaufort(MeanSpeed);
            const char* CompassFrom  = CompassRose16(Wind.BearingDegrees);

            // 1. .mp-duo: "Gusting to" | "Lulling to"
            const float DuoGap = 10.0f;
            const float DuoW   = (InnerWidth - DuoGap) * 0.5f;
            const float DuoH   = 74.0f;
            char GustNum[16]{}, LullNum[16]{};
            std::snprintf(GustNum, sizeof(GustNum), "%.1f", HiSpeed);
            std::snprintf(LullNum, sizeof(LullNum), "%.1f", LoSpeed);
            ConstructWindDuoStatCard(Surface, { PageLeftX, CursorY, DuoW, DuoH }, "Gusting", "to", GustNum, "m/s");
            ConstructWindDuoStatCard(Surface, { PageLeftX + DuoW + DuoGap, CursorY, DuoW, DuoH }, "Lulling", "to", LullNum, "m/s");
            CursorY += DuoH + 10.0f;

            // 2. .wf-hero: Streaming advection field + interactive drag from centre (bearing + speed)
            const Rectangle2D HeroBox { PageLeftX, CursorY, InnerWidth, 168.0f };
            InspectorPrimitives::RegisterInteractiveRect(HeroBox);
            if (PageInput.PrimaryPointer.Enabled && PageInput.PrimaryPointer.Pressed && HeroBox.Contains(Cur) && ActiveDragId == 0u)
            {
                ActiveDragId = 6400u;
            }
            if (ActiveDragId == 6400u)
            {
                if (PageInput.PrimaryPointer.Down)
                {
                    const Point2D HC = HeroBox.Center();
                    const float DX = Cur.X - HC.X;
                    const float DY = Cur.Y - HC.Y;
                    const float R  = std::min(HeroBox.Width, HeroBox.Height) * 0.34f;
                    float ToDeg = std::atan2(DY, DX) * (180.0f / Frontier::Constants::PiFloat) + 90.0f;
                    if (ToDeg < 0.0f) ToDeg += 360.0f;
                    const float NextBearing = std::fmod(std::round(ToDeg + 180.0f), 360.0f);
                    const float Dist        = std::hypot(DX, DY);
                    const float NextSpeed   = std::round(std::clamp((Dist / std::max(1.0f, R) - 0.25f) / 0.75f * 30.0f, 0.0f, 30.0f) * 10.0f) * 0.1f;
                    if (std::fabs(NextBearing - Wind.BearingDegrees) > 0.5f || std::fabs(NextSpeed - Wind.SpeedMetersPerSecond) > 0.05f)
                    {
                        Wind.BearingDegrees       = NextBearing;
                        Wind.SpeedMetersPerSecond = NextSpeed;
                        OutMutated                = true;
                    }
                }
                else
                {
                    ActiveDragId = 0u;
                }
            }

            HeroFieldPreview.Present(Surface, HeroBox, 16.0f, ColorRgba{ 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Cover);
            Surface.StrokeRectangle(HeroBox, ColorRgba{ 255u, 255u, 255u, 18u }, 16.0f, 1.0f);

            // Compass ring, N/E/S/W labels, incoming compass tag, and white wind vector arrow
            {
                const Point2D HC   = { HeroBox.Center().X, HeroBox.Y + HeroBox.Height * 0.45f };
                const float   Ring = std::min(HeroBox.Width, HeroBox.Height) * 0.32f;
                DrawDashedCircle(Surface, HC, Ring, ColorRgba{ 255u, 255u, 255u, 28u }, 44u);

                static constexpr std::array<const char*, 4u> CardLbls = {{ "N", "E", "S", "W" }};
                for (std::size_t CI = 0u; CI < 4u; ++CI)
                {
                    const float CA = (static_cast<float>(CI) * 90.0f - 90.0f) * DegToRadWind;
                    const float CW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.2f, CardLbls[CI]);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular,
                        { HC.X + std::cos(CA) * (Ring + 10.5f) - CW * 0.5f, HC.Y + std::sin(CA) * (Ring + 10.5f) - 4.0f },
                        8.2f, ColorRgba{ 255u, 255u, 255u, 52u }, CardLbls[CI]);
                }

                // Incoming direction label on rim (e.g. "WSW")
                const float FromAng = (Wind.BearingDegrees - 90.0f) * DegToRadWind;
                const float FW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.2f, CompassFrom);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular,
                    { HC.X + std::cos(FromAng) * (Ring + 11.5f) - FW * 0.5f, HC.Y + std::sin(FromAng) * (Ring + 11.5f) - 4.0f },
                    8.2f, ColorRgba{ 255u, 255u, 255u, 118u }, CompassFrom);

                // Vector arrow blowing TOWARDS (Bearing + 180 deg)
                const float BlowAng = (Wind.BearingDegrees + 180.0f - 90.0f) * DegToRadWind;
                const float UX = std::cos(BlowAng), UY = std::sin(BlowAng);
                const float Norm = std::clamp(MeanSpeed / 30.0f, 0.0f, 1.0f);
                const float VecLen = Ring * (0.25f + Norm * 0.75f);
                const Point2D TipBase { HC.X + UX * VecLen, HC.Y + UY * VecLen };
                Surface.StrokeLine(HC, TipBase, ColorRgba{ 255u, 255u, 255u, 224u }, 2.0f);
                const std::array<Point2D, 3u> HeadTri = {{
                    { TipBase.X + UX * 7.0f,              TipBase.Y + UY * 7.0f              },
                    { TipBase.X - UY * 4.5f - UX * 2.0f,  TipBase.Y + UX * 4.5f - UY * 2.0f  },
                    { TipBase.X + UY * 4.5f - UX * 2.0f,  TipBase.Y - UX * 4.5f - UY * 2.0f  },
                }};
                Surface.FillPolygon(HeadTri, ColorRgba{ 255u, 255u, 255u, 255u });
                Surface.FillCircle(HC, 2.5f, ColorRgba{ 255u, 255u, 255u, 150u });

                // Bottom hero caption ("Moderate breeze", "7.0 m/s from WSW 250° · dust lifts, small branches move", "FORCE 4")
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { HeroBox.X + 12.0f, HeroBox.Bottom() - 44.0f }, 15.2f,
                    ColorRgba{ 244u, 246u, 246u, 255u }, Bf.TitleName);

                char SubLine[128]{};
                std::snprintf(SubLine, sizeof(SubLine), "%.1f m/s from %s %.0f\xC2\xB0 \xC2\xB7 %s",
                              MeanSpeed, CompassFrom, std::round(Wind.BearingDegrees), Bf.LandEffect);
                (void)InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, HeroBox.X + 12.0f, HeroBox.Bottom() - 25.5f, HeroBox.Width - 62.0f, 9.8f, 12.0f,
                    ColorRgba{ 168u, 178u, 176u, 240u }, SubLine);

                char ForceNum[12]{};
                std::snprintf(ForceNum, sizeof(ForceNum), "%d", Bf.Force);
                const float FHW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.5f, "FORCE");
                const float FNW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.5f, ForceNum);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { HeroBox.Right() - 12.0f - FHW, HeroBox.Bottom() - 23.0f }, 8.5f,
                    ColorRgba{ 154u, 162u, 162u, 220u }, "FORCE");
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { HeroBox.Right() - 12.0f - FNW, HeroBox.Bottom() - 12.0f }, 9.5f,
                    ColorRgba{ 196u, 204u, 204u, 235u }, ForceNum);
            }
            CursorY = HeroBox.Bottom() + 10.0f;

            // 3. .wf-trace: Anemometer card
            const float CardH = TallTrace ? 504.0f : 446.0f;
            const Rectangle2D S { PageLeftX, CursorY, InnerWidth, CardH };
            Surface.FillRectangle(S, ColorRgba{ 26u, 27u, 28u, 255u }, InspectorMetrics::SectionRadius);
            Surface.StrokeRectangle(S, InspectorMetrics::SectionBorder, InspectorMetrics::SectionRadius, 1.0f);

            const float APadX = 14.0f;
            const float AX    = PageLeftX + APadX;
            const float AW    = InnerWidth - APadX * 2.0f;

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { AX, S.Y + 12.0f }, 17.5f, ColorRgba{ 232u, 233u, 230u, 255u }, "Anemometer");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { AX, S.Y + 33.0f }, 9.5f, InspectorMetrics::DimInk, "LAST 60 SECONDS");

            const Rectangle2D ExpandBtn { AX + AW - 18.0f, S.Y + 13.0f, 18.0f, 18.0f };
            InspectorPrimitives::RegisterInteractiveRect(ExpandBtn);
            const Point2D Ec = ExpandBtn.Center();
            Surface.StrokeLine({ Ec.X - 3.5f, Ec.Y + 3.5f }, { Ec.X + 3.5f, Ec.Y - 3.5f }, ColorRgba{ 136u, 136u, 136u, 255u }, 1.2f);
            Surface.StrokeLine({ Ec.X - 1.0f, Ec.Y - 3.5f }, { Ec.X + 3.5f, Ec.Y - 3.5f }, ColorRgba{ 136u, 136u, 136u, 255u }, 1.2f);
            Surface.StrokeLine({ Ec.X + 3.5f, Ec.Y - 3.5f }, { Ec.X + 3.5f, Ec.Y + 1.0f }, ColorRgba{ 136u, 136u, 136u, 255u }, 1.2f);
            if (ExpandBtn.Contains(Cur) && PageInput.PrimaryPointer.Pressed)
            {
                TallTrace  = !TallTrace;
                OutMutated = true;
            }

            char CurBuf[24]{};
            std::snprintf(CurBuf, sizeof(CurBuf), "%.1f", CurrentSpeed);
            (void)InspectorPrimitives::ConstructMetricReadout(Surface, AX, S.Y + 44.0f, CurBuf, "m/s", nullptr, 48.0f);

            char MeanLine[96]{};
            std::snprintf(MeanLine, sizeof(MeanLine), "%.1f m/s \xC2\xB7 %s, force %d", MeanSpeed, Bf.LowerName, Bf.Force);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { AX, S.Y + 99.0f }, 9.5f, InspectorMetrics::DimInk, "MEAN");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { AX + 36.0f, S.Y + 98.0f }, 11.6f, InspectorMetrics::MutedInk, MeanLine);

            const float TraceH = TallTrace ? 166.0f : 108.0f;
            const Rectangle2D Plot { AX, S.Y + 116.0f, AW, TraceH };
            const float RightMargin = 24.0f;
            const float PlotW       = Plot.Width - RightMargin;
            const float TopPad      = 6.0f;
            const float BotPad      = 16.0f;
            const float TopVal      = std::max(2.0f, HiSpeed * 1.18f);
            auto TX = [&](float T) noexcept -> float { return Plot.X + T * PlotW; };
            auto TY = [&](float V) noexcept -> float { return Plot.Y + TopPad + (1.0f - std::clamp(V / TopVal, 0.0f, 1.0f)) * (Plot.Height - TopPad - BotPad); };

            for (float Frac : { 0.0f, 0.5f, 1.0f })
            {
                const float Y = TY(TopVal * Frac);
                InspectorPrimitives::ConstructDashedSegment(Surface, { TX(0.0f), Y }, { TX(1.0f), Y }, ColorRgba{ 255u, 255u, 255u, 18u }, 3.0f, 5.0f, 1.0f);
                char Lbl[16]{};
                if (Frac == 0.0f) std::snprintf(Lbl, sizeof(Lbl), "0");
                else              std::snprintf(Lbl, sizeof(Lbl), (TopVal > 12.0f) ? "%.0f" : "%.1f", TopVal * Frac);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Plot.X + PlotW + 5.0f, Y - 4.5f }, 9.2f, InspectorMetrics::DimInk, Lbl);
            }

            const float BaseY = TY(0.0f);
            for (std::size_t I = 0u; I + 1u < SampleCount; ++I)
            {
                const float X0 = TX(static_cast<float>(I) / static_cast<float>(SampleCount - 1u));
                const float X1 = TX(static_cast<float>(I + 1u) / static_cast<float>(SampleCount - 1u));
                const float Y0 = TY(Trace[I]);
                const float Y1 = TY(Trace[I + 1u]);
                const std::array<Point2D, 4u> Quad = {{ { X0, Y0 }, { X1, Y1 }, { X1, BaseY }, { X0, BaseY } }};
                Surface.FillPolygon(Quad, ColorRgba{ 255u, 255u, 255u, 14u });
            }

            InspectorPrimitives::ConstructDashedSegment(Surface, { TX(0.0f), TY(MeanSpeed) }, { TX(1.0f), TY(MeanSpeed) }, ColorRgba{ 255u, 255u, 255u, 55u }, 3.0f, 4.0f, 1.0f);

            const ColorRgba HighInk { 235u, 235u, 232u, 235u };
            const ColorRgba LowInk  { 216u, 86u, 76u, 235u };
            for (std::size_t I = 0u; I + 1u < SampleCount; ++I)
            {
                const float X0 = TX(static_cast<float>(I) / static_cast<float>(SampleCount - 1u));
                const float X1 = TX(static_cast<float>(I + 1u) / static_cast<float>(SampleCount - 1u));
                const float Y0 = TY(Trace[I]);
                const float Y1 = TY(Trace[I + 1u]);
                const bool Below = (0.5f * (Trace[I] + Trace[I + 1u]) < MeanSpeed);
                Surface.StrokeLine({ X0, Y0 }, { X1, Y1 }, Below ? LowInk : HighInk, 1.4f);
            }
            Surface.FillCircle({ TX(1.0f), TY(CurrentSpeed) }, 3.0f, ColorRgba{ 255u, 255u, 255u, 255u });

            const float AxisY = Plot.Bottom() - 10.0f;
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TX(0.0f), AxisY }, 9.2f, InspectorMetrics::DimInk, "-60 s");
            const float MidW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.2f, "-30 s");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TX(0.5f) - MidW * 0.5f, AxisY }, 9.2f, InspectorMetrics::DimInk, "-30 s");
            const float NowW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.2f, "now");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TX(1.0f) - NowW, AxisY }, 9.2f, InspectorMetrics::DimInk, "now");

            const float GridY = Plot.Bottom() + 14.0f;
            const float Gap   = 10.0f;
            const float TileW = std::floor((AW - Gap) * 0.5f);
            const float TileH = 56.0f;
            char MeanBuf[16]{}, GustBuf[16]{}, LullBuf[16]{}, DegBuf[16]{}, BfBuf[16]{}, GfBuf[16]{};
            std::snprintf(MeanBuf, sizeof(MeanBuf), "%.1f", MeanSpeed);
            std::snprintf(GustBuf, sizeof(GustBuf), "%.1f", HiSpeed);
            std::snprintf(LullBuf, sizeof(LullBuf), "%.1f", LoSpeed);
            std::snprintf(DegBuf,  sizeof(DegBuf),  "%.0f\xC2\xB0", std::round(Wind.BearingDegrees));
            std::snprintf(BfBuf,   sizeof(BfBuf),   "%d", Bf.Force);
            std::snprintf(GfBuf,   sizeof(GfBuf),   "%.2f", GustFactor);

            ConstructAnemoTile(Surface, { AX,               GridY,                       TileW, TileH }, MeanBuf,     "m/s",      "MEAN");
            ConstructAnemoTile(Surface, { AX + TileW + Gap, GridY,                       TileW, TileH }, GustBuf,     "m/s",      "GUST");
            ConstructAnemoTile(Surface, { AX,               GridY + (TileH + Gap),       TileW, TileH }, LullBuf,     "m/s",      "LULL");
            ConstructAnemoTile(Surface, { AX + TileW + Gap, GridY + (TileH + Gap),       TileW, TileH }, CompassFrom, DegBuf,     "FROM");
            ConstructAnemoTile(Surface, { AX,               GridY + (TileH + Gap) * 2.f, TileW, TileH }, BfBuf,       "bf",       "FORCE");
            ConstructAnemoTile(Surface, { AX + TileW + Gap, GridY + (TileH + Gap) * 2.f, TileW, TileH }, GfBuf,       "\xC3\x97", "GUST FACTOR");

            CursorY = S.Bottom() + 12.0f;

            // 4. .mp-rail (4 rounded pills: MEAN, GUST, FROM, FORCE) + Reference study caption
            {
                struct RailSpec { std::string Val; const char* Unit; const char* Key; };
                const std::array<RailSpec, 4u> Rail = {{
                    { MeanBuf,     "m/s", "MEAN"  },
                    { GustBuf,     "m/s", "GUST"  },
                    { CompassFrom, "",    "FROM"  },
                    { BfBuf,       "bf",  "FORCE" },
                }};
                const float PillGap = 6.0f;
                const float PillW   = (InnerWidth - PillGap * 3.0f) * 0.25f;
                for (std::size_t RI = 0u; RI < 4u; ++RI)
                {
                    const Rectangle2D Pill { PageLeftX + static_cast<float>(RI) * (PillW + PillGap), CursorY, PillW, 46.0f };
                    Surface.FillRectangle(Pill, ColorRgba{ 22u, 23u, 25u, 255u }, 20.0f);
                    Surface.StrokeRectangle(Pill, ColorRgba{ 255u, 255u, 255u, 15u }, 20.0f, 1.0f);

                    std::string TopTxt = Rail[RI].Val;
                    if (Rail[RI].Unit[0] != '\0')
                    {
                        const float FullW = WorkspaceAppearance::MeasureWeightedTextWidth(
                            Surface, FontWeightClass::Medium, 13.0f, (TopTxt + " " + Rail[RI].Unit).c_str());
                        if (FullW <= Pill.Width - 16.0f) TopTxt += std::string(" ") + Rail[RI].Unit;
                    }
                    WorkspaceAppearance::ConstructTruncatedText(
                        Surface, FontWeightClass::Medium, { Pill.X + 9.0f, Pill.Y + 7.0f }, Pill.Width - 14.0f, 13.0f,
                        ColorRgba{ 238u, 240u, 242u, 255u }, TopTxt);
                    WorkspaceAppearance::ConstructTruncatedText(
                        Surface, FontWeightClass::Regular, { Pill.X + 9.0f, Pill.Y + 25.5f }, Pill.Width - 14.0f, 8.2f,
                        ColorRgba{ 122u, 124u, 128u, 255u }, Rail[RI].Key);
                }
                CursorY += 54.0f;

                CursorY = InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, PageLeftX + 2.0f, CursorY, InnerWidth - 4.0f, 9.8f, 14.2f,
                    ColorRgba{ 133u, 137u, 133u, 255u },
                    "Reference study \xC2\xB7 gust and lull are source-model estimates.");
                CursorY += 12.0f;
            }

            // 5. .world-quick-presence: Enabled + Air shear
            const std::array<InspectorQuickSwitchSpec, 2u> Quick = {{
                { "Enabled",   InspectorSwitchSymbol::Wind,  Entry.VisibilityEnabled, false },
                { "Air shear", InspectorSwitchSymbol::Cycle, Wind.AirShearAdvection,  false },
            }};
            int32_t Clicked = -1;
            CursorY = InspectorPrimitives::ConstructWorldPresenceQuickControls(Surface, PageLeftX, CursorY, InnerWidth, Quick, PageInput, Clicked);
            if (Clicked == 0)
            {
                Entry.VisibilityEnabled = !Entry.VisibilityEnabled;
                Wind.Enabled            = Entry.VisibilityEnabled;
                OutMutated              = true;
            }
            else if (Clicked == 1)
            {
                Wind.AirShearAdvection = !Wind.AirShearAdvection;
                OutMutated             = true;
            }

            // 6. Interactive Tags ("environment", "air") + Notes
            CursorY = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, CursorY, InnerWidth, Instance.Tags, PageInput, OutMutated);
            CursorY = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, CursorY, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
        }
        else
        {
            // ========================================================================================================
            // TAB 2: AIR — Atmospheric modifiers · native draft
            // ========================================================================================================
            const Rectangle2D S { PageLeftX, CursorY, InnerWidth, 490.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, S, "Atmospheric modifiers \xC2\xB7 native draft");

            float FY = S.Y + 72.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6401u, "Shear",      "/km",  "%.2g",   0.0f,  2.0f, Wind.ShearPerKilometer, ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6402u, "Veer",       "d/km", "%.0f", -60.0f, 60.0f, Wind.VeerDegreesPerKm,  ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6403u, "Turbulence", "",     "%.2g",   0.0f,  1.0f, Wind.Turbulence,        ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6404u, "Steadiness", "",     "%.2g",   0.0f,  1.0f, Wind.Steadiness,        ActiveDragId, PageInput, OutMutated);

            // Readout row "Force" / crisp vector em-dash "—"
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, S.Y + 358.0f }, 12.0f, InspectorMetrics::MutedInk, "Force");
            Surface.StrokeLine(
                { BodyX + BodyW - 11.5f, S.Y + 365.5f },
                { BodyX + BodyW - 1.5f,  S.Y + 365.5f },
                InspectorMetrics::MutedInk, 1.35f);

            // 4-line note
            (void)InspectorPrimitives::ConstructWrappedParagraph(
                Surface, BodyX, S.Y + 388.0f, BodyW, 12.2f, 16.5f, InspectorMetrics::MutedInk,
                "Stored atmospheric descriptors for the native mirror. Altitude shear, veer and turbulence are not evaluated by this horizontal 2D field preview.");

            CursorY = S.Bottom() + InspectorMetrics::SectionGap;
        }

        return CursorY;
    });
}

} // namespace Frontier
