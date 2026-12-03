/*============================================================================================================================================
                                                  WINDSHIELDOPTICALHUDENCODER.CPP
============================================================================================================================================*/
// 🧩 Panoramic Collimated AR Windshield HUD: 3D world-locked road carpet, fuel station path, 75m lead lock, oncoming & animal crossing alerts

#include "Engine/Components/Instrumentation/WindshieldOpticalHudEncoder.h"
#include "Engine/Components/Instrumentation/ModularGaugeComponents.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Frontier::Components::Instrumentation
{

namespace
{

void AppendCornerTargetBrackets(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      Cx,
    float                      Cy,
    float                      HalfW,
    float                      HalfH,
    float                      ArmLen,
    float                      Thickness,
    const RgbaColor&           Color,
    float                      HaloPx)
{
    for (int Sx = -1; Sx <= 1; Sx += 2)
    {
        for (int Sy = -1; Sy <= 1; Sy += 2)
        {
            const float CornerX = Cx + static_cast<float>(Sx) * HalfW;
            const float CornerY = Cy + static_cast<float>(Sy) * HalfH;

            PanelBoxParameters Horiz {};
            Horiz.CenterX        = CornerX - static_cast<float>(Sx) * (0.5f * ArmLen);
            Horiz.CenterY        = CornerY;
            Horiz.WidthPx        = ArmLen;
            Horiz.HeightPx       = Thickness;
            Horiz.CornerRadiusPx = 0.5f * Thickness;
            Horiz.HaloRadiusPx   = HaloPx;
            Horiz.PrimaryColor   = Color;
            Horiz.SecondaryColor = Color;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Horiz);

            PanelBoxParameters Vert = Horiz;
            Vert.CenterX  = CornerX;
            Vert.CenterY  = CornerY - static_cast<float>(Sy) * (0.5f * ArmLen);
            Vert.WidthPx  = Thickness;
            Vert.HeightPx = ArmLen;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Vert);
        }
    }
}

void AppendVectorStagHazardEmblem(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      Cx,
    float                      Cy,
    float                      Scale,
    float                      StridePhase,
    const RgbaColor&           GoldCol,
    const RgbaColor&           AlertCol)
{
    // Glowing Triangular Bio-Hazard Frame
    const float TriR = 26.0f * Scale;
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, Cx, Cy - TriR, Cx - TriR * 0.5f, Cy, Cx - TriR * 0.95f, Cy + TriR * 0.82f,
        2.2f * Scale, AlertCol, GoldCol);
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, Cx, Cy - TriR, Cx + TriR * 0.5f, Cy, Cx + TriR * 0.95f, Cy + TriR * 0.82f,
        2.2f * Scale, AlertCol, GoldCol);
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, Cx - TriR * 0.95f, Cy + TriR * 0.82f, Cx, Cy + TriR * 0.82f, Cx + TriR * 0.95f, Cy + TriR * 0.82f,
        2.2f * Scale, GoldCol, GoldCol);

    // Animated Leaping Stag Silhouette (body arc + neck + antlers + bounding fore/hind legs)
    const float Kick = std::sin(StridePhase) * 3.5f * Scale;
    const float S    = Scale;
    // Torso & leaping back
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, Cx - 9.0f * S, Cy + 5.0f * S, Cx, Cy + 1.0f * S, Cx + 8.0f * S, Cy + 3.0f * S,
        2.3f * S, GoldCol, GoldCol);
    // Neck & head
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, Cx + 6.5f * S, Cy + 3.0f * S, Cx + 9.5f * S, Cy - 4.0f * S, Cx + 12.5f * S, Cy - 5.5f * S,
        1.9f * S, GoldCol, GoldCol);
    // Crown antlers
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, Cx + 9.5f * S, Cy - 5.5f * S, Cx + 6.5f * S, Cy - 12.5f * S, Cx + 11.5f * S, Cy - 15.0f * S,
        1.3f * S, AlertCol, GoldCol);
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, Cx + 8.0f * S, Cy - 9.5f * S, Cx + 4.5f * S, Cy - 11.5f * S, Cx + 3.5f * S, Cy - 14.0f * S,
        1.2f * S, GoldCol, GoldCol);
    // Bounding forelegs & hindlegs
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, Cx + 7.0f * S, Cy + 4.0f * S, Cx + 11.0f * S, Cy + 9.0f * S, Cx + (14.0f + Kick * 0.4f) * S, Cy + (13.0f - Kick * 0.3f) * S,
        1.5f * S, GoldCol, GoldCol);
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, Cx - 8.5f * S, Cy + 5.0f * S, Cx - 12.0f * S, Cy + 10.0f * S, Cx - (14.5f + Kick * 0.4f) * S, Cy + (14.5f + Kick * 0.3f) * S,
        1.5f * S, GoldCol, GoldCol);
}

void AppendVectorFuelStationIcon(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      Cx,
    float                      Cy,
    float                      Scale,
    const RgbaColor&           Primary)
{
    PanelBoxParameters Body {};
    Body.CenterX           = Cx - 2.0f * Scale;
    Body.CenterY           = Cy + 2.0f * Scale;
    Body.WidthPx           = 14.0f * Scale;
    Body.HeightPx          = 20.0f * Scale;
    Body.CornerRadiusPx    = 3.0f * Scale;
    Body.BorderThicknessPx = 2.0f * Scale;
    Body.HaloRadiusPx      = 5.0f * Scale;
    Body.PrimaryColor      = { Primary.Red * 0.22f, Primary.Green * 0.24f, Primary.Blue * 0.26f, 0.85f };
    Body.SecondaryColor    = Primary;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Body);

    // Dispenser window
    PanelBoxParameters Window {};
    Window.CenterX        = Cx - 2.0f * Scale;
    Window.CenterY        = Cy - 3.0f * Scale;
    Window.WidthPx        = 8.0f * Scale;
    Window.HeightPx       = 5.5f * Scale;
    Window.CornerRadiusPx = 1.5f * Scale;
    Window.PrimaryColor   = Primary;
    Window.SecondaryColor = Primary;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Window);

    // Curved fuel hose & nozzle
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer,
        Cx + 5.0f * Scale, Cy + 4.0f * Scale,
        Cx + 12.0f * Scale, Cy + 9.0f * Scale,
        Cx + 10.0f * Scale, Cy - 5.0f * Scale,
        1.6f * Scale, Primary, Primary);
}

} // namespace

