/*============================================================================================================================================
                                                   CENTERCONSOLEHMIENCODER.CPP
============================================================================================================================================*/
// 🧩 Implementation of 5-page touch-interactive Center-Console Automotive HMI OS using modular GPU SDF/MSDF primitives

#include "Engine/Components/Instrumentation/CenterConsoleHmiEncoder.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Frontier::Components::Instrumentation
{

namespace
{

[[nodiscard]] RgbaColor QueryProfileAccent(VehicleDriveProfile Profile) noexcept
{
    switch (Profile)
    {
        case VehicleDriveProfile::Comfort: return { 0.34f, 0.78f, 0.98f, 1.0f };
        case VehicleDriveProfile::Sport:   return { 0.24f, 0.92f, 0.72f, 1.0f };
        case VehicleDriveProfile::Track:   return { 1.00f, 0.68f, 0.20f, 1.0f };
        case VehicleDriveProfile::Drift:   return { 0.98f, 0.34f, 0.44f, 1.0f };
        default:                           return { 0.24f, 0.92f, 0.72f, 1.0f };
    }
}

[[nodiscard]] const char* QueryClusterThemeLabel(ClusterDesignTheme Theme) noexcept
{
    switch (Theme)
    {
        case ClusterDesignTheme::ChronoDualDial:            return "CHRONO DIAL";
        case ClusterDesignTheme::HorizontalRibbonTach:      return "GT RIBBON";
        case ClusterDesignTheme::MinimalistPerformanceHalo: return "HALO RING";
        default:                                            return "CHRONO DIAL";
    }
}

[[nodiscard]] const char* QueryCameraSourceLabel(CameraViewpointSource Source) noexcept
{
    switch (Source)
    {
        case CameraViewpointSource::RearReverse:   return "REAR WIDE CAM";
        case CameraViewpointSource::FrontSplitter: return "FRONT SPLITTER CAM";
        case CameraViewpointSource::QuarterWheel:  return "DRIFT QUARTER CAM";
        default:                                   return "REAR WIDE CAM";
    }
}

} // namespace

void CenterConsoleHmiEncoder::Initialize() noexcept
{
    PageSlideMotion_     = {};
    HitRegions_.clear();
    SampleAccumSeconds_  = 0.0;
    RingSamples_.fill(0.25f);
    WaveformTexelsRgba8_.assign(static_cast<std::size_t>(WaveformSampleCount) * WaveformChannelCount * 4u, 64u);
}

void CenterConsoleHmiEncoder::AdvanceWaveformSamples(const VehicleInstrumentReading& Reading) noexcept
{
    if (WaveformTexelsRgba8_.empty())
    {
        Initialize();
    }

    SampleAccumSeconds_ += std::clamp(static_cast<double>(Reading.DeltaSeconds), 0.0, 0.1);
    if (SampleAccumSeconds_ < (1.0 / 30.0))
    {
        return;
    }
    SampleAccumSeconds_ = 0.0;

    const float NormRpm   = std::clamp(Reading.EngineRpm / std::max(1000.0f, Reading.MaximumRpm), 0.0f, 1.0f);
    const float NormSpeed = std::clamp(Reading.SpeedKph / 280.0f, 0.0f, 1.0f);
    const float NormBoost = std::clamp((Reading.TurboBoostBar + 0.4f) / 2.0f, 0.0f, 1.0f);
    const float NormLatG  = std::clamp(0.5f + Reading.LateralG * 0.32f, 0.0f, 1.0f);
    const float Fresh[4]  { NormRpm, NormSpeed, NormBoost, NormLatG };

    for (uint32_t Row = 0u; Row < WaveformChannelCount; ++Row)
    {
        const uint32_t Base = Row * WaveformSampleCount;
        for (uint32_t Col = 0u; Col + 1u < WaveformSampleCount; ++Col)
        {
            RingSamples_[Base + Col] = RingSamples_[Base + Col + 1u];
        }
        RingSamples_[Base + WaveformSampleCount - 1u] = Fresh[Row];

        for (uint32_t Col = 0u; Col < WaveformSampleCount; ++Col)
        {
            const uint8_t Quant = static_cast<uint8_t>(std::lround(RingSamples_[Base + Col] * 255.0f));
            const std::size_t Idx = (static_cast<std::size_t>(Row) * WaveformSampleCount + Col) * 4u;
            WaveformTexelsRgba8_[Idx + 0u] = Quant;
            WaveformTexelsRgba8_[Idx + 1u] = Quant;
            WaveformTexelsRgba8_[Idx + 2u] = Quant;
            WaveformTexelsRgba8_[Idx + 3u] = 255u;
        }
    }
}

void CenterConsoleHmiEncoder::EncodeSurface(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    OutBuffer.ResetEntries();
    HitRegions_.clear();

    LastWidthPx_        = OutBuffer.QueryWidthPx();
    LastHeightPx_       = OutBuffer.QueryHeightPx();
    const float WidthF  = static_cast<float>(LastWidthPx_);
    const float HeightF = static_cast<float>(LastHeightPx_);
    const float Dt      = std::clamp(Reading.DeltaSeconds, 1.0f / 240.0f, 0.05f);

    const RgbaColor Accent = QueryProfileAccent(Configuration.DriveProfile);

    // 1. Deep Automotive OLED Tablet Canvas
    PanelBoxParameters ScreenBg {};
    ScreenBg.CenterX        = 0.5f * WidthF;
    ScreenBg.CenterY        = 0.5f * HeightF;
    ScreenBg.WidthPx        = WidthF;
    ScreenBg.HeightPx       = HeightF;
    ScreenBg.CornerRadiusPx = 24.0f;
    ScreenBg.Gradient       = BoxGradientDirection::VerticalLinear;
    ScreenBg.PrimaryColor   = { 0.055f, 0.064f, 0.080f, 1.0f };
    ScreenBg.SecondaryColor = { 0.030f, 0.035f, 0.045f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, ScreenBg);

    // 2. Top Status Header Bar (Y = 0..54)
    PanelBoxParameters HeaderBar {};
    HeaderBar.CenterX           = 0.5f * WidthF;
    HeaderBar.CenterY           = 28.0f;
    HeaderBar.WidthPx           = WidthF - 24.0f;
    HeaderBar.HeightPx          = 40.0f;
    HeaderBar.CornerRadiusPx    = 14.0f;
    HeaderBar.BorderThicknessPx = 1.0f;
    HeaderBar.PrimaryColor      = { 0.082f, 0.095f, 0.118f, 0.96f };
    HeaderBar.SecondaryColor    = { 0.18f, 0.22f, 0.28f, 0.80f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, HeaderBar);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "FRONTIER VEHICLE OS  2.4", 34.0f, 28.0f, 14.0f,
        Accent, TextHorizontalAlign::Left, 1.4f);

    char TelemetryHeader[80] {};
    std::snprintf(
        TelemetryHeader, sizeof(TelemetryHeader),
        "%3.0f KM/H   |   %4.0f RPM   |   CABIN %0.1fC   |   5G GPS",
        Reading.SpeedKph, Reading.EngineRpm, Configuration.DriverTempCelsius);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, TelemetryHeader, WidthF - 34.0f, 28.0f, 13.0f,
        { 0.78f, 0.85f, 0.94f, 0.94f }, TextHorizontalAlign::Right, 1.1f);

    // 3. Persistent Left Navigation Dock Rail (X = 14..188, Y = 58..636)
    PanelBoxParameters LeftRail {};
    LeftRail.CenterX           = 100.0f;
    LeftRail.CenterY           = 348.0f;
    LeftRail.WidthPx           = 172.0f;
    LeftRail.HeightPx          = 576.0f;
    LeftRail.CornerRadiusPx    = 18.0f;
    LeftRail.BorderThicknessPx = 1.0f;
    LeftRail.PrimaryColor      = { 0.074f, 0.085f, 0.105f, 0.96f };
    LeftRail.SecondaryColor    = { 0.17f, 0.20f, 0.25f, 0.85f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, LeftRail);

    struct RailPageSpec
    {
        HmiPageCategory Page;
        HmiTouchCommand Cmd;
        const char*     Title;
        const char*     Sub;
    };
    static constexpr RailPageSpec Pages[5] {
        { HmiPageCategory::RouteNavigation, HmiTouchCommand::SelectPageNavigation, "NAVIGATION", "VECTOR ROUTE" },
        { HmiPageCategory::VehicleDynamics, HmiTouchCommand::SelectPageDynamics,   "DYNAMICS",   "CHASSIS & DYNO" },
        { HmiPageCategory::CabinClimate,    HmiTouchCommand::SelectPageClimate,    "CLIMATE",    "AIR & SEATS" },
        { HmiPageCategory::CameraTelemetry, HmiTouchCommand::SelectPageCamera,     "CAMERAS",    "FEED & SCOPE" },
        { HmiPageCategory::MediaAcoustics,  HmiTouchCommand::SelectPageMedia,      "MEDIA",      "AUDIO STAGE" },
    };

    for (int Idx = 0; Idx < 5; ++Idx)
    {
        const float BtnY = 112.0f + static_cast<float>(Idx) * 82.0f;
        ModularGaugeComponents::AppendInteractiveTouchTile(
            OutBuffer, HitRegions_, Typeface, Pages[Idx].Cmd,
            100.0f, BtnY, 150.0f, 68.0f, Pages[Idx].Title, Pages[Idx].Sub,
            Configuration.ActivePage == Pages[Idx].Page,
            Configuration.HoveredCommand == Pages[Idx].Cmd,
            Accent);
    }

    // Quick Cluster-Design Switcher & Windshield HUD toggle at bottom of Left Rail
    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::CycleClusterTheme,
        100.0f, 528.0f, 150.0f, 52.0f, "CLUSTER UI", QueryClusterThemeLabel(Configuration.ClusterTheme),
        false, Configuration.HoveredCommand == HmiTouchCommand::CycleClusterTheme, Accent);

    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::ToggleWindshieldHud,
        100.0f, 592.0f, 150.0f, 52.0f, "GLASS HUD", Configuration.WindshieldHudEnabled ? "ACTIVE" : "HIDDEN",
        Configuration.WindshieldHudEnabled,
        Configuration.HoveredCommand == HmiTouchCommand::ToggleWindshieldHud,
        Accent);

    // 4. Persistent Bottom Climate & Quick-Control Dock (Y = 648..708)
    PanelBoxParameters BottomDock {};
    BottomDock.CenterX           = 0.5f * WidthF;
    BottomDock.CenterY           = 678.0f;
    BottomDock.WidthPx           = WidthF - 24.0f;
    BottomDock.HeightPx          = 56.0f;
    BottomDock.CornerRadiusPx    = 16.0f;
    BottomDock.BorderThicknessPx = 1.0f;
    BottomDock.PrimaryColor      = { 0.080f, 0.092f, 0.114f, 0.96f };
    BottomDock.SecondaryColor    = { 0.19f, 0.23f, 0.29f, 0.85f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, BottomDock);

    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::DriverTempDown,
        64.0f, 678.0f, 56.0f, 40.0f, "-", "", false,
        Configuration.HoveredCommand == HmiTouchCommand::DriverTempDown, Accent);

    char DrvTemp[24] {};
    std::snprintf(DrvTemp, sizeof(DrvTemp), "DRV %0.1fC", Configuration.DriverTempCelsius);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, DrvTemp, 168.0f, 678.0f, 15.5f,
        { 0.94f, 0.97f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 1.0f);

    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::DriverTempUp,
        272.0f, 678.0f, 56.0f, 40.0f, "+", "", false,
        Configuration.HoveredCommand == HmiTouchCommand::DriverTempUp, Accent);

    // Center Fan Speed & Seat Heaters in dock
    char FanBuf[24] {};
    std::snprintf(FanBuf, sizeof(FanBuf), "FAN %u/7", Configuration.CabinFanLevel);
    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::FanSpeedStep,
        460.0f, 678.0f, 154.0f, 40.0f, FanBuf, "", Configuration.CabinFanLevel > 0u,
        Configuration.HoveredCommand == HmiTouchCommand::FanSpeedStep, Accent);

    char SeatL[24] {};
    std::snprintf(SeatL, sizeof(SeatL), "SEAT L:%u", Configuration.LeftSeatHeatLevel);
    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::ToggleSeatHeatLeft,
        640.0f, 678.0f, 146.0f, 40.0f, SeatL, "", Configuration.LeftSeatHeatLevel > 0u,
        Configuration.HoveredCommand == HmiTouchCommand::ToggleSeatHeatLeft, { 1.0f, 0.52f, 0.24f, 1.0f });

    char SeatR[24] {};
    std::snprintf(SeatR, sizeof(SeatR), "SEAT R:%u", Configuration.RightSeatHeatLevel);
    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::ToggleSeatHeatRight,
        812.0f, 678.0f, 146.0f, 40.0f, SeatR, "", Configuration.RightSeatHeatLevel > 0u,
        Configuration.HoveredCommand == HmiTouchCommand::ToggleSeatHeatRight, { 1.0f, 0.52f, 0.24f, 1.0f });

    // Passenger Temp Controls on right of dock
    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::PassengerTempDown,
        1008.0f, 678.0f, 56.0f, 40.0f, "-", "", false,
        Configuration.HoveredCommand == HmiTouchCommand::PassengerTempDown, Accent);

    char PasTemp[24] {};
    std::snprintf(PasTemp, sizeof(PasTemp), "PAS %0.1fC", Configuration.PassengerTempCelsius);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, PasTemp, 1112.0f, 678.0f, 15.5f,
        { 0.94f, 0.97f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 1.0f);

    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::PassengerTempUp,
        1216.0f, 678.0f, 56.0f, 40.0f, "+", "", false,
        Configuration.HoveredCommand == HmiTouchCommand::PassengerTempUp, Accent);

    // 5. Main Interactive Page Viewport (X = 200..1266, Y = 60..636) with smooth spring slide
    const float TargetPageIdx = static_cast<float>(Configuration.ActivePage);
    const float SmoothPageIdx = PageSlideMotion_.AdvanceMotion(TargetPageIdx, 24.0f, 0.88f, Dt);
    const float SlideOffsetX  = (TargetPageIdx - SmoothPageIdx) * 90.0f;

    OutBuffer.PushClipRegion({ 198.0f, 58.0f, 1266.0f, 638.0f });

    switch (Configuration.ActivePage)
    {
        case HmiPageCategory::RouteNavigation:
            EncodeRouteNavigationPage(OutBuffer, Typeface, Reading, Configuration, 202.0f + SlideOffsetX, 62.0f);
            break;
        case HmiPageCategory::CabinClimate:
            EncodeCabinClimatePage(OutBuffer, Typeface, Reading, Configuration, 202.0f + SlideOffsetX, 62.0f);
            break;
        case HmiPageCategory::CameraTelemetry:
            EncodeCameraTelemetryPage(OutBuffer, Typeface, Reading, Configuration, 202.0f + SlideOffsetX, 62.0f);
            break;
        case HmiPageCategory::MediaAcoustics:
            EncodeMediaAcousticsPage(OutBuffer, Typeface, Reading, Configuration, 202.0f + SlideOffsetX, 62.0f);
            break;
        case HmiPageCategory::VehicleDynamics:
        default:
            EncodeVehicleDynamicsPage(OutBuffer, Typeface, Reading, Configuration, 202.0f + SlideOffsetX, 62.0f);
            break;
    }

    OutBuffer.PopClipRegion();
}

