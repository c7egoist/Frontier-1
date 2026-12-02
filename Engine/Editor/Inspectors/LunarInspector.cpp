/*============================================================================================================================================
                                                           LUNARINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero Editor parity for Moon (Lunar) Inspector (3 tabs: Overview, Appearance, Position across 6 moon slots + sliding PageCarousel)

#include "Engine/Editor/Inspectors/LunarInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Constants/MathConstants.h"
#include "Engine/GeometricRaster/Atmosphere/CelestialEphemerisSolver.h"
#include "Engine/GeometricRaster/Atmosphere/LunarStarfieldSequence.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier
{

namespace
{

constexpr uint32_t RefSkyChartDragId  = 7870u;
constexpr uint32_t PosSphereDragId    = 7871u;
constexpr uint32_t CatStripDragId     = 7872u;
constexpr uint32_t RefAzSliderId      = 7873u;
constexpr uint32_t RefAltSliderId     = 7874u;
constexpr uint32_t RefSpinSliderId    = 7875u;
constexpr uint32_t RefTiltSliderId    = 7876u;

constexpr std::array<const char*, 6u> kMoonPresetNames = {{
    "Luna", "Ember", "Glacier", "Sulfur", "Shroud", "Shard"
}};

constexpr std::array<const char*, 16u> kCompassPoints = {{
    "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
    "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"
}};

[[nodiscard]] uint8_t ClampByteLu(float V) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(V), 0l, 255l));
}

[[nodiscard]] float SmoothStepLu(float Edge0, float Edge1, float X) noexcept
{
    const float T = std::clamp((X - Edge0) / std::max(1.0e-5f, Edge1 - Edge0), 0.0f, 1.0f);
    return T * T * (3.0f - 2.0f * T);
}

[[nodiscard]] const char* CompassDirection16(float AzimuthDeg) noexcept
{
    const float Wrapped = std::fmod(std::fmod(AzimuthDeg, 360.0f) + 360.0f, 360.0f);
    const std::size_t Idx = static_cast<std::size_t>(std::lround(Wrapped / 22.5f)) % 16u;
    return kCompassPoints[Idx];
}

[[nodiscard]] float LunarIllumination01(float Phase01) noexcept
{
    return 0.5f * (1.0f - std::cos(Phase01 * Constants::TauFloat));
}

[[nodiscard]] bool MoonConfigsMatch(
    const GeometricRaster::LunarBodyConfiguration& A,
    const GeometricRaster::LunarBodyConfiguration& B) noexcept
{
    return A.Visible == B.Visible &&
           A.FollowSkyOppositeSun == B.FollowSkyOppositeSun &&
           A.SurfacePreset == B.SurfacePreset &&
           A.HasAtmosphere == B.HasAtmosphere &&
           std::fabs(A.SynodicPhaseFraction - B.SynodicPhaseFraction) < 1.0e-5f &&
           std::fabs(A.BrightnessMultiplier - B.BrightnessMultiplier) < 1.0e-5f &&
           std::fabs(A.HaloGlowMultiplier - B.HaloGlowMultiplier) < 1.0e-5f &&
           std::fabs(A.AngularDiameterDegrees - B.AngularDiameterDegrees) < 1.0e-5f &&
           std::fabs(A.AzimuthDegrees - B.AzimuthDegrees) < 1.0e-4f &&
           std::fabs(A.ElevationDegrees - B.ElevationDegrees) < 1.0e-4f &&
           std::fabs(A.SurfaceRollDegrees - B.SurfaceRollDegrees) < 1.0e-4f &&
           std::fabs(A.SurfacePitchDegrees - B.SurfacePitchDegrees) < 1.0e-4f &&
           std::fabs(A.AtmosphereIntensity - B.AtmosphereIntensity) < 1.0e-5f &&
           std::fabs(A.AtmosphereThicknessScale - B.AtmosphereThicknessScale) < 1.0e-5f &&
           std::fabs(A.AtmosphereTint.R - B.AtmosphereTint.R) < 1.0e-4f &&
           std::fabs(A.AtmosphereTint.G - B.AtmosphereTint.G) < 1.0e-4f &&
           std::fabs(A.AtmosphereTint.B - B.AtmosphereTint.B) < 1.0e-4f;
}

void SampleLunarAtlasBilinear(
    const std::vector<uint8_t>& Atlas,
    uint32_t PresetIdx, float U, float V,
    float& OutR, float& OutG, float& OutB) noexcept
{
    const uint32_t W          = GeometricRaster::LunarStarfieldSequence::AtlasTileWidthPx;
    const uint32_t H          = GeometricRaster::LunarStarfieldSequence::AtlasTileHeightPx;
    const uint32_t SafePreset = std::min(PresetIdx, GeometricRaster::LunarStarfieldSequence::AtlasPresetCount - 1u);
    const std::size_t ExpectedSize = static_cast<std::size_t>(W) * H * GeometricRaster::LunarStarfieldSequence::AtlasPresetCount * 4u;
    if (Atlas.size() < ExpectedSize)
    {
        OutR = 200.0f; OutG = 196.0f; OutB = 188.0f;
        return;
    }

    const float WrappedU = U - std::floor(U);
    const float ClampedV = std::clamp(V, 0.0f, 1.0f);
    const float FX       = WrappedU * static_cast<float>(W) - 0.5f;
    const float FY       = ClampedV * static_cast<float>(H) - 0.5f;
    const int32_t X0     = ((static_cast<int32_t>(std::floor(FX)) % static_cast<int32_t>(W)) + static_cast<int32_t>(W)) % static_cast<int32_t>(W);
    const int32_t X1     = (X0 + 1) % static_cast<int32_t>(W);
    const int32_t Y0     = std::clamp(static_cast<int32_t>(std::floor(FY)), 0, static_cast<int32_t>(H) - 1);
    const int32_t Y1     = std::min(Y0 + 1, static_cast<int32_t>(H) - 1);
    const float TX       = std::clamp(FX - std::floor(FX), 0.0f, 1.0f);
    const float TY       = std::clamp(FY - std::floor(FY), 0.0f, 1.0f);

    const std::size_t TileRowOff = static_cast<std::size_t>(SafePreset) * H;
    const auto Fetch = [&](int32_t X, int32_t Y, uint32_t C) noexcept -> float
    {
        return static_cast<float>(Atlas[((TileRowOff + static_cast<std::size_t>(Y)) * W + static_cast<std::size_t>(X)) * 4u + C]);
    };
    const auto Bilerp = [&](uint32_t C) noexcept -> float
    {
        const float Top = Fetch(X0, Y0, C) + (Fetch(X1, Y0, C) - Fetch(X0, Y0, C)) * TX;
        const float Bot = Fetch(X0, Y1, C) + (Fetch(X1, Y1, C) - Fetch(X0, Y1, C)) * TX;
        return Top + (Bot - Top) * TY;
    };

    OutR = Bilerp(0u);
    OutG = Bilerp(1u);
    OutB = Bilerp(2u);
}

void DrawDashedCircle(
    PixelSpace& Surface, Point2D Center, float Radius,
    ColorRgba Ink, int Segments = 56, float StrokeW = 1.0f) noexcept
{
    for (int I = 0; I < Segments; I += 2)
    {
        const float A0 = static_cast<float>(I) / static_cast<float>(Segments) * Constants::TauFloat;
        const float A1 = static_cast<float>(I + 1) / static_cast<float>(Segments) * Constants::TauFloat;
        Surface.StrokeLine(
            { Center.X + std::cos(A0) * Radius, Center.Y + std::sin(A0) * Radius },
            { Center.X + std::cos(A1) * Radius, Center.Y + std::sin(A1) * Radius },
            Ink, StrokeW);
    }
}

void DrawCrescentMoonGlyph(PixelSpace& Surface, Point2D Center, ColorRgba Ink, ColorRgba BgFill) noexcept
{
    Surface.FillCircle(Center, 4.4f, Ink);
    Surface.FillCircle({ Center.X + 2.2f, Center.Y - 1.3f }, 3.8f, BgFill);
}

void DrawSunRaysMark(PixelSpace& Surface, Point2D Center, ColorRgba Ink) noexcept
{
    Surface.StrokeCircle(Center, 2.8f, Ink, 1.2f);
    for (int I = 0; I < 8; ++I)
    {
        const float A = static_cast<float>(I) * (Constants::TauFloat / 8.0f);
        Surface.StrokeLine(
            { Center.X + std::cos(A) * 4.2f, Center.Y + std::sin(A) * 4.2f },
            { Center.X + std::cos(A) * 5.8f, Center.Y + std::sin(A) * 5.8f },
            Ink, 1.1f);
    }
}

void DrawUvTargetMark(PixelSpace& Surface, Point2D Center, ColorRgba Ink) noexcept
{
    Surface.StrokeCircle(Center, 5.0f, Ink, 1.15f);
    Surface.FillCircle(Center, 2.2f, Ink);
}

void DrawExpandCornerGlyph(PixelSpace& Surface, Point2D TopRight, ColorRgba Ink) noexcept
{
    const Point2D Tip { TopRight.X, TopRight.Y };
    Surface.StrokeLine({ Tip.X - 5.5f, Tip.Y + 5.5f }, Tip, Ink, 1.1f);
    Surface.StrokeLine({ Tip.X - 3.5f, Tip.Y }, Tip, Ink, 1.1f);
    Surface.StrokeLine({ Tip.X, Tip.Y + 3.5f }, Tip, Ink, 1.1f);
}

// Compact full-width slider used inside CelestialReferenceCards (.cel-ref-card)
[[nodiscard]] float ConstructCompactRefSlider(
    PixelSpace&             Surface,
    float                   LeftX,
    float                   TopY,
    float                   Width,
    uint32_t                ControlId,
    const char*             Label,
    const char*             ValueText,
    float                   MinVal,
    float                   MaxVal,
    float&                  InOutVal,
    uint32_t&               InOutActiveDragId,
    const PaneInputReading& Input,
    bool&                   OutMutated) noexcept
{
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftX, TopY }, 9.6f, InspectorMetrics::MutedInk, Label);
    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 9.8f, ValueText);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { LeftX + Width - VW, TopY }, 9.8f, ColorRgba{ 226u, 228u, 232u, 255u }, ValueText);

    const Rectangle2D Track { LeftX, TopY + 15.0f, Width, 16.0f };
    InspectorPrimitives::RegisterInteractiveRect(Track);
    const Point2D Cur { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    if (Input.PrimaryPointer.Enabled)
    {
        if (Input.PrimaryPointer.Pressed && Track.Contains(Cur) && InOutActiveDragId == 0u)
        {
            InOutActiveDragId = ControlId;
        }
        if (InOutActiveDragId == ControlId)
        {
            if (Input.PrimaryPointer.Down)
            {
                const float T    = std::clamp((Cur.X - (Track.X + 8.0f)) / std::max(1.0f, Track.Width - 16.0f), 0.0f, 1.0f);
                const float Next = std::round(MinVal + T * (MaxVal - MinVal));
                if (std::fabs(Next - InOutVal) > 1.0e-3f)
                {
                    InOutVal   = Next;
                    OutMutated = true;
                }
            }
            else
            {
                InOutActiveDragId = 0u;
            }
        }
    }

    Surface.FillRectangle(Track, ColorRgba{ 41u, 42u, 45u, 255u }, 8.0f);
    const float Frac  = std::clamp((InOutVal - MinVal) / std::max(1.0e-5f, MaxVal - MinVal), 0.0f, 1.0f);
    const float KnobX = Track.X + 8.0f + Frac * (Track.Width - 16.0f);
    if (KnobX > Track.X + 4.0f)
    {
        Surface.FillRectangle({ Track.X, Track.Y, KnobX - Track.X + 6.0f, Track.Height }, ColorRgba{ 62u, 64u, 70u, 255u }, 8.0f);
    }
    Surface.FillCircle({ KnobX, Track.Center().Y }, 7.0f, ColorRgba{ 238u, 238u, 240u, 255u });
    return Track.Bottom() + 10.0f;
}

} // namespace

void LunarInspector::RasterizeLunarGlobe(
    InspectorPreviewSurface&                      Target,
    const GeometricRaster::LunarBodyConfiguration& Moon,
    uint32_t                                      WidthPx,
    uint32_t                                      HeightPx,
    float                                         DiscRadiusPx,
    bool                                          ApplyPhaseShadow,
    bool                                          IncludeNightBackdrop,
    uint8_t                                       OverridePresetIndex)
{
    const uint8_t Preset = (OverridePresetIndex < 6u) ? OverridePresetIndex : static_cast<uint8_t>(Moon.SurfacePreset);
    const bool    UseRollPitch = (OverridePresetIndex >= 6u);
    const float   EffRoll      = UseRollPitch ? Moon.SurfaceRollDegrees  : 0.0f;
    const float   EffPitch     = UseRollPitch ? Moon.SurfacePitchDegrees : 0.0f;
    const bool    UseAir       = IncludeNightBackdrop && Moon.HasAtmosphere;
    const ColorRgba AirSrgb    = InspectorPrimitives::EncodeLinearRgbToSrgb8(Moon.AtmosphereTint);

    uint64_t Key = 0x104A0019ull ^ (static_cast<uint64_t>(Preset) << 8u);
    Key = InspectorPrimitives::MixRevisionU64(Key, (ApplyPhaseShadow ? 1ull : 0ull) | (IncludeNightBackdrop ? 2ull : 0ull) | (UseAir ? 4ull : 0ull));
    Key = InspectorPrimitives::MixRevisionFloat(Key, ApplyPhaseShadow ? Moon.SynodicPhaseFraction : 0.5f);
    Key = InspectorPrimitives::MixRevisionFloat(Key, IncludeNightBackdrop ? Moon.BrightnessMultiplier : 1.6f);
    Key = InspectorPrimitives::MixRevisionFloat(Key, IncludeNightBackdrop ? Moon.HaloGlowMultiplier   : 0.0f);
    Key = InspectorPrimitives::MixRevisionFloat(Key, EffRoll);
    Key = InspectorPrimitives::MixRevisionFloat(Key, EffPitch);
    Key = InspectorPrimitives::MixRevisionFloat(Key, DiscRadiusPx);
    if (UseAir)
    {
        Key = InspectorPrimitives::MixRevisionFloat(Key, Moon.AtmosphereIntensity);
        Key = InspectorPrimitives::MixRevisionFloat(Key, Moon.AtmosphereThicknessScale);
        Key = InspectorPrimitives::MixRevisionU64(Key, (static_cast<uint64_t>(AirSrgb.Red) << 16u) | (static_cast<uint64_t>(AirSrgb.Green) << 8u) | AirSrgb.Blue);
    }

    Target.EnsureUpdated(Key, WidthPx, HeightPx, [&](std::vector<uint8_t>& Pixels)
    {
        const auto& Atlas = GeometricRaster::LunarStarfieldSequence::QueryLunarSurfaceAtlasRgba8();
        const float Cx    = static_cast<float>(WidthPx) * 0.5f;
        const float Cy    = static_cast<float>(HeightPx) * 0.5f;

        // 1:1 MoonGlobe.jsx lighting & rotation frame
        const float RollRad  = EffRoll  * Constants::DegToRadFloat;
        const float PitchRad = EffPitch * Constants::DegToRadFloat;
        const float CR = std::cos(RollRad),  SR = std::sin(RollRad);
        const float CP = std::cos(PitchRad), SP = std::sin(PitchRad);

        const float PhaseAngle = (ApplyPhaseShadow ? Moon.SynodicPhaseFraction : 0.5f) * Constants::TauFloat;
        const float LX   = std::sin(PhaseAngle);
        const float LZ   = -std::cos(PhaseAngle);
        const float Gain = IncludeNightBackdrop
            ? std::min(1.45f, 0.55f + 0.32f * Moon.BrightnessMultiplier)
            : 1.06f;

        const float HaloFactor  = (IncludeNightBackdrop && Moon.HaloGlowMultiplier > 0.0f) ? (1.25f + Moon.HaloGlowMultiplier * 0.9f) : 1.0f;
        const float HaloReach   = DiscRadiusPx * HaloFactor;
        const float HaloLit     = ApplyPhaseShadow ? (0.25f + 0.75f * LunarIllumination01(Moon.SynodicPhaseFraction)) : 1.0f;
        const float HaloPeak    = std::min(0.75f, 0.14f * Moon.BrightnessMultiplier * std::min(1.5f, Moon.HaloGlowMultiplier)) * HaloLit;

        const float AirRimExt   = UseAir ? (0.06f + 0.07f * Moon.AtmosphereThicknessScale) : 0.0f;
        const float AirOuter    = DiscRadiusPx * (1.0f + AirRimExt);
        const float AirRimAlpha = UseAir ? std::min(0.90f, 0.55f * Moon.AtmosphereIntensity) : 0.0f;
        const float AirLimbStr  = UseAir ? std::min(1.00f, 0.60f * Moon.AtmosphereIntensity) : 0.0f;

        // Base fill + Night sky gradient (#04070f -> #0b1426 -> #16213a)
        for (uint32_t Y = 0u; Y < HeightPx; ++Y)
        {
            const float V = static_cast<float>(Y) / std::max(1.0f, static_cast<float>(HeightPx - 1u));
            float SkyR = 0.0f, SkyG = 0.0f, SkyB = 0.0f;
            if (IncludeNightBackdrop)
            {
                if (V < 0.75f)
                {
                    const float T = V / 0.75f;
                    SkyR = 4.0f  + (11.0f - 4.0f)  * T;
                    SkyG = 7.0f  + (20.0f - 7.0f)  * T;
                    SkyB = 15.0f + (38.0f - 15.0f) * T;
                }
                else
                {
                    const float T = (V - 0.75f) / 0.25f;
                    SkyR = 11.0f + (22.0f - 11.0f) * T;
                    SkyG = 20.0f + (33.0f - 20.0f) * T;
                    SkyB = 38.0f + (58.0f - 38.0f) * T;
                }
            }

            for (uint32_t X = 0u; X < WidthPx; ++X)
            {
                const float DX = static_cast<float>(X) + 0.5f - Cx;
                const float DY = static_cast<float>(Y) + 0.5f - Cy;
                const float D  = std::sqrt(DX * DX + DY * DY);

                float R = SkyR, G = SkyG, B = SkyB;
                float A = IncludeNightBackdrop ? 255.0f : 0.0f;

                if (IncludeNightBackdrop && HaloPeak > 1.0e-3f && D < HaloReach)
                {
                    const float HT = 1.0f - std::clamp((D - DiscRadiusPx * 0.9f) / std::max(1.0f, HaloReach - DiscRadiusPx * 0.9f), 0.0f, 1.0f);
                    const float HA = HaloPeak * HT * HT;
                    R = R * (1.0f - HA) + 214.0f * HA;
                    G = G * (1.0f - HA) + 226.0f * HA;
                    B = B * (1.0f - HA) + 255.0f * HA;
                }

                if (UseAir && D < AirOuter && D >= DiscRadiusPx * 0.96f)
                {
                    const float AT = std::clamp((D - DiscRadiusPx * 0.97f) / std::max(1.0f, AirOuter - DiscRadiusPx * 0.97f), 0.0f, 1.0f);
                    const float AA = AirRimAlpha * std::pow(1.0f - AT, 1.85f);
                    R = R * (1.0f - AA) + static_cast<float>(AirSrgb.Red)   * AA;
                    G = G * (1.0f - AA) + static_cast<float>(AirSrgb.Green) * AA;
                    B = B * (1.0f - AA) + static_cast<float>(AirSrgb.Blue)  * AA;
                    A = std::max(A, AA * 255.0f);
                }

                const std::size_t Off = (static_cast<std::size_t>(Y) * WidthPx + X) * 4u;
                Pixels[Off + 0u] = ClampByteLu(R);
                Pixels[Off + 1u] = ClampByteLu(G);
                Pixels[Off + 2u] = ClampByteLu(B);
                Pixels[Off + 3u] = ClampByteLu(A);
            }
        }

        // Fixed 70-star scatter matching MoonGlobe.jsx (Seed = 7, Lehmer LCG)
        if (IncludeNightBackdrop)
        {
            uint64_t Seed = 7ull;
            auto Next01 = [&Seed]() noexcept -> float
            {
                Seed = (Seed * 16807ull) % 2147483647ull;
                return static_cast<float>(Seed) / 2147483647.0f;
            };
            for (int I = 0; I < 70; ++I)
            {
                const int   SX   = std::clamp(static_cast<int>(Next01() * static_cast<float>(WidthPx)),  0, static_cast<int>(WidthPx)  - 2);
                const int   SY   = std::clamp(static_cast<int>(Next01() * static_cast<float>(HeightPx) * 0.85f), 0, static_cast<int>(HeightPx) - 2);
                const float SA   = 0.25f + Next01() * 0.55f;
                const bool  Wide = (Next01() < 0.15f);
                const bool  Tall = (Next01() < 0.15f);
                for (int DY = 0; DY <= (Tall ? 1 : 0); ++DY)
                {
                    for (int DX = 0; DX <= (Wide ? 1 : 0); ++DX)
                    {
                        const std::size_t Off = (static_cast<std::size_t>(SY + DY) * WidthPx + static_cast<std::size_t>(SX + DX)) * 4u;
                        Pixels[Off + 0u] = ClampByteLu(static_cast<float>(Pixels[Off + 0u]) * (1.0f - SA) + 220.0f * SA);
                        Pixels[Off + 1u] = ClampByteLu(static_cast<float>(Pixels[Off + 1u]) * (1.0f - SA) + 230.0f * SA);
                        Pixels[Off + 2u] = ClampByteLu(static_cast<float>(Pixels[Off + 2u]) * (1.0f - SA) + 255.0f * SA);
                    }
                }
            }
        }

        // Lit 3D textured lunar sphere
        const int X0 = std::max(0, static_cast<int>(std::floor(Cx - DiscRadiusPx - 1.5f)));
        const int X1 = std::min(static_cast<int>(WidthPx) - 1,  static_cast<int>(std::ceil(Cx + DiscRadiusPx + 1.5f)));
        const int Y0 = std::max(0, static_cast<int>(std::floor(Cy - DiscRadiusPx - 1.5f)));
        const int Y1 = std::min(static_cast<int>(HeightPx) - 1, static_cast<int>(std::ceil(Cy + DiscRadiusPx + 1.5f)));

        for (int Y = Y0; Y <= Y1; ++Y)
        {
            for (int X = X0; X <= X1; ++X)
            {
                const float NX = (static_cast<float>(X) + 0.5f - Cx) / std::max(1.0f, DiscRadiusPx);
                const float NY = -(static_cast<float>(Y) + 0.5f - Cy) / std::max(1.0f, DiscRadiusPx);
                const float D2 = NX * NX + NY * NY;
                if (D2 > 1.0f) continue;

                const float NZ = std::sqrt(std::max(0.0f, 1.0f - D2));
                const float X1B = NX * CR + NY * SR;
                const float Y1B = -NX * SR + NY * CR;
                const float Y2B = Y1B * CP - NZ * SP;
                const float Z2B = Y1B * SP + NZ * CP;

                const float U = 0.5f + std::atan2(X1B, Z2B) / Constants::TauFloat;
                const float V = 0.5f - std::asin(std::clamp(Y2B, -1.0f, 1.0f)) / Constants::PiFloat;
                float TexR = 180.0f, TexG = 180.0f, TexB = 180.0f;
                SampleLunarAtlasBilinear(Atlas, Preset, U, V, TexR, TexG, TexB);

                const float Facing = NX * LX + NZ * LZ;
                const float PhaseShade = ApplyPhaseShadow
                    ? (0.038f + 0.962f * SmoothStepLu(-0.06f, 0.12f, Facing) * (0.45f + 0.55f * std::max(0.0f, Facing)))
                    : 1.0f;
                const float Shade = PhaseShade * (0.62f + 0.38f * NZ) * Gain;
                const float Limb  = AirLimbStr * std::pow(1.0f - NZ, 2.5f);
                const float Edge  = std::clamp((1.0f - std::sqrt(D2)) * DiscRadiusPx * 1.25f, 0.0f, 1.0f);

                const float LitR = std::min(255.0f, TexR * Shade + static_cast<float>(AirSrgb.Red)   * Limb);
                const float LitG = std::min(255.0f, TexG * Shade + static_cast<float>(AirSrgb.Green) * Limb);
                const float LitB = std::min(255.0f, TexB * Shade + static_cast<float>(AirSrgb.Blue)  * Limb);

                const std::size_t Off = (static_cast<std::size_t>(Y) * WidthPx + static_cast<std::size_t>(X)) * 4u;
                if (IncludeNightBackdrop || Pixels[Off + 3u] > 0u)
                {
                    Pixels[Off + 0u] = ClampByteLu(static_cast<float>(Pixels[Off + 0u]) * (1.0f - Edge) + LitR * Edge);
                    Pixels[Off + 1u] = ClampByteLu(static_cast<float>(Pixels[Off + 1u]) * (1.0f - Edge) + LitG * Edge);
                    Pixels[Off + 2u] = ClampByteLu(static_cast<float>(Pixels[Off + 2u]) * (1.0f - Edge) + LitB * Edge);
                    Pixels[Off + 3u] = ClampByteLu(std::max(static_cast<float>(Pixels[Off + 3u]), Edge * 255.0f));
                }
                else
                {
                    Pixels[Off + 0u] = ClampByteLu(LitR);
                    Pixels[Off + 1u] = ClampByteLu(LitG);
                    Pixels[Off + 2u] = ClampByteLu(LitB);
                    Pixels[Off + 3u] = ClampByteLu(Edge * 255.0f);
                }
            }
        }
    });
}

void LunarInspector::RasterizeLunarAtlasMap(
    InspectorPreviewSurface& Target,
    uint8_t                  PresetIndex,
    float                    SynodicPhase,
    bool                     ShowTerminator)
{
    uint64_t Key = 0x104AA71Aull ^ static_cast<uint64_t>(PresetIndex);
    Key = InspectorPrimitives::MixRevisionU64(Key, ShowTerminator ? 1ull : 0ull);
    Key = InspectorPrimitives::MixRevisionFloat(Key, ShowTerminator ? SynodicPhase : 0.5f);

    constexpr uint32_t W = 384u;
    constexpr uint32_t H = 200u;
    Target.EnsureUpdated(Key, W, H, [&](std::vector<uint8_t>& Pixels)
    {
        const auto& Atlas = GeometricRaster::LunarStarfieldSequence::QueryLunarSurfaceAtlasRgba8();
        const float SubSolarLonDeg = (0.5f - SynodicPhase) * 360.0f;

        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            const float V      = static_cast<float>(Y) / static_cast<float>(H - 1u);
            const float LatRad = (0.5f - V) * Constants::PiFloat * 0.85f;
            for (uint32_t X = 0u; X < W; ++X)
            {
                // Near-side selenographic window [-90°..+90°] maps to atlas U [0.25..0.75]
                const float MapFrac = static_cast<float>(X) / static_cast<float>(W - 1u);
                const float LonDeg  = -90.0f + MapFrac * 180.0f;
                const float AtlasU  = 0.25f + MapFrac * 0.50f;

                float TexR = 140.0f, TexG = 144.0f, TexB = 152.0f;
                SampleLunarAtlasBilinear(Atlas, PresetIndex, AtlasU, V, TexR, TexG, TexB);

                // Deep obsidian-indigo selenographic tint matching moon.js Atlas
                float R = 9.0f  + TexR * 0.068f;
                float G = 12.0f + TexG * 0.078f;
                float B = 19.0f + TexB * 0.105f;

                if (ShowTerminator)
                {
                    const float DLonRad = (LonDeg - SubSolarLonDeg) * Constants::DegToRadFloat;
                    const float CosInc  = std::cos(LatRad) * std::cos(DLonRad);
                    const float Lit     = SmoothStepLu(-0.06f, 0.06f, CosInc);
                    const float Gain    = 0.44f + 0.66f * Lit;
                    R *= Gain; G *= Gain; B *= Gain;
                }

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteLu(R);
                Pixels[Off + 1u] = ClampByteLu(G);
                Pixels[Off + 2u] = ClampByteLu(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

float LunarInspector::Construct(
    PixelSpace&             Surface,
    float                   LeftX,
    float                   TopY,
    float                   InnerWidth,
    OutlinerRecordEntry&    Entry,
    LunarInstanceData&      Instance,
    uint32_t                DisplayOrdinal,
    const PaneInputReading& Input,
    bool&                   OutMutated,
    bool&                   OutPageSwitched)
{
    const GeometricRaster::SolarCelestialConfiguration DefaultSolar {};
    return Construct(Surface, LeftX, TopY, InnerWidth, Entry, Instance, DefaultSolar, DisplayOrdinal, Input, OutMutated, OutPageSwitched);
}

float LunarInspector::Construct(
    PixelSpace&                                         Surface,
    float                                               LeftX,
    float                                               TopY,
    float                                               InnerWidth,
    OutlinerRecordEntry&                                Entry,
    LunarInstanceData&                                  Instance,
    const GeometricRaster::SolarCelestialConfiguration& Solar,
    uint32_t                                            DisplayOrdinal,
    const PaneInputReading&                             Input,
    bool&                                               OutMutated,
    bool&                                               OutPageSwitched)
{
    // Initialize 6-slot bank if constructed standalone without AccessLunar
    if (!Instance.SlotsInitialized)
    {
        for (uint32_t S = 0u; S < 6u; ++S)
        {
            Instance.Slots[S]                          = Instance.Moon;
            Instance.Slots[S].SurfacePreset            = static_cast<GeometricRaster::LunarSurfacePreset>(S);
            Instance.Slots[S].AtmosphereIntensity      = 1.0f;
            Instance.Slots[S].AtmosphereThicknessScale = 1.0f;
            Instance.Slots[S].AtmosphereTint           = { 0.3467f, 0.5520f, 1.0000f };
        }
        Instance.ActiveSlotIndex  = std::min<uint32_t>(DisplayOrdinal, 5u);
        Instance.Slots[Instance.ActiveSlotIndex] = Instance.Moon;
        Instance.SlotsInitialized = true;
    }
    else if (!HasObservedMoon || !MoonConfigsMatch(Instance.Moon, LastObservedMoon))
    {
        // Honor external C++ mutations to Instance.Moon seamlessly
        Instance.Slots[std::min<uint32_t>(Instance.ActiveSlotIndex, 5u)] = Instance.Moon;
    }

    static constexpr std::array<const char*, 3u> Pages = {{ "Overview", "Appearance", "Position" }};
    const float CursorY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    const float FinalBottomY = InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, CursorY, InnerWidth,
        static_cast<uint32_t>(Pages.size()),
        Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIndex, float PageLeftX, const PaneInputReading& PageInput) -> float
    {
        uint32_t& ActiveSlot = Instance.ActiveSlotIndex;
        ActiveSlot           = std::min<uint32_t>(ActiveSlot, 5u);
        auto&     Moon       = Instance.Slots[ActiveSlot];

        float         Y      = CursorY;
        const float   PadX   = InspectorMetrics::SectionPadX;
        const float   BodyX  = PageLeftX + PadX;
        const float   BodyW  = std::max(100.0f, InnerWidth - PadX * 2.0f);
        const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };

        if (PageIndex == 0u)
        {
            // ── TAB 1: OVERVIEW ──────────────────────────────────────────────────────────
            // 1. Card: Moon slot (h = 138, inline select dropdown Moon 1..6)
            const Rectangle2D SlotCard { PageLeftX, Y, InnerWidth, 138.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, SlotCard, "Moon slot");

            const Rectangle2D SlotPill { BodyX + BodyW - 102.0f, SlotCard.Y + 17.0f, 102.0f, 28.0f };
            InspectorPrimitives::RegisterInteractiveRect(SlotPill);
            const bool PillHov = PageInput.PrimaryPointer.Enabled && SlotPill.Contains(Cursor);
            Surface.FillRectangle(SlotPill, PillHov ? ColorRgba{ 24u, 24u, 26u, 255u } : ColorRgba{ 16u, 16u, 16u, 255u }, 14.0f);
            Surface.StrokeRectangle(SlotPill, ColorRgba{ 255u, 255u, 255u, 18u }, 14.0f, 1.0f);

            char SlotShort[24]{};
            std::snprintf(SlotShort, sizeof(SlotShort), "Moon %u", ActiveSlot + 1u);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { SlotPill.X + 14.0f, SlotPill.Y + 7.5f }, 11.4f, InspectorMetrics::HeadingInk, SlotShort);
            const Point2D Ch { SlotPill.Right() - 14.0f, SlotPill.Center().Y + 0.5f };
            Surface.StrokeLine({ Ch.X - 3.5f, Ch.Y - 1.5f }, { Ch.X, Ch.Y + 2.0f }, InspectorMetrics::HeadingInk, 1.4f);
            Surface.StrokeLine({ Ch.X, Ch.Y + 2.0f }, { Ch.X + 3.5f, Ch.Y - 1.5f }, InspectorMetrics::HeadingInk, 1.4f);

            if (PillHov && PageInput.PrimaryPointer.Pressed)
            {
                SlotMenuOpen = !SlotMenuOpen;
            }

            (void)InspectorPrimitives::ConstructWrappedParagraph(
                Surface, BodyX, SlotCard.Y + 68.0f, BodyW, 11.4f, 16.5f, InspectorMetrics::MutedInk,
                "Six moons can be up at once; every card edits the slot chosen here.");

            if (SlotMenuOpen)
            {
                const Rectangle2D MenuBox { BodyX + BodyW - 148.0f, SlotPill.Bottom() + 4.0f, 148.0f, 6.0f * 26.0f + 8.0f };
                InspectorPrimitives::RegisterInteractiveRect(MenuBox);
                Surface.FillRectangle(MenuBox, ColorRgba{ 22u, 22u, 25u, 252u }, 10.0f);
                Surface.StrokeRectangle(MenuBox, ColorRgba{ 255u, 255u, 255u, 32u }, 10.0f, 1.0f);
                for (uint32_t S = 0u; S < 6u; ++S)
                {
                    const Rectangle2D RowR { MenuBox.X + 4.0f, MenuBox.Y + 4.0f + static_cast<float>(S) * 26.0f, MenuBox.Width - 8.0f, 24.0f };
                    const bool        RHov = PageInput.PrimaryPointer.Enabled && RowR.Contains(Cursor);
                    const bool        RSel = (S == ActiveSlot);
                    if (RSel || RHov)
                    {
                        Surface.FillRectangle(RowR, RSel ? ColorRgba{ 46u, 52u, 64u, 255u } : ColorRgba{ 36u, 36u, 40u, 255u }, 6.0f);
                    }
                    const uint32_t PresetIdx = std::min<uint32_t>(static_cast<uint32_t>(Instance.Slots[S].SurfacePreset), 5u);
                    char OptLbl[40]{};
                    std::snprintf(OptLbl, sizeof(OptLbl), "Moon %u \xC2\xB7 %s", S + 1u, kMoonPresetNames[PresetIdx]);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, RSel ? FontWeightClass::Medium : FontWeightClass::Regular,
                        { RowR.X + 8.0f, RowR.Y + 5.5f }, 10.4f,
                        RSel ? ColorRgba{ 242u, 244u, 248u, 255u } : InspectorMetrics::HeadingInk, OptLbl);
                    if (RHov && PageInput.PrimaryPointer.Pressed)
                    {
                        Instance.ActiveSlotIndex = S;
                        SlotMenuOpen             = false;
                        OutMutated               = true;
                    }
                }
                if (PageInput.PrimaryPointer.Pressed && !SlotPill.Contains(Cursor) && !MenuBox.Contains(Cursor))
                {
                    SlotMenuOpen = false;
                }
            }

            Y = SlotCard.Bottom() + InspectorMetrics::SectionGap;

            // ── 2. Reference Moon Study (Duo + Atlas + Sky track + Rail + Illumination) ──
            const float Illum01  = LunarIllumination01(Moon.SynodicPhaseFraction);
            const float IllumPct = Illum01 * 100.0f;
            const float LuxEst   = 0.35f * (Moon.BrightnessMultiplier / 1.60f) * Illum01;
            const bool  IsUp     = Moon.ElevationDegrees >= 0.0f;
            const char* BearingC = CompassDirection16(Moon.AzimuthDegrees);

            // 2a. Duo stat cards: "Above horizon 28°" | "Moonlight 0.30 lx"
            {
                const float DuoGap = 8.0f;
                const float DuoW   = std::floor((InnerWidth - DuoGap) * 0.5f);
                const float DuoH   = 68.0f;
                const Rectangle2D LeftDuo  { PageLeftX, Y, DuoW, DuoH };
                const Rectangle2D RightDuo { PageLeftX + DuoW + DuoGap, Y, InnerWidth - DuoW - DuoGap, DuoH };
                for (const Rectangle2D& C : { LeftDuo, RightDuo })
                {
                    Surface.FillRectangle(C, ColorRgba{ 27u, 27u, 29u, 255u }, 14.0f);
                    Surface.StrokeRectangle(C, ColorRgba{ 255u, 255u, 255u, 12u }, 14.0f, 1.0f);
                }

                const Point2D BL { LeftDuo.X + 20.0f, LeftDuo.Y + 20.0f };
                Surface.FillCircle(BL, 10.0f, IsUp ? ColorRgba{ 26u, 52u, 36u, 255u } : ColorRgba{ 54u, 42u, 26u, 255u });
                if (IsUp)
                {
                    const std::array<Point2D, 3u> Chk = {{ { BL.X - 3.6f, BL.Y + 0.2f }, { BL.X - 0.8f, BL.Y + 3.0f }, { BL.X + 4.0f, BL.Y - 2.6f } }};
                    Surface.StrokePolyline(Chk, InspectorMetrics::QuickActiveGreen, 1.5f, false);
                }
                else
                {
                    Surface.StrokeLine({ BL.X - 3.5f, BL.Y }, { BL.X + 3.5f, BL.Y }, ColorRgba{ 232u, 178u, 96u, 255u }, 1.5f);
                }
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftDuo.X + 12.0f, LeftDuo.Y + 37.0f }, 9.8f, InspectorMetrics::MutedInk, IsUp ? "Above" : "Below");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftDuo.X + 12.0f, LeftDuo.Y + 49.0f }, 9.8f, InspectorMetrics::MutedInk, "horizon");

                char AltNum[16]{};
                std::snprintf(AltNum, sizeof(AltNum), "%.0f", Moon.ElevationDegrees);
                const float DegW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 12.0f, "\xC2\xB0");
                const float AltW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 23.0f, AltNum);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { LeftDuo.Right() - 12.0f - DegW - AltW, LeftDuo.Y + 35.0f }, 23.0f, ColorRgba{ 242u, 242u, 245u, 255u }, AltNum);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftDuo.Right() - 12.0f - DegW, LeftDuo.Y + 38.0f }, 12.0f, InspectorMetrics::MutedInk, "\xC2\xB0");

                const Point2D BR { RightDuo.X + 20.0f, RightDuo.Y + 20.0f };
                const ColorRgba BgR { 26u, 52u, 36u, 255u };
                Surface.FillCircle(BR, 10.0f, BgR);
                DrawCrescentMoonGlyph(Surface, BR, InspectorMetrics::QuickActiveGreen, BgR);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RightDuo.X + 12.0f, RightDuo.Y + 47.0f }, 9.8f, InspectorMetrics::MutedInk, "Moonlight");

                char LuxNum[16]{};
                std::snprintf(LuxNum, sizeof(LuxNum), "%.2f", LuxEst);
                const float LxW  = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.6f, "lx");
                const float ValW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 22.0f, LuxNum);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { RightDuo.Right() - 11.0f - LxW - 2.0f - ValW, RightDuo.Y + 35.5f }, 22.0f, ColorRgba{ 242u, 242u, 245u, 255u }, LuxNum);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RightDuo.Right() - 11.0f - LxW, RightDuo.Y + 46.5f }, 10.6f, InspectorMetrics::MutedInk, "lx");

                Y = LeftDuo.Bottom() + 10.0f;
            }

            // 2b. Atlas card ("NEAR SIDE · SELENOGRAPHIC GRID")
            {
                RasterizeLunarAtlasMap(AtlasMap, static_cast<uint8_t>(Moon.SurfacePreset), Moon.SynodicPhaseFraction, Instance.AtlasShowTerminator);
                const Rectangle2D AtlasCard { PageLeftX, Y, InnerWidth, 232.0f };
                Surface.FillRectangle(AtlasCard, ColorRgba{ 27u, 27u, 29u, 255u }, 16.0f);
                Surface.StrokeRectangle(AtlasCard, ColorRgba{ 255u, 255u, 255u, 12u }, 16.0f, 1.0f);

                const float AX = PageLeftX + 14.0f;
                const float AW = InnerWidth - 28.0f;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { AX, AtlasCard.Y + 12.0f }, 12.4f, ColorRgba{ 236u, 236u, 240u, 255u }, "Atlas");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { AX, AtlasCard.Y + 28.0f }, 8.2f, InspectorMetrics::DimInk, "NEAR SIDE \xC2\xB7 SELENOGRAPHIC GRID");
                DrawExpandCornerGlyph(Surface, { AX + AW - 2.0f, AtlasCard.Y + 15.0f }, InspectorMetrics::DimInk);

                const Rectangle2D MapBox { AX, AtlasCard.Y + 45.0f, AW, 146.0f };
                AtlasMap.Present(Surface, MapBox, 11.0f, { 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Stretch);
                Surface.StrokeRectangle(MapBox, ColorRgba{ 255u, 255u, 255u, 18u }, 11.0f, 1.0f);

                const float PlotH = MapBox.Height - 28.0f;
                if (Instance.AtlasShowGrid)
                {
                    for (int LatIdx = -2; LatIdx <= 2; ++LatIdx)
                    {
                        const float GY = MapBox.Y + PlotH * (0.5f - static_cast<float>(LatIdx) * 0.18f);
                        Surface.StrokeLine({ MapBox.X + 4.0f, GY }, { MapBox.Right() - 4.0f, GY }, ColorRgba{ 180u, 198u, 232u, static_cast<uint8_t>((LatIdx == 0) ? 38u : 18u) }, 1.0f);
                    }
                    for (int LonIdx = -2; LonIdx <= 2; ++LonIdx)
                    {
                        const float GX = MapBox.X + MapBox.Width * (0.5f + static_cast<float>(LonIdx) * 0.166f);
                        Surface.StrokeLine({ GX, MapBox.Y + 4.0f }, { GX, MapBox.Y + PlotH }, ColorRgba{ 180u, 198u, 232u, static_cast<uint8_t>((LonIdx == 0) ? 38u : 18u) }, 1.0f);
                    }
                }
                if (Instance.AtlasShowLabels)
                {
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { MapBox.X + 6.0f, MapBox.Y + PlotH * 0.14f - 5.0f }, 7.6f, ColorRgba{ 170u, 182u, 206u, 130u }, "+30");
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { MapBox.X + 6.0f, MapBox.Y + PlotH * 0.86f - 5.0f }, 7.6f, ColorRgba{ 170u, 182u, 206u, 130u }, "-30");
                }
                if (Instance.AtlasShowTerminator)
                {
                    const float SubSolarLon = (0.5f - Moon.SynodicPhaseFraction) * 360.0f;
                    const float TermLon     = std::fmod(SubSolarLon + 90.0f + 540.0f, 360.0f) - 180.0f;
                    if (TermLon >= -88.0f && TermLon <= 88.0f)
                    {
                        const float TX = MapBox.X + ((TermLon + 90.0f) / 180.0f) * MapBox.Width;
                        InspectorPrimitives::ConstructDashedSegment(Surface, { TX, MapBox.Y + 4.0f }, { TX, MapBox.Y + PlotH }, ColorRgba{ 226u, 234u, 250u, 145u }, 3.0f, 3.0f, 1.1f);
                    }
                    if (SubSolarLon >= -88.0f && SubSolarLon <= 88.0f)
                    {
                        const Point2D SubS { MapBox.X + ((SubSolarLon + 90.0f) / 180.0f) * MapBox.Width, MapBox.Y + PlotH * 0.5f };
                        const std::array<Point2D, 4u> Dia = {{ { SubS.X, SubS.Y - 4.5f }, { SubS.X + 4.5f, SubS.Y }, { SubS.X, SubS.Y + 4.5f }, { SubS.X - 4.5f, SubS.Y } }};
                        Surface.StrokePolyline(Dia, ColorRgba{ 238u, 198u, 128u, 225u }, 1.2f, true);
                    }
                }
                // Sub-Earth crosshair at (0, 0)
                const Point2D SubE { MapBox.Center().X, MapBox.Y + PlotH * 0.5f };
                Surface.FillCircle(SubE, 2.2f, ColorRgba{ 246u, 248u, 255u, 240u });
                Surface.StrokeLine({ SubE.X - 5.0f, SubE.Y }, { SubE.X + 5.0f, SubE.Y }, ColorRgba{ 246u, 248u, 255u, 150u }, 1.0f);
                Surface.StrokeLine({ SubE.X, SubE.Y - 5.0f }, { SubE.X, SubE.Y + 5.0f }, ColorRgba{ 246u, 248u, 255u, 150u }, 1.0f);

                // Bottom selenographic telemetry strip inside MapBox
                const Rectangle2D TeleBar { MapBox.X + 6.0f, MapBox.Bottom() - 25.0f, MapBox.Width - 12.0f, 20.0f };
                Surface.FillRectangle(TeleBar, ColorRgba{ 8u, 10u, 14u, 215u }, 6.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TeleBar.X + 6.0f, TeleBar.Y + 3.5f }, 7.2f, InspectorMetrics::DimInk, "SUB-EARTH");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { TeleBar.X + 54.0f, TeleBar.Y + 3.5f }, 8.0f, ColorRgba{ 222u, 226u, 234u, 255u }, "0.0\xC2\xB0N 0.0\xC2\xB0" "E");

                const float SubSolarLon = (0.5f - Moon.SynodicPhaseFraction) * 360.0f;
                char SubSolBuf[24]{};
                std::snprintf(SubSolBuf, sizeof(SubSolBuf), "%.1f\xC2\xB0%c", SubSolarLon, (SubSolarLon < 0.0f) ? 'W' : 'E');
                const float SSW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 8.0f, SubSolBuf);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { TeleBar.Right() - 6.0f - SSW, TeleBar.Y + 3.5f }, 8.0f, ColorRgba{ 222u, 226u, 234u, 255u }, SubSolBuf);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TeleBar.Right() - 48.0f - SSW, TeleBar.Y + 3.5f }, 7.2f, InspectorMetrics::DimInk, "SUB-SOLAR");

                // 3 filter pills: GRID | LABELS | TERMINATOR
                float TagX = AX;
                const float TagY = MapBox.Bottom() + 7.0f;
                struct LayerBtn { const char* Name; bool* Flag; };
                std::array<LayerBtn, 3u> LayerBtns = {{
                    { "GRID",       &Instance.AtlasShowGrid       },
                    { "LABELS",     &Instance.AtlasShowLabels     },
                    { "TERMINATOR", &Instance.AtlasShowTerminator },
                }};
                for (auto& LB : LayerBtns)
                {
                    const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 8.0f, LB.Name) + 14.0f;
                    const Rectangle2D PillR { TagX, TagY, TW, 19.0f };
                    InspectorPrimitives::RegisterInteractiveRect(PillR);
                    const bool On  = *LB.Flag;
                    const bool Hov = PageInput.PrimaryPointer.Enabled && PillR.Contains(Cursor);
                    Surface.FillRectangle(PillR, On ? ColorRgba{ 40u, 42u, 48u, 255u } : ColorRgba{ 22u, 22u, 24u, 255u }, 9.5f);
                    Surface.StrokeRectangle(PillR, ColorRgba{ 255u, 255u, 255u, static_cast<uint8_t>(On ? 34u : 14u) }, 9.5f, 1.0f);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Medium, { PillR.X + 7.0f, PillR.Y + 4.5f }, 8.0f,
                        On ? ColorRgba{ 226u, 228u, 234u, 255u } : InspectorMetrics::DimInk, LB.Name);
                    if (Hov && PageInput.PrimaryPointer.Pressed)
                    {
                        *LB.Flag   = !(*LB.Flag);
                        OutMutated = true;
                    }
                    TagX += TW + 5.0f;
                }

                Y = AtlasCard.Bottom() + 10.0f;
            }

            // 2c. Sky track card ("TONIGHT'S ARC · NOON TO NOON")
            {
                const Rectangle2D TrackCard { PageLeftX, Y, InnerWidth, 344.0f };
                Surface.FillRectangle(TrackCard, ColorRgba{ 27u, 27u, 29u, 255u }, 16.0f);
                Surface.StrokeRectangle(TrackCard, ColorRgba{ 255u, 255u, 255u, 12u }, 16.0f, 1.0f);

                const float TX = PageLeftX + 14.0f;
                const float TW = InnerWidth - 28.0f;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { TX, TrackCard.Y + 12.0f }, 12.4f, ColorRgba{ 236u, 236u, 240u, 255u }, "Sky track");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TX, TrackCard.Y + 28.0f }, 8.2f, InspectorMetrics::DimInk, "TONIGHT'S ARC \xC2\xB7 NOON TO NOON");
                DrawExpandCornerGlyph(Surface, { TX + TW - 2.0f, TrackCard.Y + 15.0f }, InspectorMetrics::DimInk);

                // Split-precision altitude readout: "+28" ".0" "°"
                const float AbsEl = std::fabs(Moon.ElevationDegrees);
                char WholeAlt[16]{}, FracAlt[12]{};
                std::snprintf(WholeAlt, sizeof(WholeAlt), "%c%d", (Moon.ElevationDegrees >= 0.0f) ? '+' : '-', static_cast<int>(std::floor(AbsEl)));
                std::snprintf(FracAlt,  sizeof(FracAlt),  ".%d",  static_cast<int>(std::lround(AbsEl * 10.0f)) % 10);
                float NumX = TX;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { NumX, TrackCard.Y + 42.0f }, 28.0f, ColorRgba{ 246u, 246u, 248u, 255u }, WholeAlt);
                NumX += WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 28.0f, WholeAlt);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { NumX, TrackCard.Y + 42.0f }, 28.0f, InspectorMetrics::DimInk, FracAlt);
                NumX += WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 28.0f, FracAlt);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { NumX + 2.0f, TrackCard.Y + 52.0f }, 12.0f, InspectorMetrics::DimInk, "\xC2\xB0");

                char BearLine[48]{};
                std::snprintf(BearLine, sizeof(BearLine), "%s %.0f\xC2\xB0 \xC2\xB7 %s", BearingC, std::round(Moon.AzimuthDegrees), IsUp ? "up" : "under the horizon");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TX, TrackCard.Y + 78.0f }, 8.2f, InspectorMetrics::DimInk, "BEARING");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { TX + 44.0f, TrackCard.Y + 77.5f }, 9.2f, ColorRgba{ 216u, 218u, 224u, 255u }, BearLine);

                // Sinusoidal 24h altitude chart (12:00 -> 00:00 -> 12:00)
                const Rectangle2D ArcBox { TX, TrackCard.Y + 96.0f, TW - 26.0f, 82.0f };
                const float MidY = ArcBox.Center().Y;
                Surface.StrokeLine({ ArcBox.X, MidY }, { ArcBox.Right(), MidY }, ColorRgba{ 255u, 255u, 255u, 36u }, 1.0f);
                for (const float F : { 0.16f, 0.33f, 0.67f, 0.84f })
                {
                    InspectorPrimitives::ConstructDashedSegment(Surface, { ArcBox.X, ArcBox.Y + ArcBox.Height * F }, { ArcBox.Right(), ArcBox.Y + ArcBox.Height * F }, ColorRgba{ 255u, 255u, 255u, 14u }, 2.0f, 4.0f, 1.0f);
                }

                constexpr int ArcSegs = 56;
                Point2D PrevPt {};
                for (int I = 0; I <= ArcSegs; ++I)
                {
                    const float T   = static_cast<float>(I) / static_cast<float>(ArcSegs);
                    const float Hr  = 12.0f + T * 24.0f;
                    const float Alt = 58.0f * std::sin((Hr - 18.0f) / 12.0f * Constants::PiFloat);
                    const Point2D P { ArcBox.X + T * ArcBox.Width, MidY - (Alt / 68.0f) * (ArcBox.Height * 0.46f) };
                    if (I > 0)
                    {
                        Surface.StrokeLine(PrevPt, P, (Alt >= 0.0f) ? ColorRgba{ 218u, 224u, 238u, 215u } : ColorRgba{ 255u, 255u, 255u, 48u }, 1.4f);
                    }
                    PrevPt = P;
                }

                // Current moon marker along arc derived from Elevation/Azimuth
                const float ClampedEl = std::clamp(Moon.ElevationDegrees, -58.0f, 58.0f);
                const float ArcFrac   = (Moon.AzimuthDegrees >= 180.0f)
                    ? (0.5f + (1.0f - std::asin(ClampedEl / 58.0f) / (Constants::PiFloat * 0.5f)) * 0.25f)
                    : (0.25f + (std::asin(ClampedEl / 58.0f) / (Constants::PiFloat * 0.5f)) * 0.25f);
                const Point2D MoonDot {
                    ArcBox.X + std::clamp(ArcFrac, 0.04f, 0.96f) * ArcBox.Width,
                    MidY - (ClampedEl / 68.0f) * (ArcBox.Height * 0.46f)
                };
                Surface.StrokeLine({ MoonDot.X, ArcBox.Y + 4.0f }, { MoonDot.X, ArcBox.Bottom() - 4.0f }, ColorRgba{ 255u, 255u, 255u, 24u }, 1.0f);
                Surface.FillCircle(MoonDot, 9.0f, ColorRgba{ 204u, 220u, 255u, 42u });
                Surface.FillCircle(MoonDot, 4.0f, ColorRgba{ 246u, 248u, 255u, 255u });

                // Y/X axis labels
                static constexpr std::array<const char*, 5u> YScale = {{ "+60", "+30", "0\xC2\xB0", "-30", "-60" }};
                for (std::size_t I = 0u; I < 5u; ++I)
                {
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular,
                        { ArcBox.Right() + 4.0f, ArcBox.Y + 2.0f + static_cast<float>(I) * ((ArcBox.Height - 12.0f) / 4.0f) },
                        7.6f, InspectorMetrics::DimInk, YScale[I]);
                }
                static constexpr std::array<const char*, 5u> XHours = {{ "12:00", "18:00", "00:00", "06:00", "12:00" }};
                for (std::size_t I = 0u; I < 5u; ++I)
                {
                    const float HW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.6f, XHours[I]);
                    float HX = ArcBox.X + (static_cast<float>(I) / 4.0f) * ArcBox.Width - HW * 0.5f;
                    if (I == 0u) HX = ArcBox.X;
                    if (I == 4u) HX = ArcBox.Right() - HW;
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { HX, ArcBox.Bottom() + 3.0f }, 7.6f, InspectorMetrics::DimInk, XHours[I]);
                }

                // BEARING stepper (-  300°  +) + compass tick ruler
                const float StepY = ArcBox.Bottom() + 21.0f;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TX, StepY + 5.0f }, 8.2f, InspectorMetrics::DimInk, "BEARING");

                const Rectangle2D PlusBtn  { TX + TW - 22.0f, StepY, 22.0f, 20.0f };
                const Rectangle2D BearBox  { PlusBtn.X - 4.0f - 56.0f, StepY, 56.0f, 20.0f };
                const Rectangle2D MinusBtn { BearBox.X - 4.0f - 22.0f, StepY, 22.0f, 20.0f };
                InspectorPrimitives::RegisterInteractiveRect(MinusBtn);
                InspectorPrimitives::RegisterInteractiveRect(PlusBtn);

                Surface.FillRectangle(MinusBtn, ColorRgba{ 36u, 36u, 39u, 255u }, 6.0f);
                Surface.FillRectangle(PlusBtn,  ColorRgba{ 36u, 36u, 39u, 255u }, 6.0f);
                Surface.FillRectangle(BearBox,  ColorRgba{ 14u, 14u, 16u, 255u }, 6.0f);
                Surface.StrokeRectangle(BearBox, ColorRgba{ 255u, 255u, 255u, 16u }, 6.0f, 1.0f);
                Surface.StrokeLine({ MinusBtn.Center().X - 3.5f, MinusBtn.Center().Y }, { MinusBtn.Center().X + 3.5f, MinusBtn.Center().Y }, InspectorMetrics::HeadingInk, 1.3f);
                Surface.StrokeLine({ PlusBtn.Center().X - 3.5f,  PlusBtn.Center().Y  }, { PlusBtn.Center().X + 3.5f,  PlusBtn.Center().Y  }, InspectorMetrics::HeadingInk, 1.3f);
                Surface.StrokeLine({ PlusBtn.Center().X, PlusBtn.Center().Y - 3.5f }, { PlusBtn.Center().X, PlusBtn.Center().Y + 3.5f }, InspectorMetrics::HeadingInk, 1.3f);

                char BearDeg[16]{};
                std::snprintf(BearDeg, sizeof(BearDeg), "%.0f\xC2\xB0", std::round(Moon.AzimuthDegrees));
                const float BDW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 9.8f, BearDeg);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { BearBox.Center().X - BDW * 0.5f, BearBox.Y + 4.0f }, 9.8f, ColorRgba{ 238u, 238u, 242u, 255u }, BearDeg);

                if (PageInput.PrimaryPointer.Enabled && PageInput.PrimaryPointer.Pressed)
                {
                    if (MinusBtn.Contains(Cursor))
                    {
                        Moon.AzimuthDegrees = std::fmod(Moon.AzimuthDegrees - 5.0f + 360.0f, 360.0f);
                        OutMutated          = true;
                    }
                    else if (PlusBtn.Contains(Cursor))
                    {
                        Moon.AzimuthDegrees = std::fmod(Moon.AzimuthDegrees + 5.0f, 360.0f);
                        OutMutated          = true;
                    }
                }

                // Compass ruler (N - E - S - W - N)
                const float RuleY = StepY + 26.0f;
                for (int Deg = 0; Deg <= 360; Deg += 15)
                {
                    const float RX  = TX + (static_cast<float>(Deg) / 360.0f) * TW;
                    const bool  Maj = (Deg % 90) == 0;
                    Surface.StrokeLine({ RX, RuleY }, { RX, RuleY + (Maj ? 7.0f : 4.0f) }, ColorRgba{ 255u, 255u, 255u, static_cast<uint8_t>(Maj ? 58u : 24u) }, 1.0f);
                }
                static constexpr std::array<const char*, 5u> CardN = {{ "N", "E", "S", "W", "N" }};
                for (std::size_t I = 0u; I < 5u; ++I)
                {
                    const float RX = TX + (static_cast<float>(I) / 4.0f) * TW - 3.0f;
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RX, RuleY + 8.0f }, 7.4f, InspectorMetrics::DimInk, CardN[I]);
                }
                const float AzFrac = std::clamp(std::fmod(std::fmod(Moon.AzimuthDegrees, 360.0f) + 360.0f, 360.0f) / 360.0f, 0.0f, 1.0f);
                const float PtrX   = TX + AzFrac * TW;
                Surface.StrokeLine({ PtrX, RuleY - 2.0f }, { PtrX, RuleY + 8.0f }, ColorRgba{ 246u, 246u, 250u, 235u }, 1.5f);

                // 3 ephemeris capsules: RISE 18:00 | TRANSIT 00:00 | SET 06:00
                const float CapY   = RuleY + 23.0f;
                const float CapGap = 6.0f;
                const float CapW   = (TW - CapGap * 2.0f) / 3.0f;
                static constexpr std::array<std::pair<const char*, const char*>, 3u> EphemCaps = {{
                    { "RISE",    "18:00" },
                    { "TRANSIT", "00:00" },
                    { "SET",     "06:00" },
                }};
                for (std::size_t I = 0u; I < 3u; ++I)
                {
                    const Rectangle2D CRect { TX + static_cast<float>(I) * (CapW + CapGap), CapY, CapW, 34.0f };
                    Surface.FillRectangle(CRect, ColorRgba{ 14u, 14u, 16u, 255u }, 9.0f);
                    Surface.StrokeRectangle(CRect, ColorRgba{ 255u, 255u, 255u, 14u }, 9.0f, 1.0f);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { CRect.X + 9.0f, CRect.Y + 6.0f }, 7.2f, InspectorMetrics::DimInk, EphemCaps[I].first);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { CRect.X + 9.0f, CRect.Y + 17.5f }, 10.6f, ColorRgba{ 236u, 238u, 242u, 255u }, EphemCaps[I].second);
                }

                // Bottom clock scrubber (12:00 .. MIDNIGHT .. 12:00)
                const float ScrubY = CapY + 46.0f;
                for (int Tck = 0; Tck <= 24; ++Tck)
                {
                    const float SX = TX + 14.0f + (static_cast<float>(Tck) / 24.0f) * (TW - 28.0f);
                    Surface.StrokeLine({ SX, ScrubY - 2.5f }, { SX, ScrubY + 2.5f }, ColorRgba{ 255u, 255u, 255u, static_cast<uint8_t>((Tck % 6 == 0) ? 46u : 20u) }, 1.0f);
                }
                const float KnobX = TX + 14.0f + std::clamp(ArcFrac, 0.05f, 0.95f) * (TW - 28.0f);
                Surface.FillCircle({ KnobX, ScrubY }, 6.5f, ColorRgba{ 46u, 52u, 64u, 255u });
                Surface.FillCircle({ KnobX - 1.0f, ScrubY }, 4.2f, ColorRgba{ 230u, 236u, 248u, 255u });
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TX, ScrubY + 7.0f }, 7.4f, InspectorMetrics::DimInk, "12:00");
                const float MidTxtW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.4f, "MIDNIGHT");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TX + TW * 0.5f - MidTxtW * 0.5f, ScrubY + 7.0f }, 7.4f, InspectorMetrics::DimInk, "MIDNIGHT");
                const float EndW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.4f, "12:00");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TX + TW - EndW, ScrubY + 7.0f }, 7.4f, InspectorMetrics::DimInk, "12:00");

                Y = TrackCard.Bottom() + 10.0f;
            }

            // 2d. 4-pill .mp-rail row: LIT | AGE | ALT | BEARING
            {
                const float PillGap = 6.0f;
                const float PillW   = (InnerWidth - PillGap * 3.0f) / 4.0f;
                const float PillH   = 44.0f;
                char LitStr[16]{}, AgeStr[16]{}, AltStr[16]{};
                std::snprintf(LitStr, sizeof(LitStr), "%.0f %%",       IllumPct);
                std::snprintf(AgeStr, sizeof(AgeStr), "%.1f d",        Moon.SynodicPhaseFraction * 27.3f);
                std::snprintf(AltStr, sizeof(AltStr), "%+.0f\xC2\xB0", Moon.ElevationDegrees);

                const std::array<std::pair<const char*, const char*>, 4u> Pills = {{
                    { LitStr,   "LIT"     },
                    { AgeStr,   "AGE"     },
                    { AltStr,   "ALT"     },
                    { BearingC, "BEARING" },
                }};
                for (std::size_t I = 0u; I < 4u; ++I)
                {
                    const Rectangle2D PRect { PageLeftX + static_cast<float>(I) * (PillW + PillGap), Y, PillW, PillH };
                    Surface.FillRectangle(PRect, ColorRgba{ 27u, 27u, 29u, 255u }, 12.0f);
                    Surface.StrokeRectangle(PRect, ColorRgba{ 255u, 255u, 255u, 12u }, 12.0f, 1.0f);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { PRect.X + 9.0f, PRect.Y + 8.0f }, 11.4f, ColorRgba{ 234u, 234u, 238u, 255u }, Pills[I].first);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { PRect.X + 9.0f, PRect.Y + 25.5f }, 8.0f, InspectorMetrics::DimInk, Pills[I].second);
                }
                Y += PillH + 10.0f;
            }

            // 2e. Illumination card (86.4% + synodic bell curve)
            {
                const Rectangle2D IllumCard { PageLeftX, Y, InnerWidth, 198.0f };
                Surface.FillRectangle(IllumCard, ColorRgba{ 27u, 27u, 29u, 255u }, 16.0f);
                Surface.StrokeRectangle(IllumCard, ColorRgba{ 255u, 255u, 255u, 12u }, 16.0f, 1.0f);

                const float IX = PageLeftX + 14.0f;
                const float IW = InnerWidth - 28.0f;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { IX, IllumCard.Y + 12.0f }, 12.4f, ColorRgba{ 236u, 236u, 240u, 255u }, "Illumination");
                DrawExpandCornerGlyph(Surface, { IX + IW - 2.0f, IllumCard.Y + 15.0f }, InspectorMetrics::DimInk);

                char WholeIl[16]{}, FracIl[12]{};
                std::snprintf(WholeIl, sizeof(WholeIl), "%d",  static_cast<int>(std::floor(IllumPct)));
                std::snprintf(FracIl,  sizeof(FracIl),  ".%d", static_cast<int>(std::lround(IllumPct * 10.0f)) % 10);
                float NX = IX;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { NX, IllumCard.Y + 32.0f }, 28.0f, ColorRgba{ 246u, 246u, 248u, 255u }, WholeIl);
                NX += WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 28.0f, WholeIl);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { NX, IllumCard.Y + 32.0f }, 28.0f, InspectorMetrics::DimInk, FracIl);
                NX += WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 28.0f, FracIl);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { NX + 3.0f, IllumCard.Y + 44.0f }, 11.4f, InspectorMetrics::DimInk, "%");

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { IX, IllumCard.Y + 68.0f }, 8.2f, InspectorMetrics::DimInk, "PEAK");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { IX + 28.0f, IllumCard.Y + 67.5f }, 9.2f, ColorRgba{ 214u, 216u, 222u, 255u }, "100% at full");

                const Rectangle2D CBox { IX, IllumCard.Y + 88.0f, IW - 30.0f, 82.0f };
                for (int G = 0; G < 4; ++G)
                {
                    const float GY = CBox.Y + 6.0f + static_cast<float>(G) * ((CBox.Height - 18.0f) / 3.0f);
                    InspectorPrimitives::ConstructDashedSegment(Surface, { CBox.X, GY }, { CBox.Right(), GY }, ColorRgba{ 255u, 255u, 255u, 14u }, 2.0f, 4.0f, 1.0f);
                }
                static constexpr std::array<const char*, 4u> PctLbls = {{ "100%", "75%", "50%", "25%" }};
                for (std::size_t G = 0u; G < 4u; ++G)
                {
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular,
                        { CBox.Right() + 4.0f, CBox.Y + 2.0f + static_cast<float>(G) * ((CBox.Height - 18.0f) / 3.0f) },
                        7.6f, InspectorMetrics::DimInk, PctLbls[G]);
                }

                const float PlotTop = CBox.Y + 6.0f;
                const float PlotBot = CBox.Bottom() - 12.0f;
                constexpr int Segs = 48;
                Point2D Prev {};
                for (int I = 0; I <= Segs; ++I)
                {
                    const float T  = static_cast<float>(I) / static_cast<float>(Segs);
                    const float Il = LunarIllumination01(T);
                    const Point2D P { CBox.X + T * CBox.Width, PlotBot - Il * (PlotBot - PlotTop) };
                    if (I > 0)
                    {
                        const ColorRgba Col {
                            ClampByteLu(228.0f + (236.0f - 228.0f) * Il),
                            ClampByteLu(168.0f + (238.0f - 168.0f) * Il),
                            ClampByteLu(92.0f  + (246.0f - 92.0f)  * Il),
                            230u
                        };
                        Surface.StrokeLine(Prev, P, Col, 1.5f);
                    }
                    Prev = P;
                }

                const float CurX = CBox.X + std::clamp(Moon.SynodicPhaseFraction, 0.0f, 1.0f) * CBox.Width;
                const float CurY = PlotBot - Illum01 * (PlotBot - PlotTop);
                Surface.StrokeLine({ CurX, CurY + 3.0f }, { CurX, PlotBot }, ColorRgba{ 255u, 255u, 255u, 64u }, 1.1f);
                Surface.FillCircle({ CurX, CurY }, 3.2f, ColorRgba{ 250u, 250u, 255u, 255u });

                static constexpr std::array<const char*, 5u> PhLbls = {{ "NEW", "1Q", "FULL", "3Q", "NEW" }};
                for (std::size_t I = 0u; I < 5u; ++I)
                {
                    const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.6f, PhLbls[I]);
                    float LX = CBox.X + (static_cast<float>(I) / 4.0f) * CBox.Width - LW * 0.5f;
                    if (I == 0u) LX = CBox.X;
                    if (I == 4u) LX = CBox.Right() - LW;
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LX, CBox.Bottom() - 6.0f }, 7.6f, InspectorMetrics::DimInk, PhLbls[I]);
                }

                Y = IllumCard.Bottom() + 10.0f;
            }

            // Reference study note
            Y = InspectorPrimitives::ConstructWrappedParagraph(
                Surface, PageLeftX + 2.0f, Y, InnerWidth - 4.0f, 9.6f, 14.0f, InspectorMetrics::DimInk,
                "Reference study \xC2\xB7 selected moon slot. Track is illustrative and its clock is not connected; moonlight is a reference estimate.");
            Y += 10.0f;

            // ── 3. CelestialReferenceCards: Position (SKY POSITION) + Texture (ORIENTATION) ──
            // 3a. Position (SKY POSITION) card
            {
                const Rectangle2D SkyCard { PageLeftX, Y, InnerWidth, 456.0f };
                Surface.FillRectangle(SkyCard, ColorRgba{ 25u, 26u, 28u, 255u }, 16.0f);
                Surface.StrokeRectangle(SkyCard, ColorRgba{ 255u, 255u, 255u, 14u }, 16.0f, 1.0f);

                const float CX = PageLeftX + 14.0f;
                const float CW = InnerWidth - 28.0f;
                DrawSunRaysMark(Surface, { CX + 6.0f, SkyCard.Y + 19.0f }, InspectorMetrics::MutedInk);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { CX + 18.0f, SkyCard.Y + 12.0f }, 11.4f, ColorRgba{ 226u, 228u, 232u, 255u }, "Position");

                const Rectangle2D TagPill { CX + CW - 66.0f, SkyCard.Y + 10.0f, 66.0f, 18.0f };
                Surface.FillRectangle(TagPill, ColorRgba{ 34u, 35u, 39u, 255u }, 9.0f);
                Surface.StrokeRectangle(TagPill, ColorRgba{ 255u, 255u, 255u, 18u }, 9.0f, 1.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TagPill.X + 7.0f, TagPill.Y + 3.5f }, 7.6f, InspectorMetrics::MutedInk, "SKY POSITION");

                Surface.StrokeLine({ PageLeftX, SkyCard.Y + 36.0f }, { PageLeftX + InnerWidth, SkyCard.Y + 36.0f }, ColorRgba{ 255u, 255u, 255u, 10u }, 1.0f);

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { CX, SkyCard.Y + 46.0f }, 10.4f, ColorRgba{ 228u, 230u, 234u, 255u }, "Sky Position");
                (void)InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, CX, SkyCard.Y + 61.0f, CW * 0.56f, 8.8f, 12.5f, InspectorMetrics::DimInk,
                    "All-sky chart \xC2\xB7 centre = zenith, ring = horizon \xC2\xB7 drag the moon");

                char TopRightRead[40]{};
                std::snprintf(TopRightRead, sizeof(TopRightRead), "%.1f\xC2\xB0 alt   %.0f\xC2\xB0 az", Moon.ElevationDegrees, std::round(Moon.AzimuthDegrees));
                const float TRW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 11.2f, TopRightRead);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { CX + CW - TRW, SkyCard.Y + 48.0f }, 11.2f, ColorRgba{ 234u, 236u, 240u, 255u }, TopRightRead);

                // Interactive all-sky polar chart box
                const Rectangle2D ChartBox { CX, SkyCard.Y + 102.0f, CW, 162.0f };
                InspectorPrimitives::RegisterInteractiveRect(ChartBox);
                Surface.FillRectangle(ChartBox, ColorRgba{ 30u, 32u, 36u, 255u }, 10.0f);
                Surface.StrokeRectangle(ChartBox, ColorRgba{ 255u, 255u, 255u, 16u }, 10.0f, 1.0f);

                const Point2D ZenC { ChartBox.Center().X, ChartBox.Center().Y + 2.0f };
                const float   HorR = std::min(ChartBox.Width, ChartBox.Height) * 0.36f;

                if (PageInput.PrimaryPointer.Enabled && !Moon.FollowSkyOppositeSun)
                {
                    if (PageInput.PrimaryPointer.Pressed && ChartBox.Contains(Cursor) && ActiveDragId == 0u)
                    {
                        ActiveDragId = RefSkyChartDragId;
                    }
                    if (ActiveDragId == RefSkyChartDragId)
                    {
                        if (PageInput.PrimaryPointer.Down)
                        {
                            const float DX   = Cursor.X - ZenC.X;
                            const float DY   = Cursor.Y - ZenC.Y;
                            const float Dist = std::hypot(DX, DY);
                            float Az = std::atan2(DX, -DY) * Constants::RadToDegFloat;
                            if (Az < 0.0f) Az += 360.0f;
                            const float El = std::clamp(90.0f * (1.0f - Dist / std::max(1.0f, HorR)), -90.0f, 90.0f);
                            Moon.AzimuthDegrees   = std::round(Az);
                            Moon.ElevationDegrees = std::round(El);
                            OutMutated            = true;
                        }
                        else
                        {
                            ActiveDragId = 0u;
                        }
                    }
                }

                // Horizon & zenith rings + N/E/S/W
                Surface.StrokeCircle(ZenC, HorR, ColorRgba{ 255u, 255u, 255u, 44u }, 1.1f);
                DrawDashedCircle(Surface, ZenC, HorR * 0.66f, ColorRgba{ 255u, 255u, 255u, 20u }, 40, 1.0f);
                DrawDashedCircle(Surface, ZenC, HorR * 0.33f, ColorRgba{ 255u, 255u, 255u, 20u }, 28, 1.0f);
                Surface.StrokeLine({ ZenC.X - HorR, ZenC.Y }, { ZenC.X + HorR, ZenC.Y }, ColorRgba{ 255u, 255u, 255u, 16u }, 1.0f);
                Surface.StrokeLine({ ZenC.X, ZenC.Y - HorR }, { ZenC.X, ZenC.Y + HorR }, ColorRgba{ 255u, 255u, 255u, 16u }, 1.0f);

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ZenC.X - 3.0f, ZenC.Y - HorR - 13.0f }, 7.6f, InspectorMetrics::DimInk, "N");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ZenC.X + HorR + 5.0f, ZenC.Y - 4.0f }, 7.6f, InspectorMetrics::DimInk, "E");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ZenC.X - 3.0f, ZenC.Y + HorR + 3.0f }, 7.6f, InspectorMetrics::DimInk, "S");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ZenC.X - HorR - 11.0f, ZenC.Y - 4.0f }, 7.6f, InspectorMetrics::DimInk, "W");

                // Solve Sun & Moon sky coordinates + angular separation
                const auto  SunEphem = GeometricRaster::CelestialEphemerisSolver::SolveSolarEphemeris(Solar);
                const float SunAz    = SunEphem.AzimuthDegrees;
                const float SunEl    = SunEphem.ElevationDegrees;
                const auto  ProjectSky = [&](float AzDeg, float ElDeg) noexcept -> Point2D
                {
                    const float Rad = AzDeg * Constants::DegToRadFloat;
                    const float Rho = std::clamp((90.0f - ElDeg) / 90.0f, 0.0f, 1.25f) * HorR;
                    return { ZenC.X + std::sin(Rad) * Rho, ZenC.Y - std::cos(Rad) * Rho };
                };
                const Point2D SunPt  = ProjectSky(SunAz, SunEl);
                const Point2D MoonPt = ProjectSky(Moon.AzimuthDegrees, Moon.ElevationDegrees);

                InspectorPrimitives::ConstructDashedSegment(Surface, SunPt, MoonPt, ColorRgba{ 238u, 208u, 132u, 110u }, 2.5f, 3.0f, 1.0f);
                Surface.FillCircle(SunPt, 3.2f, ColorRgba{ 244u, 198u, 96u, 235u });
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { SunPt.X + 5.0f, SunPt.Y - 4.0f }, 7.4f, InspectorMetrics::DimInk, "Sun");

                Surface.FillCircle(MoonPt, 8.5f, ColorRgba{ 220u, 232u, 255u, 45u });
                Surface.FillCircle(MoonPt, 5.2f, ColorRgba{ 246u, 248u, 255u, 255u });

                // Corner telemetry inside ChartBox
                char CAlt[24]{}, CAz[24]{};
                std::snprintf(CAlt, sizeof(CAlt), "ALT %.1f\xC2\xB0", Moon.ElevationDegrees);
                std::snprintf(CAz,  sizeof(CAz),  "AZ %.0f\xC2\xB0",  std::round(Moon.AzimuthDegrees));
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ChartBox.X + 8.0f, ChartBox.Y + 7.0f }, 7.4f, InspectorMetrics::MutedInk, CAlt);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ChartBox.X + 8.0f, ChartBox.Y + 17.5f }, 7.4f, InspectorMetrics::DimInk, CAz);

                const char* RisenStr = IsUp ? "RISEN" : "BELOW";
                const float RisW     = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 7.4f, RisenStr);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { ChartBox.Right() - 8.0f - RisW, ChartBox.Y + 7.0f }, 7.4f, InspectorMetrics::MutedInk, RisenStr);

                const float S1 = std::sin(SunEl * Constants::DegToRadFloat), C1 = std::cos(SunEl * Constants::DegToRadFloat);
                const float S2 = std::sin(Moon.ElevationDegrees * Constants::DegToRadFloat), C2 = std::cos(Moon.ElevationDegrees * Constants::DegToRadFloat);
                const float CosSep = std::clamp(S1 * S2 + C1 * C2 * std::cos((Moon.AzimuthDegrees - SunAz) * Constants::DegToRadFloat), -1.0f, 1.0f);
                const int   SepDeg = static_cast<int>(std::lround(std::acos(CosSep) * Constants::RadToDegFloat));
                char SepBuf[32]{};
                std::snprintf(SepBuf, sizeof(SepBuf), "%d\xC2\xB0 from Sun", SepDeg);
                const float SepW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.4f, SepBuf);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ChartBox.Right() - 8.0f - SepW, ChartBox.Y + 17.5f }, 7.4f, InspectorMetrics::DimInk, SepBuf);

                // Azimuth & Altitude compact sliders + Opposite the Sun row
                float RY = ChartBox.Bottom() + 12.0f;
                char AzV[16]{}, ElV[16]{};
                std::snprintf(AzV, sizeof(AzV), "%.0f\xC2\xB0", std::round(Moon.AzimuthDegrees));
                std::snprintf(ElV, sizeof(ElV), "%.0f\xC2\xB0", std::round(Moon.ElevationDegrees));
                RY = ConstructCompactRefSlider(Surface, CX, RY, CW, RefAzSliderId,  "Azimuth",  AzV,   0.0f, 360.0f, Moon.AzimuthDegrees,   ActiveDragId, PageInput, OutMutated);
                RY = ConstructCompactRefSlider(Surface, CX, RY, CW, RefAltSliderId, "Altitude", ElV, -90.0f,  90.0f, Moon.ElevationDegrees, ActiveDragId, PageInput, OutMutated);

                Surface.StrokeLine({ CX, RY + 2.0f }, { CX + CW, RY + 2.0f }, ColorRgba{ 255u, 255u, 255u, 12u }, 1.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { CX, RY + 10.0f }, 10.0f, InspectorMetrics::MutedInk, "Opposite the Sun");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { CX, RY + 23.0f }, 8.4f, InspectorMetrics::DimInk, "Not connected in this preview");
                const Rectangle2D DisSw { CX + CW - 36.0f, RY + 12.0f, 36.0f, 20.0f };
                Surface.FillRectangle(DisSw, ColorRgba{ 42u, 42u, 45u, 180u }, 10.0f);
                Surface.FillCircle({ DisSw.X + 10.0f, DisSw.Center().Y }, 7.0f, ColorRgba{ 120u, 120u, 124u, 200u });

                Y = SkyCard.Bottom() + 10.0f;
            }

            // 3b. Texture (UV sphere) ORIENTATION card
            {
                const Rectangle2D UvCard { PageLeftX, Y, InnerWidth, 358.0f };
                Surface.FillRectangle(UvCard, ColorRgba{ 25u, 26u, 28u, 255u }, 16.0f);
                Surface.StrokeRectangle(UvCard, ColorRgba{ 255u, 255u, 255u, 14u }, 16.0f, 1.0f);

                const float CX = PageLeftX + 14.0f;
                const float CW = InnerWidth - 28.0f;
                DrawUvTargetMark(Surface, { CX + 6.0f, UvCard.Y + 19.0f }, ColorRgba{ 226u, 228u, 232u, 255u });
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { CX + 18.0f, UvCard.Y + 12.0f }, 11.4f, ColorRgba{ 226u, 228u, 232u, 255u }, "Texture");
                const float TxW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 11.4f, "Texture");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { CX + 22.0f + TxW, UvCard.Y + 12.5f }, 10.4f, InspectorMetrics::MutedInk, "(UV sphere)");

                const Rectangle2D TagPill { CX + CW - 64.0f, UvCard.Y + 10.0f, 64.0f, 18.0f };
                Surface.FillRectangle(TagPill, ColorRgba{ 34u, 35u, 39u, 255u }, 9.0f);
                Surface.StrokeRectangle(TagPill, ColorRgba{ 255u, 255u, 255u, 18u }, 9.0f, 1.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TagPill.X + 7.0f, TagPill.Y + 3.5f }, 7.6f, InspectorMetrics::MutedInk, "ORIENTATION");

                Surface.StrokeLine({ PageLeftX, UvCard.Y + 36.0f }, { PageLeftX + InnerWidth, UvCard.Y + 36.0f }, ColorRgba{ 255u, 255u, 255u, 10u }, 1.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { CX, UvCard.Y + 46.0f }, 10.4f, ColorRgba{ 228u, 230u, 234u, 255u }, "Spin & Axial Tilt");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { CX, UvCard.Y + 60.0f }, 8.8f, InspectorMetrics::DimInk, "Surface orientation of the selected moon");

                char SpinTop[24]{};
                std::snprintf(SpinTop, sizeof(SpinTop), "%.0f\xC2\xB0 spin", std::round(Moon.SurfaceRollDegrees));
                const float STW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 11.2f, SpinTop);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { CX + CW - STW, UvCard.Y + 48.0f }, 11.2f, ColorRgba{ 234u, 236u, 240u, 255u }, SpinTop);

                // Tilted UV wireframe sphere
                const Point2D SphC { UvCard.Center().X, UvCard.Y + 132.0f };
                const float   SphR = 42.0f;
                const float   TiltRad = std::clamp(Moon.SurfacePitchDegrees, -85.0f, 85.0f) * Constants::DegToRadFloat;
                const float   CT = std::cos(TiltRad), ST = std::sin(TiltRad);
                const auto    RotTilt = [&](float DX, float DY) noexcept -> Point2D
                {
                    return { SphC.X + DX * CT - DY * ST, SphC.Y + DX * ST + DY * CT };
                };

                Surface.FillCircle(SphC, SphR, ColorRgba{ 30u, 32u, 36u, 255u });
                Surface.StrokeCircle(SphC, SphR, ColorRgba{ 255u, 255u, 255u, 48u }, 1.1f);

                // Equator + 2 parallels + 3 meridians rotated by SurfaceRollDegrees
                for (const float LatF : { -0.5f, 0.0f, 0.5f })
                {
                    const float PY = LatF * SphR;
                    const float RX = std::sqrt(std::max(0.0f, SphR * SphR - PY * PY));
                    constexpr int Segs = 28;
                    Point2D Prev {};
                    for (int I = 0; I <= Segs; ++I)
                    {
                        const float A  = static_cast<float>(I) / static_cast<float>(Segs) * Constants::TauFloat;
                        const Point2D P = RotTilt(std::cos(A) * RX, PY + std::sin(A) * RX * 0.22f);
                        if (I > 0) Surface.StrokeLine(Prev, P, ColorRgba{ 255u, 255u, 255u, static_cast<uint8_t>((LatF == 0.0f) ? 44u : 22u) }, 1.0f);
                        Prev = P;
                    }
                }
                for (int M = 0; M < 3; ++M)
                {
                    const float LonA = (Moon.SurfaceRollDegrees + static_cast<float>(M) * 60.0f) * Constants::DegToRadFloat;
                    const float MX   = std::sin(LonA) * SphR;
                    constexpr int Segs = 28;
                    Point2D Prev {};
                    for (int I = 0; I <= Segs; ++I)
                    {
                        const float A  = static_cast<float>(I) / static_cast<float>(Segs) * Constants::TauFloat;
                        const Point2D P = RotTilt(std::cos(A) * MX, std::sin(A) * SphR);
                        if (I > 0) Surface.StrokeLine(Prev, P, ColorRgba{ 255u, 255u, 255u, static_cast<uint8_t>((M == 0) ? 48u : 22u) }, 1.0f);
                        Prev = P;
                    }
                }

                // Polar axis dashed line + bright north pole dot
                const Point2D NorthPole = RotTilt(0.0f, -SphR - 7.0f);
                const Point2D SouthPole = RotTilt(0.0f,  SphR + 7.0f);
                InspectorPrimitives::ConstructDashedSegment(Surface, NorthPole, SouthPole, ColorRgba{ 226u, 232u, 244u, 120u }, 2.5f, 2.5f, 1.0f);
                Surface.FillCircle(NorthPole, 2.8f, ColorRgba{ 248u, 248u, 252u, 255u });

                // Spin & Axial tilt sliders editing Roll & Pitch directly
                float UY = UvCard.Y + 196.0f;
                char SpV[16]{}, TlV[16]{};
                std::snprintf(SpV, sizeof(SpV), "%.0f\xC2\xB0", std::round(Moon.SurfaceRollDegrees));
                std::snprintf(TlV, sizeof(TlV), "%.0f\xC2\xB0", std::round(Moon.SurfacePitchDegrees));
                UY = ConstructCompactRefSlider(Surface, CX, UY, CW, RefSpinSliderId, "Spin",       SpV,    0.0f, 360.0f, Moon.SurfaceRollDegrees,  ActiveDragId, PageInput, OutMutated);
                UY = ConstructCompactRefSlider(Surface, CX, UY, CW, RefTiltSliderId, "Axial tilt", TlV, -180.0f, 180.0f, Moon.SurfacePitchDegrees, ActiveDragId, PageInput, OutMutated);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { CX, UY + 4.0f }, 8.4f, InspectorMetrics::DimInk, "Spin and tilt edit the existing Roll and Pitch properties.");

                Y = UvCard.Bottom() + 12.0f;
            }

            // ── 4. Card: Lunar phase (h = 444.5) ─────────────────────────────────────────
            RasterizeLunarGlobe(PhaseGlobe, Moon, 304u, 304u, 146.0f, true, false, 255u);
            const Rectangle2D PhaseCard { PageLeftX, Y, InnerWidth, 444.5f };
            InspectorPrimitives::ConstructSectionSurface(Surface, PhaseCard, "Lunar phase");

            char DayBuf[24]{};
            std::snprintf(DayBuf, sizeof(DayBuf), "%.1f", Moon.SynodicPhaseFraction * 29.53f);
            (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, PhaseCard.Y + 62.0f, DayBuf, "days", nullptr, 36.0f);

            char IllumCap[32]{};
            std::snprintf(IllumCap, sizeof(IllumCap), "%d%% illuminated", static_cast<int>(std::lround(IllumPct)));
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, PhaseCard.Y + 116.5f }, 11.4f, InspectorMetrics::MutedInk, IllumCap);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, PhaseCard.Y + 147.0f }, 11.4f, InspectorMetrics::MutedInk, "Position in the 29.53-day synodic cycle");

            const float GlobeD = std::clamp(BodyW - 12.0f, 96.0f, 150.0f);
            const Rectangle2D GlobeBox { PhaseCard.Center().X - GlobeD * 0.5f, PhaseCard.Y + 179.0f + (150.0f - GlobeD) * 0.5f, GlobeD, GlobeD };
            PhaseGlobe.Present(Surface, GlobeBox, 0.0f, { 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Contain, ColorRgba{ 0u, 0u, 0u, 0u });

            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, PhaseCard.Y + 350.0f, BodyW, 7801u, "Phase", "", "%.2f",
                0.0f, 1.0f, Moon.SynodicPhaseFraction, ActiveDragId, PageInput, OutMutated,
                Moon.FollowSkyOppositeSun);
            Y = PhaseCard.Bottom() + InspectorMetrics::SectionGap;

            // ── 5. Quick controls (.world-quick-presence: Visible | Follow Sky | Has atmosphere) ──
            const bool SlotVis = (ActiveSlot == 0u) ? Entry.VisibilityEnabled : Moon.Visible;
            const std::array<InspectorQuickSwitchSpec, 3u> Quick = {{
                { "Visible",        InspectorSwitchSymbol::Eye,   SlotVis,                    false },
                { "Follow Sky",     InspectorSwitchSymbol::Orbit, Moon.FollowSkyOppositeSun,  false },
                { "Has atmosphere", InspectorSwitchSymbol::Cloud, Moon.HasAtmosphere,         false },
            }};
            int32_t Clicked = -1;
            Y = InspectorPrimitives::ConstructWorldPresenceQuickControls(Surface, PageLeftX, Y, InnerWidth, Quick, PageInput, Clicked);
            if (Clicked == 0)
            {
                const bool NextVis = !SlotVis;
                Moon.Visible = NextVis;
                if (ActiveSlot == 0u) Entry.VisibilityEnabled = NextVis;
                OutMutated = true;
            }
            else if (Clicked == 1) { Moon.FollowSkyOppositeSun = !Moon.FollowSkyOppositeSun; OutMutated = true; }
            else if (Clicked == 2) { Moon.HasAtmosphere        = !Moon.HasAtmosphere;        OutMutated = true; }

            Surface.StrokeLine({ PageLeftX, Y + 2.0f }, { PageLeftX + InnerWidth, Y + 2.0f }, ColorRgba{ 255u, 255u, 255u, 12u }, 1.0f);
            Y += 14.0f;

            // ── 6. Tags & Notes cards ────────────────────────────────────────────────────
            Y = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, Y, InnerWidth, Instance.Tags, PageInput, OutMutated);
            Y = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, Y, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
        }
        else if (PageIndex == 1u)
        {
            // ── TAB 2: APPEARANCE ────────────────────────────────────────────────────────
            // Card 1: Moon catalogue (h = 231, horizontal scrolling flex strip of all 6 presets!)
            const Rectangle2D CatCard { PageLeftX, Y, InnerWidth, 231.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, CatCard, "Moon catalogue");

            const Rectangle2D StripClip { BodyX, CatCard.Y + 66.0f, BodyW, 142.0f };
            InspectorPrimitives::RegisterInteractiveRect(StripClip);

            const float TileW    = 108.0f;
            const float TileH    = 126.0f;
            const float TileGap  = 12.0f;
            const float ContentW = 6.0f * TileW + 5.0f * TileGap;
            const float MaxScroll = std::max(0.0f, ContentW - BodyW);
            Instance.CatalogueScrollX = std::clamp(Instance.CatalogueScrollX, 0.0f, MaxScroll);

            if (PageInput.PrimaryPointer.Enabled)
            {
                if (StripClip.Contains(Cursor) && std::fabs(PageInput.WheelDeltaY) > 0.01f)
                {
                    Instance.CatalogueScrollX = std::clamp(Instance.CatalogueScrollX - PageInput.WheelDeltaY * 36.0f, 0.0f, MaxScroll);
                }
                if (PageInput.PrimaryPointer.Pressed && StripClip.Contains(Cursor) && ActiveDragId == 0u)
                {
                    CatDragStartX  = Cursor.X;
                    CatDragOriginX = Instance.CatalogueScrollX;
                }
                if (PageInput.PrimaryPointer.Down && StripClip.Contains(Cursor) && ActiveDragId == 0u && std::fabs(Cursor.X - CatDragStartX) > 6.0f)
                {
                    ActiveDragId = CatStripDragId;
                }
                if (ActiveDragId == CatStripDragId)
                {
                    if (PageInput.PrimaryPointer.Down)
                    {
                        Instance.CatalogueScrollX = std::clamp(CatDragOriginX - (Cursor.X - CatDragStartX), 0.0f, MaxScroll);
                    }
                    else
                    {
                        ActiveDragId = 0u;
                    }
                }
            }

            Surface.PushClip(StripClip);
            for (uint32_t I = 0u; I < 6u; ++I)
            {
                const Rectangle2D Tile {
                    BodyX + static_cast<float>(I) * (TileW + TileGap) - Instance.CatalogueScrollX,
                    StripClip.Y + 2.0f,
                    TileW,
                    TileH
                };
                if (Tile.Right() < StripClip.X - 4.0f || Tile.X > StripClip.Right() + 4.0f) continue;

                RasterizeLunarGlobe(PresetGlobes[I], Moon, 176u, 176u, 82.0f, false, false, static_cast<uint8_t>(I));

                const bool Sel = (static_cast<uint32_t>(Moon.SurfacePreset) == I);
                const bool Hov = PageInput.PrimaryPointer.Enabled && StripClip.Contains(Cursor) && Tile.Contains(Cursor);
                if (Sel)
                {
                    Surface.FillRectangle(Tile, ColorRgba{ 42u, 43u, 46u, 255u }, 14.0f);
                    Surface.StrokeRectangle(Tile, ColorRgba{ 158u, 184u, 216u, 235u }, 14.0f, 1.2f);
                }
                else if (Hov)
                {
                    Surface.FillRectangle(Tile, ColorRgba{ 36u, 36u, 38u, 255u }, 14.0f);
                }

                const Rectangle2D Img { Tile.Center().X - 43.0f, Tile.Y + 8.0f, 86.0f, 86.0f };
                PresetGlobes[I].Present(Surface, Img, 0.0f, { 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Contain, ColorRgba{ 0u, 0u, 0u, 0u });

                const float NW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.4f, kMoonPresetNames[I]);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular,
                    { Tile.Center().X - NW * 0.5f, Tile.Bottom() - 22.0f },
                    11.4f, ColorRgba{ 232u, 234u, 238u, 255u }, kMoonPresetNames[I]);

                if (Hov && PageInput.PrimaryPointer.Pressed && ActiveDragId != CatStripDragId)
                {
                    Moon.SurfacePreset = static_cast<GeometricRaster::LunarSurfacePreset>(I);
                    OutMutated         = true;
                }
            }
            if (MaxScroll > 1.0f)
            {
                const float TrackW = BodyW;
                const float ThumbW = std::max(28.0f, TrackW * (BodyW / ContentW));
                const float ThumbX = BodyX + (Instance.CatalogueScrollX / MaxScroll) * (TrackW - ThumbW);
                Surface.FillRectangle({ BodyX, StripClip.Bottom() - 4.0f, TrackW, 3.0f }, ColorRgba{ 255u, 255u, 255u, 12u }, 1.5f);
                Surface.FillRectangle({ ThumbX, StripClip.Bottom() - 4.0f, ThumbW, 3.0f }, ColorRgba{ 255u, 255u, 255u, 48u }, 1.5f);
            }
            Surface.PopClip();

            Y = CatCard.Bottom() + InspectorMetrics::SectionGap;

            // Card 2: Moonlight, size and atmosphere (h = 895, matching tab-2-appearance-full.png 1:1!)
            const float PreviewScale = 444.0f / 300.0f;
            const float PreviewRadPx = std::min(78.0f, 14.0f + 26.0f * std::sqrt(std::max(0.05f, Moon.AngularDiameterDegrees))) * PreviewScale;
            RasterizeLunarGlobe(NightPreview, Moon, 444u, 312u, PreviewRadPx, true, true, 255u);

            const Rectangle2D LookCard { PageLeftX, Y, InnerWidth, 895.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, LookCard, "Moonlight, size and atmosphere");

            char BriBuf[24]{}, DiaBuf[24]{}, AtmBuf[24]{};
            std::snprintf(BriBuf, sizeof(BriBuf), "%.2f\xC3\x97", Moon.BrightnessMultiplier);
            std::snprintf(DiaBuf, sizeof(DiaBuf), "%.2f\xC2\xB0", Moon.AngularDiameterDegrees);
            if (Moon.HasAtmosphere)
                std::snprintf(AtmBuf, sizeof(AtmBuf), "%.2f\xC3\x97", Moon.AtmosphereIntensity);
            else
                std::snprintf(AtmBuf, sizeof(AtmBuf), "None");

            const float ColW = BodyW / 3.0f;
            const float KpiY = LookCard.Y + 66.0f;
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, KpiY }, 16.5f, ColorRgba{ 238u, 238u, 240u, 255u }, BriBuf);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, KpiY + 21.0f }, 10.6f, InspectorMetrics::MutedInk, "moonlight");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + ColW, KpiY }, 16.5f, ColorRgba{ 238u, 238u, 240u, 255u }, DiaBuf);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + ColW, KpiY + 21.0f }, 10.6f, InspectorMetrics::MutedInk, "across");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + ColW * 2.0f, KpiY }, 16.5f, ColorRgba{ 238u, 238u, 240u, 255u }, AtmBuf);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + ColW * 2.0f, KpiY + 21.0f }, 10.6f, InspectorMetrics::MutedInk, "atmosphere");

            // Night sky preview + dashed 0.52° natural reference ring
            const Rectangle2D NightBox { BodyX, LookCard.Y + 114.0f, BodyW, 156.0f };
            NightPreview.Present(Surface, NightBox, 10.0f, { 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Cover);
            Surface.StrokeRectangle(NightBox, ColorRgba{ 255u, 255u, 255u, 16u }, 10.0f, 1.0f);

            const float NatRadiusLogical = (14.0f + 26.0f * std::sqrt(0.52f)) * (NightBox.Width / 300.0f);
            DrawDashedCircle(Surface, NightBox.Center(), NatRadiusLogical, ColorRgba{ 220u, 230u, 255u, 145u }, 36, 1.0f);

            // Group 1: MOONLIGHT (Bright, Glow)
            float FY = NightBox.Bottom() + 14.0f;
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, FY }, 9.4f, InspectorMetrics::DimInk, "MOONLIGHT");
            FY += 32.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 7810u, "Bright", "\xC3\x97", "%.2g", 0.0f, 6.0f, Moon.BrightnessMultiplier, ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 7811u, "Glow",   "\xC3\x97", "%.2g", 0.0f, 3.0f, Moon.HaloGlowMultiplier,   ActiveDragId, PageInput, OutMutated);

            // Group 2: SIZE (Size + "Natural size · 0.52°" button)
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, FY + 2.0f }, 9.4f, InspectorMetrics::DimInk, "SIZE");
            FY += 34.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 7812u, "Size", "deg", "%.2f", 0.1f, 20.0f, Moon.AngularDiameterDegrees, ActiveDragId, PageInput, OutMutated);

            const Rectangle2D NatBtn { BodyX, FY + 2.0f, 134.0f, 29.0f };
            InspectorPrimitives::RegisterInteractiveRect(NatBtn);
            const bool NatHov = PageInput.PrimaryPointer.Enabled && NatBtn.Contains(Cursor);
            Surface.FillRectangle(NatBtn, NatHov ? ColorRgba{ 44u, 44u, 46u, 255u } : ColorRgba{ 34u, 34u, 36u, 255u }, 14.5f);
            Surface.StrokeRectangle(NatBtn, ColorRgba{ 255u, 255u, 255u, 22u }, 14.5f, 1.0f);
            const char* NatLbl = "Natural size \xC2\xB7 0.52\xC2\xB0";
            const float NatLW  = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.6f, NatLbl);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { NatBtn.Center().X - NatLW * 0.5f, NatBtn.Y + 7.5f }, 10.6f, ColorRgba{ 230u, 232u, 236u, 255u }, NatLbl);
            if (NatHov && PageInput.PrimaryPointer.Pressed)
            {
                Moon.AngularDiameterDegrees = 0.52f;
                OutMutated                  = true;
            }
            FY = NatBtn.Bottom() + 14.0f;

            // Group 3: ATMOSPHERE (Has atmosphere + Atmosphere intensity + Thickness scale + Atmosphere tint)
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, FY }, 9.4f, InspectorMetrics::DimInk, "ATMOSPHERE");
            FY += 32.0f;
            FY = InspectorPrimitives::ConstructToggleFieldRow(Surface, BodyX, FY, BodyW, "Has atmosphere", Moon.HasAtmosphere, PageInput, OutMutated);
            FY += 8.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 7813u, "Atmosphere intensity", "\xC3\x97", "%.2g", 0.0f, 3.0f, Moon.AtmosphereIntensity,      ActiveDragId, PageInput, OutMutated, !Moon.HasAtmosphere);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 7814u, "Thickness scale",      "\xC3\x97", "%.2g", 0.1f, 4.0f, Moon.AtmosphereThicknessScale, ActiveDragId, PageInput, OutMutated, !Moon.HasAtmosphere);
            (void)InspectorPrimitives::ConstructColourFieldRow(Surface, BodyX, FY, BodyW, 7815u, "Atmosphere tint", Moon.AtmosphereTint, ActiveDragId, PageInput, OutMutated, !Moon.HasAtmosphere);

            Y = LookCard.Bottom() + InspectorMetrics::SectionGap;
        }
        else
        {
            // ── TAB 3: POSITION ──────────────────────────────────────────────────────────
            // Card 1: Lunar position (h = 444, interactive spherical dial + Azimuth + Elevation)
            const Rectangle2D PosCard { PageLeftX, Y, InnerWidth, 444.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, PosCard, "Lunar position");
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { BodyX, PosCard.Y + 68.0f }, 11.4f, InspectorMetrics::MutedInk,
                Moon.FollowSkyOppositeSun ? "Solved direction \xC2\xB7 Follow sky is ON" : "Position in the sky \xC2\xB7 drag the spherical dial");

            const Point2D DialC { PosCard.Center().X, PosCard.Y + 170.0f };
            const float   R     = std::clamp(BodyW * 0.255f, 36.0f, 56.0f);
            const Rectangle2D DialHit { DialC.X - R - 18.0f, DialC.Y - R - 18.0f, (R + 18.0f) * 2.0f, (R + 18.0f) * 2.0f };
            InspectorPrimitives::RegisterInteractiveRect(DialHit);

            if (PageInput.PrimaryPointer.Enabled && !Moon.FollowSkyOppositeSun)
            {
                if (PageInput.PrimaryPointer.Pressed && DialHit.Contains(Cursor) && ActiveDragId == 0u)
                {
                    ActiveDragId = PosSphereDragId;
                }
                if (ActiveDragId == PosSphereDragId)
                {
                    if (PageInput.PrimaryPointer.Down)
                    {
                        const float NX = std::clamp((Cursor.X - DialC.X) / std::max(1.0f, R * 0.92f), -1.0f, 1.0f);
                        const float NY = std::clamp((DialC.Y - Cursor.Y) / std::max(1.0f, R * 0.85f), -1.0f, 1.0f);
                        const float El = std::asin(std::clamp(NY, -1.0f, 1.0f)) * Constants::RadToDegFloat;
                        float       Az = std::atan2(NX, std::sqrt(std::max(0.04f, 1.0f - NX * NX - NY * NY))) * Constants::RadToDegFloat;
                        if (Az < 0.0f) Az += 360.0f;
                        Moon.AzimuthDegrees   = std::round(Az);
                        Moon.ElevationDegrees = std::round(El);
                        OutMutated            = true;
                    }
                    else
                    {
                        ActiveDragId = 0u;
                    }
                }
            }

            // Outer tick ring + 3D sky sphere wireframe
            Surface.StrokeCircle(DialC, R + 12.0f, ColorRgba{ 255u, 255u, 255u, 22u }, 1.0f);
            for (int Deg = 0; Deg < 360; Deg += 15)
            {
                const float A  = static_cast<float>(Deg) * Constants::DegToRadFloat;
                const float R0 = R + 9.0f;
                const float R1 = R + 12.0f;
                Surface.StrokeLine({ DialC.X + std::sin(A) * R0, DialC.Y - std::cos(A) * R0 }, { DialC.X + std::sin(A) * R1, DialC.Y - std::cos(A) * R1 }, ColorRgba{ 255u, 255u, 255u, 28u }, 1.0f);
            }
            Surface.FillCircle(DialC, R, ColorRgba{ 26u, 33u, 45u, 255u });
            Surface.StrokeCircle(DialC, R, ColorRgba{ 118u, 136u, 162u, 145u }, 1.2f);

            // Latitude & meridian wireframe ellipses + horizon ellipse
            for (const float LatF : { -0.52f, 0.0f, 0.52f })
            {
                const float EY = DialC.Y + LatF * R * 0.82f;
                const float ER = std::sqrt(std::max(0.0f, R * R - (LatF * R * 0.82f) * (LatF * R * 0.82f)));
                for (int Seg = 0; Seg < 36; ++Seg)
                {
                    const float A0 = static_cast<float>(Seg) / 36.0f * Constants::TauFloat;
                    const float A1 = static_cast<float>(Seg + 1) / 36.0f * Constants::TauFloat;
                    Surface.StrokeLine(
                        { DialC.X + std::cos(A0) * ER, EY + std::sin(A0) * ER * 0.30f },
                        { DialC.X + std::cos(A1) * ER, EY + std::sin(A1) * ER * 0.30f },
                        (LatF == 0.0f) ? ColorRgba{ 152u, 170u, 194u, 130u } : ColorRgba{ 130u, 148u, 172u, 38u }, 1.0f);
                }
            }
            for (const float MXF : { 0.42f, 0.78f })
            {
                for (int Seg = 0; Seg < 36; ++Seg)
                {
                    const float A0 = static_cast<float>(Seg) / 36.0f * Constants::TauFloat;
                    const float A1 = static_cast<float>(Seg + 1) / 36.0f * Constants::TauFloat;
                    Surface.StrokeLine(
                        { DialC.X + std::cos(A0) * R * MXF, DialC.Y + std::sin(A0) * R },
                        { DialC.X + std::cos(A1) * R * MXF, DialC.Y + std::sin(A1) * R },
                        ColorRgba{ 130u, 148u, 172u, 32u }, 1.0f);
                }
            }
            Surface.FillCircle(DialC, 2.0f, ColorRgba{ 228u, 234u, 244u, 220u });

            // Cardinal N / E / S / W
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { DialC.X - 3.5f, DialC.Y - R - 24.0f }, 9.0f, InspectorMetrics::MutedInk, "N");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { DialC.X + R + 16.0f, DialC.Y - 4.5f }, 9.0f, InspectorMetrics::MutedInk, "E");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { DialC.X - 3.0f, DialC.Y + R + 14.0f }, 9.0f, InspectorMetrics::MutedInk, "S");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { DialC.X - R - 24.0f, DialC.Y - 4.5f }, 9.0f, InspectorMetrics::MutedInk, "W");

            // Moon orb + elevation arc from horizon plane
            const float AzRad = Moon.AzimuthDegrees * Constants::DegToRadFloat;
            const float ElRad = std::clamp(Moon.ElevationDegrees, -85.0f, 85.0f) * Constants::DegToRadFloat;
            const Point2D HorFoot { DialC.X + std::sin(AzRad) * R * 0.90f, DialC.Y - std::cos(AzRad) * R * 0.28f };
            const Point2D Handle  { DialC.X + std::sin(AzRad) * std::cos(ElRad) * R * 0.90f, DialC.Y - std::sin(ElRad) * R * 0.85f };
            Surface.StrokeLine(HorFoot, Handle, ColorRgba{ 196u, 218u, 248u, 175u }, 1.4f);
            InspectorPrimitives::ConstructDashedSegment(Surface, DialC, Handle, ColorRgba{ 165u, 186u, 215u, 130u }, 2.2f, 3.0f, 1.0f);
            Surface.FillCircle(Handle, 5.8f, ColorRgba{ 176u, 206u, 242u, 255u });
            Surface.StrokeCircle(Handle, 5.8f, ColorRgba{ 244u, 248u, 255u, 230u }, 1.1f);

            const char* OrbitNote = "Near side \xC2\xB7 drag to orbit";
            const float CapW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.6f, OrbitNote);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { DialC.X - CapW * 0.5f, DialC.Y + R + 28.0f }, 8.6f, InspectorMetrics::DimInk, OrbitNote);

            float FY = PosCard.Y + 278.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 7820u, "Azimuth",   "deg", "%.0f",   0.0f, 360.0f, Moon.AzimuthDegrees,   ActiveDragId, PageInput, OutMutated, Moon.FollowSkyOppositeSun);
            (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 7821u, "Elevation", "deg", "%.0f", -90.0f,  90.0f, Moon.ElevationDegrees, ActiveDragId, PageInput, OutMutated, Moon.FollowSkyOppositeSun);
            Y = PosCard.Bottom() + InspectorMetrics::SectionGap;

            // Card 2: Moon rotation (h = 507, lit 3D TurnGlobe + Roll + Pitch + "Reset orientation")
            RasterizeLunarGlobe(TurnGlobe, Moon, 344u, 344u, 164.0f, false, false, 255u);
            const Rectangle2D RotCard { PageLeftX, Y, InnerWidth, 507.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, RotCard, "Moon rotation");
            (void)InspectorPrimitives::ConstructWrappedParagraph(
                Surface, BodyX, RotCard.Y + 68.0f, BodyW, 11.4f, 16.5f, InspectorMetrics::MutedInk,
                "Surface orientation \xC2\xB7 independent of sky position");

            const float TurnD = std::clamp(BodyW - 12.0f, 120.0f, 168.0f);
            const Rectangle2D RotBox { RotCard.Center().X - TurnD * 0.5f, RotCard.Y + 112.0f + (168.0f - TurnD) * 0.5f, TurnD, TurnD };
            TurnGlobe.Present(Surface, RotBox, 0.0f, { 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Contain, ColorRgba{ 0u, 0u, 0u, 0u });

            float RY = RotCard.Y + 302.0f;
            RY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, RY, BodyW, 7822u, "Roll",  "deg", "%.0f",    0.0f, 360.0f, Moon.SurfaceRollDegrees,  ActiveDragId, PageInput, OutMutated);
            RY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, RY, BodyW, 7823u, "Pitch", "deg", "%.0f", -180.0f, 180.0f, Moon.SurfacePitchDegrees, ActiveDragId, PageInput, OutMutated);

            const Rectangle2D ResetBtn { BodyX, RY + 2.0f, 132.0f, 30.0f };
            InspectorPrimitives::RegisterInteractiveRect(ResetBtn);
            const bool ResHov = PageInput.PrimaryPointer.Enabled && ResetBtn.Contains(Cursor);
            Surface.FillRectangle(ResetBtn, ResHov ? ColorRgba{ 44u, 44u, 46u, 255u } : ColorRgba{ 34u, 34u, 36u, 255u }, 15.0f);
            Surface.StrokeRectangle(ResetBtn, ColorRgba{ 255u, 255u, 255u, 22u }, 15.0f, 1.0f);
            const float ResLW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.8f, "Reset orientation");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ResetBtn.Center().X - ResLW * 0.5f, ResetBtn.Y + 8.0f }, 10.8f, ColorRgba{ 230u, 232u, 236u, 255u }, "Reset orientation");
            if (ResHov && PageInput.PrimaryPointer.Pressed)
            {
                Moon.SurfaceRollDegrees  = 0.0f;
                Moon.SurfacePitchDegrees = 0.0f;
                OutMutated               = true;
            }

            Y = RotCard.Bottom() + InspectorMetrics::SectionGap;
        }

        return Y;
    });

    // Keep primary Instance.Moon synced with the active slot for WorldScene combination & external C++ readers
    Instance.Moon    = Instance.Slots[std::min<uint32_t>(Instance.ActiveSlotIndex, 5u)];
    LastObservedMoon = Instance.Moon;
    HasObservedMoon  = true;

    return FinalBottomY;
}

} // namespace Frontier