void WindshieldOpticalHudEncoder::Initialize() noexcept
{
    SmoothedSpeedKph_ = {};
    SmoothedRpm_      = {};
    SmoothedLatG_     = {};
    SmoothedLongG_    = {};
    HitRegions_.clear();
}

ProjectedHudPoint WindshieldOpticalHudEncoder::ProjectVehicleLocalToHud(
    float ForwardX,
    float LateralLeftY,
    float UpZ) const noexcept
{
    // Exact collimated virtual-plane geometry matching CockpitSurfaceRegister::ConfigureControlVehicleDefaults()
    constexpr float EyeX       = -0.18f;
    constexpr float EyeY       =  0.34f;
    constexpr float EyeZ       =  1.40f;
    constexpr float SightX     =  0.999236f; // normalize(0.97 - (-0.18), 0, 1.355 - 1.40)
    constexpr float SightZ     = -0.039100f;
    constexpr float FocalDistM =  2.40f;
    constexpr float VirtWidthM =  0.54f * 2.45f; // 1.323 m
    constexpr float VirtHeightM=  0.25f * 2.45f; // 0.6125 m
    // VirtRight = (0, -1, 0), VirtUp = (-SightZ, 0, SightX) = (0.039100, 0, 0.999236)

    const float Dx = ForwardX - EyeX;
    const float Dy = LateralLeftY - EyeY;
    const float Dz = UpZ - EyeZ;

    const float Denom = Dx * SightX + Dz * SightZ;
    if (Denom <= 0.8f)
    {
        return {};
    }

    const float HitT  = FocalDistM / Denom;
    const float RelQx = Dx * HitT - FocalDistM * SightX;
    const float RelQy = Dy * HitT;
    const float RelQz = Dz * HitT - FocalDistM * SightZ;

    const float DotRight = -RelQy;
    const float DotUp    = RelQx * (-SightZ) + RelQz * SightX;

    const float NormU = DotRight / VirtWidthM + 0.5f;
    const float NormV = 0.5f - DotUp / VirtHeightM;

    ProjectedHudPoint Out {};
    Out.PixelX  = NormU * static_cast<float>(DefaultWidthPx);
    Out.PixelY  = NormV * static_cast<float>(DefaultHeightPx);
    Out.Scale   = std::clamp(FocalDistM / Denom, 0.015f, 0.45f);
    Out.Visible = (NormU >= -0.08f && NormU <= 1.08f && NormV >= -0.08f && NormV <= 1.08f);
    return Out;
}

HudTouchCommand WindshieldOpticalHudEncoder::ResolveTouchCommand(float NormalizedU, float NormalizedV) const noexcept
{
    const float Px = std::clamp(NormalizedU, 0.0f, 1.0f) * static_cast<float>(DefaultWidthPx);
    const float Py = std::clamp(NormalizedV, 0.0f, 1.0f) * static_cast<float>(DefaultHeightPx);
    for (auto It = HitRegions_.rbegin(); It != HitRegions_.rend(); ++It)
    {
        if (Px >= It->MinX && Px <= It->MaxX && Py >= It->MinY && Py <= It->MaxY)
        {
            return It->Command;
        }
    }
    return HudTouchCommand::None;
}

void WindshieldOpticalHudEncoder::ApplyTouchCommand(
    HudTouchCommand              Command,
    HmiInteractiveConfiguration& InOutConfiguration,
    VehicleInstrumentReading&    InOutReading) noexcept
{
    switch (Command)
    {
        case HudTouchCommand::ToggleFuelStationRoute:
            InOutConfiguration.FuelStationRouteActive = !InOutConfiguration.FuelStationRouteActive;
            break;
        case HudTouchCommand::RefuelVehicleReserve:
            InOutReading.FuelFraction01               = 0.96f;
            InOutReading.EstimatedRangeKm             = 448.0f;
            InOutConfiguration.FuelStationRouteActive = false;
            break;
        case HudTouchCommand::AcknowledgeHazardAlert:
            InOutConfiguration.HazardAlertDismissed   = !InOutConfiguration.HazardAlertDismissed;
            break;
        default:
            break;
    }
}