void CenterConsoleHmiEncoder::EncodeRouteNavigationPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration,
    float                              OriginX,
    float                              OriginY)
{
    const RgbaColor Accent = QueryProfileAccent(Configuration.DriveProfile);

    // Vector Road Chart Surface
    PanelBoxParameters ChartPanel {};
    ChartPanel.CenterX           = OriginX + 530.0f;
    ChartPanel.CenterY           = OriginY + 286.0f;
    ChartPanel.WidthPx           = 1056.0f;
    ChartPanel.HeightPx          = 568.0f;
    ChartPanel.CornerRadiusPx    = 20.0f;
    ChartPanel.BorderThicknessPx = 1.2f;
    ChartPanel.Gradient          = BoxGradientDirection::RadialCenter;
    ChartPanel.PrimaryColor      = { 0.068f, 0.092f, 0.125f, 0.98f };
    ChartPanel.SecondaryColor    = { 0.042f, 0.054f, 0.074f, 0.98f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, ChartPanel);

    const float Zoom = std::clamp(Configuration.NavigationZoomLevel, 0.5f, 2.2f);
    const float ScrollShift = std::fmod(static_cast<float>(Reading.ElapsedSeconds) * (12.0f + Reading.SpeedKph * 0.45f), 110.0f);

    // Secondary vector road grid curves
    const RgbaColor RoadMinor { 0.15f, 0.20f, 0.27f, 0.85f };
    for (int GridIdx = -2; GridIdx <= 3; ++GridIdx)
    {
        const float Gy = OriginY + 280.0f + (static_cast<float>(GridIdx) * 110.0f + ScrollShift - 55.0f) * Zoom;
        ModularGaugeComponents::AppendQuadraticBezier(
            OutBuffer,
            OriginX + 40.0f, Gy + 24.0f,
            OriginX + 520.0f, Gy - 18.0f,
            OriginX + 1020.0f, Gy + 32.0f,
            4.5f, RoadMinor, RoadMinor);
    }

    // Main Circuit / Highway Loop + Active Highlighted Navigation Route
    const float Cx = OriginX + 580.0f;
    const float Cy = OriginY + 320.0f;
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, Cx - 280.0f * Zoom, Cy + 210.0f, Cx - 110.0f * Zoom, Cy + 40.0f, Cx, Cy,
        11.0f, { 0.16f, 0.22f, 0.30f, 0.95f }, { 0.16f, 0.22f, 0.30f, 0.95f });
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, Cx, Cy, Cx + 135.0f * Zoom, Cy - 55.0f, Cx + 290.0f * Zoom, Cy - 210.0f,
        11.0f, { 0.16f, 0.22f, 0.30f, 0.95f }, { 0.16f, 0.22f, 0.30f, 0.95f });

    // Glowing Cyan-to-Mint Active Navigation Polyline
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, Cx - 240.0f * Zoom, Cy + 185.0f, Cx - 95.0f * Zoom, Cy + 36.0f, Cx, Cy,
        5.0f, { 0.18f, 0.78f, 1.0f, 0.55f }, Accent);
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, Cx, Cy, Cx + 135.0f * Zoom, Cy - 55.0f, Cx + 280.0f * Zoom, Cy - 200.0f,
        5.5f, Accent, { 0.26f, 0.96f, 1.0f, 1.0f });

    // Vehicle Live Position & Heading Chevron + Radar Range Ring
    ModularGaugeComponents::AppendCollimatedReticle(
        OutBuffer, Cx, Cy, 58.0f, 1.2f, 0.0f, 0.0f, 4.0f,
        { 0.24f, 0.84f, 0.98f, 0.38f }, Accent);
    ModularGaugeComponents::AppendChevronSignal(
        OutBuffer, Cx, Cy, 16.0f, 4.0f, 10.0f, -0.52f + Reading.SteeringNormalized * 0.35f, 9.0f,
        { 0.96f, 1.0f, 1.0f, 1.0f });

    // Floating Left Turn-by-Turn Guidance Panel
    PanelBoxParameters TurnTile {};
    TurnTile.CenterX           = OriginX + 190.0f;
    TurnTile.CenterY           = OriginY + 150.0f;
    TurnTile.WidthPx           = 328.0f;
    TurnTile.HeightPx          = 220.0f;
    TurnTile.CornerRadiusPx    = 18.0f;
    TurnTile.BorderThicknessPx = 1.5f;
    TurnTile.PrimaryColor      = { 0.075f, 0.090f, 0.115f, 0.94f };
    TurnTile.SecondaryColor    = Accent;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, TurnTile);

    ModularGaugeComponents::AppendChevronSignal(
        OutBuffer, OriginX + 86.0f, OriginY + 114.0f, 22.0f, 4.5f, 12.0f, -0.35f, 7.0f, Accent);

    char DistStr[32] {};
    std::snprintf(DistStr, sizeof(DistStr), "%3.0f M", Reading.Navigation.DistanceToTurnMeters);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, DistStr, OriginX + 138.0f, OriginY + 106.0f, 32.0f,
        { 0.98f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Left, 1.0f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Reading.Navigation.NextStreetLabel, OriginX + 52.0f, OriginY + 166.0f, 14.5f,
        Accent, TextHorizontalAlign::Left, 1.1f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Reading.Navigation.EtaLabel, OriginX + 52.0f, OriginY + 206.0f, 13.5f,
        { 0.68f, 0.78f, 0.88f, 0.92f }, TextHorizontalAlign::Left, 1.1f);

    // Map Zoom +/- Touch Controls
    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::RouteZoomIn,
        OriginX + 990.0f, OriginY + 452.0f, 72.0f, 52.0f, "ZOOM +", "",
        false, Configuration.HoveredCommand == HmiTouchCommand::RouteZoomIn, Accent);
    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::RouteZoomOut,
        OriginX + 990.0f, OriginY + 518.0f, 72.0f, 52.0f, "ZOOM -", "",
        false, Configuration.HoveredCommand == HmiTouchCommand::RouteZoomOut, Accent);
}

