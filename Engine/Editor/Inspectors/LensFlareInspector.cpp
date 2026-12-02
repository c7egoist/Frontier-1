/*============================================================================================================================================
                                                         LENSFLAREINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Lens Flare Inspector matching ?inspect=flare (4 tabs: Overview, Optics, Halo, Baking + LensFlare.js math)

#include "Engine/Editor/Inspectors/LensFlareInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier
{

namespace
{

[[nodiscard]] uint8_t ClampByteLf(float V) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(V), 0l, 255l));
}

struct FlareTypeWeights
{
    float Glow;
    float Burst;
    float Rays;
    float Streak;
    float Halo;
    float Ghosts;
};

constexpr std::array<FlareTypeWeights, 5u> kFlareTypeWeights = {{
    { 1.0f, 1.0f, 1.0f, 0.6f, 1.0f, 1.0f }, // Cinematic
    { 0.9f, 0.6f, 0.4f, 1.7f, 0.5f, 0.8f }, // Anamorphic
    { 1.0f, 1.5f, 1.4f, 0.3f, 0.4f, 0.6f }, // Starburst
    { 0.9f, 0.7f, 0.3f, 0.2f, 1.7f, 0.6f }, // Halo
    { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }, // Custom layers
}};

constexpr std::array<std::array<float, 3u>, 4u> kGhostTints = {{
    { 1.00f, 0.72f, 0.38f }, // Ghost amber
    { 0.55f, 1.00f, 0.62f }, // Ghost green
    { 0.45f, 0.62f, 1.00f }, // Ghost blue
    { 0.86f, 0.52f, 1.00f }, // Ghost violet
}};

// Exact deterministic ghost sequence matching LensFlare.js Sequence(Index, Salt)
[[nodiscard]] float GhostSequenceLf(uint32_t Index, uint32_t Salt) noexcept
{
    const float X = std::sin(static_cast<float>(Index) * 12.9898f + static_cast<float>(Salt) * 78.233f) * 43758.5453f;
    return X - std::floor(X);
}

// Signed polygonal / circular distance normalized to Radius (<= 1 inside polygon, > 1 outside)
[[nodiscard]] float GhostNormRadiusLf(float DX, float DY, float Radius, uint32_t Sides, float TurnRad) noexcept
{
    if (Radius <= 0.5f) return 2.0f;
    if (Sides < 3u)
    {
        return std::hypot(DX, DY) / Radius;
    }
    const float C   = std::cos(-TurnRad);
    const float S   = std::sin(-TurnRad);
    const float RX  = DX * C - DY * S;
    const float RY  = DX * S + DY * C;
    const float Sec = Constants::TauFloat / static_cast<float>(Sides);
    float Ang = std::atan2(RY, RX) - Constants::PiFloat / static_cast<float>(Sides);
    Ang = std::fmod(Ang, Sec);
    if (Ang < 0.0f) Ang += Sec;
    const float InRad = Radius * std::cos(Sec * 0.5f);
    return (std::hypot(RX, RY) * std::cos(Ang - Sec * 0.5f)) / std::max(0.5f, InRad);
}

// Small Project Zero specification-note badge next to non-spec field labels (matching 5x7 outline glyph in HTML)
void DrawSpecNoteGlyphLf(PixelSpace& Surface, Point2D Pos, const PaneInputReading& Input, const char* TooltipText) noexcept
{
    const Rectangle2D Doc { Pos.X, Pos.Y + 1.0f, 5.2f, 7.2f };
    Surface.StrokeRectangle(Doc, ColorRgba{ 148u, 148u, 154u, 165u }, 0.8f, 1.0f);
    const Rectangle2D Hit { Doc.X - 3.0f, Doc.Y - 3.0f, Doc.Width + 6.0f, Doc.Height + 6.0f };
    if (TooltipText != nullptr && Hit.Contains({ Input.PrimaryPointer.X, Input.PrimaryPointer.Y }))
    {
        InspectorPrimitives::QueueTooltip(Hit, "Specification note", TooltipText);
    }
}

void DrawScalarWithSpecNoteLf(
    PixelSpace& Surface, float BodyX, float& InOutY, float BodyW, uint32_t ControlId,
    const char* Label, const char* UnitText, const char* FormatSpec,
    float MinV, float MaxV, float& InOutVal, uint32_t& ActiveDragId,
    const PaneInputReading& Input, bool& OutChanged, const char* SpecNote) noexcept
{
    const float LabelW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.0f, Label);
    DrawSpecNoteGlyphLf(Surface, { BodyX + LabelW + 6.0f, InOutY + 1.5f }, Input, SpecNote);
    InOutY = InspectorPrimitives::ConstructScalarFieldRow(
        Surface, BodyX, InOutY, BodyW, ControlId, Label, UnitText, FormatSpec, MinV, MaxV, InOutVal, ActiveDragId, Input, OutChanged);
}

void DrawRightArrowLf(PixelSpace& Surface, Point2D MidLeft, float Length, ColorRgba Color) noexcept
{
    const Point2D Tip { MidLeft.X + Length, MidLeft.Y };
    Surface.StrokeLine(MidLeft, Tip, Color, 1.25f);
    Surface.StrokeLine({ Tip.X - 3.0f, Tip.Y - 2.6f }, Tip, Color, 1.25f);
    Surface.StrokeLine({ Tip.X - 3.0f, Tip.Y + 2.6f }, Tip, Color, 1.25f);
}

void DrawDownTrayIconLf(PixelSpace& Surface, Point2D Center, float Scale, ColorRgba Ink) noexcept
{
    Surface.StrokeLine({ Center.X, Center.Y - 5.2f * Scale }, { Center.X, Center.Y + 2.2f * Scale }, Ink, 1.5f);
    Surface.StrokeLine({ Center.X - 3.6f * Scale, Center.Y - 1.2f * Scale }, { Center.X, Center.Y + 2.4f * Scale }, Ink, 1.5f);
    Surface.StrokeLine({ Center.X + 3.6f * Scale, Center.Y - 1.2f * Scale }, { Center.X, Center.Y + 2.4f * Scale }, Ink, 1.5f);
    Surface.StrokeLine({ Center.X - 5.2f * Scale, Center.Y + 5.2f * Scale }, { Center.X + 5.2f * Scale, Center.Y + 5.2f * Scale }, Ink, 1.5f);
}

void DrawUpTrayIconLf(PixelSpace& Surface, Point2D Center, ColorRgba Ink) noexcept
{
    Surface.StrokeLine({ Center.X, Center.Y + 3.5f }, { Center.X, Center.Y - 3.5f }, Ink, 1.25f);
    Surface.StrokeLine({ Center.X - 2.6f, Center.Y - 1.0f }, { Center.X, Center.Y - 3.6f }, Ink, 1.25f);
    Surface.StrokeLine({ Center.X + 2.6f, Center.Y - 1.0f }, { Center.X, Center.Y - 3.6f }, Ink, 1.25f);
    Surface.StrokeLine({ Center.X - 3.5f, Center.Y + 4.8f }, { Center.X + 3.5f, Center.Y + 4.8f }, Ink, 1.25f);
}

void DrawBakeSparkleIconLf(PixelSpace& Surface, Point2D Center, ColorRgba Ink) noexcept
{
    const Rectangle2D Box { Center.X - 6.0f, Center.Y - 4.5f, 11.0f, 10.0f };
    Surface.StrokeRectangle(Box, Ink, 2.5f, 1.3f);
    Surface.FillRectangle({ Box.X + 3.5f, Box.Y + 3.0f, 4.0f, 4.0f }, ColorRgba{ Ink.Red, Ink.Green, Ink.Blue, 85u }, 1.0f);
    const Point2D Sp { Box.X + 0.5f, Box.Y + 0.5f };
    Surface.StrokeLine({ Sp.X - 2.5f, Sp.Y }, { Sp.X + 2.5f, Sp.Y }, Ink, 1.2f);
    Surface.StrokeLine({ Sp.X, Sp.Y - 2.5f }, { Sp.X, Sp.Y + 2.5f }, Ink, 1.2f);
}

void DrawRebakeCwIconLf(PixelSpace& Surface, Point2D Center, ColorRgba Ink) noexcept
{
    constexpr int Segs = 18;
    Point2D Prev {};
    for (int I = 0; I <= Segs; ++I)
    {
        const float A = (-0.62f + 1.65f * (static_cast<float>(I) / static_cast<float>(Segs))) * Constants::PiFloat;
        const Point2D P { Center.X + std::cos(A) * 5.0f, Center.Y + std::sin(A) * 5.0f };
        if (I > 0) Surface.StrokeLine(Prev, P, Ink, 1.35f);
        Prev = P;
    }
    const Point2D Tip { Center.X - 3.5f, Center.Y - 3.6f };
    Surface.StrokeLine(Tip, { Tip.X + 3.6f, Tip.Y + 0.2f }, Ink, 1.35f);
    Surface.StrokeLine(Tip, { Tip.X + 0.4f, Tip.Y + 3.6f }, Ink, 1.35f);
}

} // namespace

void LensFlareInspector::UpdateFlareComposite(const LensFlareInstanceData& Instance, bool MasterVisible)
{
    const auto& Flare = Instance.Flare;
    uint64_t Key = 0x1F1A8801ull
        ^ (MasterVisible ? 1ull : 0ull)
        ^ (Instance.AnamorphicEnabled ? 2ull : 0ull)
        ^ (Instance.StreaksEnabled ? 4ull : 0ull)
        ^ (Instance.StarburstEnabled ? 8ull : 0ull)
        ^ (Instance.FollowLight ? 16ull : 0ull);
    Key = InspectorPrimitives::MixRevisionU64(Key, Instance.TypeIndex);
    Key = InspectorPrimitives::MixRevisionU64(Key, Instance.RayPairs);
    Key = InspectorPrimitives::MixRevisionU64(Key, Instance.ApertureBlades);
    Key = InspectorPrimitives::MixRevisionU64(Key, Flare.GhostCount);
    Key = InspectorPrimitives::MixRevisionU64(Key, Flare.GhostSides);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.PreviewX);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.PreviewY);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Flare.FlareIntensity);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Flare.FlareSpread);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.LayerRotationDeg);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.StreakGain);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Flare.GhostIntensity);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Flare.GhostSpacing);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.HaloRadius);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Flare.HaloIntensity);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.HaloWidth);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.Chromatic);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Flare.StreakRotationDegrees);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.HaloRotationDegrees);

    const uint32_t W = 276u;
    const uint32_t H = 244u;
    FlareComposite.EnsureUpdated(Key, W, H, [&](std::vector<uint8_t>& Pixels)
    {
        if (!MasterVisible || !Flare.Enabled || Flare.FlareIntensity <= 0.002f)
        {
            std::fill(Pixels.begin(), Pixels.end(), 0u);
            for (std::size_t Off = 3u; Off < Pixels.size(); Off += 4u) Pixels[Off] = 255u;
            return;
        }

        const auto& TW      = kFlareTypeWeights[std::min<uint32_t>(Instance.TypeIndex, 4u)];
        const float Gain    = std::clamp(Flare.FlareIntensity, 0.0f, 3.0f);
        const float Spread  = std::clamp(Flare.FlareSpread, 0.2f, 2.0f);
        const float Short   = static_cast<float>(std::min(W, H));
        const float Sx      = std::clamp(Instance.PreviewX, 0.06f, 0.94f) * static_cast<float>(W);
        const float Sy      = std::clamp(Instance.PreviewY, 0.08f, 0.92f) * static_cast<float>(H);
        const float Cx      = static_cast<float>(W) * 0.5f;
        const float Cy      = static_cast<float>(H) * 0.5f;
        const float Turn    = Instance.LayerRotationDeg * Constants::DegToRadFloat;
        const float Toward  = Instance.FollowLight ? std::atan2(Sy - Cy, Sx - Cx) : 0.0f;
        const float StrTurn = Turn + Flare.StreakRotationDegrees * Constants::DegToRadFloat + Toward;
        const float HalTurn = Instance.HaloRotationDegrees * Constants::DegToRadFloat + Toward;
        const uint32_t Blades = std::clamp(Instance.ApertureBlades, 3u, 12u);
        const uint32_t Spikes = (Blades % 2u != 0u) ? (Blades * 2u) : Blades;
        const uint32_t Pairs  = std::clamp(Instance.RayPairs, 2u, 12u);
        const uint32_t Ghosts = std::min(Flare.GhostCount, 16u);
        const uint32_t Sides  = (Flare.GhostSides == 6u || Flare.GhostSides == 8u) ? Flare.GhostSides : 0u;

        // Precompute ghost element poses matching LensFlare.js PaintFlare
        struct GhostPose
        {
            float X, Y, Rad, Alpha;
            std::array<float, 3u> Col;
        };
        std::array<GhostPose, 16u> GhostList {};
        for (uint32_t Gi = 0u; Gi < Ghosts; ++Gi)
        {
            const float Along = 0.32f + ((Ghosts > 1u) ? (static_cast<float>(Gi) / static_cast<float>(Ghosts - 1u)) : 0.5f) * 1.75f * Flare.GhostSpacing;
            GhostList[Gi].X     = Sx + (Cx - Sx) * Along;
            GhostList[Gi].Y     = Sy + (Cy - Sy) * Along;
            GhostList[Gi].Rad   = std::max(2.0f, Short * (0.03f + 0.13f * GhostSequenceLf(Gi, 1u)) * Spread * 0.5f * 0.86f);
            GhostList[Gi].Alpha = Gain * Flare.GhostIntensity * TW.Ghosts * (0.16f + 0.24f * GhostSequenceLf(Gi, 2u));
            const auto& Hue     = kGhostTints[Gi % 4u];
            const float ChMix   = 0.25f + 0.75f * Instance.Chromatic;
            GhostList[Gi].Col   = {{
                1.0f + (Hue[0] - 1.0f) * ChMix,
                1.0f + (Hue[1] - 1.0f) * ChMix,
                1.0f + (Hue[2] - 1.0f) * ChMix,
            }};
        }

        const float HaloR     = Short * Instance.HaloRadius * 1.0f * Spread;
        const float HaloBand  = std::max(2.0f, Instance.HaloWidth * Short * 0.86f);
        const float HaloChrom = Instance.Chromatic * HaloBand * 0.48f;
        const float CosH      = std::cos(-HalTurn);
        const float SinH      = std::sin(-HalTurn);
        const float AnaAngle  = StrTurn - Turn;
        const float CosAna    = std::cos(-AnaAngle);
        const float SinAna    = std::sin(-AnaAngle);

        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            for (uint32_t X = 0u; X < W; ++X)
            {
                const float DX = static_cast<float>(X) - Sx;
                const float DY = static_cast<float>(Y) - Sy;
                const float D  = std::hypot(DX, DY);
                const float Ang = std::atan2(DY, DX);

                float R = 0.0f, G = 0.0f, B = 0.0f;

                // 1. Veiling glare + warm core glow
                const float GlowRad = std::max(6.0f, Short * 0.17f * Spread);
                const float VeilRad = std::max(18.0f, Short * 0.75f * Spread);
                const float Core = (std::exp(-D / (GlowRad * 0.19f)) * 245.0f + std::exp(-D / (GlowRad * 0.62f)) * 74.0f) * Gain * TW.Glow
                                 + std::exp(-D / (VeilRad * 0.45f)) * 22.0f * Gain * TW.Glow;
                R += Core;
                G += Core * 0.93f;
                B += Core * 0.80f;

                // 2. Aperture-blade diffraction starburst
                if (Instance.StarburstEnabled)
                {
                    const float BurstMaxR = Short * 0.31f * Spread;
                    if (D < BurstMaxR)
                    {
                        const float RelAng = Ang - Turn;
                        const float Sector = Constants::TauFloat / static_cast<float>(Spikes);
                        float ModA = std::fmod(RelAng + Constants::TauFloat * 4.0f, Sector);
                        const float DistSp = std::fabs(ModA - Sector * 0.5f) * D;
                        const float Taper  = 1.8f * (1.0f - D / BurstMaxR) + 0.25f;
                        if (DistSp < Taper + 1.2f)
                        {
                            const float Edge = std::clamp(1.0f - (DistSp - Taper * 0.35f) / (Taper * 0.85f + 0.6f), 0.0f, 1.0f);
                            const float Fade = std::pow(1.0f - D / BurstMaxR, 1.55f);
                            const float Amp  = Edge * Fade * 215.0f * Gain * TW.Burst;
                            R += Amp;
                            G += Amp * 0.94f;
                            B += Amp * 0.84f;
                        }
                    }
                }

                // 3. Fanned streak ray pairs
                if (Instance.StreaksEnabled)
                {
                    const float RayMaxR = Short * 0.47f * Spread;
                    if (D < RayMaxR)
                    {
                        const float BaseA = Ang - (StrTurn + 0.12f);
                        const float StepA = Constants::PiFloat / static_cast<float>(Pairs);
                        float ModR = std::fmod(BaseA + Constants::TauFloat * 4.0f, StepA);
                        const float Perp = std::fabs(std::sin(ModR - StepA * 0.5f)) * D;
                        if (Perp < 2.6f)
                        {
                            const float Wgt = std::exp(-Perp * 1.35f) * std::pow(1.0f - D / RayMaxR, 1.8f);
                            const float Amp = Wgt * 92.0f * Gain * Instance.StreakGain * TW.Rays;
                            R += Amp * 0.88f;
                            G += Amp * 0.92f;
                            B += Amp * 1.04f;
                        }
                    }
                }

                // 4. Horizontal / rotated anamorphic smear
                if (Instance.AnamorphicEnabled)
                {
                    const float AX = DX * CosAna - DY * SinAna;
                    const float AY = DX * SinAna + DY * CosAna;
                    const float AnaW = static_cast<float>(W) * 0.72f * Spread;
                    if (std::fabs(AX) < AnaW && std::fabs(AY) < 12.0f)
                    {
                        const float St = std::exp(-std::fabs(AY) / 2.1f) * std::exp(-std::fabs(AX) / (AnaW * 0.36f)) * 96.0f * Gain * Instance.StreakGain * TW.Streak;
                        R += St * 0.68f;
                        G += St * 0.84f;
                        B += St * 1.14f;
                    }
                }

                // 5. Lateral + radial chromatic halo ring
                if (Flare.HaloIntensity > 0.002f && D < HaloR + HaloBand * 3.5f && D > std::max(0.0f, HaloR - HaloBand * 3.5f))
                {
                    const float HX = DX * CosH - DY * SinH;
                    const float HY = DX * SinH + DY * CosH;
                    const std::array<float, 3u> Shifts = {{ -1.0f, 0.0f, +1.0f }};
                    std::array<float, 3u> HChan {{ 0.0f, 0.0f, 0.0f }};
                    for (uint32_t Ci = 0u; Ci < 3u; ++Ci)
                    {
                        const float ShX = Shifts[Ci] * HaloChrom * 1.35f;
                        const float ChR = HaloR + Shifts[Ci] * HaloChrom;
                        const float CD  = std::hypot(HX - ShX, HY);
                        const float T   = (CD - ChR) / HaloBand;
                        HChan[Ci]       = std::exp(-T * T * 1.85f);
                    }
                    const float ChMix = 0.28f + 0.56f * Instance.Chromatic;
                    const float White = (HChan[0] + HChan[1] + HChan[2]) / 3.0f;
                    const float HGain = 68.0f * Gain * Flare.HaloIntensity * TW.Halo;
                    R += (White * (1.0f - ChMix) * 1.04f + HChan[0] * ChMix) * HGain;
                    G += (White * (1.0f - ChMix) * 0.94f + HChan[1] * ChMix * 0.92f) * HGain;
                    B += (White * (1.0f - ChMix) * 0.78f + HChan[2] * ChMix * 0.88f) * HGain;
                }

                // 6. Coated aperture ghosts along optical axis
                for (uint32_t Gi = 0u; Gi < Ghosts; ++Gi)
                {
                    const auto& GP  = GhostList[Gi];
                    const float GDX = static_cast<float>(X) - GP.X;
                    const float GDY = static_cast<float>(Y) - GP.Y;
                    if (std::fabs(GDX) > GP.Rad * 1.25f || std::fabs(GDY) > GP.Rad * 1.25f) continue;
                    const float NR = GhostNormRadiusLf(GDX, GDY, GP.Rad, Sides, Turn);
                    if (NR < 1.12f)
                    {
                        const float Body = (NR <= 1.0f) ? (0.20f + 0.48f * std::pow(NR, 3.2f)) : 0.0f;
                        const float Rim  = std::exp(-std::pow((NR - 0.96f) / 0.065f, 2.0f)) * 0.62f;
                        const float Amp  = (Body + Rim) * 210.0f * GP.Alpha;
                        R += Amp * GP.Col[0];
                        G += Amp * GP.Col[1];
                        B += Amp * GP.Col[2];
                    }
                }

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteLf(R);
                Pixels[Off + 1u] = ClampByteLf(G);
                Pixels[Off + 2u] = ClampByteLf(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

void LensFlareInspector::UpdateFlareAtlas(const LensFlareInstanceData& Instance)
{
    const auto& Flare = Instance.Flare;
    uint64_t Key = 0x1F1A4409ull;
    Key = InspectorPrimitives::MixRevisionU64(Key, Instance.ApertureBlades);
    Key = InspectorPrimitives::MixRevisionU64(Key, Flare.GhostSides);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.Chromatic);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.HaloWidth);

    const uint32_t W = 376u;
    const uint32_t H = 188u;
    FlareAtlas.EnsureUpdated(Key, W, H, [&](std::vector<uint8_t>& Pixels)
    {
        const float CellW = static_cast<float>(W) * 0.25f;
        const float CellH = static_cast<float>(H) * 0.50f;
        const uint32_t Blades = std::clamp(Instance.ApertureBlades, 3u, 12u);
        const uint32_t Spikes = (Blades % 2u != 0u) ? (Blades * 2u) : Blades;
        const uint32_t Sides  = (Flare.GhostSides == 6u || Flare.GhostSides == 8u) ? Flare.GhostSides : 0u;

        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            const uint32_t Row = (Y < H / 2u) ? 0u : 1u;
            for (uint32_t X = 0u; X < W; ++X)
            {
                const uint32_t Col = std::min(3u, static_cast<uint32_t>(static_cast<float>(X) / CellW));
                const float LX = (static_cast<float>(X) - (static_cast<float>(Col) + 0.5f) * CellW) / (CellW * 0.5f);
                const float LY = (static_cast<float>(Y) - (static_cast<float>(Row) + 0.5f) * CellH) / (CellH * 0.5f);
                const float D  = std::hypot(LX, LY);

                float R = 0.0f, G = 0.0f, B = 0.0f;
                if (Row == 0u)
                {
                    if (Col == 0u) // Cell 0: Glow
                    {
                        const float Core = std::exp(-D * D * 6.5f) * 255.0f + std::exp(-D * 2.6f) * 72.0f;
                        R += Core; G += Core * 0.92f; B += Core * 0.78f;
                    }
                    else if (Col == 1u) // Cell 1: Starburst (Blades spikes)
                    {
                        if (D < 0.98f)
                        {
                            const float Ang    = std::atan2(LY, LX);
                            const float Sector = Constants::TauFloat / static_cast<float>(Spikes);
                            const float ModA   = std::fmod(Ang + Constants::TauFloat * 4.0f, Sector);
                            const float Perp   = std::fabs(ModA - Sector * 0.5f) * D;
                            const float Taper  = 0.055f * (1.0f - D) + 0.008f;
                            if (Perp < Taper * 1.8f)
                            {
                                const float Edge = std::clamp(1.0f - (Perp - Taper * 0.3f) / (Taper * 1.5f), 0.0f, 1.0f);
                                const float Amp  = Edge * std::pow(1.0f - D, 1.35f) * 245.0f;
                                R += Amp; G += Amp * 0.95f; B += Amp * 0.88f;
                            }
                            const float Dot = std::exp(-D * D * 90.0f) * 240.0f;
                            R += Dot; G += Dot; B += Dot;
                        }
                    }
                    else if (Col == 2u) // Cell 2: Lateral + radial Chromatic Halo
                    {
                        const float BaseR  = 0.78f;
                        const float WidthN = std::clamp(Instance.HaloWidth * 2.8f, 0.042f, 0.22f);
                        const float Spread = Instance.Chromatic * WidthN * 0.52f;
                        const std::array<float, 3u> Sh = {{ -1.0f, 0.0f, +1.0f }};
                        std::array<float, 3u> Ch {{ 0.0f, 0.0f, 0.0f }};
                        for (uint32_t Ci = 0u; Ci < 3u; ++Ci)
                        {
                            const float CD = std::hypot(LX - Sh[Ci] * Spread * 1.35f, LY);
                            const float T  = (CD - (BaseR + Sh[Ci] * Spread)) / WidthN;
                            Ch[Ci]         = std::exp(-T * T * 2.2f);
                        }
                        const float MixC = 0.28f + 0.54f * Instance.Chromatic;
                        const float Avg  = (Ch[0] + Ch[1] + Ch[2]) / 3.0f;
                        R += (Avg * (1.0f - MixC) * 1.05f + Ch[0] * MixC) * 215.0f;
                        G += (Avg * (1.0f - MixC) * 0.93f + Ch[1] * MixC * 0.90f) * 205.0f;
                        B += (Avg * (1.0f - MixC) * 0.72f + Ch[2] * MixC * 0.85f) * 195.0f;
                    }
                    else // Cell 3: Streak
                    {
                        const float St = std::exp(-std::fabs(LY) * 14.5f) * std::exp(-std::fabs(LX) * 2.4f) * 245.0f;
                        R += St * 0.68f; G += St * 0.84f; B += St * 1.15f;
                    }
                }
                else
                {
                    // Bottom row: 4 Ghost polygons (Round / Hexagon / Octagon) matching LensFlare.js coating tints
                    static constexpr std::array<std::array<float, 3u>, 4u> AtlasHues = {{
                        { 0.96f, 0.68f, 0.38f },
                        { 0.58f, 0.82f, 0.48f },
                        { 0.52f, 0.60f, 0.78f },
                        { 0.82f, 0.48f, 0.66f },
                    }};
                    const auto& Hue  = AtlasHues[Col];
                    const float MixC = 0.30f + 0.70f * Instance.Chromatic;
                    const float CR   = 0.72f * (1.0f - MixC) + Hue[0] * MixC;
                    const float CG   = 0.72f * (1.0f - MixC) + Hue[1] * MixC;
                    const float CB   = 0.72f * (1.0f - MixC) + Hue[2] * MixC;
                    const float NR   = GhostNormRadiusLf(LX, LY, 0.82f, Sides, 0.0f);
                    if (NR < 1.10f)
                    {
                        const float Body = (NR <= 1.0f) ? (0.34f + 0.24f * std::pow(NR, 2.6f)) : 0.0f;
                        const float Rim  = std::exp(-std::pow((NR - 0.95f) / 0.055f, 2.0f)) * 0.46f;
                        const float Amp  = (Body + Rim) * 215.0f;
                        R += Amp * CR; G += Amp * CG; B += Amp * CB;
                    }
                }

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteLf(R);
                Pixels[Off + 1u] = ClampByteLf(G);
                Pixels[Off + 2u] = ClampByteLf(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

float LensFlareInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, LensFlareInstanceData& Instance,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 4u> Pages = {{ "Overview", "Optics", "Halo", "Baking" }};
    const float CursorY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, CursorY, InnerWidth, 4u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIndex, float PageLeftX, const PaneInputReading& PageInput) -> float
        {
            float Y          = CursorY;
            auto& Flare      = Instance.Flare;
            const float PadX = InspectorMetrics::SectionPadX;
            const float BodyX = PageLeftX + PadX;
            const float BodyW = std::max(100.0f, InnerWidth - PadX * 2.0f);
            const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };

            if (PageIndex == 0u)
            {
                // ── TAB 1: OVERVIEW ──────────────────────────────────────────────────────────
                UpdateFlareComposite(Instance, Entry.VisibilityEnabled);

                // 1. Flare composite card (h = 425 matching tab-1-overview-metrics.json)
                const Rectangle2D CompCard { PageLeftX, Y, InnerWidth, 425.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, CompCard, "Flare composite");

                char GainBuf[16]{};
                std::snprintf(GainBuf, sizeof(GainBuf), "%.2f", Flare.FlareIntensity);
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, CompCard.Y + 56.0f, GainBuf, "\xC3\x97", nullptr, 46.0f);

                const Rectangle2D ImgBox { BodyX, CompCard.Y + 124.0f, BodyW, 196.0f };
                InspectorPrimitives::RegisterInteractiveRect(ImgBox);
                FlareComposite.Present(Surface, ImgBox, 12.0f, { 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Cover);
                Surface.StrokeRectangle(ImgBox, ColorRgba{ 255u, 255u, 255u, 16u }, 12.0f, 1.0f);

                if (ImgBox.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
                {
                    DraggingSun = true;
                }
                if (DraggingSun)
                {
                    if (PageInput.PrimaryPointer.Down)
                    {
                        const float NX = std::clamp((Cursor.X - ImgBox.X) / std::max(1.0f, ImgBox.Width),  0.06f, 0.94f);
                        const float NY = std::clamp((Cursor.Y - ImgBox.Y) / std::max(1.0f, ImgBox.Height), 0.08f, 0.92f);
                        if (std::fabs(NX - Instance.PreviewX) > 1.0e-4f || std::fabs(NY - Instance.PreviewY) > 1.0e-4f)
                        {
                            Instance.PreviewX = NX;
                            Instance.PreviewY = NY;
                            OutMutated        = true;
                        }
                    }
                    else
                    {
                        DraggingSun = false;
                    }
                }

                (void)InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, BodyX, CompCard.Y + 338.0f, BodyW, 11.0f, 16.0f, InspectorMetrics::MutedInk,
                    "Drag the sun \xC2\xB7 drawn by the 3D viewport's flare code from the atlas below, over black. Only this preview moves.");
                Y = CompCard.Bottom() + InspectorMetrics::SectionGap;

                // 2. Quick controls (4 switches: Enabled, Anamorphic, Streaks, Starburst)
                const std::array<InspectorQuickSwitchSpec, 4u> Quick = {{
                    { "Enabled",    InspectorSwitchSymbol::Starburst,  Entry.VisibilityEnabled && Flare.Enabled, false },
                    { "Anamorphic", InspectorSwitchSymbol::Anamorphic, Instance.AnamorphicEnabled,               false },
                    { "Streaks",    InspectorSwitchSymbol::Streaks,    Instance.StreaksEnabled,                  false },
                    { "Starburst",  InspectorSwitchSymbol::Starburst,  Instance.StarburstEnabled,                false },
                }};
                int32_t Clicked = -1;
                Y = InspectorPrimitives::ConstructQuickSwitchSection(Surface, PageLeftX, Y, InnerWidth, Quick, PageInput, Clicked);
                if (Clicked == 0)
                {
                    const bool Next         = !(Entry.VisibilityEnabled && Flare.Enabled);
                    Entry.VisibilityEnabled = Next;
                    Flare.Enabled           = Next;
                    OutMutated              = true;
                }
                else if (Clicked == 1) { Instance.AnamorphicEnabled = !Instance.AnamorphicEnabled; OutMutated = true; }
                else if (Clicked == 2) { Instance.StreaksEnabled    = !Instance.StreaksEnabled;    OutMutated = true; }
                else if (Clicked == 3) { Instance.StarburstEnabled  = !Instance.StarburstEnabled;  OutMutated = true; }

                // 3. Flare source card (h = 311: Intensity, Type, Style)
                const Rectangle2D SrcCard { PageLeftX, Y, InnerWidth, 311.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, SrcCard, "Flare source");
                float SY = SrcCard.Y + 68.0f;
                SY = InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, SY, BodyW, 8300u,
                    "Intensity", "\xC3\x97", "%.2g", 0.0f, 3.0f, Flare.FlareIntensity, ActiveDragId, PageInput, OutMutated);

                static constexpr std::array<const char*, 5u> TypeOptions = {{
                    "Cinematic", "Anamorphic", "Starburst", "Halo", "Custom layers"
                }};
                const float TypeLabelW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.0f, "Type");
                DrawSpecNoteGlyphLf(Surface, { BodyX + TypeLabelW + 6.0f, SY + 1.5f }, PageInput,
                    "Specification styles are Anamorphic, Streaks and Halos; Cinematic, Starburst and Custom layers are editor extras.");
                SY = InspectorPrimitives::ConstructSelectFieldRow(
                    Surface, BodyX, SY, BodyW, "Type", TypeOptions, Instance.TypeIndex, PageInput, OutMutated);

                static constexpr std::array<const char*, 3u> StyleOptions = {{ "Anamorphic", "Streaks", "Halos" }};
                uint32_t StyleIdx = std::min<uint32_t>(static_cast<uint32_t>(Flare.Style), 2u);
                bool StyleChanged = false;
                (void)InspectorPrimitives::ConstructSelectFieldRow(
                    Surface, BodyX, SY, BodyW, "Style", StyleOptions, StyleIdx, PageInput, StyleChanged);
                if (StyleChanged)
                {
                    Flare.Style = static_cast<GeometricRaster::LensFlareStyle>(StyleIdx);
                    OutMutated  = true;
                }
                Y = SrcCard.Bottom() + InspectorMetrics::SectionGap;

                // 4. Interactive Tags ("camera", "optics") & Notes cards
                Y = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, Y, InnerWidth, Instance.Tags, PageInput, OutMutated);
                Y = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, Y, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return Y;
            }

            if (PageIndex == 1u)
            {
                // ── TAB 2: OPTICS ────────────────────────────────────────────────────────────
                // 1. Flare layers card (h = 432)
                const Rectangle2D LayCard { PageLeftX, Y, InnerWidth, 432.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, LayCard, "Flare layers");
                (void)InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, BodyX, LayCard.Y + 68.0f, BodyW, 11.0f, 16.0f, InspectorMetrics::MutedInk,
                    "Combine layers instead of choosing just one. Editing a layer selects Custom layers.");

                float FY = LayCard.Y + 121.0f;
                bool LayerEdited = false;
                FY = InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, FY, BodyW, 8301u, "Spread", "\xC3\x97", "%.2g", 0.2f, 2.0f, Flare.FlareSpread, ActiveDragId, PageInput, LayerEdited);
                FY = InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, FY, BodyW, 8302u, "Rotation", "deg", "%.0f", 0.0f, 180.0f, Instance.LayerRotationDeg, ActiveDragId, PageInput, LayerEdited);

                float RayPairsF = static_cast<float>(Instance.RayPairs);
                bool  RaysCh    = false;
                DrawScalarWithSpecNoteLf(
                    Surface, BodyX, FY, BodyW, 8303u, "Ray pairs", "", "%.0f", 2.0f, 12.0f,
                    RayPairsF, ActiveDragId, PageInput, RaysCh, "Not listed in the specification.");
                if (RaysCh)
                {
                    Instance.RayPairs = static_cast<uint32_t>(std::clamp(std::lround(RayPairsF), 2l, 12l));
                    LayerEdited       = true;
                }

                DrawScalarWithSpecNoteLf(
                    Surface, BodyX, FY, BodyW, 8304u, "Streak gain", "\xC3\x97", "%.2g", 0.0f, 3.0f,
                    Instance.StreakGain, ActiveDragId, PageInput, LayerEdited, "Not listed in the specification.");
                if (LayerEdited)
                {
                    Instance.TypeIndex = 4u; // Editing a layer selects Custom layers
                    OutMutated         = true;
                }
                Y = LayCard.Bottom() + InspectorMetrics::SectionGap;

                // 2. Lens ghosts card (h = 508 matching tab-2-optics-metrics.json)
                const Rectangle2D GhostCard { PageLeftX, Y, InnerWidth, 508.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, GhostCard, "Lens ghosts");
                char GhBuf[16]{};
                std::snprintf(GhBuf, sizeof(GhBuf), "%u", Flare.GhostCount);
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, GhostCard.Y + 56.0f, GhBuf, "elements", nullptr, 46.0f);

                float GY  = GhostCard.Y + 123.0f;
                float GhF = static_cast<float>(Flare.GhostCount);
                bool  GhCh = false;
                GY = InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, GY, BodyW, 8305u, "Ghosts", "", "%.0f", 0.0f, 16.0f, GhF, ActiveDragId, PageInput, GhCh);
                if (GhCh)
                {
                    Flare.GhostCount = static_cast<uint32_t>(std::clamp(std::lround(GhF), 0l, 16l));
                    OutMutated       = true;
                }
                GY = InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, GY, BodyW, 8306u, "Ghost brightness", "\xC3\x97", "%.2g", 0.0f, 2.5f, Flare.GhostIntensity, ActiveDragId, PageInput, OutMutated);
                GY = InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, GY, BodyW, 8307u, "Ghost spacing", "\xC3\x97", "%.2g", 0.2f, 1.8f, Flare.GhostSpacing, ActiveDragId, PageInput, OutMutated);

                static constexpr std::array<const char*, 3u> ShapeOptions = {{
                    "Round (0 sides)", "Hexagon (6)", "Octagon (8)"
                }};
                uint32_t ShapeIdx = (Flare.GhostSides == 6u) ? 1u : ((Flare.GhostSides == 8u) ? 2u : 0u);
                bool ShapeChanged = false;
                GY = InspectorPrimitives::ConstructSelectFieldRow(
                    Surface, BodyX, GY, BodyW, "Ghost shape", ShapeOptions, ShapeIdx, PageInput, ShapeChanged);
                if (ShapeChanged)
                {
                    Flare.GhostSides = (ShapeIdx == 1u) ? 6u : ((ShapeIdx == 2u) ? 8u : 0u);
                    OutMutated       = true;
                }

                float BladesF = static_cast<float>(Instance.ApertureBlades);
                bool  BladesCh = false;
                DrawScalarWithSpecNoteLf(
                    Surface, BodyX, GY, BodyW, 8308u, "Aperture Blades", "", "%.0f", 3.0f, 12.0f,
                    BladesF, ActiveDragId, PageInput, BladesCh, "Not listed in the specification (ghost sides are 0 / 6 / 8).");
                if (BladesCh)
                {
                    Instance.ApertureBlades = static_cast<uint32_t>(std::clamp(std::lround(BladesF), 3l, 12l));
                    OutMutated              = true;
                }
                return GhostCard.Bottom() + InspectorMetrics::SectionGap;
            }

            if (PageIndex == 2u)
            {
                // ── TAB 3: HALO ──────────────────────────────────────────────────────────────
                // 1. Halo & optical response card (h = 379)
                const Rectangle2D HaloCard { PageLeftX, Y, InnerWidth, 379.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, HaloCard, "Halo & optical response");
                float HY = HaloCard.Y + 68.0f;
                DrawScalarWithSpecNoteLf(
                    Surface, BodyX, HY, BodyW, 8310u, "Halo Radius", "", "%.2g", 0.1f, 1.2f,
                    Instance.HaloRadius, ActiveDragId, PageInput, OutMutated, "Not listed in the specification.");
                HY = InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, HY, BodyW, 8311u, "Halo brightness", "\xC3\x97", "%.2g", 0.0f, 2.5f, Flare.HaloIntensity, ActiveDragId, PageInput, OutMutated);
                DrawScalarWithSpecNoteLf(
                    Surface, BodyX, HY, BodyW, 8312u, "Halo width", "", "%.3g", 0.005f, 0.2f,
                    Instance.HaloWidth, ActiveDragId, PageInput, OutMutated, "Not listed in the specification.");
                DrawScalarWithSpecNoteLf(
                    Surface, BodyX, HY, BodyW, 8313u, "Chromatic", "", "%.2g", 0.0f, 1.0f,
                    Instance.Chromatic, ActiveDragId, PageInput, OutMutated, "Not listed in the specification.");
                Y = HaloCard.Bottom() + InspectorMetrics::SectionGap;

                // 2. Rotation card (h = 343 matching tab-3-halo-metrics.json)
                const Rectangle2D RotCard { PageLeftX, Y, InnerWidth, 343.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, RotCard, "Rotation");
                float RY = RotCard.Y + 68.0f;
                DrawScalarWithSpecNoteLf(
                    Surface, BodyX, RY, BodyW, 8314u, "Streak rotation", "deg", "%.0f", 0.0f, 360.0f,
                    Flare.StreakRotationDegrees, ActiveDragId, PageInput, OutMutated, "Not listed in the specification (Follow-up 84).");
                DrawScalarWithSpecNoteLf(
                    Surface, BodyX, RY, BodyW, 8315u, "Halo rotation", "deg", "%.0f", 0.0f, 360.0f,
                    Instance.HaloRotationDegrees, ActiveDragId, PageInput, OutMutated, "Not listed in the specification (Follow-up 84).");

                const float FollowW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.4f, "Follow light");
                DrawSpecNoteGlyphLf(Surface, { BodyX + FollowW + 6.0f, RY + 5.5f }, PageInput, "Not listed in the specification (Follow-up 84).");
                RY = InspectorPrimitives::ConstructToggleFieldRow(
                    Surface, BodyX, RY, BodyW, "Follow light", Instance.FollowLight, PageInput, OutMutated);

                (void)InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, BodyX, RY + 4.0f, BodyW, 11.0f, 16.0f, InspectorMetrics::MutedInk,
                    "Follow light adds the angle from the frame centre to the light, so the streaks and the halo swing round with it.");
                return RotCard.Bottom() + InspectorMetrics::SectionGap;
            }

            // ── TAB 4: BAKING ────────────────────────────────────────────────────────────
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Medium, { PageLeftX, Y + 3.0f }, 9.8f, InspectorMetrics::MutedInk, "BAKING");
            const char* SubRight = "Browser bake \xC2\xB7 the 3D viewport uses this";
            const float SRW      = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.6f, SubRight);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { PageLeftX + InnerWidth - SRW, Y + 3.0f }, 9.6f, InspectorMetrics::DimInk, SubRight);
            Y += 29.0f;

            auto& BakeSlot = Instance.FlareAtlasBake;
            if (!BakeSlot.Baked && !BakeSlot.SettingsOpen)
            {
                // State A: Unbaked (0 atlas GPU uploads — matching tab-4-baking-unbaked.png 1:1)
                const Rectangle2D Card { PageLeftX, Y, InnerWidth, 197.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, Card, "Lens flare image");

                const Rectangle2D LeftTile { BodyX, Card.Y + 64.0f, 102.0f, 108.0f };
                Surface.FillRectangle(LeftTile, ColorRgba{ 35u, 35u, 37u, 255u }, 12.0f);
                Surface.StrokeRectangle(LeftTile, ColorRgba{ 255u, 255u, 255u, 15u }, 12.0f, 1.0f);
                const Rectangle2D IconWell { LeftTile.Center().X - 18.0f, LeftTile.Y + 12.0f, 36.0f, 36.0f };
                Surface.FillRectangle(IconWell, ColorRgba{ 46u, 46u, 49u, 255u }, 9.0f);
                DrawDownTrayIconLf(Surface, IconWell.Center(), 1.15f, ColorRgba{ 165u, 165u, 170u, 255u });

                const float Uw1 = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.6f, "Use baked");
                const float Uw2 = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.6f, "image");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftTile.Center().X - Uw1 * 0.5f, LeftTile.Y + 56.0f }, 10.6f, InspectorMetrics::MutedInk, "Use baked");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftTile.Center().X - Uw2 * 0.5f, LeftTile.Y + 70.0f }, 10.6f, InspectorMetrics::MutedInk, "image");
                const float UnW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 8.2f, "UNAVAILABLE");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { LeftTile.Center().X - UnW * 0.5f, LeftTile.Y + 89.0f }, 8.2f, InspectorMetrics::DimInk, "UNAVAILABLE");

                const float RightX = LeftTile.Right() + 10.0f;
                const float RightW = std::max(84.0f, BodyX + BodyW - RightX);
                const Rectangle2D BakeBtn { RightX, Card.Y + 64.0f, RightW, 34.0f };
                const bool BakeHov = BakeBtn.Contains(Cursor);
                InspectorPrimitives::RegisterInteractiveRect(BakeBtn);
                Surface.FillRectangle(BakeBtn, BakeHov ? ColorRgba{ 45u, 45u, 48u, 255u } : ColorRgba{ 36u, 36u, 38u, 255u }, 9.0f);
                Surface.StrokeRectangle(BakeBtn, ColorRgba{ 255u, 255u, 255u, 22u }, 9.0f, 1.0f);
                DrawBakeSparkleIconLf(Surface, { BakeBtn.X + RightW * 0.5f - 17.0f, BakeBtn.Center().Y }, ColorRgba{ 232u, 232u, 236u, 255u });
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { BakeBtn.X + RightW * 0.5f - 4.0f, BakeBtn.Y + 10.5f }, 11.2f, ColorRgba{ 232u, 232u, 236u, 255u }, "Bake");
                if (BakeHov && PageInput.PrimaryPointer.Pressed)
                {
                    BakeSlot.SettingsOpen = true;
                    OutMutated            = true;
                }

                const Rectangle2D LoadBtn { RightX, BakeBtn.Bottom() + 8.0f, RightW, 34.0f };
                Surface.FillRectangle(LoadBtn, ColorRgba{ 34u, 34u, 36u, 255u }, 9.0f);
                Surface.StrokeRectangle(LoadBtn, ColorRgba{ 255u, 255u, 255u, 15u }, 9.0f, 1.0f);
                DrawUpTrayIconLf(Surface, { LoadBtn.X + 20.0f, LoadBtn.Center().Y }, InspectorMetrics::DimInk);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LoadBtn.X + 32.0f, LoadBtn.Y + 10.5f }, 10.8f, InspectorMetrics::MutedInk, "Load image");

                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { RightX, LoadBtn.Bottom() + 14.0f }, 9.4f, InspectorMetrics::MutedInk, "Not baked \xC2\xB7 1024 \xC3\x97 512");
                return Card.Bottom() + InspectorMetrics::SectionGap;
            }

            if (!BakeSlot.Baked && BakeSlot.SettingsOpen)
            {
                // State B: Bake settings face (single 1024 x 512 default tile matching tab-4-baking-settings.png 1:1)
                const Rectangle2D Card { PageLeftX, Y, InnerWidth, 412.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, Card, "Lens flare image");

                float SY = Card.Y + 66.0f;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { BodyX, SY }, 11.4f, ColorRgba{ 236u, 236u, 240u, 255u }, "Bake settings");
                const float BsW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 11.4f, "Bake settings");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BsW + 8.0f, SY + 0.5f }, 10.8f, InspectorMetrics::MutedInk, "Flare atlas");
                SY += 26.0f;

                // Single half-width gold preset button ("1024 x 512 / default")
                const float OptW = std::floor((BodyW - 8.0f) * 0.5f);
                const Rectangle2D OptBtn { BodyX, SY, OptW, 44.0f };
                Surface.FillRectangle(OptBtn, ColorRgba{ 58u, 48u, 32u, 255u }, 9.0f);
                Surface.StrokeRectangle(OptBtn, ColorRgba{ 206u, 166u, 92u, 215u }, 9.0f, 1.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { OptBtn.X + 10.0f, OptBtn.Y + 8.5f }, 11.0f, ColorRgba{ 246u, 218u, 158u, 255u }, "1024 \xC3\x97 512");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { OptBtn.X + 10.0f, OptBtn.Y + 25.0f }, 9.4f, InspectorMetrics::MutedInk, "default");
                SY = OptBtn.Bottom() + 12.0f;

                // Metadata box
                const Rectangle2D MetaBox { BodyX, SY, BodyW, 162.0f };
                Surface.FillRectangle(MetaBox, ColorRgba{ 29u, 29u, 31u, 255u }, 10.0f);
                Surface.StrokeRectangle(MetaBox, ColorRgba{ 255u, 255u, 255u, 16u }, 10.0f, 1.0f);

                const float KeyX = MetaBox.X + 12.0f;
                const float ValX = MetaBox.X + 82.0f;
                float MY         = MetaBox.Y + 12.0f;
                auto DrawMetaRow = [&](const char* K, const char* V)
                {
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { KeyX, MY + 1.0f }, 8.4f, InspectorMetrics::DimInk, K);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX, MY }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, V);
                    MY += 22.0f;
                };
                DrawMetaRow("RESOLUTION", "1024 \xC3\x97 512");
                DrawMetaRow("FORMAT",     "RGBA8 sRGB \xC2\xB7 4 \xC3\x97 2 sprites");
                DrawMetaRow("TEXELS",     "524,288");
                DrawMetaRow("SIZE",       "2.0 MB \xC2\xB7 4 bytes a texel");

                // X row: Sprite 1 -> 4 · 1024 columns
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { KeyX, MY + 1.0f }, 8.4f, InspectorMetrics::DimInk, "X");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX, MY }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, "Sprite 1");
                const float Sp1W = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.0f, "Sprite 1");
                DrawRightArrowLf(Surface, { ValX + Sp1W + 4.0f, MY + 6.0f }, 8.0f, ColorRgba{ 196u, 196u, 202u, 255u });
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX + Sp1W + 16.0f, MY }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, "4 \xC2\xB7 1024 columns");
                MY += 22.0f;

                // Y row: Row Lights -> Ghosts · 512 / rows
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { KeyX, MY + 1.0f }, 8.4f, InspectorMetrics::DimInk, "Y");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX, MY }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, "Row Lights");
                const float RlW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.0f, "Row Lights");
                DrawRightArrowLf(Surface, { ValX + RlW + 4.0f, MY + 6.0f }, 8.0f, ColorRgba{ 196u, 196u, 202u, 255u });
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX + RlW + 16.0f, MY }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, "Ghosts \xC2\xB7 512");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ValX, MY + 15.0f }, 10.0f, ColorRgba{ 218u, 218u, 222u, 255u }, "rows");

                // Cancel + gold Bake buttons
                const float BtnY = MetaBox.Bottom() + 12.0f;
                const Rectangle2D ConfirmBtn { BodyX + BodyW - 76.0f, BtnY, 76.0f, 30.0f };
                const Rectangle2D CancelBtn  { ConfirmBtn.X - 68.0f,  BtnY, 60.0f, 30.0f };
                InspectorPrimitives::RegisterInteractiveRect(CancelBtn);
                InspectorPrimitives::RegisterInteractiveRect(ConfirmBtn);

                Surface.FillRectangle(CancelBtn, CancelBtn.Contains(Cursor) ? ColorRgba{ 44u, 44u, 48u, 255u } : ColorRgba{ 35u, 35u, 38u, 255u }, 8.0f);
                Surface.StrokeRectangle(CancelBtn, ColorRgba{ 255u, 255u, 255u, 20u }, 8.0f, 1.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { CancelBtn.X + 12.0f, CancelBtn.Y + 9.0f }, 10.6f, ColorRgba{ 214u, 214u, 218u, 255u }, "Cancel");

                Surface.FillRectangle(ConfirmBtn, ConfirmBtn.Contains(Cursor) ? ColorRgba{ 76u, 62u, 38u, 255u } : ColorRgba{ 62u, 50u, 32u, 255u }, 8.0f);
                Surface.StrokeRectangle(ConfirmBtn, ColorRgba{ 208u, 168u, 94u, 210u }, 8.0f, 1.0f);
                DrawBakeSparkleIconLf(Surface, { ConfirmBtn.X + 20.0f, ConfirmBtn.Center().Y }, ColorRgba{ 246u, 218u, 158u, 255u });
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { ConfirmBtn.X + 34.0f, ConfirmBtn.Y + 9.0f }, 10.8f, ColorRgba{ 246u, 218u, 158u, 255u }, "Bake");

                if (CancelBtn.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
                {
                    BakeSlot.SettingsOpen = false;
                    OutMutated            = true;
                }
                else if (ConfirmBtn.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
                {
                    BakeSlot.SettingsOpen = false;
                    BakeSlot.Baked        = true;
                    OutMutated            = true;
                }
                return Card.Bottom() + InspectorMetrics::SectionGap;
            }

            // State C: Baked 4x2 sprite sheet matching tab-4-baking-confirmed.png 1:1
            UpdateFlareAtlas(Instance);
            const Rectangle2D AtlasCard { PageLeftX, Y, InnerWidth, 266.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, AtlasCard, "Lens flare image");

            const Rectangle2D BakedPill { BodyX, AtlasCard.Y + 64.0f, 68.0f, 24.0f };
            Surface.FillRectangle(BakedPill, ColorRgba{ 24u, 46u, 34u, 255u }, 12.0f);
            Surface.StrokeRectangle(BakedPill, ColorRgba{ 74u, 156u, 102u, 165u }, 12.0f, 1.0f);
            Surface.StrokeLine({ BakedPill.X + 10.0f, BakedPill.Y + 12.5f }, { BakedPill.X + 13.0f, BakedPill.Y + 15.5f }, ColorRgba{ 126u, 228u, 156u, 255u }, 1.5f);
            Surface.StrokeLine({ BakedPill.X + 13.0f, BakedPill.Y + 15.5f }, { BakedPill.X + 18.5f, BakedPill.Y + 9.5f  }, ColorRgba{ 126u, 228u, 156u, 255u }, 1.5f);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { BakedPill.X + 24.0f, BakedPill.Y + 6.0f }, 10.4f, ColorRgba{ 138u, 232u, 166u, 255u }, "Baked");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BakedPill.Right() + 8.0f, BakedPill.Y + 6.5f }, 10.2f, InspectorMetrics::MutedInk, "1024 \xC3\x97 512");

            const Rectangle2D SaveBtn   { BodyX + BodyW - 26.0f, AtlasCard.Y + 63.0f, 26.0f, 26.0f };
            const Rectangle2D RebakeBtn { SaveBtn.X - 31.0f,     AtlasCard.Y + 63.0f, 26.0f, 26.0f };
            InspectorPrimitives::RegisterInteractiveRect(RebakeBtn);
            InspectorPrimitives::RegisterInteractiveRect(SaveBtn);
            for (const auto& Btn : { RebakeBtn, SaveBtn })
            {
                Surface.FillRectangle(Btn, Btn.Contains(Cursor) ? ColorRgba{ 44u, 44u, 48u, 255u } : ColorRgba{ 35u, 35u, 38u, 255u }, 7.0f);
                Surface.StrokeRectangle(Btn, ColorRgba{ 255u, 255u, 255u, 18u }, 7.0f, 1.0f);
            }
            DrawRebakeCwIconLf(Surface, RebakeBtn.Center(), ColorRgba{ 196u, 196u, 202u, 255u });
            DrawDownTrayIconLf(Surface, SaveBtn.Center(), 0.82f, ColorRgba{ 196u, 196u, 202u, 255u });
            if (RebakeBtn.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
            {
                BakeSlot.Baked        = false;
                BakeSlot.SettingsOpen = false;
                OutMutated            = true;
            }

            const Rectangle2D AtlasBox { BodyX + 40.0f, AtlasCard.Y + 100.0f, BodyW - 40.0f, 94.0f };
            FlareAtlas.Present(Surface, AtlasBox, 8.0f);
            Surface.StrokeRectangle(AtlasBox, ColorRgba{ 255u, 255u, 255u, 20u }, 8.0f, 1.0f);

            // Subtle axis hairlines matching HTML .baked-map
            Surface.StrokeLine({ AtlasBox.X - 4.0f, AtlasBox.Y }, { AtlasBox.X - 4.0f, AtlasBox.Bottom() }, ColorRgba{ 255u, 255u, 255u, 20u }, 1.0f);
            Surface.StrokeLine({ AtlasBox.X, AtlasBox.Bottom() + 4.0f }, { AtlasBox.Right(), AtlasBox.Bottom() + 4.0f }, ColorRgba{ 255u, 255u, 255u, 20u }, 1.0f);

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, AtlasBox.Y + 18.0f }, 9.2f, InspectorMetrics::MutedInk, "Lights");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, AtlasBox.Y + 64.0f }, 9.2f, InspectorMetrics::MutedInk, "Ghosts");
            for (int I = 0; I < 4; ++I)
            {
                char N[4]{};
                std::snprintf(N, sizeof(N), "%d", I + 1);
                const float NX = AtlasBox.X + (AtlasBox.Width / 4.0f) * (static_cast<float>(I) + 0.5f) - 2.5f;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { NX, AtlasBox.Bottom() + 8.0f }, 9.2f, InspectorMetrics::MutedInk, N);
            }

            if (AtlasBox.Contains(Cursor))
            {
                static constexpr std::array<const char*, 8u> CellNames = {{
                    "Glow", "Starburst", "Halo", "Streak",
                    "Ghost amber", "Ghost green", "Ghost blue", "Ghost violet"
                }};
                const uint32_t Col = std::min(3u, static_cast<uint32_t>(((Cursor.X - AtlasBox.X) / std::max(1.0f, AtlasBox.Width)) * 4.0f));
                const uint32_t Row = (Cursor.Y < AtlasBox.Center().Y) ? 0u : 1u;
                char Readout[80]{};
                std::snprintf(Readout, sizeof(Readout), "Sprite %u \xC2\xB7 %s (%s)",
                    Col + 1u, Row == 0u ? "Lights" : "Ghosts", CellNames[Row * 4u + Col]);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, AtlasBox.Bottom() + 25.0f }, 10.0f, ColorRgba{ 212u, 212u, 218u, 255u }, Readout);
            }
            else
            {
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, AtlasBox.Bottom() + 25.0f }, 10.0f, InspectorMetrics::MutedInk, "Point at the image to read it");
            }
            return AtlasCard.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
