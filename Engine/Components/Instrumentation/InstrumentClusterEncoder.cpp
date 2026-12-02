/*============================================================================================================================================
                                                   INSTRUMENTCLUSTERENCODER.CPP
============================================================================================================================================*/
// 🧩 Three animated automotive digital cluster themes composed from modular GPU SDF/MSDF primitive components

#include "Engine/Components/Instrumentation/InstrumentClusterEncoder.h"
#include "Engine/Components/Instrumentation/ModularGaugeComponents.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Frontier::Components::Instrumentation
{

namespace
{

[[nodiscard]] const char* ResolveDriveProfileTitle(VehicleDriveProfile Profile) noexcept
{
    switch (Profile)
    {
        case VehicleDriveProfile::Comfort: return "COMFORT";
        case VehicleDriveProfile::Sport:   return "SPORT";
        case VehicleDriveProfile::Track:   return "TRACK";
        case VehicleDriveProfile::Drift:   return "DRIFT";
        default:                           return "SPORT";
    }
}

[[nodiscard]] RgbaColor ResolveDriveProfileAccent(VehicleDriveProfile Profile) noexcept
{
    switch (Profile)
    {
        case VehicleDriveProfile::Comfort: return { 0.36f, 0.78f, 0.98f, 1.0f };
        case VehicleDriveProfile::Sport:   return { 0.24f, 0.92f, 0.72f, 1.0f };
        case VehicleDriveProfile::Track:   return { 1.00f, 0.68f, 0.18f, 1.0f };
        case VehicleDriveProfile::Drift:   return { 0.98f, 0.34f, 0.42f, 1.0f };
        default:                           return { 0.24f, 0.92f, 0.72f, 1.0f };
    }
}

void FormatGearText(int32_t Gear, char OutBuf[8]) noexcept
{
    if (Gear < 0)
    {
        std::snprintf(OutBuf, 8u, "R");
    }
    else if (Gear == 0)
    {
        std::snprintf(OutBuf, 8u, "N");
    }
    else
    {
        std::snprintf(OutBuf, 8u, "%d", std::clamp(Gear, 1, 99));
    }
}

} // namespace

void InstrumentClusterEncoder::Initialize() noexcept
{
    SmoothedRpm_      = {};
    SmoothedSpeedKph_ = {};
    SmoothedBoostBar_ = {};
    GearScalePulse_   = {};
    PeakRpmTracker_   = {};
    PreviousGear_     = 1;
}

void InstrumentClusterEncoder::EncodeSurface(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    OutBuffer.ResetEntries();

    const float WidthF  = static_cast<float>(OutBuffer.QueryWidthPx());
    const float HeightF = static_cast<float>(OutBuffer.QueryHeightPx());
    const float Dt      = std::clamp(Reading.DeltaSeconds, 1.0f / 240.0f, 0.05f);

    const float SmoothedRpm   = SmoothedRpm_.AdvanceMotion(Reading.EngineRpm, 32.0f, 0.78f, Dt);
    const float NeedleVelRpmS = SmoothedRpm_.Velocity;
    const float PeakHeldRpm   = PeakRpmTracker_.AdvancePeak(SmoothedRpm, 1.15f, 1450.0f, Dt);
    const float SmoothedSpeed = SmoothedSpeedKph_.AdvanceMotion(Reading.SpeedKph, 22.0f, 0.90f, Dt);
    const float SmoothedBoost = SmoothedBoostBar_.AdvanceMotion(Reading.TurboBoostBar, 24.0f, 0.84f, Dt);

    if (Reading.ActiveGear != PreviousGear_)
    {
        GearScalePulse_.Position = 1.28f;
        GearScalePulse_.Velocity = 0.0f;
        GearScalePulse_.Seeded   = true;
        PreviousGear_            = Reading.ActiveGear;
    }
    (void)GearScalePulse_.AdvanceMotion(1.0f, 26.0f, 0.62f, Dt);

    const bool RedlineFlash =
        (SmoothedRpm >= Reading.RedlineRpm) &&
        (std::sin(static_cast<float>(Reading.ElapsedSeconds) * 32.0f) > -0.10f);

    // Cluster deep OLED binnacle background + subtle ambient accent top sheen
    const RgbaColor ProfileAccent = ResolveDriveProfileAccent(Configuration.DriveProfile);
    PanelBoxParameters Bg {};
    Bg.CenterX        = 0.5f * WidthF;
    Bg.CenterY        = 0.5f * HeightF;
    Bg.WidthPx        = WidthF;
    Bg.HeightPx       = HeightF;
    Bg.CornerRadiusPx = 28.0f;
    Bg.Gradient       = BoxGradientDirection::VerticalLinear;
    Bg.PrimaryColor   = RedlineFlash
        ? RgbaColor{ 0.16f, 0.045f, 0.055f, 1.0f }
        : RgbaColor{ 0.055f, 0.065f, 0.082f, 1.0f };
    Bg.SecondaryColor = { 0.025f, 0.030f, 0.038f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Bg);

    // Top status header ribbon (Drive Profile, Telltale Indicators, Odometer, Fuel Range)
    PanelBoxParameters TopBar {};
    TopBar.CenterX           = 0.5f * WidthF;
    TopBar.CenterY           = 26.0f;
    TopBar.WidthPx           = WidthF - 80.0f;
    TopBar.HeightPx          = 34.0f;
    TopBar.CornerRadiusPx    = 17.0f;
    TopBar.BorderThicknessPx = 1.0f;
    TopBar.PrimaryColor      = { 0.085f, 0.098f, 0.122f, 0.92f };
    TopBar.SecondaryColor    = { 0.20f, 0.24f, 0.30f, 0.70f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, TopBar);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, ResolveDriveProfileTitle(Configuration.DriveProfile),
        84.0f, 26.0f, 14.0f, ProfileAccent, TextHorizontalAlign::Left, 1.8f);

    // Active chassis assist indicators (ESC / TCS / ABS)
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Configuration.StabilityEscEnabled ? "ESC ON" : "ESC OFF",
        244.0f, 26.0f, 12.5f,
        Reading.EscIntervening ? RgbaColor{ 1.0f, 0.72f, 0.18f, 1.0f }
                               : (Configuration.StabilityEscEnabled ? RgbaColor{ 0.56f, 0.66f, 0.76f, 0.9f }
                                                                    : RgbaColor{ 0.98f, 0.42f, 0.30f, 0.95f }),
        TextHorizontalAlign::Left, 1.2f);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Configuration.TractionTcsEnabled ? "TCS SPORT" : "TCS DRIFT",
        356.0f, 26.0f, 12.5f,
        Reading.TcsIntervening ? RgbaColor{ 1.0f, 0.72f, 0.18f, 1.0f } : RgbaColor{ 0.56f, 0.66f, 0.76f, 0.9f },
        TextHorizontalAlign::Left, 1.2f);

    if (Reading.AbsIntervening)
    {
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "ABS", 492.0f, 26.0f, 13.0f,
            { 1.0f, 0.68f, 0.16f, 1.0f }, TextHorizontalAlign::Left, 1.4f);
    }

    char RangeOdoBuf[64] {};
    std::snprintf(RangeOdoBuf, sizeof(RangeOdoBuf), "RANGE %3.0f KM   |   ODO %06.1f KM", Reading.EstimatedRangeKm, Reading.OdometerKm);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, RangeOdoBuf, WidthF - 84.0f, 26.0f, 12.5f,
        { 0.74f, 0.80f, 0.88f, 0.92f }, TextHorizontalAlign::Right, 1.1f);

    switch (Configuration.ClusterTheme)
    {
        case ClusterDesignTheme::HorizontalRibbonTach:
            EncodeHorizontalRibbonTach(
                OutBuffer, Typeface, Reading, Configuration,
                SmoothedRpm, PeakHeldRpm, SmoothedSpeed, SmoothedBoost, RedlineFlash);
            break;
        case ClusterDesignTheme::MinimalistPerformanceHalo:
            EncodeMinimalistPerformanceHalo(
                OutBuffer, Typeface, Reading, Configuration,
                SmoothedRpm, SmoothedSpeed, SmoothedBoost, RedlineFlash);
            break;
        case ClusterDesignTheme::ChronoDualDial:
        default:
            EncodeChronoDualDial(
                OutBuffer, Typeface, Reading, Configuration,
                SmoothedRpm, NeedleVelRpmS, PeakHeldRpm, SmoothedSpeed, SmoothedBoost, RedlineFlash);
            break;
    }

    // Bottom fluid/fuel bar across all themes
    const float FooterY = HeightF - 24.0f;
    char TempFooter[64] {};
    std::snprintf(TempFooter, sizeof(TempFooter), "WATER %2.0fC   OIL %3.0fC", Reading.CoolantTempCelsius, Reading.OilTempCelsius);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, TempFooter, 84.0f, FooterY, 12.5f,
        { 0.62f, 0.70f, 0.80f, 0.90f }, TextHorizontalAlign::Left, 1.1f);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "FUEL", WidthF - 252.0f, FooterY, 12.0f,
        { 0.62f, 0.70f, 0.80f, 0.90f }, TextHorizontalAlign::Right, 1.1f);
    ModularGaugeComponents::AppendSegmentedMeter(
        OutBuffer, WidthF - 156.0f, FooterY, 160.0f, 10.0f, 12u, Reading.FuelFraction01, 2.5f, 2.5f, false,
        (Reading.FuelFraction01 < 0.18f) ? RgbaColor{ 0.98f, 0.30f, 0.26f, 1.0f } : RgbaColor{ 0.24f, 0.82f, 0.96f, 1.0f },
        ProfileAccent);
}