void CenterConsoleHmiEncoder::EncodeVehicleDynamicsPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration,
    float                              OriginX,
    float                              OriginY)
{
    const RgbaColor Accent = QueryProfileAccent(Configuration.DriveProfile);

    // Top Row: 4 Drive Mode Interactive Tiles
    struct ModeBtn
    {
        VehicleDriveProfile Mode;
        HmiTouchCommand     Cmd;
        const char*         Name;
        const char*         Detail;
    };
    static constexpr ModeBtn Modes[4] {
        { VehicleDriveProfile::Comfort, HmiTouchCommand::SelectDriveComfort, "COMFORT", "PLUSH DAMPER" },
        { VehicleDriveProfile::Sport,   HmiTouchCommand::SelectDriveSport,   "SPORT",   "SHARP THROTTLE" },
        { VehicleDriveProfile::Track,   HmiTouchCommand::SelectDriveTrack,   "TRACK",   "MAX AERO + RACE" },
        { VehicleDriveProfile::Drift,   HmiTouchCommand::SelectDriveDrift,   "DRIFT",   "REAR BIAS SLIP" },
    };
    for (int Idx = 0; Idx < 4; ++Idx)
    {
        ModularGaugeComponents::AppendInteractiveTouchTile(
            OutBuffer, HitRegions_, Typeface, Modes[Idx].Cmd,
            OriginX + 136.0f + static_cast<float>(Idx) * 262.0f, OriginY + 46.0f,
            246.0f, 78.0f, Modes[Idx].Name, Modes[Idx].Detail,
            Configuration.DriveProfile == Modes[Idx].Mode,
            Configuration.HoveredCommand == Modes[Idx].Cmd,
            QueryProfileAccent(Modes[Idx].Mode));
    }

    // Left Pod: Live 4-Corner Chassis Thermal, Load & Assist Toggles
    PanelBoxParameters ChassisPanel {};
    ChassisPanel.CenterX           = OriginX + 260.0f;
    ChassisPanel.CenterY           = OriginY + 336.0f;
    ChassisPanel.WidthPx           = 496.0f;
    ChassisPanel.HeightPx          = 464.0f;
    ChassisPanel.CornerRadiusPx    = 20.0f;
    ChassisPanel.BorderThicknessPx = 1.2f;
    ChassisPanel.PrimaryColor      = { 0.072f, 0.084f, 0.106f, 0.96f };
    ChassisPanel.SecondaryColor    = { 0.18f, 0.22f, 0.28f, 0.85f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, ChassisPanel);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "PACEJKA MF6.1 TYRE & CHASSIS TELEMETRY", OriginX + 260.0f, OriginY + 132.0f, 14.0f,
        Accent, TextHorizontalAlign::Center, 1.2f);

    const float CarCx = OriginX + 260.0f;
    const float CarCy = OriginY + 294.0f;
    ModularGaugeComponents::AppendChassisThermalZone(
        OutBuffer, CarCx, CarCy, 120.0f, 236.0f,
        { 0.11f, 0.13f, 0.17f, 0.96f }, Accent);

    static constexpr const char* CornerNames[4] { "FL", "FR", "RL", "RR" };
    static constexpr float       Dx[4]          { -70.0f, 70.0f, -70.0f, 70.0f };
    static constexpr float       Dy[4]          { -68.0f, -68.0f, 72.0f, 72.0f };
    for (std::size_t Idx = 0u; Idx < 4u; ++Idx)
    {
        const auto& C = Reading.Corners[Idx];
        PanelBoxParameters Pad {};
        Pad.CenterX        = CarCx + Dx[Idx];
        Pad.CenterY        = CarCy + Dy[Idx];
        Pad.WidthPx        = 28.0f;
        Pad.HeightPx       = 50.0f;
        Pad.CornerRadiusPx = 7.0f;
        Pad.HaloRadiusPx   = (C.CombinedSlipRatio > 0.18f) ? 8.0f : 2.0f;
        Pad.PrimaryColor   = ModularGaugeComponents::EvaluateThermalGradientColor(C.TreadTemperatureCelsius);
        Pad.SecondaryColor = Pad.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Pad);

        const float TextX = CarCx + ((Idx & 1u) != 0u ? 104.0f : -104.0f);
        const auto  Align = ((Idx & 1u) != 0u) ? TextHorizontalAlign::Left : TextHorizontalAlign::Right;
        char LineA[32] {};
        std::snprintf(LineA, sizeof(LineA), "%s %2.0fC  %0.2fB", CornerNames[Idx], C.TreadTemperatureCelsius, C.PressureBar);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, LineA, TextX, Pad.CenterY - 10.0f, 12.5f,
            { 0.92f, 0.96f, 1.0f, 0.95f }, Align, 0.8f);

        char LineB[32] {};
        std::snprintf(LineB, sizeof(LineB), "%4.0fN SLIP %2.0f%%", C.VerticalLoadNewtons, C.CombinedSlipRatio * 100.0f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, LineB, TextX, Pad.CenterY + 10.0f, 11.0f,
            { 0.58f, 0.68f, 0.80f, 0.9f }, Align, 0.7f);
    }

    // Chassis Assist Toggles along bottom of Left Pod
    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::ToggleStabilityEsc,
        OriginX + 108.0f, OriginY + 516.0f, 148.0f, 56.0f, "ESC", Configuration.StabilityEscEnabled ? "ENGAGED" : "OFF",
        Configuration.StabilityEscEnabled, Configuration.HoveredCommand == HmiTouchCommand::ToggleStabilityEsc, Accent);
    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::ToggleTractionTcs,
        OriginX + 260.0f, OriginY + 516.0f, 148.0f, 56.0f, "TCS", Configuration.TractionTcsEnabled ? "SPORT" : "DRIFT",
        Configuration.TractionTcsEnabled, Configuration.HoveredCommand == HmiTouchCommand::ToggleTractionTcs, Accent);
    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::ToggleAeroWing,
        OriginX + 412.0f, OriginY + 516.0f, 148.0f, 56.0f, "ACTIVE AERO", Configuration.ActiveAeroEnabled ? "DEPLOYED" : "STOWED",
        Configuration.ActiveAeroEnabled, Configuration.HoveredCommand == HmiTouchCommand::ToggleAeroWing, Accent);

    // Right Pod: Analytical GPU Bezier Powertrain Dyno Curve + Live Operating Point
    PanelBoxParameters DynoPanel = ChassisPanel;
    DynoPanel.CenterX = OriginX + 794.0f;
    DynoPanel.WidthPx = 536.0f;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, DynoPanel);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "POWERTRAIN DYNO CURVE | LIVE OPERATING POINT", OriginX + 794.0f, OriginY + 132.0f, 14.0f,
        Accent, TextHorizontalAlign::Center, 1.2f);

    const float PlotLeft   = OriginX + 566.0f;
    const float PlotRight  = OriginX + 1022.0f;
    const float PlotBottom = OriginY + 420.0f;
    const float PlotTop    = OriginY + 180.0f;

    // Torque curve (two smooth quadratic Bezier spans)
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer,
        PlotLeft, PlotBottom - 70.0f,
        PlotLeft + 140.0f, PlotTop + 18.0f,
        PlotLeft + 260.0f, PlotTop + 28.0f,
        3.2f, { 0.22f, 0.82f, 1.0f, 0.95f }, Accent);
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer,
        PlotLeft + 260.0f, PlotTop + 28.0f,
        PlotLeft + 370.0f, PlotTop + 38.0f,
        PlotRight, PlotBottom - 92.0f,
        3.2f, Accent, { 1.0f, 0.36f, 0.28f, 0.95f });

    // Power curve (rising to redline peak)
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer,
        PlotLeft, PlotBottom - 20.0f,
        PlotLeft + 250.0f, PlotBottom - 110.0f,
        PlotRight, PlotTop + 16.0f,
        2.6f, { 0.98f, 0.72f, 0.20f, 0.75f }, { 1.0f, 0.30f, 0.30f, 1.0f });

    // Live RPM cursor along dyno plot
    const float RpmNorm = std::clamp(Reading.EngineRpm / std::max(1000.0f, Reading.MaximumRpm), 0.0f, 1.0f);
    const float LiveX   = PlotLeft + (PlotRight - PlotLeft) * RpmNorm;
    PanelBoxParameters CursorLine {};
    CursorLine.CenterX        = LiveX;
    CursorLine.CenterY        = 0.5f * (PlotTop + PlotBottom);
    CursorLine.WidthPx        = 2.5f;
    CursorLine.HeightPx       = PlotBottom - PlotTop;
    CursorLine.CornerRadiusPx = 1.2f;
    CursorLine.HaloRadiusPx   = 5.0f;
    CursorLine.PrimaryColor   = Accent;
    CursorLine.SecondaryColor = Accent;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, CursorLine);

    const float OneMinusR = 1.0f - RpmNorm;
    const float LivePowerY =
        OneMinusR * OneMinusR * (PlotBottom - 20.0f) +
        2.0f * OneMinusR * RpmNorm * (PlotBottom - 110.0f) +
        RpmNorm * RpmNorm * (PlotTop + 16.0f);
    PanelBoxParameters PowerDot {};
    PowerDot.CenterX           = LiveX;
    PowerDot.CenterY           = LivePowerY;
    PowerDot.WidthPx           = 13.0f;
    PowerDot.HeightPx          = 13.0f;
    PowerDot.CornerRadiusPx    = 6.5f;
    PowerDot.BorderThicknessPx = 2.0f;
    PowerDot.HaloRadiusPx      = 9.0f;
    PowerDot.PrimaryColor      = { 1.0f, 0.42f, 0.28f, 1.0f };
    PowerDot.SecondaryColor    = { 1.0f, 1.0f, 1.0f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, PowerDot);

    char DynoReadout[80] {};
    std::snprintf(
        DynoReadout, sizeof(DynoReadout),
        "%4.0f RPM   |   %3.0f NM TORQUE   |   %3.0f KW POWER   |   %+0.2f BAR",
        Reading.EngineRpm, Reading.EngineTorqueNm, Reading.EnginePowerKw, Reading.TurboBoostBar);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, DynoReadout, OriginX + 794.0f, OriginY + 472.0f, 13.5f,
        { 0.90f, 0.95f, 1.0f, 0.96f }, TextHorizontalAlign::Center, 1.0f);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "DAMPER STIFFNESS", OriginX + 640.0f, OriginY + 524.0f, 12.0f,
        { 0.62f, 0.72f, 0.84f, 0.9f }, TextHorizontalAlign::Left, 1.0f);
    ModularGaugeComponents::AppendSegmentedMeter(
        OutBuffer, OriginX + 895.0f, OriginY + 524.0f, 240.0f, 14.0f, 14u,
        Configuration.SuspensionStiffness01, 2.5f, 3.0f, false,
        { 0.22f, 0.80f, 0.98f, 1.0f }, Accent);
}