void WindshieldOpticalHudEncoder::EncodeSurface(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    OutBuffer.ResetEntries();
    HitRegions_.clear();
    if (!Configuration.WindshieldHudEnabled)
    {
        return;
    }

    const float WidthF  = static_cast<float>(OutBuffer.QueryWidthPx());
    const float Dt      = std::clamp(Reading.DeltaSeconds, 1.0f / 240.0f, 0.05f);
    const float TimeS   = static_cast<float>(Reading.ElapsedSeconds);

    const float SpeedKph = SmoothedSpeedKph_.AdvanceMotion(Reading.SpeedKph, 22.0f, 0.92f, Dt);
    const float Rpm      = SmoothedRpm_.AdvanceMotion(Reading.EngineRpm, 28.0f, 0.86f, Dt);
    const float LatG     = SmoothedLatG_.AdvanceMotion(Reading.LateralG, 18.0f, 0.88f, Dt);
    const float LongG    = SmoothedLongG_.AdvanceMotion(Reading.LongitudinalG, 18.0f, 0.88f, Dt);

    const float ElevShiftPx = (Configuration.HudElevationOffset01 - 0.5f) * -36.0f;
    const float AlphaGain   = std::clamp(0.50f + 0.50f * Configuration.HudBrightness01, 0.30f, 1.0f);

    const RgbaColor CyanOptical   { 0.22f, 0.94f, 1.00f, 0.96f * AlphaGain };
    const RgbaColor MintOptical   { 0.26f, 0.98f, 0.66f, 0.96f * AlphaGain };
    const RgbaColor AmberOptical  { 1.00f, 0.76f, 0.20f, 0.98f * AlphaGain };
    const RgbaColor RedOptical    { 1.00f, 0.24f, 0.26f, 0.99f * AlphaGain };
    const RgbaColor WhiteOptical  { 0.95f, 0.99f, 1.00f, 0.98f * AlphaGain };
    const RgbaColor FaintOptical  { 0.20f, 0.78f, 0.92f, 0.30f * AlphaGain };

    const AugmentedRealityHudReading& Ar = Reading.AugmentedHud;
    const bool LowFuelWarning            = (Reading.FuelFraction01 <= 0.16f);
    const bool OutOfFuelCritical         = (Reading.FuelFraction01 <= 0.02f);
    const bool ShowFuelCarpet            = Configuration.FuelStationRouteActive ||
                                           (Ar.FuelStationNearby && LowFuelWarning);

    //====================================================================================================================
    // LAYER 1: AUGMENTED-REALITY 3D ROAD-CARPET PATH & FUEL STATION EXIT BRANCH (WORLD-TO-WINDSHIELD PROJECTED)
    //====================================================================================================================
    if (Ar.RoadCarpetEnabled)
    {
        const auto LaneCenterY = [&](float DistX) -> float
        {
            const float NormD = std::clamp((DistX - 10.0f) / 70.0f, 0.0f, 1.0f);
            return 0.34f + Ar.LaneCurveOffsetMeters * NormD * NormD;
        };

        // Left & Right Glowing Perspective Lane Boundary Carpet Rails (13 m -> 72 m ahead)
        const ProjectedHudPoint L0 = ProjectVehicleLocalToHud(13.5f, LaneCenterY(13.5f) + 1.55f, 0.02f);
        const ProjectedHudPoint L1 = ProjectVehicleLocalToHud(32.0f, LaneCenterY(32.0f) + 1.55f, 0.02f);
        const ProjectedHudPoint L2 = ProjectVehicleLocalToHud(70.0f, LaneCenterY(70.0f) + 1.55f, 0.02f);

        const ProjectedHudPoint R0 = ProjectVehicleLocalToHud(13.5f, LaneCenterY(13.5f) - 1.55f, 0.02f);
        const ProjectedHudPoint R1 = ProjectVehicleLocalToHud(32.0f, LaneCenterY(32.0f) - 1.55f, 0.02f);
        const ProjectedHudPoint R2 = ProjectVehicleLocalToHud(70.0f, LaneCenterY(70.0f) - 1.55f, 0.02f);

        const RgbaColor RailNear = Ar.OncomingLaneThreatActive
            ? RgbaColor{ 1.0f, 0.28f, 0.26f, 0.72f * AlphaGain }
            : RgbaColor{ 0.20f, 0.88f, 0.98f, 0.56f * AlphaGain };
        const RgbaColor RailFar { 0.24f, 0.96f, 0.68f, 0.14f * AlphaGain };

        ModularGaugeComponents::AppendQuadraticBezier(
            OutBuffer, L0.PixelX, L0.PixelY + ElevShiftPx, L1.PixelX, L1.PixelY + ElevShiftPx, L2.PixelX, L2.PixelY + ElevShiftPx,
            2.6f, RailNear, RailFar);
        ModularGaugeComponents::AppendQuadraticBezier(
            OutBuffer, R0.PixelX, R0.PixelY + ElevShiftPx, R1.PixelX, R1.PixelY + ElevShiftPx, R2.PixelX, R2.PixelY + ElevShiftPx,
            2.6f, RailNear, RailFar);

        // Animated Scrolling Road-Carpet Forward Chevrons (locked to ground motion)
        const float ScrollMeters = std::fmod(TimeS * std::max(14.0f, SpeedKph / 3.6f), 11.0f);
        for (int Step = 0; Step < 5; ++Step)
        {
            const float DistX = 15.0f + static_cast<float>(Step) * 11.0f - ScrollMeters * 0.55f;
            if (DistX < 12.5f || DistX > 68.0f)
            {
                continue;
            }
            const ProjectedHudPoint C = ProjectVehicleLocalToHud(DistX, LaneCenterY(DistX), 0.03f);
            if (!C.Visible)
            {
                continue;
            }
            const float PerspArm  = std::clamp(340.0f * C.Scale, 8.0f, 38.0f);
            const float FadeAlpha = std::clamp(1.18f - DistX / 68.0f, 0.18f, 0.88f) * AlphaGain;
            ModularGaugeComponents::AppendChevronSignal(
                OutBuffer,
                C.PixelX, C.PixelY + ElevShiftPx,
                PerspArm, std::max(1.6f, PerspArm * 0.11f), PerspArm * 0.34f,
                -1.5707963f, 6.0f,
                { 0.22f, 0.95f, 0.84f, FadeAlpha });
        }

        // AR Fuel-Station Detour Road Carpet Branch + Floating Holographic Pin!
        if (ShowFuelCarpet && Ar.FuelStationForwardMeters > 14.0f && Ar.FuelStationForwardMeters < 240.0f)
        {
            const float ExitDist   = std::clamp(Ar.FuelStationForwardMeters, 22.0f, 88.0f);
            const float StartDist  = std::max(13.0f, ExitDist * 0.34f);
            const float MidDist    = (StartDist + ExitDist) * 0.54f;

            const ProjectedHudPoint PStart = ProjectVehicleLocalToHud(StartDist, LaneCenterY(StartDist), 0.04f);
            const ProjectedHudPoint PMid   = ProjectVehicleLocalToHud(MidDist,   LaneCenterY(MidDist) + Ar.FuelStationLateralMeters * 0.32f, 0.04f);
            const ProjectedHudPoint PEnd   = ProjectVehicleLocalToHud(ExitDist,  Ar.FuelStationLateralMeters, 0.08f);

            const RgbaColor CarpetStart { 0.22f, 0.96f, 0.72f, 0.88f * AlphaGain };
            const RgbaColor CarpetEnd   { 1.00f, 0.80f, 0.22f, 0.96f * AlphaGain };

            // Wide luminous road-carpet ribbon curving directly into the Fuel Station bay
            ModularGaugeComponents::AppendQuadraticBezier(
                OutBuffer,
                PStart.PixelX, PStart.PixelY + ElevShiftPx,
                PMid.PixelX,   PMid.PixelY + ElevShiftPx,
                PEnd.PixelX,   PEnd.PixelY + ElevShiftPx,
                7.5f, { 0.18f, 0.88f, 0.64f, 0.32f * AlphaGain }, { 1.00f, 0.76f, 0.20f, 0.42f * AlphaGain });
            ModularGaugeComponents::AppendQuadraticBezier(
                OutBuffer,
                PStart.PixelX, PStart.PixelY + ElevShiftPx,
                PMid.PixelX,   PMid.PixelY + ElevShiftPx,
                PEnd.PixelX,   PEnd.PixelY + ElevShiftPx,
                2.8f, CarpetStart, CarpetEnd);

            // Animated pulse traveling along the Bezier detour carpet toward the Fuel Station
            const float PulseT   = std::fmod(TimeS * 0.85f, 1.0f);
            const float OneMinus = 1.0f - PulseT;
            const float PulseX   = OneMinus * OneMinus * PStart.PixelX + 2.0f * OneMinus * PulseT * PMid.PixelX + PulseT * PulseT * PEnd.PixelX;
            const float PulseY   = OneMinus * OneMinus * PStart.PixelY + 2.0f * OneMinus * PulseT * PMid.PixelY + PulseT * PulseT * PEnd.PixelY;
            PanelBoxParameters CarpetOrb {};
            CarpetOrb.CenterX        = PulseX;
            CarpetOrb.CenterY        = PulseY + ElevShiftPx;
            CarpetOrb.WidthPx        = 11.0f;
            CarpetOrb.HeightPx       = 11.0f;
            CarpetOrb.CornerRadiusPx = 5.5f;
            CarpetOrb.HaloRadiusPx   = 9.0f;
            CarpetOrb.PrimaryColor   = WhiteOptical;
            CarpetOrb.SecondaryColor = CarpetEnd;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, CarpetOrb);

            // Floating Holographic Fuel Oasis Beacon above the 3D station canopy
            const ProjectedHudPoint PinTop = ProjectVehicleLocalToHud(ExitDist, Ar.FuelStationLateralMeters, 3.2f);
            const float PinX = std::clamp(PinTop.PixelX, 580.0f, 920.0f);
            const float PinY = std::clamp(PinTop.PixelY + ElevShiftPx, 108.0f, 250.0f);

            // Vertical laser tether from station roof down to asphalt exit carpet
            ModularGaugeComponents::AppendQuadraticBezier(
                OutBuffer, PinX, PinY + 26.0f, 0.5f * (PinX + PEnd.PixelX), 0.5f * (PinY + PEnd.PixelY + ElevShiftPx), PEnd.PixelX, PEnd.PixelY + ElevShiftPx,
                1.3f, CarpetEnd, CarpetStart);

            PanelBoxParameters FuelTag {};
            FuelTag.CenterX           = PinX;
            FuelTag.CenterY           = PinY;
            FuelTag.WidthPx           = 228.0f;
            FuelTag.HeightPx          = 50.0f;
            FuelTag.CornerRadiusPx    = 12.0f;
            FuelTag.BorderThicknessPx = 1.8f;
            FuelTag.HaloRadiusPx      = 8.0f;
            FuelTag.PrimaryColor      = { 0.04f, 0.14f, 0.14f, 0.78f * AlphaGain };
            FuelTag.SecondaryColor    = LowFuelWarning ? AmberOptical : MintOptical;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, FuelTag);

            AppendVectorFuelStationIcon(OutBuffer, PinX - 88.0f, PinY, 1.0f, LowFuelWarning ? AmberOptical : MintOptical);

            char FuelPinTitle[40] {};
            std::snprintf(FuelPinTitle, sizeof(FuelPinTitle), "FUEL STATION %3.0fM", Ar.FuelStationForwardMeters);
            ModularGaugeComponents::AppendCharacterRun(
                OutBuffer, Typeface, FuelPinTitle, PinX + 16.0f, PinY - 8.0f, 13.0f,
                WhiteOptical, TextHorizontalAlign::Center, 0.7f, 0.02f);
            ModularGaugeComponents::AppendCharacterRun(
                OutBuffer, Typeface, "EXIT RIGHT CARPET ->", PinX + 16.0f, PinY + 11.0f, 10.5f,
                LowFuelWarning ? AmberOptical : MintOptical, TextHorizontalAlign::Center, 0.7f);
        }
    }

    //====================================================================================================================
    // LAYER 2: AR LEAD-VEHICLE TARGET LOCK ("75 M AHEAD · LEAD VEHICLE")
    //====================================================================================================================
    if (Ar.LeadVehicleDetected && Ar.LeadVehicleForwardMeters > 8.0f && Ar.LeadVehicleForwardMeters < 180.0f)
    {
        const float ClampedDist = std::clamp(Ar.LeadVehicleForwardMeters, 16.0f, 120.0f);
        const ProjectedHudPoint LeadCenter = ProjectVehicleLocalToHud(ClampedDist, Ar.LeadVehicleLateralMeters, 0.88f);
        const ProjectedHudPoint LeadRoad   = ProjectVehicleLocalToHud(ClampedDist, Ar.LeadVehicleLateralMeters, 0.04f);

        if (LeadCenter.Visible)
        {
            const float BoxHalfW = std::clamp(580.0f * LeadCenter.Scale, 20.0f, 64.0f);
            const float BoxHalfH = std::clamp(390.0f * LeadCenter.Scale, 15.0f, 44.0f);
            const float Breath   = 2.0f * std::sin(TimeS * 5.0f);

            const RgbaColor LockColor = (Ar.LeadVehicleForwardMeters < 32.0f)
                ? RedOptical
                : ((Ar.LeadVehicleForwardMeters < 55.0f) ? AmberOptical : MintOptical);

            AppendCornerTargetBrackets(
                OutBuffer,
                LeadCenter.PixelX, LeadCenter.PixelY + ElevShiftPx,
                BoxHalfW + Breath, BoxHalfH + Breath,
                std::max(8.0f, BoxHalfW * 0.38f), 2.2f, LockColor, 6.0f);

            // Glowing road-surface distance bar under lead vehicle's rear bumper
            PanelBoxParameters BumperBar {};
            BumperBar.CenterX        = LeadRoad.PixelX;
            BumperBar.CenterY        = LeadRoad.PixelY + ElevShiftPx;
            BumperBar.WidthPx        = BoxHalfW * 2.1f;
            BumperBar.HeightPx       = 3.4f;
            BumperBar.CornerRadiusPx = 1.7f;
            BumperBar.HaloRadiusPx   = 7.0f;
            BumperBar.PrimaryColor   = LockColor;
            BumperBar.SecondaryColor = CyanOptical;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, BumperBar);

            // Floating "75 M AHEAD · VEHICLE" callout above target lock
            const float LabelY = LeadCenter.PixelY + ElevShiftPx - BoxHalfH - 22.0f;
            PanelBoxParameters TagBox {};
            TagBox.CenterX           = LeadCenter.PixelX;
            TagBox.CenterY           = LabelY;
            TagBox.WidthPx           = 192.0f;
            TagBox.HeightPx          = 28.0f;
            TagBox.CornerRadiusPx    = 8.0f;
            TagBox.BorderThicknessPx = 1.4f;
            TagBox.HaloRadiusPx      = 5.0f;
            TagBox.PrimaryColor      = { 0.03f, 0.11f, 0.15f, 0.72f * AlphaGain };
            TagBox.SecondaryColor    = LockColor;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, TagBox);

            char LeadText[48] {};
            std::snprintf(LeadText, sizeof(LeadText), "%2.0fM AHEAD | VEHICLE", Ar.LeadVehicleForwardMeters);
            ModularGaugeComponents::AppendCharacterRun(
                OutBuffer, Typeface, LeadText, LeadCenter.PixelX, LabelY, 12.5f,
                WhiteOptical, TextHorizontalAlign::Center, 0.8f, 0.02f);
        }
    }

    //====================================================================================================================
    // LAYER 3: AR ONCOMING-LANE COLLISION WARNING ("WRONG LANE · APPROACHING VEHICLE")
    //====================================================================================================================
    if (Ar.OncomingLaneThreatActive)
    {
        const float Pulse01 = 0.5f + 0.5f * std::sin(TimeS * 14.0f);
        const float OncDist = std::clamp(Ar.OncomingForwardMeters, 16.0f, 130.0f);
        const ProjectedHudPoint OncPt = ProjectVehicleLocalToHud(OncDist, Ar.OncomingLateralMeters, 0.92f);

        if (OncPt.Visible)
        {
            const float RingR = std::clamp(680.0f * OncPt.Scale, 24.0f, 68.0f);
            // Expanding red radar shockwave ring around oncoming vehicle
            const float WaveFrac = std::fmod(TimeS * 1.8f, 1.0f);
            RadialArcParameters ShockRing {};
            ShockRing.CenterX       = OncPt.PixelX;
            ShockRing.CenterY       = OncPt.PixelY + ElevShiftPx;
            ShockRing.InnerRadiusPx = RingR * (0.55f + 0.85f * WaveFrac);
            ShockRing.OuterRadiusPx = ShockRing.InnerRadiusPx + 2.8f;
            ShockRing.StartAngleRad = 0.0f;
            ShockRing.SweepAngleRad = 6.2830f;
            ShockRing.HaloRadiusPx  = 8.0f;
            ShockRing.StartColor    = { 1.0f, 0.22f, 0.24f, (1.0f - WaveFrac) * 0.95f * AlphaGain };
            ShockRing.EndColor      = ShockRing.StartColor;
            ModularGaugeComponents::AppendRadialArc(OutBuffer, ShockRing);

            // Rotated crimson collision diamond locked to oncoming headlights
            PanelBoxParameters Diamond {};
            Diamond.CenterX           = OncPt.PixelX;
            Diamond.CenterY           = OncPt.PixelY + ElevShiftPx;
            Diamond.WidthPx           = RingR * 1.15f;
            Diamond.HeightPx          = RingR * 1.15f;
            Diamond.CornerRadiusPx    = 5.0f;
            Diamond.BorderThicknessPx = 2.6f;
            Diamond.RotationRadians   = 0.785398f;
            Diamond.HaloRadiusPx      = 10.0f;
            Diamond.PrimaryColor      = { 0.35f, 0.04f, 0.05f, 0.32f * AlphaGain };
            Diamond.SecondaryColor    = RedOptical;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Diamond);
        }

        // Animated Evasive Right-Merge Chevrons sweeping across windshield
        const int SweepStep = static_cast<int>(std::floor(TimeS * 8.0f)) % 4;
        for (int Idx = 0; Idx < 4; ++Idx)
        {
            const bool Highlight = (Idx == SweepStep);
            ModularGaugeComponents::AppendChevronSignal(
                OutBuffer,
                400.0f + static_cast<float>(Idx) * 52.0f, 304.0f + ElevShiftPx,
                18.0f, 3.8f, 10.0f, 0.0f, Highlight ? 10.0f : 3.0f,
                Highlight ? RedOptical : AmberOptical);
        }

        // Urgent Top-Center Oncoming Collision Banner
        PanelBoxParameters AlertBanner {};
        AlertBanner.CenterX           = WidthF * 0.5f;
        AlertBanner.CenterY           = 86.0f + ElevShiftPx;
        AlertBanner.WidthPx           = 478.0f;
        AlertBanner.HeightPx          = 50.0f;
        AlertBanner.CornerRadiusPx    = 14.0f;
        AlertBanner.BorderThicknessPx = 2.4f;
        AlertBanner.HaloRadiusPx      = 10.0f + 6.0f * Pulse01;
        AlertBanner.PrimaryColor      = { 0.24f, 0.03f, 0.04f, 0.86f * AlphaGain };
        AlertBanner.SecondaryColor    = RedOptical;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, AlertBanner);

        char OncBanner[64] {};
        std::snprintf(OncBanner, sizeof(OncBanner), "ONCOMING LANE! VEHICLE %3.0fM (%.1fS)", Ar.OncomingForwardMeters, Ar.OncomingTimeToCollisionSec);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, OncBanner, WidthF * 0.5f, 78.0f + ElevShiftPx, 15.0f,
            WhiteOptical, TextHorizontalAlign::Center, 0.9f, 0.04f, 0.40f, RedOptical);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "MERGE RIGHT IMMEDIATELY >>>", WidthF * 0.5f, 99.0f + ElevShiftPx, 11.5f,
            AmberOptical, TextHorizontalAlign::Center, 1.3f);
    }

    //====================================================================================================================
    // LAYER 4: AR BIO-LIDAR "ANIMAL CROSSING" THERMAL TRACKER & VECTOR STAG HAZARD ANIMATION
    //====================================================================================================================
    if (Ar.AnimalCrossingActive && Ar.AnimalForwardMeters > 8.0f && Ar.AnimalForwardMeters < 140.0f)
    {
        const float AnimDist = std::clamp(Ar.AnimalForwardMeters, 15.0f, 95.0f);
        const ProjectedHudPoint AnimBody = ProjectVehicleLocalToHud(AnimDist, Ar.AnimalLateralMeters, 0.85f);
        const ProjectedHudPoint AnimGround = ProjectVehicleLocalToHud(AnimDist, Ar.AnimalLateralMeters, 0.02f);

        if (AnimBody.Visible)
        {
            const float BoxW = std::clamp(520.0f * AnimBody.Scale, 26.0f, 68.0f);
            const float BoxH = std::clamp(480.0f * AnimBody.Scale, 24.0f, 62.0f);
            const float Cx   = AnimBody.PixelX;
            const float Cy   = AnimBody.PixelY + ElevShiftPx;

            // Bio-Thermal Corner Brackets + Vertical Sweeping LiDAR Scanbar
            AppendCornerTargetBrackets(OutBuffer, Cx, Cy, BoxW, BoxH, BoxW * 0.42f, 2.4f, AmberOptical, 8.0f);

            const float ScanY = Cy + std::sin(TimeS * 6.5f) * (BoxH * 0.86f);
            PanelBoxParameters ScanBeam {};
            ScanBeam.CenterX        = Cx;
            ScanBeam.CenterY        = ScanY;
            ScanBeam.WidthPx        = BoxW * 1.88f;
            ScanBeam.HeightPx       = 2.2f;
            ScanBeam.CornerRadiusPx = 1.1f;
            ScanBeam.HaloRadiusPx   = 7.0f;
            ScanBeam.PrimaryColor   = AmberOptical;
            ScanBeam.SecondaryColor = RedOptical;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, ScanBeam);

            // Ground Sonar Pulse Ring under crossing hooves
            const float SonarWave = std::fmod(TimeS * 1.5f, 1.0f);
            RadialArcParameters GroundSonar {};
            GroundSonar.CenterX       = AnimGround.PixelX;
            GroundSonar.CenterY       = AnimGround.PixelY + ElevShiftPx;
            GroundSonar.InnerRadiusPx = 14.0f + 36.0f * SonarWave;
            GroundSonar.OuterRadiusPx = GroundSonar.InnerRadiusPx + 2.2f;
            GroundSonar.StartAngleRad = 0.0f;
            GroundSonar.SweepAngleRad = 6.2830f;
            GroundSonar.HaloRadiusPx  = 5.0f;
            GroundSonar.StartColor    = { 1.0f, 0.78f, 0.22f, (1.0f - SonarWave) * 0.90f * AlphaGain };
            GroundSonar.EndColor      = GroundSonar.StartColor;
            ModularGaugeComponents::AppendRadialArc(OutBuffer, GroundSonar);

            // Side-by-side Bio-LiDAR Stag Hazard Badge + Callout cleanly above Bio-Thermal brackets!
            const float BadgeCenterX = std::clamp(Cx + 24.0f, 240.0f, 840.0f);
            const float BadgeCenterY = std::max(142.0f, Cy - BoxH - 30.0f);

            PanelBoxParameters AnimCallout {};
            AnimCallout.CenterX           = BadgeCenterX;
            AnimCallout.CenterY           = BadgeCenterY;
            AnimCallout.WidthPx           = 274.0f;
            AnimCallout.HeightPx          = 48.0f;
            AnimCallout.CornerRadiusPx    = 12.0f;
            AnimCallout.BorderThicknessPx = 1.6f;
            AnimCallout.HaloRadiusPx      = 7.0f;
            AnimCallout.PrimaryColor      = { 0.18f, 0.10f, 0.02f, 0.84f * AlphaGain };
            AnimCallout.SecondaryColor    = AmberOptical;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, AnimCallout);

            AppendVectorStagHazardEmblem(
                OutBuffer, BadgeCenterX - 102.0f, BadgeCenterY + 2.0f, 0.76f, Ar.AnimalStridePhase + TimeS * 9.0f, AmberOptical, RedOptical);

            char BioText[48] {};
            std::snprintf(BioText, sizeof(BioText), "ANIMAL CROSSING | %2.0fM", Ar.AnimalForwardMeters);
            ModularGaugeComponents::AppendCharacterRun(
                OutBuffer, Typeface, BioText, BadgeCenterX + 20.0f, BadgeCenterY - 7.0f, 12.5f,
                WhiteOptical, TextHorizontalAlign::Center, 0.7f, 0.03f);
            ModularGaugeComponents::AppendCharacterRun(
                OutBuffer, Typeface, "BIO-LIDAR AUTO-BRAKE ARMED", BadgeCenterX + 20.0f, BadgeCenterY + 11.0f, 10.0f,
                AmberOptical, TextHorizontalAlign::Center, 0.7f);

            // Projected Red Stop-Line across the lane ahead of the animal
            const ProjectedHudPoint StopL = ProjectVehicleLocalToHud(AnimDist - 4.0f,  1.8f, 0.03f);
            const ProjectedHudPoint StopR = ProjectVehicleLocalToHud(AnimDist - 4.0f, -1.2f, 0.03f);
            ModularGaugeComponents::AppendQuadraticBezier(
                OutBuffer,
                StopL.PixelX, StopL.PixelY + ElevShiftPx,
                0.5f * (StopL.PixelX + StopR.PixelX), 0.5f * (StopL.PixelY + StopR.PixelY) + ElevShiftPx,
                StopR.PixelX, StopR.PixelY + ElevShiftPx,
                3.2f, RedOptical, AmberOptical);
        }
    }

    //====================================================================================================================
    // LAYER 5: INTERACTIVE LOW / OUT-OF-FUEL WINDSHIELD HUD MODULE (DIRECT 3D TOUCH / CLICKABLE!)
    //====================================================================================================================
    if (LowFuelWarning || Configuration.FuelStationRouteActive)
    {
        const float CardX   = 188.0f;
        const float CardY   = 156.0f + ElevShiftPx;
        const float Pulse   = 0.5f + 0.5f * std::sin(TimeS * (OutOfFuelCritical ? 12.0f : 5.5f));
        const RgbaColor AccentFuel = OutOfFuelCritical ? RedOptical : (LowFuelWarning ? AmberOptical : MintOptical);

        PanelBoxParameters FuelAlert {};
        FuelAlert.CenterX           = CardX;
        FuelAlert.CenterY           = CardY;
        FuelAlert.WidthPx           = 276.0f;
        FuelAlert.HeightPx          = 112.0f;
        FuelAlert.CornerRadiusPx    = 16.0f;
        FuelAlert.BorderThicknessPx = 2.0f;
        FuelAlert.HaloRadiusPx      = 6.0f + 5.0f * Pulse;
        FuelAlert.PrimaryColor      = { 0.05f, 0.10f, 0.13f, 0.78f * AlphaGain };
        FuelAlert.SecondaryColor    = AccentFuel;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, FuelAlert);

        AppendVectorFuelStationIcon(OutBuffer, CardX - 108.0f, CardY - 22.0f, 1.15f, AccentFuel);

        char FuelHeader[48] {};
        if (OutOfFuelCritical)
        {
            std::snprintf(FuelHeader, sizeof(FuelHeader), "OUT OF FUEL! 0 KM");
        }
        else if (LowFuelWarning)
        {
            std::snprintf(FuelHeader, sizeof(FuelHeader), "RESERVE FUEL %2.0f%%", Reading.FuelFraction01 * 100.0f);
        }
        else
        {
            std::snprintf(FuelHeader, sizeof(FuelHeader), "FUEL ROUTE GUIDANCE");
        }
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, FuelHeader, CardX + 14.0f, CardY - 32.0f, 14.5f,
            WhiteOptical, TextHorizontalAlign::Center, 0.8f, 0.03f);

        ModularGaugeComponents::AppendSegmentedMeter(
            OutBuffer, CardX + 14.0f, CardY - 10.0f, 196.0f, 9.0f, 12u,
            std::max(0.04f, Reading.FuelFraction01), 2.5f, 2.0f, false, RedOptical, AccentFuel);

        // Interactive 3D Windshield HUD Action Button!
        const HudTouchCommand BtnCmd = (Configuration.FuelStationRouteActive && LowFuelWarning)
            ? HudTouchCommand::RefuelVehicleReserve
            : HudTouchCommand::ToggleFuelStationRoute;
        const bool Hovered = (Configuration.HoveredHudCommand == BtnCmd);

        const float BtnW = 246.0f;
        const float BtnH = 34.0f;
        const float BtnY = CardY + 28.0f;
        HitRegions_.push_back({ CardX - 0.5f * BtnW, BtnY - 0.5f * BtnH, CardX + 0.5f * BtnW, BtnY + 0.5f * BtnH, BtnCmd });

        PanelBoxParameters ActionChip {};
        ActionChip.CenterX           = CardX;
        ActionChip.CenterY           = BtnY;
        ActionChip.WidthPx           = BtnW;
        ActionChip.HeightPx          = BtnH;
        ActionChip.CornerRadiusPx    = 10.0f;
        ActionChip.BorderThicknessPx = Hovered ? 2.2f : 1.4f;
        ActionChip.HaloRadiusPx      = Hovered ? 10.0f : 4.0f;
        ActionChip.PrimaryColor      = Hovered
            ? RgbaColor{ AccentFuel.Red * 0.35f, AccentFuel.Green * 0.35f, AccentFuel.Blue * 0.35f, 0.92f }
            : RgbaColor{ 0.08f, 0.18f, 0.22f, 0.82f };
        ActionChip.SecondaryColor    = Hovered ? WhiteOptical : AccentFuel;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, ActionChip);

        const char* ChipLabel = (BtnCmd == HudTouchCommand::RefuelVehicleReserve)
            ? "TAP HUD: INSTANT PIT REFUEL"
            : (Configuration.FuelStationRouteActive ? "TAP HUD: HIDE FUEL PATH" : "TAP HUD: SHOW FUEL PATH");
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, ChipLabel, CardX, BtnY, 11.5f,
            WhiteOptical, TextHorizontalAlign::Center, 0.8f, 0.02f);
    }

    //====================================================================================================================
    // LAYER 6: TOP SHIFT-LIGHT CHEVRONS & LOWER COLLIMATED FLIGHT-DECK TELEMETRY BAR (UNOBSTRUCTED ROAD VIEW!)
    //====================================================================================================================
    const float RpmFrac       = std::clamp(Rpm / std::max(1000.0f, Reading.MaximumRpm), 0.0f, 1.0f);
    const float RedlineFrac   = std::clamp(Reading.RedlineRpm / std::max(1000.0f, Reading.MaximumRpm), 0.5f, 0.98f);
    const bool  ShiftStrobeOn = (Rpm >= Reading.RedlineRpm) && (std::sin(TimeS * 34.0f) > -0.15f);

    for (int PairIdx = 0; PairIdx < 6; ++PairIdx)
    {
        const float Threshold = 0.38f + (static_cast<float>(PairIdx) / 5.0f) * (RedlineFrac - 0.36f);
        const bool  Active    = (RpmFrac >= Threshold);
        RgbaColor   SegColor  = (PairIdx < 2) ? MintOptical : ((PairIdx < 4) ? AmberOptical : RedOptical);
        if (ShiftStrobeOn) SegColor = RedOptical;
        else if (!Active)  SegColor = { 0.18f, 0.54f, 0.66f, 0.18f * AlphaGain };

        const float OffX = 252.0f - static_cast<float>(PairIdx) * 38.0f;
        const float TopY = 36.0f + ElevShiftPx;
        ModularGaugeComponents::AppendChevronSignal(OutBuffer, WidthF * 0.5f - OffX, TopY, 11.5f, 2.6f, 7.0f, 0.0f, Active ? 7.0f : 0.0f, SegColor);
        ModularGaugeComponents::AppendChevronSignal(OutBuffer, WidthF * 0.5f + OffX, TopY, 11.5f, 2.6f, 7.0f, 3.14159265f, Active ? 7.0f : 0.0f, SegColor);
    }

    // Subtle Side Framing Brackets
    ModularGaugeComponents::AppendChevronSignal(OutBuffer, 44.0f, 250.0f + ElevShiftPx, 78.0f, 1.8f, -16.0f, 0.0f, 4.0f, FaintOptical);
    ModularGaugeComponents::AppendChevronSignal(OutBuffer, WidthF - 44.0f, 250.0f + ElevShiftPx, 78.0f, 1.8f, -16.0f, 3.14159265f, 4.0f, FaintOptical);

    // Lower Telemetry Dock (Y = 434 px — leaves entire windshield horizon clear for AR!)
    const float DockY = 438.0f + ElevShiftPx;

    // Left: Speed Limit Sign + Next Turn Distance
    RadialArcParameters LimitRing {};
    LimitRing.CenterX       = 112.0f;
    LimitRing.CenterY       = DockY;
    LimitRing.InnerRadiusPx = 24.0f;
    LimitRing.OuterRadiusPx = 29.5f;
    LimitRing.StartAngleRad = 0.0f;
    LimitRing.SweepAngleRad = 6.2830f;
    LimitRing.HaloRadiusPx  = (SpeedKph > static_cast<float>(Reading.Navigation.SpeedLimitKph) + 3.0f) ? 8.0f : 3.0f;
    LimitRing.StartColor    = RedOptical;
    LimitRing.EndColor      = RedOptical;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, LimitRing);

    char LimitBuf[16] {};
    std::snprintf(LimitBuf, sizeof(LimitBuf), "%u", Reading.Navigation.SpeedLimitKph);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, LimitBuf, 112.0f, DockY, 18.0f, WhiteOptical, TextHorizontalAlign::Center, 0.5f);

    char NavLine[48] {};
    std::snprintf(NavLine, sizeof(NavLine), "TURN %3.0fM", std::max(0.0f, Reading.Navigation.DistanceToTurnMeters));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, NavLine, 212.0f, DockY - 10.0f, 16.0f, MintOptical, TextHorizontalAlign::Left, 0.9f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Reading.Navigation.NextStreetLabel, 212.0f, DockY + 13.0f, 11.0f, CyanOptical, TextHorizontalAlign::Left, 0.8f);

    // Center: Rolling Speed + Gear Capsule + Swept RPM Bar
    ModularGaugeComponents::AppendRollingSpeedReadout(
        OutBuffer, Typeface, SpeedKph, WidthF * 0.5f - 34.0f, DockY - 6.0f, 62.0f, CyanOptical, 0.42f, CyanOptical);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "KM/H", WidthF * 0.5f - 34.0f, DockY + 38.0f, 12.5f, MintOptical, TextHorizontalAlign::Center, 1.8f);

    PanelBoxParameters GearBox {};
    GearBox.CenterX           = WidthF * 0.5f + 86.0f;
    GearBox.CenterY           = DockY - 2.0f;
    GearBox.WidthPx           = 58.0f;
    GearBox.HeightPx          = 68.0f;
    GearBox.CornerRadiusPx    = 12.0f;
    GearBox.BorderThicknessPx = 2.0f;
    GearBox.HaloRadiusPx      = ShiftStrobeOn ? 10.0f : 5.0f;
    GearBox.PrimaryColor      = { 0.04f, 0.16f, 0.22f, 0.42f * AlphaGain };
    GearBox.SecondaryColor    = ShiftStrobeOn ? RedOptical : CyanOptical;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, GearBox);

    char GearText[8] {};
    if (Reading.ActiveGear < 0) std::snprintf(GearText, sizeof(GearText), "R");
    else if (Reading.ActiveGear == 0) std::snprintf(GearText, sizeof(GearText), "N");
    else std::snprintf(GearText, sizeof(GearText), "%d", std::clamp(Reading.ActiveGear, 1, 99));

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, GearText, GearBox.CenterX, GearBox.CenterY - 5.0f, 38.0f,
        ShiftStrobeOn ? RedOptical : WhiteOptical, TextHorizontalAlign::Center, 0.0f, 0.03f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "GEAR", GearBox.CenterX, GearBox.CenterY + 22.0f, 10.0f, CyanOptical, TextHorizontalAlign::Center, 1.2f);

    // Compact Segmented RPM Ribbon right above speed dock
    ModularGaugeComponents::AppendSegmentedMeter(
        OutBuffer, WidthF * 0.5f + 12.0f, DockY - 52.0f, 248.0f, 7.0f, 22u, RpmFrac, 2.5f, 2.0f, false,
        CyanOptical, (RpmFrac >= RedlineFrac) ? RedOptical : MintOptical);

    // Right: Collimated G-Force Reticle & Live RPM/Boost
    const float RetX = WidthF - 118.0f;
    ModularGaugeComponents::AppendCollimatedReticle(
        OutBuffer, RetX, DockY - 4.0f, 36.0f, 1.3f,
        std::clamp(LatG * 22.0f, -30.0f, 30.0f),
        std::clamp(-LongG * 22.0f, -30.0f, 30.0f),
        5.0f, FaintOptical, MintOptical);

    char GReadout[32] {};
    std::snprintf(GReadout, sizeof(GReadout), "%.2fG  %4.0fRPM", std::hypot(LatG, LongG), Rpm);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, GReadout, RetX - 54.0f, DockY + 26.0f, 11.5f, CyanOptical, TextHorizontalAlign::Right, 0.8f);
}

} // namespace Frontier::Components::Instrumentation