void InstrumentClusterEncoder::EncodeChronoDualDial(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration,
    float                              SmoothedRpm,
    float                              NeedleVelocityRpmS,
    float                              PeakHeldRpm,
    float                              SmoothedSpeedKph,
    float                              SmoothedBoostBar,
    bool                               RedlineFlashActive)
{
    const RgbaColor Accent      = ResolveDriveProfileAccent(Configuration.DriveProfile);
    const RgbaColor CrimsonRed  { 1.00f, 0.24f, 0.28f, 1.0f };
    const float     MaxRpm      = std::max(1000.0f, Reading.MaximumRpm);
    const float     RpmFrac     = std::clamp(SmoothedRpm / MaxRpm, 0.0f, 1.0f);
    const float     PeakFrac    = std::clamp(PeakHeldRpm / MaxRpm, 0.0f, 1.0f);
    const float     RedlineFrac = std::clamp(Reading.RedlineRpm / MaxRpm, 0.50f, 0.98f);

    // Center Hero Tachometer (X = 640, Y = 258, OuterR = 186)
    constexpr float TachX      = 640.0f;
    constexpr float TachY      = 258.0f;
    constexpr float StartAngle = 2.268928f;  // +130 deg (bottom-left in Y-down screen space)
    constexpr float FullSweep  = 4.886922f;  // 280 deg clockwise sweep

    // Dial recessed inner disc
    RadialArcParameters BezelRing {};
    BezelRing.CenterX       = TachX;
    BezelRing.CenterY       = TachY;
    BezelRing.InnerRadiusPx = 0.0f;
    BezelRing.OuterRadiusPx = 192.0f;
    BezelRing.StartAngleRad = 0.0f;
    BezelRing.SweepAngleRad = 6.2830f;
    BezelRing.StartColor    = { 0.075f, 0.088f, 0.112f, 0.98f };
    BezelRing.EndColor      = { 0.045f, 0.052f, 0.068f, 0.98f };
    ModularGaugeComponents::AppendRadialArc(OutBuffer, BezelRing);

    // Inactive background arc + Redline warning zone arc
    RadialArcParameters BaseTrack {};
    BaseTrack.CenterX          = TachX;
    BaseTrack.CenterY          = TachY;
    BaseTrack.InnerRadiusPx    = 166.0f;
    BaseTrack.OuterRadiusPx    = 184.0f;
    BaseTrack.StartAngleRad    = StartAngle;
    BaseTrack.SweepAngleRad    = FullSweep;
    BaseTrack.RoundCapsEnabled = false;
    BaseTrack.StartColor       = { 0.14f, 0.17f, 0.22f, 0.90f };
    BaseTrack.EndColor         = { 0.18f, 0.21f, 0.27f, 0.90f };
    ModularGaugeComponents::AppendRadialArc(OutBuffer, BaseTrack);

    RadialArcParameters RedZone = BaseTrack;
    RedZone.InnerRadiusPx = 170.0f;
    RedZone.OuterRadiusPx = 184.0f;
    RedZone.StartAngleRad = StartAngle + FullSweep * RedlineFrac;
    RedZone.SweepAngleRad = FullSweep * (1.0f - RedlineFrac);
    RedZone.StartColor    = { 0.85f, 0.18f, 0.22f, 0.55f };
    RedZone.EndColor      = CrimsonRed;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, RedZone);

    // Live illuminated RPM sweep arc
    RadialArcParameters ActiveArc = BaseTrack;
    ActiveArc.InnerRadiusPx    = 168.0f;
    ActiveArc.OuterRadiusPx    = 184.0f;
    ActiveArc.SweepAngleRad    = std::max(0.02f, FullSweep * RpmFrac);
    ActiveArc.HaloRadiusPx     = RedlineFlashActive ? 14.0f : 8.0f;
    ActiveArc.RoundCapsEnabled = false;
    ActiveArc.StartColor       = { 0.18f, 0.78f, 0.98f, 0.96f };
    ActiveArc.EndColor         = (RpmFrac >= RedlineFrac) ? CrimsonRed : Accent;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, ActiveArc);

    // Peak-hold RPM glowing marker tick
    RadialArcParameters PeakMarker {};
    PeakMarker.CenterX          = TachX;
    PeakMarker.CenterY          = TachY;
    PeakMarker.InnerRadiusPx    = 156.0f;
    PeakMarker.OuterRadiusPx    = 187.0f;
    PeakMarker.StartAngleRad    = StartAngle + FullSweep * PeakFrac - 0.014f;
    PeakMarker.SweepAngleRad    = 0.028f;
    PeakMarker.HaloRadiusPx     = 6.0f;
    PeakMarker.RoundCapsEnabled = false;
    PeakMarker.StartColor       = { 1.0f, 0.86f, 0.28f, 0.98f };
    PeakMarker.EndColor         = { 1.0f, 0.86f, 0.28f, 0.98f };
    ModularGaugeComponents::AppendRadialArc(OutBuffer, PeakMarker);

    // 86-tick PolarTickRing in ONE single GPU instance!
    PolarTickRingParameters Ticks {};
    Ticks.CenterX          = TachX;
    Ticks.CenterY          = TachY;
    Ticks.MajorInnerRadius = 148.0f;
    Ticks.OuterRadius      = 164.0f;
    Ticks.StartAngleRad    = StartAngle;
    Ticks.SweepAngleRad    = FullSweep;
    Ticks.TotalTickCount   = 86u;
    Ticks.MajorTickStride  = 10u;
    Ticks.MajorHalfWidthPx = 1.65f;
    Ticks.RedlineStartFrac = RedlineFrac;
    Ticks.NormalColor      = { 0.88f, 0.92f, 0.97f, 0.94f };
    Ticks.RedlineColor     = CrimsonRed;
    ModularGaugeComponents::AppendPolarTickRing(OutBuffer, Ticks);

    // Major numeral labels 0..8 around dial
    for (int RpmK = 0; RpmK <= 8; ++RpmK)
    {
        const float Frac = (static_cast<float>(RpmK) * 1000.0f) / MaxRpm;
        if (Frac > 1.02f)
        {
            break;
        }
        const float Ang = StartAngle + FullSweep * Frac;
        const float Nx  = TachX + std::cos(Ang) * 127.0f;
        const float Ny  = TachY + std::sin(Ang) * 127.0f;
        char LabelBuf[4] {};
        std::snprintf(LabelBuf, sizeof(LabelBuf), "%d", RpmK);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, LabelBuf, Nx, Ny, 18.0f,
            (Frac >= RedlineFrac - 0.01f) ? CrimsonRed : RgbaColor{ 0.88f, 0.92f, 0.96f, 0.96f },
            TextHorizontalAlign::Center, 0.0f);
    }

    // Center Gear & Rolling Speed inside Tachometer
    char GearStr[8] {};
    FormatGearText(Reading.ActiveGear, GearStr);
    const float GearScale = std::clamp(GearScalePulse_.Position, 0.90f, 1.35f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, GearStr, TachX, TachY - 26.0f, 56.0f * GearScale,
        RedlineFlashActive ? CrimsonRed : Accent, TextHorizontalAlign::Center, 0.0f, 0.03f, 0.35f, Accent);

    ModularGaugeComponents::AppendRollingSpeedReadout(
        OutBuffer, Typeface, SmoothedSpeedKph, TachX, TachY + 52.0f, 40.0f,
        { 0.96f, 0.98f, 1.0f, 1.0f }, 0.22f, Accent);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "KM/H  x1000 RPM", TachX, TachY + 86.0f, 11.5f,
        { 0.56f, 0.64f, 0.74f, 0.92f }, TextHorizontalAlign::Center, 1.2f);

    // Dynamic Tapered Needle + Velocity Motion Trail
    TaperedNeedleParameters Needle {};
    Needle.CenterX           = TachX;
    Needle.CenterY           = TachY;
    Needle.AngleRadians      = StartAngle + FullSweep * RpmFrac;
    Needle.InnerStartRadius  = 34.0f;
    Needle.TipRadius         = 180.0f;
    Needle.RootHalfWidthPx   = 4.0f;
    Needle.TipHalfWidthPx    = 1.1f;
    Needle.BossRadiusPx      = 0.0f;
    Needle.TrailSweepRadians = std::clamp((NeedleVelocityRpmS / MaxRpm) * FullSweep * 0.085f, -0.55f, 0.55f);
    Needle.NeedleColor       = { 1.00f, 0.34f, 0.26f, 1.0f };
    Needle.TrailColor        = Accent;
    ModularGaugeComponents::AppendTaperedNeedle(OutBuffer, Needle);

    // Left Auxiliary Dial: Powertrain Torque, Turbo Boost & Pedals (X = 236, Y = 258)
    constexpr float LeftX = 236.0f;
    PanelBoxParameters LeftPod {};
    LeftPod.CenterX           = LeftX;
    LeftPod.CenterY           = TachY;
    LeftPod.WidthPx           = 312.0f;
    LeftPod.HeightPx          = 312.0f;
    LeftPod.CornerRadiusPx    = 24.0f;
    LeftPod.BorderThicknessPx = 1.2f;
    LeftPod.PrimaryColor      = { 0.072f, 0.084f, 0.106f, 0.95f };
    LeftPod.SecondaryColor    = { 0.18f, 0.22f, 0.28f, 0.85f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, LeftPod);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "TURBO BOOST & OUTPUT", LeftX, TachY - 122.0f, 13.0f,
        { 0.62f, 0.72f, 0.84f, 0.95f }, TextHorizontalAlign::Center, 1.3f);

    RadialArcParameters BoostTrack {};
    BoostTrack.CenterX       = LeftX;
    BoostTrack.CenterY       = TachY - 10.0f;
    BoostTrack.InnerRadiusPx = 86.0f;
    BoostTrack.OuterRadiusPx = 100.0f;
    BoostTrack.StartAngleRad = 2.45f;
    BoostTrack.SweepAngleRad = 4.52f;
    BoostTrack.StartColor    = { 0.14f, 0.17f, 0.22f, 0.9f };
    BoostTrack.EndColor      = { 0.14f, 0.17f, 0.22f, 0.9f };
    ModularGaugeComponents::AppendRadialArc(OutBuffer, BoostTrack);

    const float BoostNorm = std::clamp((SmoothedBoostBar + 0.4f) / 2.0f, 0.0f, 1.0f);
    RadialArcParameters BoostFill = BoostTrack;
    BoostFill.SweepAngleRad = std::max(0.03f, 4.52f * BoostNorm);
    BoostFill.HaloRadiusPx  = 6.0f;
    BoostFill.StartColor    = { 0.22f, 0.76f, 0.98f, 1.0f };
    BoostFill.EndColor      = Accent;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, BoostFill);

    char BoostStr[24] {};
    std::snprintf(BoostStr, sizeof(BoostStr), "%+0.2f", SmoothedBoostBar);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, BoostStr, LeftX, TachY - 18.0f, 30.0f,
        { 0.95f, 0.98f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 0.8f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "BAR", LeftX, TachY + 12.0f, 12.0f, Accent, TextHorizontalAlign::Center, 1.4f);

    char PowerStr[40] {};
    std::snprintf(PowerStr, sizeof(PowerStr), "%3.0f KW   %3.0f NM", Reading.EnginePowerKw, Reading.EngineTorqueNm);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, PowerStr, LeftX, TachY + 66.0f, 14.5f,
        { 0.84f, 0.90f, 0.96f, 0.95f }, TextHorizontalAlign::Center, 1.1f);

    // Throttle & Brake live telemetry bars
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "THR", LeftX - 122.0f, TachY + 104.0f, 11.0f,
        { 0.56f, 0.66f, 0.76f, 0.9f }, TextHorizontalAlign::Left, 1.0f);
    ModularGaugeComponents::AppendSegmentedMeter(
        OutBuffer, LeftX + 18.0f, TachY + 104.0f, 200.0f, 9.0f, 16u, Reading.Throttle01, 2.0f, 2.0f, false,
        { 0.22f, 0.86f, 0.62f, 1.0f }, Accent);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "BRK", LeftX - 122.0f, TachY + 126.0f, 11.0f,
        { 0.56f, 0.66f, 0.76f, 0.9f }, TextHorizontalAlign::Left, 1.0f);
    ModularGaugeComponents::AppendSegmentedMeter(
        OutBuffer, LeftX + 18.0f, TachY + 126.0f, 200.0f, 9.0f, 16u, Reading.Brake01, 2.0f, 2.0f, false,
        { 0.98f, 0.46f, 0.22f, 1.0f }, CrimsonRed);

    // Right Auxiliary Pod: 4-Corner Tyre Thermal & Slip + G-Meter (X = 1044, Y = 258)
    constexpr float RightX = 1044.0f;
    PanelBoxParameters RightPod = LeftPod;
    RightPod.CenterX = RightX;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, RightPod);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "TYRE THERMAL & G-LOAD", RightX, TachY - 122.0f, 13.0f,
        { 0.62f, 0.72f, 0.84f, 0.95f }, TextHorizontalAlign::Center, 1.3f);

    ModularGaugeComponents::AppendChassisThermalZone(
        OutBuffer, RightX - 58.0f, TachY + 8.0f, 84.0f, 168.0f,
        { 0.11f, 0.13f, 0.17f, 0.95f }, { 0.34f, 0.46f, 0.60f, 0.85f });

    static constexpr float WheelDx[4] { -46.0f, 46.0f, -46.0f, 46.0f };
    static constexpr float WheelDy[4] { -48.0f, -48.0f, 52.0f, 52.0f };
    for (std::size_t Idx = 0u; Idx < 4u; ++Idx)
    {
        const auto& Corner = Reading.Corners[Idx];
        PanelBoxParameters TyrePad {};
        TyrePad.CenterX           = (RightX - 58.0f) + WheelDx[Idx];
        TyrePad.CenterY           = (TachY + 8.0f) + WheelDy[Idx];
        TyrePad.WidthPx           = 20.0f;
        TyrePad.HeightPx          = 36.0f;
        TyrePad.CornerRadiusPx    = 5.0f;
        TyrePad.HaloRadiusPx      = (Corner.CombinedSlipRatio > 0.20f) ? 6.0f : 0.0f;
        TyrePad.PrimaryColor      = ModularGaugeComponents::EvaluateThermalGradientColor(Corner.TreadTemperatureCelsius);
        TyrePad.SecondaryColor    = TyrePad.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, TyrePad);

        char TempBuf[16] {};
        std::snprintf(TempBuf, sizeof(TempBuf), "%2.0fC", Corner.TreadTemperatureCelsius);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, TempBuf,
            TyrePad.CenterX + ((Idx & 1u) != 0u ? 26.0f : -26.0f), TyrePad.CenterY,
            11.0f, { 0.84f, 0.90f, 0.96f, 0.92f },
            ((Idx & 1u) != 0u) ? TextHorizontalAlign::Left : TextHorizontalAlign::Right, 0.6f);
    }

    ModularGaugeComponents::AppendCollimatedReticle(
        OutBuffer, RightX + 82.0f, TachY - 4.0f, 48.0f, 1.3f,
        std::clamp(Reading.LateralG * 28.0f, -40.0f, 40.0f),
        std::clamp(-Reading.LongitudinalG * 28.0f, -40.0f, 40.0f),
        5.5f, { 0.28f, 0.42f, 0.56f, 0.75f }, Accent);

    char GText[24] {};
    std::snprintf(GText, sizeof(GText), "%0.2f G", std::hypot(Reading.LateralG, Reading.LongitudinalG));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, GText, RightX + 82.0f, TachY + 68.0f, 15.0f,
        Accent, TextHorizontalAlign::Center, 1.0f);
}