void CenterConsoleHmiEncoder::EncodeCabinClimatePage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration,
    float                              OriginX,
    float                              OriginY)
{
    PanelBoxParameters CabinBox {};
    CabinBox.CenterX           = OriginX + 530.0f;
    CabinBox.CenterY           = OriginY + 286.0f;
    CabinBox.WidthPx           = 1056.0f;
    CabinBox.HeightPx          = 568.0f;
    CabinBox.CornerRadiusPx    = 20.0f;
    CabinBox.BorderThicknessPx = 1.2f;
    CabinBox.PrimaryColor      = { 0.068f, 0.082f, 0.104f, 0.98f };
    CabinBox.SecondaryColor    = { 0.18f, 0.22f, 0.28f, 0.85f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, CabinBox);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "DUAL-ZONE CABIN CLIMATE & LAMINAR AIR STREAMLINES",
        OriginX + 530.0f, OriginY + 42.0f, 16.0f,
        { 0.86f, 0.93f, 1.0f, 0.96f }, TextHorizontalAlign::Center, 1.4f);

    // Cabin Top-Down Silhouette in center
    const float Cx = OriginX + 530.0f;
    const float Cy = OriginY + 306.0f;
    ModularGaugeComponents::AppendChassisThermalZone(
        OutBuffer, Cx, Cy, 230.0f, 410.0f,
        { 0.10f, 0.12f, 0.16f, 0.96f }, { 0.30f, 0.44f, 0.58f, 0.90f });

    // Animated GPU Bezier Air-Streams colored by Driver/Passenger target temperature
    auto TempToStreamColor = [](float TempC) -> RgbaColor
    {
        const float WarmT = std::clamp((TempC - 17.0f) / 10.0f, 0.0f, 1.0f);
        return {
            0.20f + 0.80f * WarmT,
            0.88f - 0.36f * WarmT,
            1.00f - 0.72f * WarmT,
            0.92f,
        };
    };

    const RgbaColor LeftCol  = TempToStreamColor(Configuration.DriverTempCelsius);
    const RgbaColor RightCol = TempToStreamColor(Configuration.PassengerTempCelsius);
    const float     Wave     = std::sin(static_cast<float>(Reading.ElapsedSeconds) * 3.4f) * 18.0f;

    if (Configuration.CabinFanLevel > 0u)
    {
        for (int Lane = 0; Lane < 3; ++Lane)
        {
            const float Offset = (static_cast<float>(Lane) - 1.0f) * 26.0f;
            ModularGaugeComponents::AppendQuadraticBezier(
                OutBuffer,
                Cx - 48.0f + Offset * 0.4f, Cy - 115.0f,
                Cx - 58.0f + Offset + Wave, Cy + 10.0f,
                Cx - 44.0f + Offset * 0.8f, Cy + 135.0f,
                3.2f, LeftCol, { LeftCol.Red, LeftCol.Green, LeftCol.Blue, 0.18f });

            ModularGaugeComponents::AppendQuadraticBezier(
                OutBuffer,
                Cx + 48.0f + Offset * 0.4f, Cy - 115.0f,
                Cx + 58.0f + Offset - Wave, Cy + 10.0f,
                Cx + 44.0f + Offset * 0.8f, Cy + 135.0f,
                3.2f, RightCol, { RightCol.Red, RightCol.Green, RightCol.Blue, 0.18f });
        }
    }

    // Left & Right Zone Large Temperature Readout Pods
    char LeftTempBig[16] {};
    std::snprintf(LeftTempBig, sizeof(LeftTempBig), "%0.1fC", Configuration.DriverTempCelsius);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "DRIVER ZONE", OriginX + 190.0f, OriginY + 190.0f, 14.0f,
        LeftCol, TextHorizontalAlign::Center, 1.4f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, LeftTempBig, OriginX + 190.0f, OriginY + 252.0f, 52.0f,
        { 0.98f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 0.8f, 0.02f, 0.30f, LeftCol);

    char RightTempBig[16] {};
    std::snprintf(RightTempBig, sizeof(RightTempBig), "%0.1fC", Configuration.PassengerTempCelsius);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "PASSENGER ZONE", OriginX + 870.0f, OriginY + 190.0f, 14.0f,
        RightCol, TextHorizontalAlign::Center, 1.4f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, RightTempBig, OriginX + 870.0f, OriginY + 252.0f, 52.0f,
        { 0.98f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 0.8f, 0.02f, 0.30f, RightCol);
}

void CenterConsoleHmiEncoder::EncodeCameraTelemetryPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration,
    float                              OriginX,
    float                              OriginY)
{
    const RgbaColor Accent = QueryProfileAccent(Configuration.DriveProfile);

    // Left: Zero-Readback GPU Auxiliary Camera Viewport + Dynamic Ackermann Trajectory Guidelines
    const float CamCx = OriginX + 310.0f;
    const float CamCy = OriginY + 258.0f;
    const float CamW  = 576.0f;
    const float CamH  = 360.0f;

    ModularGaugeComponents::AppendAuxiliaryCameraRegion(
        OutBuffer, CamCx, CamCy, CamW, CamH, 18.0f, 0.45f);

    // Dynamic steering-bent Ackermann guidelines overlaid directly in the same instanced pass
    const float SteerBend = Reading.SteeringNormalized * 115.0f;
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer,
        CamCx - 170.0f, CamCy + 158.0f,
        CamCx - 125.0f + SteerBend * 0.45f, CamCy + 42.0f,
        CamCx - 76.0f + SteerBend, CamCy - 46.0f,
        3.2f, { 0.24f, 0.96f, 0.68f, 0.92f }, { 1.0f, 0.78f, 0.20f, 0.92f });
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer,
        CamCx + 170.0f, CamCy + 158.0f,
        CamCx + 125.0f + SteerBend * 0.45f, CamCy + 42.0f,
        CamCx + 76.0f + SteerBend, CamCy - 46.0f,
        3.2f, { 0.24f, 0.96f, 0.68f, 0.92f }, { 1.0f, 0.78f, 0.20f, 0.92f });

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, QueryCameraSourceLabel(Configuration.CameraSource),
        CamCx - 262.0f, CamCy - 152.0f, 14.0f, Accent, TextHorizontalAlign::Left, 1.3f);

    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::CycleCameraSource,
        CamCx, OriginY + 496.0f, 320.0f, 56.0f, "SWITCH CAMERA FEED", QueryCameraSourceLabel(Configuration.CameraSource),
        true, Configuration.HoveredCommand == HmiTouchCommand::CycleCameraSource, Accent);

    // Right: 4-Channel Real-Time GPU Oscilloscope Strips (RPM, Speed, Boost, Lateral G)
    struct ScopeRow
    {
        const char* Label;
        float       RowUv;
        RgbaColor   Color;
    };
    static constexpr ScopeRow Rows[4] {
        { "ENGINE RPM",   0.125f, { 0.26f, 0.88f, 1.00f, 1.0f } },
        { "SPEED KM/H",   0.375f, { 0.30f, 0.96f, 0.68f, 1.0f } },
        { "TURBO BOOST",  0.625f, { 1.00f, 0.72f, 0.22f, 1.0f } },
        { "LATERAL G",    0.875f, { 0.98f, 0.38f, 0.50f, 1.0f } },
    };

    const float ScopeX = OriginX + 834.0f;
    for (int Idx = 0; Idx < 4; ++Idx)
    {
        const float Sy = OriginY + 86.0f + static_cast<float>(Idx) * 134.0f;
        PanelBoxParameters Bg {};
        Bg.CenterX           = ScopeX;
        Bg.CenterY           = Sy;
        Bg.WidthPx           = 416.0f;
        Bg.HeightPx          = 114.0f;
        Bg.CornerRadiusPx    = 14.0f;
        Bg.BorderThicknessPx = 1.0f;
        Bg.PrimaryColor      = { 0.068f, 0.080f, 0.102f, 0.96f };
        Bg.SecondaryColor    = { 0.18f, 0.22f, 0.28f, 0.80f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Bg);

        ModularGaugeComponents::AppendOscilloscopeStrip(
            OutBuffer, ScopeX, Sy + 10.0f, 396.0f, 78.0f, Rows[Idx].RowUv, 1.8f, 0.28f, 10.0f,
            Rows[Idx].Color, Rows[Idx].Color);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Rows[Idx].Label, ScopeX - 192.0f, Sy - 38.0f, 12.0f,
            Rows[Idx].Color, TextHorizontalAlign::Left, 1.1f);
    }
}