void InstrumentClusterEncoder::EncodeHorizontalRibbonTach(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration,
    float                              SmoothedRpm,
    float                              PeakHeldRpm,
    float                              SmoothedSpeedKph,
    float                              SmoothedBoostBar,
    bool                               RedlineFlashActive)
{
    const float     WidthF     = static_cast<float>(OutBuffer.QueryWidthPx());
    const RgbaColor Accent     = ResolveDriveProfileAccent(Configuration.DriveProfile);
    const RgbaColor CrimsonRed { 1.00f, 0.24f, 0.28f, 1.0f };
    const float     MaxRpm     = std::max(1000.0f, Reading.MaximumRpm);
    const float     RpmFrac    = std::clamp(SmoothedRpm / MaxRpm, 0.0f, 1.0f);
    const float     PeakFrac   = std::clamp(PeakHeldRpm / MaxRpm, 0.0f, 1.0f);

    // Wide GT3 Segmented LED Ribbon across upper binnacle (X = 100..1180, Y = 108)
    PanelBoxParameters RibbonFrame {};
    RibbonFrame.CenterX           = 0.5f * WidthF;
    RibbonFrame.CenterY           = 112.0f;
    RibbonFrame.WidthPx           = 1096.0f;
    RibbonFrame.HeightPx          = 64.0f;
    RibbonFrame.CornerRadiusPx    = 14.0f;
    RibbonFrame.BorderThicknessPx = 1.5f;
    RibbonFrame.HaloRadiusPx      = RedlineFlashActive ? 12.0f : 0.0f;
    RibbonFrame.PrimaryColor      = { 0.072f, 0.082f, 0.105f, 0.96f };
    RibbonFrame.SecondaryColor    = RedlineFlashActive ? CrimsonRed : RgbaColor{ 0.22f, 0.28f, 0.36f, 0.9f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, RibbonFrame);

    ModularGaugeComponents::AppendSegmentedMeter(
        OutBuffer, 0.5f * WidthF, 108.0f, 1052.0f, 34.0f, 44u, RpmFrac, 3.5f, 3.0f, false,
        { 0.18f, 0.84f, 0.98f, 1.0f }, RedlineFlashActive ? CrimsonRed : RgbaColor{ 1.0f, 0.36f, 0.24f, 1.0f });

    // Peak-hold vertical cursor bar on ribbon
    PanelBoxParameters PeakCursor {};
    PeakCursor.CenterX        = (0.5f * WidthF - 526.0f) + 1052.0f * PeakFrac;
    PeakCursor.CenterY        = 108.0f;
    PeakCursor.WidthPx        = 5.0f;
    PeakCursor.HeightPx       = 42.0f;
    PeakCursor.CornerRadiusPx = 2.0f;
    PeakCursor.HaloRadiusPx   = 5.0f;
    PeakCursor.PrimaryColor   = { 1.0f, 0.88f, 0.26f, 1.0f };
    PeakCursor.SecondaryColor = PeakCursor.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, PeakCursor);

    // Scale numerals 0..8 beneath ribbon
    for (int RpmK = 0; RpmK <= 8; ++RpmK)
    {
        const float Frac = (static_cast<float>(RpmK) * 1000.0f) / MaxRpm;
        if (Frac > 1.01f)
        {
            break;
        }
        const float TickX = (0.5f * WidthF - 526.0f) + 1052.0f * Frac;
        char Buf[4] {};
        std::snprintf(Buf, sizeof(Buf), "%d", RpmK);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Buf, TickX, 156.0f, 14.0f,
            (RpmK >= 7) ? CrimsonRed : RgbaColor{ 0.68f, 0.76f, 0.86f, 0.9f },
            TextHorizontalAlign::Center, 0.0f);
    }

    // Giant Center Motorsport Gear Box + Left Speed + Right Telemetry Matrix
    PanelBoxParameters CenterGearTile {};
    CenterGearTile.CenterX           = 0.5f * WidthF;
    CenterGearTile.CenterY           = 296.0f;
    CenterGearTile.WidthPx           = 176.0f;
    CenterGearTile.HeightPx          = 188.0f;
    CenterGearTile.CornerRadiusPx    = 22.0f;
    CenterGearTile.BorderThicknessPx = 2.4f;
    CenterGearTile.HaloRadiusPx      = RedlineFlashActive ? 14.0f : 7.0f;
    CenterGearTile.PrimaryColor      = { 0.08f, 0.095f, 0.12f, 0.96f };
    CenterGearTile.SecondaryColor    = RedlineFlashActive ? CrimsonRed : Accent;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, CenterGearTile);

    char GearStr[8] {};
    FormatGearText(Reading.ActiveGear, GearStr);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, GearStr, 0.5f * WidthF, 286.0f, 96.0f,
        RedlineFlashActive ? CrimsonRed : RgbaColor{ 0.98f, 0.99f, 1.0f, 1.0f },
        TextHorizontalAlign::Center, 0.0f, 0.03f, 0.35f, Accent);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "GEAR", 0.5f * WidthF, 366.0f, 14.0f, Accent, TextHorizontalAlign::Center, 2.2f);

    // Left: Speed & Digital RPM
    ModularGaugeComponents::AppendRollingSpeedReadout(
        OutBuffer, Typeface, SmoothedSpeedKph, 312.0f, 276.0f, 76.0f,
        { 0.96f, 0.99f, 1.0f, 1.0f }, 0.30f, Accent);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "KM/H GROUND SPEED", 312.0f, 336.0f, 13.5f,
        Accent, TextHorizontalAlign::Center, 1.4f);

    char ExactRpmBuf[32] {};
    std::snprintf(ExactRpmBuf, sizeof(ExactRpmBuf), "%4.0f RPM", SmoothedRpm);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, ExactRpmBuf, 312.0f, 374.0f, 22.0f,
        { 0.80f, 0.88f, 0.96f, 0.95f }, TextHorizontalAlign::Center, 1.2f);

    // Right: Boost, Downforce & Pedal Split
    const float RightColX = 968.0f;
    char RightLine1[40] {};
    std::snprintf(RightLine1, sizeof(RightLine1), "BOOST  %+0.2f BAR", SmoothedBoostBar);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, RightLine1, RightColX, 232.0f, 18.0f, Accent, TextHorizontalAlign::Center, 1.1f);

    char RightLine2[40] {};
    std::snprintf(RightLine2, sizeof(RightLine2), "AERO   %4.0f N", Reading.AeroDownforceNewtons);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, RightLine2, RightColX, 268.0f, 16.0f,
        { 0.82f, 0.89f, 0.96f, 0.95f }, TextHorizontalAlign::Center, 1.1f);

    char RightLine3[40] {};
    std::snprintf(RightLine3, sizeof(RightLine3), "LAT G  %+0.2f G", Reading.LateralG);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, RightLine3, RightColX, 304.0f, 16.0f,
        { 0.82f, 0.89f, 0.96f, 0.95f }, TextHorizontalAlign::Center, 1.1f);

    ModularGaugeComponents::AppendSegmentedMeter(
        OutBuffer, RightColX, 352.0f, 310.0f, 14.0f, 20u, Reading.Throttle01, 2.5f, 3.0f, false,
        { 0.20f, 0.88f, 0.62f, 1.0f }, Accent);
    ModularGaugeComponents::AppendSegmentedMeter(
        OutBuffer, RightColX, 378.0f, 310.0f, 14.0f, 20u, Reading.Brake01, 2.5f, 3.0f, false,
        { 0.98f, 0.42f, 0.22f, 1.0f }, CrimsonRed);
}