void CenterConsoleHmiEncoder::EncodeMediaAcousticsPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration,
    float                              OriginX,
    float                              OriginY)
{
    const RgbaColor Accent = QueryProfileAccent(Configuration.DriveProfile);

    static constexpr const char* TrackTitles[3] {
        "HORIZON TELEMETRY  -  SYNTHESIS STAGE",
        "APEX VELOCITY  -  MIDNIGHT RUN",
        "SOLAR TRANSIT  -  ORBITAL SUITE",
    };

    PanelBoxParameters MediaPod {};
    MediaPod.CenterX           = OriginX + 340.0f;
    MediaPod.CenterY           = OriginY + 286.0f;
    MediaPod.WidthPx           = 636.0f;
    MediaPod.HeightPx          = 520.0f;
    MediaPod.CornerRadiusPx    = 20.0f;
    MediaPod.BorderThicknessPx = 1.2f;
    MediaPod.PrimaryColor      = { 0.072f, 0.084f, 0.106f, 0.96f };
    MediaPod.SecondaryColor    = { 0.18f, 0.22f, 0.28f, 0.85f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, MediaPod);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "LOSSLESS CABIN AUDIO STREAM", OriginX + 340.0f, OriginY + 76.0f, 13.0f,
        Accent, TextHorizontalAlign::Center, 1.4f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, TrackTitles[Configuration.MediaTrackIndex % 3u],
        OriginX + 340.0f, OriginY + 118.0f, 17.5f,
        { 0.96f, 0.99f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 1.0f);

    // 20-Band Dynamic GPU Spectrum Analyzer
    const float TimeS = static_cast<float>(Reading.ElapsedSeconds);
    for (int Band = 0; Band < 20; ++Band)
    {
        const float Phase = TimeS * 5.2f + static_cast<float>(Band) * 0.55f;
        const float Level = Configuration.MediaPlaying
            ? (0.22f + 0.68f * std::fabs(std::sin(Phase) * std::cos(Phase * 0.43f + static_cast<float>(Band))))
            : 0.08f;
        const float Bx = OriginX + 82.0f + static_cast<float>(Band) * 27.0f;
        ModularGaugeComponents::AppendSegmentedMeter(
            OutBuffer, Bx, OriginY + 284.0f, 18.0f, 196.0f, 14u, Level, 3.0f, 2.5f, true,
            { 0.20f, 0.82f, 1.0f, 1.0f }, Accent);
    }

    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::ToggleMediaPlayback,
        OriginX + 236.0f, OriginY + 468.0f, 184.0f, 58.0f,
        Configuration.MediaPlaying ? "PAUSE" : "PLAY", "TRANSPORT",
        Configuration.MediaPlaying, Configuration.HoveredCommand == HmiTouchCommand::ToggleMediaPlayback, Accent);

    ModularGaugeComponents::AppendInteractiveTouchTile(
        OutBuffer, HitRegions_, Typeface, HmiTouchCommand::NextMediaTrack,
        OriginX + 444.0f, OriginY + 468.0f, 184.0f, 58.0f,
        "NEXT TRACK", "SKIP >>",
        false, Configuration.HoveredCommand == HmiTouchCommand::NextMediaTrack, Accent);

    // Right Pod: 3D Cabin Soundstage Focus Balance Reticle
    PanelBoxParameters StagePod = MediaPod;
    StagePod.CenterX = OriginX + 868.0f;
    StagePod.WidthPx = 368.0f;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, StagePod);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "CABIN SOUNDSTAGE FOCUS", OriginX + 868.0f, OriginY + 76.0f, 14.0f,
        Accent, TextHorizontalAlign::Center, 1.2f);
    ModularGaugeComponents::AppendChassisThermalZone(
        OutBuffer, OriginX + 868.0f, OriginY + 300.0f, 156.0f, 300.0f,
        { 0.11f, 0.13f, 0.17f, 0.96f }, { 0.28f, 0.42f, 0.56f, 0.85f });
    ModularGaugeComponents::AppendCollimatedReticle(
        OutBuffer, OriginX + 868.0f, OriginY + 300.0f, 92.0f, 1.3f,
        Configuration.SoundstageBalanceX * 56.0f,
        Configuration.SoundstageFadeY * 72.0f,
        8.0f, { 0.26f, 0.50f, 0.68f, 0.70f }, Accent);
}