void InstrumentClusterEncoder::EncodeMinimalistPerformanceHalo(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration,
    float                              SmoothedRpm,
    float                              SmoothedSpeedKph,
    float                              SmoothedBoostBar,
    bool                               RedlineFlashActive)
{
    const RgbaColor Accent     = ResolveDriveProfileAccent(Configuration.DriveProfile);
    const RgbaColor CyanGlow   { 0.22f, 0.88f, 1.00f, 1.0f };
    const RgbaColor CrimsonRed { 1.00f, 0.26f, 0.30f, 1.0f };
    const float     RpmFrac    = std::clamp(SmoothedRpm / std::max(1000.0f, Reading.MaximumRpm), 0.0f, 1.0f);
    const float     SpeedFrac  = std::clamp(SmoothedSpeedKph / 320.0f, 0.0f, 1.0f);

    // Twin Symmetric Luminous Performance Halos (Left = Speed Halo at X=390, Right = RPM Halo at X=890)
    auto EncodeHaloRing = [&](float Cx, float Cy, float Frac, const RgbaColor& StartC, const RgbaColor& EndC)
    {
        RadialArcParameters Base {};
        Base.CenterX       = Cx;
        Base.CenterY       = Cy;
        Base.InnerRadiusPx = 148.0f;
        Base.OuterRadiusPx = 160.0f;
        Base.StartAngleRad = 2.18f;
        Base.SweepAngleRad = 5.06f;
        Base.StartColor    = { 0.12f, 0.15f, 0.20f, 0.85f };
        Base.EndColor      = { 0.12f, 0.15f, 0.20f, 0.85f };
        ModularGaugeComponents::AppendRadialArc(OutBuffer, Base);

        RadialArcParameters Glow = Base;
        Glow.InnerRadiusPx = 146.0f;
        Glow.OuterRadiusPx = 162.0f;
        Glow.SweepAngleRad = std::max(0.03f, 5.06f * Frac);
        Glow.HaloRadiusPx  = 11.0f;
        Glow.StartColor    = StartC;
        Glow.EndColor      = EndC;
        ModularGaugeComponents::AppendRadialArc(OutBuffer, Glow);
    };

    EncodeHaloRing(380.0f, 256.0f, SpeedFrac, CyanGlow, Accent);
    EncodeHaloRing(900.0f, 256.0f, RpmFrac, Accent, RedlineFlashActive ? CrimsonRed : RgbaColor{ 1.0f, 0.62f, 0.20f, 1.0f });

    ModularGaugeComponents::AppendRollingSpeedReadout(
        OutBuffer, Typeface, SmoothedSpeedKph, 380.0f, 244.0f, 62.0f,
        { 0.96f, 0.99f, 1.0f, 1.0f }, 0.32f, CyanGlow);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "KM/H", 380.0f, 298.0f, 14.0f, CyanGlow, TextHorizontalAlign::Center, 1.8f);

    char RpmDigits[24] {};
    std::snprintf(RpmDigits, sizeof(RpmDigits), "%4.0f", SmoothedRpm);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, RpmDigits, 900.0f, 244.0f, 54.0f,
        RedlineFlashActive ? CrimsonRed : RgbaColor{ 0.96f, 0.99f, 1.0f, 1.0f },
        TextHorizontalAlign::Center, 1.0f, 0.02f, 0.30f, Accent);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "RPM", 900.0f, 298.0f, 14.0f, Accent, TextHorizontalAlign::Center, 1.8f);

    // Center Floating Bridge: Active Gear + Boost + Power Output
    char GearStr[8] {};
    FormatGearText(Reading.ActiveGear, GearStr);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, GearStr, 640.0f, 224.0f, 68.0f,
        Accent, TextHorizontalAlign::Center, 0.0f, 0.03f, 0.35f, Accent);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "ACTIVE GEAR", 640.0f, 276.0f, 12.0f,
        { 0.58f, 0.68f, 0.78f, 0.9f }, TextHorizontalAlign::Center, 1.4f);

    char BoostPwr[32] {};
    std::snprintf(BoostPwr, sizeof(BoostPwr), "%+0.2f BAR  |  %3.0f KW", SmoothedBoostBar, Reading.EnginePowerKw);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, BoostPwr, 640.0f, 326.0f, 14.5f,
        { 0.84f, 0.92f, 0.98f, 0.95f }, TextHorizontalAlign::Center, 1.0f);
}

} // namespace Frontier::Components::Instrumentation