HmiTouchCommand CenterConsoleHmiEncoder::ResolveTouchCommand(float NormalizedU, float NormalizedV) const noexcept
{
    const float Px = NormalizedU * static_cast<float>(LastWidthPx_);
    const float Py = NormalizedV * static_cast<float>(LastHeightPx_);
    for (auto It = HitRegions_.rbegin(); It != HitRegions_.rend(); ++It)
    {
        if (Px >= It->MinX && Px <= It->MaxX && Py >= It->MinY && Py <= It->MaxY)
        {
            return It->Command;
        }
    }
    return HmiTouchCommand::None;
}

void CenterConsoleHmiEncoder::ApplyTouchCommand(
    HmiTouchCommand              Command,
    HmiInteractiveConfiguration& InOutConfiguration) noexcept
{
    switch (Command)
    {
        case HmiTouchCommand::SelectPageNavigation:
            InOutConfiguration.ActivePage = HmiPageCategory::RouteNavigation;
            break;
        case HmiTouchCommand::SelectPageDynamics:
            InOutConfiguration.ActivePage = HmiPageCategory::VehicleDynamics;
            break;
        case HmiTouchCommand::SelectPageClimate:
            InOutConfiguration.ActivePage = HmiPageCategory::CabinClimate;
            break;
        case HmiTouchCommand::SelectPageCamera:
            InOutConfiguration.ActivePage = HmiPageCategory::CameraTelemetry;
            break;
        case HmiTouchCommand::SelectPageMedia:
            InOutConfiguration.ActivePage = HmiPageCategory::MediaAcoustics;
            break;
        case HmiTouchCommand::SelectDriveComfort:
            InOutConfiguration.DriveProfile          = VehicleDriveProfile::Comfort;
            InOutConfiguration.SuspensionStiffness01 = 0.30f;
            break;
        case HmiTouchCommand::SelectDriveSport:
            InOutConfiguration.DriveProfile          = VehicleDriveProfile::Sport;
            InOutConfiguration.SuspensionStiffness01 = 0.68f;
            break;
        case HmiTouchCommand::SelectDriveTrack:
            InOutConfiguration.DriveProfile          = VehicleDriveProfile::Track;
            InOutConfiguration.SuspensionStiffness01 = 0.92f;
            break;
        case HmiTouchCommand::SelectDriveDrift:
            InOutConfiguration.DriveProfile          = VehicleDriveProfile::Drift;
            InOutConfiguration.TractionTcsEnabled    = false;
            InOutConfiguration.SuspensionStiffness01 = 0.78f;
            break;
        case HmiTouchCommand::ToggleStabilityEsc:
            InOutConfiguration.StabilityEscEnabled = !InOutConfiguration.StabilityEscEnabled;
            break;
        case HmiTouchCommand::ToggleTractionTcs:
            InOutConfiguration.TractionTcsEnabled = !InOutConfiguration.TractionTcsEnabled;
            break;
        case HmiTouchCommand::ToggleAeroWing:
            InOutConfiguration.ActiveAeroEnabled = !InOutConfiguration.ActiveAeroEnabled;
            break;
        case HmiTouchCommand::CycleClusterTheme:
            InOutConfiguration.ClusterTheme = static_cast<ClusterDesignTheme>(
                (static_cast<uint8_t>(InOutConfiguration.ClusterTheme) + 1u) %
                static_cast<uint8_t>(ClusterDesignTheme::Count));
            break;
        case HmiTouchCommand::DriverTempUp:
            InOutConfiguration.DriverTempCelsius = std::min(28.0f, InOutConfiguration.DriverTempCelsius + 0.5f);
            break;
        case HmiTouchCommand::DriverTempDown:
            InOutConfiguration.DriverTempCelsius = std::max(16.0f, InOutConfiguration.DriverTempCelsius - 0.5f);
            break;
        case HmiTouchCommand::PassengerTempUp:
            InOutConfiguration.PassengerTempCelsius = std::min(28.0f, InOutConfiguration.PassengerTempCelsius + 0.5f);
            break;
        case HmiTouchCommand::PassengerTempDown:
            InOutConfiguration.PassengerTempCelsius = std::max(16.0f, InOutConfiguration.PassengerTempCelsius - 0.5f);
            break;
        case HmiTouchCommand::FanSpeedStep:
            InOutConfiguration.CabinFanLevel = (InOutConfiguration.CabinFanLevel + 1u) % 8u;
            break;
        case HmiTouchCommand::ToggleSeatHeatLeft:
            InOutConfiguration.LeftSeatHeatLevel = (InOutConfiguration.LeftSeatHeatLevel + 1u) % 4u;
            break;
        case HmiTouchCommand::ToggleSeatHeatRight:
            InOutConfiguration.RightSeatHeatLevel = (InOutConfiguration.RightSeatHeatLevel + 1u) % 4u;
            break;
        case HmiTouchCommand::ToggleWindshieldHud:
            InOutConfiguration.WindshieldHudEnabled = !InOutConfiguration.WindshieldHudEnabled;
            break;
        case HmiTouchCommand::CycleCameraSource:
            InOutConfiguration.CameraSource = static_cast<CameraViewpointSource>(
                (static_cast<uint8_t>(InOutConfiguration.CameraSource) + 1u) %
                static_cast<uint8_t>(CameraViewpointSource::Count));
            break;
        case HmiTouchCommand::RouteZoomIn:
            InOutConfiguration.NavigationZoomLevel = std::min(2.2f, InOutConfiguration.NavigationZoomLevel + 0.25f);
            break;
        case HmiTouchCommand::RouteZoomOut:
            InOutConfiguration.NavigationZoomLevel = std::max(0.5f, InOutConfiguration.NavigationZoomLevel - 0.25f);
            break;
        case HmiTouchCommand::ToggleMediaPlayback:
            InOutConfiguration.MediaPlaying = !InOutConfiguration.MediaPlaying;
            break;
        case HmiTouchCommand::NextMediaTrack:
            InOutConfiguration.MediaTrackIndex = (InOutConfiguration.MediaTrackIndex + 1u) % 3u;
            break;
        case HmiTouchCommand::None:
        default:
            break;
    }
    if (Command != HmiTouchCommand::None)
    {
        InOutConfiguration.TouchPulse01 = 1.0f;
    }
}

std::span<const uint8_t> CenterConsoleHmiEncoder::InspectWaveformTexelsRgba8() const noexcept
{
    return WaveformTexelsRgba8_;
}

} // namespace Frontier::Components::Instrumentation
