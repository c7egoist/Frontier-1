/*============================================================================================================================================
                                                   INSTRUMENTCLUSTERENCODER.CPP
============================================================================================================================================*/
// 🧩 Modular implementation of Surface 2: Digital Instrument Cluster (1280×480) across 4 switchable themes using ReusableClusterWidgets

#include "Engine/Components/Instrumentation/InstrumentClusterEncoder.h"

#include "Engine/Components/Instrumentation/ModularGaugeComponents.h"
#include "Engine/Components/Instrumentation/ReusableClusterWidgets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace Frontier::Components::Instrumentation
{

namespace
{

constexpr float PiConst  = 3.14159265359f;
constexpr float DegToRad = PiConst / 180.0f;

} // namespace

void InstrumentClusterEncoder::Initialize() noexcept
{
    SmoothedRpm_           = {};
    SmoothedSpeedKph_      = {};
    SmoothedBoostBar_      = {};
    SmoothedLateralG_      = {};
    SmoothedLongitudinalG_ = {};
    GearScalePulse_        = {};
    PeakRpmTracker_        = {};
    PeakCombinedGTracker_  = {};
    PreviousGear_          = 0;
    BootSequenceActive_    = false;
    BootElapsedSeconds_    = 0.0f;
    ActiveBootPhase_       = ClusterBootPhase::Inactive;
}

void InstrumentClusterEncoder::BeginBootSequence() noexcept
{
    BootSequenceActive_ = true;
    BootElapsedSeconds_ = 0.0f;
    ActiveBootPhase_    = ClusterBootPhase::BlackScreenStartup;
}

void InstrumentClusterEncoder::SkipBootSequence() noexcept
{
    BootSequenceActive_ = false;
    BootElapsedSeconds_ = BootDurationSeconds;
    ActiveBootPhase_    = ClusterBootPhase::Inactive;
}

bool InstrumentClusterEncoder::QueryBootSequenceActive() const noexcept
{
    return BootSequenceActive_;
}

float InstrumentClusterEncoder::QueryBootProgress01() const noexcept
{
    if (!BootSequenceActive_)
    {
        return 1.0f;
    }
    return std::clamp(BootElapsedSeconds_ / BootDurationSeconds, 0.0f, 1.0f);
}

ClusterBootPhase InstrumentClusterEncoder::QueryActiveBootPhase() const noexcept
{
    return ActiveBootPhase_;
}

void InstrumentClusterEncoder::EncodeSurface(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    OutBuffer.ResetEntries();

    const float Dt            = std::clamp(Reading.DeltaSeconds, 1.0f / 240.0f, 0.05f);
    const float SmoothedRpm   = SmoothedRpm_.AdvanceMotion(Reading.EngineRpm, 32.0f, 0.78f, Dt);
    (void)PeakRpmTracker_.AdvancePeak(SmoothedRpm, 1.15f, 1450.0f, Dt);
    const float SmoothedSpeed = SmoothedSpeedKph_.AdvanceMotion(Reading.SpeedKph, 22.0f, 0.90f, Dt);
    (void)SmoothedBoostBar_.AdvanceMotion(Reading.TurboBoostBar, 24.0f, 0.84f, Dt);
    const float SmoothedLatG  = SmoothedLateralG_.AdvanceMotion(Reading.LateralG, 18.0f, 0.82f, Dt);
    const float SmoothedLonG  = SmoothedLongitudinalG_.AdvanceMotion(Reading.LongitudinalG, 18.0f, 0.82f, Dt);
    const float InstantCombG  = std::hypot(SmoothedLatG, SmoothedLonG);
    const float PeakCombinedG = PeakCombinedGTracker_.AdvancePeak(InstantCombG, 2.40f, 0.35f, Dt);

    if (Reading.ActiveGear != PreviousGear_)
    {
        GearScalePulse_.Position = 1.28f;
        GearScalePulse_.Velocity = 0.0f;
        GearScalePulse_.Seeded   = true;
        PreviousGear_            = Reading.ActiveGear;
    }
    (void)GearScalePulse_.AdvanceMotion(1.0f, 26.0f, 0.62f, Dt);

    float                       DisplayRpm        = SmoothedRpm;
    float                       DisplaySpeedKph   = SmoothedSpeed;
    float                       DisplayLatG       = SmoothedLatG;
    float                       DisplayLonG       = SmoothedLonG;
    float                       DisplayPeakG      = PeakCombinedG;
    VehicleInstrumentReading    EffectiveReading       = Reading;
    HmiInteractiveConfiguration EffectiveConfiguration = Configuration;
    ClusterBootCalibrationReading BootReading          {};

    if (BootSequenceActive_)
    {
        BootReading = ReusableClusterWidgets::ComputeBootCalibrationReading(
            BootElapsedSeconds_,
            BootDurationSeconds,
            Configuration.ClusterTheme,
            Reading,
            Configuration,
            SmoothedRpm,
            SmoothedSpeed,
            SmoothedLatG,
            SmoothedLonG,
            PeakCombinedG);

        if (BootReading.BootSequenceActive)
        {
            ActiveBootPhase_ = BootReading.ActivePhase;

            // Stage 1 (0.00..2.35 s): Pure black-screen bespoke OS startup — cluster is NOT loaded yet
            if (!BootReading.RenderClusterSurface)
            {
                ReusableClusterWidgets::AppendThemeStartupScreen(
                    OutBuffer,
                    Typeface,
                    Configuration.ClusterTheme,
                    BootReading.ElapsedBootSeconds);

                BootElapsedSeconds_ += Dt;
                if (BootElapsedSeconds_ >= BootDurationSeconds)
                {
                    BootSequenceActive_ = false;
                    ActiveBootPhase_    = ClusterBootPhase::Inactive;
                }
                return;
            }

            // Stage 2 (2.35..4.00 s): OS startup completed — load actual cluster & calibrate gauges cleanly
            DisplayRpm                          = BootReading.CalibratedRpm;
            DisplaySpeedKph                     = BootReading.CalibratedSpeedKph;
            DisplayLatG                         = BootReading.CalibratedLateralG;
            DisplayLonG                         = BootReading.CalibratedLongitudinalG;
            DisplayPeakG                        = BootReading.CalibratedPeakG;
            EffectiveReading.ActiveGear         = BootReading.CalibratedGear;
            EffectiveReading.CoolantTempCelsius = BootReading.CalibratedCoolantCelsius;
            EffectiveReading.FuelFraction01     = BootReading.CalibratedFuel01;
            EffectiveConfiguration.DriveProfile = BootReading.CalibratedDriveProfile;
        }
        else
        {
            BootSequenceActive_ = false;
            ActiveBootPhase_    = ClusterBootPhase::Inactive;
        }
    }

    const bool RedlineFlash =
        BootReading.CalibrationRedlineAlert ||
        ((DisplayRpm >= Reading.RedlineRpm) &&
         (std::sin(static_cast<float>(Reading.ElapsedSeconds) * 32.0f) > -0.10f));

    switch (Configuration.ClusterTheme)
    {
        case ClusterDesignTheme::SportChronoGForce:
            EncodeSportChronoGForce(OutBuffer, Typeface, EffectiveReading, EffectiveConfiguration, DisplayRpm, DisplaySpeedKph, DisplayLatG, DisplayLonG, DisplayPeakG);
            break;

        case ClusterDesignTheme::ApexHockeyRibbon:
            EncodeApexHockeyRibbon(OutBuffer, Typeface, EffectiveReading, EffectiveConfiguration, DisplayRpm, DisplaySpeedKph, RedlineFlash);
            break;

        case ClusterDesignTheme::LuxuryFiligreeMedallion:
            EncodeLuxuryFiligreeMedallion(OutBuffer, Typeface, EffectiveReading, DisplayRpm, DisplaySpeedKph);
            break;

        case ClusterDesignTheme::CobaltDualDialShowcase:
            EncodeCobaltDualDialShowcase(OutBuffer, Typeface, EffectiveReading, DisplayRpm, DisplaySpeedKph);
            break;

        case ClusterDesignTheme::GrandTourerQuadWing:
            EncodeGrandTourerQuadWing(OutBuffer, Typeface, EffectiveReading, DisplayRpm, DisplaySpeedKph);
            break;

        default:
            EncodeSportChronoGForce(OutBuffer, Typeface, EffectiveReading, EffectiveConfiguration, DisplayRpm, DisplaySpeedKph, DisplayLatG, DisplayLonG, DisplayPeakG);
            break;
    }

    if (BootSequenceActive_ && BootReading.BootSequenceActive)
    {
        ReusableClusterWidgets::AppendClusterEmergenceVeil(
            OutBuffer,
            Configuration.ClusterTheme,
            BootReading.ClusterReveal01);

        BootElapsedSeconds_ += Dt;
        if (BootElapsedSeconds_ >= BootDurationSeconds)
        {
            BootSequenceActive_ = false;
            ActiveBootPhase_    = ClusterBootPhase::Inactive;
        }
    }
}

void InstrumentClusterEncoder::EncodeSportChronoGForce(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration,
    float                              SmoothedRpm,
    float                              SmoothedSpeedKph,
    float                              SmoothedLateralG,
    float                              SmoothedLongitudinalG,
    float                              PeakCombinedG)
{
    const float WidthF  = static_cast<float>(OutBuffer.QueryWidthPx());
    const float HeightF = static_cast<float>(OutBuffer.QueryHeightPx());

    PanelBoxParameters Backdrop {};
    Backdrop.CenterX        = 0.5f * WidthF;
    Backdrop.CenterY        = 0.5f * HeightF;
    Backdrop.WidthPx        = WidthF;
    Backdrop.HeightPx       = HeightF;
    Backdrop.CornerRadiusPx = 18.0f;
    Backdrop.Gradient       = BoxGradientDirection::VerticalLinear;
    Backdrop.PrimaryColor   = { 0.068f, 0.078f, 0.096f, 1.0f };
    Backdrop.SecondaryColor = { 0.044f, 0.050f, 0.064f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Backdrop);

    const float DialCx = 376.0f;
    const float DialCy = 248.0f;
    const RgbaColor SportCoral { 0.95f, 0.31f, 0.21f, 1.0f };

    ConcentricSportDialDescriptor SportDial {};
    SportDial.CenterX          = DialCx;
    SportDial.CenterY          = DialCy;
    SportDial.SmoothedRpm      = SmoothedRpm;
    SportDial.MaximumRpm       = Reading.MaximumRpm;
    SportDial.SmoothedSpeedKph = SmoothedSpeedKph;
    SportDial.ActiveGear       = Reading.ActiveGear;
    SportDial.DriveProfile     = Configuration.DriveProfile;
    SportDial.AccentTint       = SportCoral;
    ReusableClusterWidgets::AppendConcentricSportDial(OutBuffer, Typeface, SportDial);

    const RgbaColor FlankTrackColor { 0.35f, 0.41f, 0.48f, 0.88f };
    const RgbaColor FlankFillColor  { 0.97f, 0.98f, 1.00f, 0.98f };
    const RgbaColor FlankLabelTint  { 0.42f, 0.49f, 0.56f, 0.92f };
    const RgbaColor FlankIconTint   { 0.44f, 0.52f, 0.60f, 0.95f };
    const float     FlankArcR       = 286.0f;

    // Mirrored Left Coolant Temperature Flank Gauge (concave '(' wrapping left side of Sport Dial)
    const float CoolantTopRad  = (180.0f + 21.5f) * DegToRad;
    const float CoolantBotRad  = (180.0f - 21.5f) * DegToRad;
    const float ClampedCoolant = std::clamp((Reading.CoolantTempCelsius - 40.0f) / 80.0f, 0.0f, 1.0f);

    CurvedFlankGaugeDescriptor LeftCoolantBar {};
    LeftCoolantBar.ArcCenterX        = DialCx;
    LeftCoolantBar.ArcCenterY        = DialCy;
    LeftCoolantBar.ArcRadiusPx       = FlankArcR;
    LeftCoolantBar.TopAngleRad       = CoolantTopRad;
    LeftCoolantBar.BottomAngleRad    = CoolantBotRad;
    LeftCoolantBar.TickLeftOffsetPx  = -8.0f;
    LeftCoolantBar.TickRightOffsetPx =  2.0f;
    LeftCoolantBar.FillHalfWidthPx   =  2.8f;
    LeftCoolantBar.FillGlareRadiusPx =  3.5f;
    LeftCoolantBar.NormalizedFill01  = ClampedCoolant;
    LeftCoolantBar.SuppressNearZero  = true;
    LeftCoolantBar.TrackTint         = FlankTrackColor;
    LeftCoolantBar.ActiveFillTint    = (Reading.CoolantTempCelsius >= 108.0f) ? SportCoral : FlankFillColor;
    ReusableClusterWidgets::AppendCurvedFlankGauge(OutBuffer, LeftCoolantBar);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "H",
        DialCx + std::cos(CoolantTopRad) * FlankArcR - 18.0f, DialCy + std::sin(CoolantTopRad) * FlankArcR + 2.0f,
        16.5f, FlankLabelTint, TextHorizontalAlign::Right, 0.0f, 0.0f, 0.0f, {}, 0.76f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "C",
        DialCx + std::cos(CoolantBotRad) * FlankArcR - 18.0f, DialCy + std::sin(CoolantBotRad) * FlankArcR - 2.0f,
        16.5f, FlankLabelTint, TextHorizontalAlign::Right, 0.0f, 0.0f, 0.0f, {}, 0.76f);

    ReusableClusterWidgets::AppendCoolantThermometerIcon(
        OutBuffer, DialCx - FlankArcR - 46.0f, DialCy - 14.0f, 1.24f, FlankIconTint);

    char TempReadoutBuf[16] {};
    std::snprintf(TempReadoutBuf, sizeof(TempReadoutBuf), "%d^C", static_cast<int>(std::lround(Reading.CoolantTempCelsius)));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, TempReadoutBuf,
        DialCx - FlankArcR - 46.0f, DialCy + 18.0f, 14.5f, FlankLabelTint,
        TextHorizontalAlign::Center, 0.4f, 0.0f, 0.0f, {}, 0.80f);

    // Mirrored Right Fuel Reserve Flank Gauge (concave ')' wrapping right side of Sport Dial)
    const float FuelTopRad  = -21.5f * DegToRad;
    const float FuelBotRad  =  21.5f * DegToRad;
    const float ClampedFuel = std::clamp(Reading.FuelFraction01, 0.0f, 1.0f);

    CurvedFlankGaugeDescriptor RightFuelBar {};
    RightFuelBar.ArcCenterX        = DialCx;
    RightFuelBar.ArcCenterY        = DialCy;
    RightFuelBar.ArcRadiusPx       = FlankArcR;
    RightFuelBar.TopAngleRad       = FuelTopRad;
    RightFuelBar.BottomAngleRad    = FuelBotRad;
    RightFuelBar.TickLeftOffsetPx  = -2.0f;
    RightFuelBar.TickRightOffsetPx =  8.0f;
    RightFuelBar.FillHalfWidthPx   =  2.8f;
    RightFuelBar.FillGlareRadiusPx =  3.5f;
    RightFuelBar.NormalizedFill01  = ClampedFuel;
    RightFuelBar.SuppressNearZero  = true;
    RightFuelBar.TrackTint         = FlankTrackColor;
    RightFuelBar.ActiveFillTint    = (ClampedFuel <= 0.15f) ? SportCoral : FlankFillColor;
    ReusableClusterWidgets::AppendCurvedFlankGauge(OutBuffer, RightFuelBar);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "F",
        DialCx + std::cos(FuelTopRad) * FlankArcR + 18.0f, DialCy + std::sin(FuelTopRad) * FlankArcR + 2.0f,
        16.5f, FlankLabelTint, TextHorizontalAlign::Left, 0.0f, 0.0f, 0.0f, {}, 0.76f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "E",
        DialCx + std::cos(FuelBotRad) * FlankArcR + 18.0f, DialCy + std::sin(FuelBotRad) * FlankArcR - 2.0f,
        16.5f, FlankLabelTint, TextHorizontalAlign::Left, 0.0f, 0.0f, 0.0f, {}, 0.76f);

    ReusableClusterWidgets::AppendFuelDispenserIcon(
        OutBuffer, DialCx + FlankArcR + 46.0f, DialCy - 14.0f, 1.32f,
        FlankIconTint, { 0.06f, 0.07f, 0.09f, 1.0f }, false);

    char FuelPctBuf[16] {};
    std::snprintf(FuelPctBuf, sizeof(FuelPctBuf), "%d%%", static_cast<int>(std::lround(ClampedFuel * 100.0f)));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, FuelPctBuf,
        DialCx + FlankArcR + 46.0f, DialCy + 18.0f, 14.5f, FlankLabelTint,
        TextHorizontalAlign::Center, 0.4f, 0.0f, 0.0f, {}, 0.80f);

    LateralLoadTargetDescriptor LoadTarget {};
    LoadTarget.CenterX               = 1004.0f;
    LoadTarget.CenterY               = 248.0f;
    LoadTarget.OuterRadiusPx         = 104.0f;
    LoadTarget.TitleAnchorX          = 816.0f;
    LoadTarget.TitleCenterY          = 114.0f;
    LoadTarget.PeakReadoutCenterY    = 434.0f;
    LoadTarget.SmoothedLateralG      = SmoothedLateralG;
    LoadTarget.SmoothedLongitudinalG = SmoothedLongitudinalG;
    LoadTarget.PeakCombinedG         = PeakCombinedG;
    LoadTarget.AccentTint            = SportCoral;
    ReusableClusterWidgets::AppendLateralLoadTarget(OutBuffer, Typeface, LoadTarget);

    VerticalIndicatorColumnDescriptor PageDots {};
    PageDots.CenterX        = WidthF - 46.0f;
    PageDots.CenterY        = 248.0f;
    PageDots.VerticalStepPx = 26.0f;
    PageDots.TotalCount     = 3u;
    PageDots.ActiveIndex    = 1u;
    ReusableClusterWidgets::AppendVerticalIndicatorColumn(OutBuffer, PageDots);
}

void InstrumentClusterEncoder::EncodeApexHockeyRibbon(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration,
    float                              SmoothedRpm,
    float                              SmoothedSpeedKph,
    bool                               RedlineFlashActive)
{
    const float WidthF  = static_cast<float>(OutBuffer.QueryWidthPx());
    const float HeightF = static_cast<float>(OutBuffer.QueryHeightPx());

    PanelBoxParameters BlackOled {};
    BlackOled.CenterX        = 0.5f * WidthF;
    BlackOled.CenterY        = 0.5f * HeightF;
    BlackOled.WidthPx        = WidthF;
    BlackOled.HeightPx       = HeightF;
    BlackOled.CornerRadiusPx = 14.0f;
    BlackOled.PrimaryColor   = { 0.014f, 0.014f, 0.018f, 1.0f };
    BlackOled.SecondaryColor = BlackOled.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, BlackOled);

    PanelBoxParameters FloorGlow {};
    FloorGlow.CenterX          = 638.0f;
    FloorGlow.CenterY          = 456.0f;
    FloorGlow.WidthPx          = 680.0f;
    FloorGlow.HeightPx         = 112.0f;
    FloorGlow.CornerRadiusPx   = 56.0f;
    FloorGlow.DotMatrixPitchPx = 4.8f;
    FloorGlow.Gradient         = BoxGradientDirection::RadialCenter;
    FloorGlow.PrimaryColor     = { 0.26f, 0.11f, 0.03f, 0.42f };
    FloorGlow.SecondaryColor   = { 0.02f, 0.01f, 0.01f, 0.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, FloorGlow);

    const RgbaColor IconSilver   { 0.72f, 0.76f, 0.81f, 0.96f };
    const RgbaColor ReadoutWhite { 0.95f, 0.97f, 0.99f, 1.00f };

    ReusableClusterWidgets::AppendFuelDispenserIcon(
        OutBuffer, 80.0f, 68.0f, 1.04f, IconSilver, { 0.02f, 0.02f, 0.03f, 1.0f }, true);
    const int RangeMiles = std::max(0, static_cast<int>(std::lround(Reading.EstimatedRangeKm * 0.621371f)));
    char RangeNumBuf[16] {};
    std::snprintf(RangeNumBuf, sizeof(RangeNumBuf), "%d", RangeMiles);
    const std::string ChiseledRange = ReusableClusterWidgets::ConvertDigitsToChiseledCodes(RangeNumBuf);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, ChiseledRange, 222.0f, 68.0f, 29.0f,
        ReadoutWhite, TextHorizontalAlign::Right, 2.6f, -0.010f, 0.0f, {}, 1.04f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "mi", 226.0f, 72.0f, 20.0f,
        IconSilver, TextHorizontalAlign::Left, 0.8f, -0.010f, 0.0f, {}, 0.96f);

    SegmentedLevelBarDescriptor FuelLevelBar {};
    FuelLevelBar.OriginX             = 82.0f;
    FuelLevelBar.CenterY             = 95.0f;
    FuelLevelBar.SegmentPitchPx      = 48.0f;
    FuelLevelBar.SegmentWidthPx      = 43.0f;
    FuelLevelBar.SegmentHeightPx     = 5.5f;
    FuelLevelBar.SegmentCount        = 4u;
    FuelLevelBar.NormalizedFill01    = Reading.FuelFraction01;
    FuelLevelBar.EnableLeftUnderline = true;
    FuelLevelBar.LeftUnderlineStartX = 60.5f;
    FuelLevelBar.LeftUnderlineEndX   = 82.5f;
    FuelLevelBar.LeftUnderlineTint   = { 0.80f, 0.16f, 0.16f, 0.96f };
    ReusableClusterWidgets::AppendSegmentedLevelBar(OutBuffer, FuelLevelBar);

    ReusableClusterWidgets::AppendCoolantThermometerIcon(OutBuffer, 78.0f, 128.0f, 1.04f, IconSilver);
    const int CoolantFahrenheit = static_cast<int>(std::lround(Reading.CoolantTempCelsius * 1.8f + 32.0f));
    char TempNumBuf[16] {};
    std::snprintf(TempNumBuf, sizeof(TempNumBuf), "%d^", CoolantFahrenheit);
    const std::string ChiseledTemp = ReusableClusterWidgets::ConvertDigitsToChiseledCodes(TempNumBuf);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, ChiseledTemp, 248.0f, 128.0f, 29.0f,
        ReadoutWhite, TextHorizontalAlign::Right, 2.6f, -0.010f, 0.0f, {}, 1.04f);

    SegmentedLevelBarDescriptor TempLevelBar {};
    TempLevelBar.OriginX              = 82.0f;
    TempLevelBar.CenterY              = 155.0f;
    TempLevelBar.SegmentPitchPx       = 48.0f;
    TempLevelBar.SegmentWidthPx       = 43.0f;
    TempLevelBar.SegmentHeightPx      = 5.5f;
    TempLevelBar.SegmentCount         = 4u;
    TempLevelBar.NormalizedFill01     = (Reading.CoolantTempCelsius - 40.0f) / 80.0f;
    TempLevelBar.EnableLeftUnderline  = true;
    TempLevelBar.LeftUnderlineStartX  = 60.5f;
    TempLevelBar.LeftUnderlineEndX    = 82.5f;
    TempLevelBar.LeftUnderlineTint    = { 0.12f, 0.56f, 0.96f, 0.96f };
    TempLevelBar.EnableRightUnderline = true;
    TempLevelBar.RightUnderlineStartX = 226.5f;
    TempLevelBar.RightUnderlineEndX   = 248.5f;
    TempLevelBar.RightUnderlineTint   = { 0.82f, 0.16f, 0.16f, 0.96f };
    ReusableClusterWidgets::AppendSegmentedLevelBar(OutBuffer, TempLevelBar);

    CurvedRibbonTachometerDescriptor Ribbon {};
    Ribbon.SmoothedRpm        = SmoothedRpm;
    Ribbon.RedlineAlertActive = RedlineFlashActive;
    ReusableClusterWidgets::AppendCurvedRibbonTachometer(OutBuffer, Typeface, Ribbon);

    EllipticalProfileSelectorDescriptor SelectorDrum {};
    SelectorDrum.CenterX      = 348.0f;
    SelectorDrum.CenterY      = 318.0f;
    SelectorDrum.RadiusX      = 20.0f;
    SelectorDrum.RadiusY      = 76.0f;
    SelectorDrum.DriveProfile = Configuration.DriveProfile;
    ReusableClusterWidgets::AppendEllipticalProfileSelector(OutBuffer, Typeface, SelectorDrum);

    OctagonalGearReadoutDescriptor GearReadout {};
    GearReadout.CenterX    = 638.0f;
    GearReadout.CenterY    = 314.0f;
    GearReadout.GuideLineY = 318.0f;
    GearReadout.CaptionY   = 444.0f;
    GearReadout.ActiveGear = Reading.ActiveGear;
    ReusableClusterWidgets::AppendOctagonalGearReadout(OutBuffer, Typeface, GearReadout);

    ReusableClusterWidgets::AppendLinearGearRow(OutBuffer, Typeface, Reading.ActiveGear, 64.0f, 444.0f, 48.0f);

    const int SpeedMph = std::max(0, static_cast<int>(std::lround(SmoothedSpeedKph * 0.621371f)));
    char MphDigits[16] {};
    std::snprintf(MphDigits, sizeof(MphDigits), "%d", SpeedMph);
    const std::string ChiseledMph = ReusableClusterWidgets::ConvertDigitsToChiseledCodes(MphDigits);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, ChiseledMph,
        1224.0f, 308.0f, 92.0f, { 0.85f, 0.87f, 0.91f, 0.98f },
        TextHorizontalAlign::Right, 6.0f, -0.008f, 0.0f, {}, 1.04f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "MPH",
        1224.0f, 390.0f, 25.0f, { 0.34f, 0.36f, 0.40f, 0.92f },
        TextHorizontalAlign::Right, 6.5f, -0.025f, 0.0f, {}, 1.16f);

    const float OdoMiles = Reading.OdometerKm * 0.621371f;
    char OdoNumBuf[24] {};
    std::snprintf(OdoNumBuf, sizeof(OdoNumBuf), "%0.1f", OdoMiles);
    const std::string ChiseledOdo = ReusableClusterWidgets::ConvertDigitsToChiseledCodes(OdoNumBuf);
    const float MiSuffixWidth = ModularGaugeComponents::MeasureCharacterRunWidth(Typeface, "mi", 21.0f, 0.8f, 0.96f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, ChiseledOdo,
        1224.0f - MiSuffixWidth - 4.0f, 444.0f, 28.0f,
        { 0.80f, 0.83f, 0.87f, 0.96f }, TextHorizontalAlign::Right, 2.4f, -0.008f, 0.0f, {}, 1.04f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "mi",
        1224.0f, 447.0f, 21.0f,
        { 0.74f, 0.77f, 0.82f, 0.94f }, TextHorizontalAlign::Right, 0.8f, -0.008f, 0.0f, {}, 0.96f);
}

void InstrumentClusterEncoder::EncodeLuxuryFiligreeMedallion(
    InstrumentPrimitiveBuffer&      OutBuffer,
    const ProceduralTypefaceSheet&  Typeface,
    const VehicleInstrumentReading& Reading,
    float                           SmoothedRpm,
    float                           SmoothedSpeedKph)
{
    const float WidthF  = static_cast<float>(OutBuffer.QueryWidthPx());
    const float HeightF = static_cast<float>(OutBuffer.QueryHeightPx());

    PanelBoxParameters Backdrop {};
    Backdrop.CenterX        = 0.5f * WidthF;
    Backdrop.CenterY        = 0.5f * HeightF;
    Backdrop.WidthPx        = WidthF;
    Backdrop.HeightPx       = HeightF;
    Backdrop.CornerRadiusPx = 18.0f;
    Backdrop.Gradient       = BoxGradientDirection::VerticalLinear;
    Backdrop.PrimaryColor   = { 0.042f, 0.038f, 0.046f, 1.0f };
    Backdrop.SecondaryColor = { 0.014f, 0.013f, 0.016f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Backdrop);

    PanelBoxParameters LeatherSpotlight {};
    LeatherSpotlight.CenterX        = 460.0f;
    LeatherSpotlight.CenterY        = 48.0f;
    LeatherSpotlight.WidthPx        = 580.0f;
    LeatherSpotlight.HeightPx       = 380.0f;
    LeatherSpotlight.CornerRadiusPx = 190.0f;
    LeatherSpotlight.Gradient       = BoxGradientDirection::RadialCenter;
    LeatherSpotlight.PrimaryColor   = { 0.18f, 0.14f, 0.09f, 0.38f };
    LeatherSpotlight.SecondaryColor = { 0.02f, 0.02f, 0.02f, 0.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, LeatherSpotlight);

    HorologicalMedallionDescriptor Medallion {};
    Medallion.CenterX          = 640.0f;
    Medallion.CenterY          = 264.0f;
    Medallion.InnerRadiusPx    = 110.0f;
    Medallion.OuterRadiusPx    = 216.0f;
    Medallion.SmoothedRpm      = SmoothedRpm;
    Medallion.SmoothedSpeedKph = SmoothedSpeedKph;
    Medallion.ActiveGear       = Reading.ActiveGear;
    ReusableClusterWidgets::AppendHorologicalMedallion(OutBuffer, Typeface, Medallion);
}

void InstrumentClusterEncoder::EncodeCobaltDualDialShowcase(
    InstrumentPrimitiveBuffer&      OutBuffer,
    const ProceduralTypefaceSheet&  Typeface,
    const VehicleInstrumentReading& Reading,
    float                           SmoothedRpm,
    float                           SmoothedSpeedKph)
{
    const float WidthF    = static_cast<float>(OutBuffer.QueryWidthPx());
    const float HeightF   = static_cast<float>(OutBuffer.QueryHeightPx());
    const float LeftCx    = 258.0f;
    const float RightCx   = 1022.0f;
    const float DialCy    = 246.0f;
    const float StartRad  = 140.0f * DegToRad;
    const float FullSweep = 260.0f * DegToRad;
    const RgbaColor CyanElectric { 0.16f, 0.88f, 1.00f, 1.0f };
    const RgbaColor CrimsonNeon  { 0.90f, 0.15f, 0.30f, 1.0f };

    PanelBoxParameters OuterCasing {};
    OuterCasing.CenterX        = 0.5f * WidthF;
    OuterCasing.CenterY        = 0.5f * HeightF;
    OuterCasing.WidthPx        = WidthF;
    OuterCasing.HeightPx       = HeightF;
    OuterCasing.CornerRadiusPx = 16.0f;
    OuterCasing.PrimaryColor   = { 0.024f, 0.034f, 0.050f, 1.0f };
    OuterCasing.SecondaryColor = OuterCasing.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, OuterCasing);

    PanelBoxParameters Binnacle {};
    Binnacle.CenterX           = 0.5f * WidthF;
    Binnacle.CenterY           = 0.5f * HeightF;
    Binnacle.WidthPx           = WidthF - 24.0f;
    Binnacle.HeightPx          = HeightF - 20.0f;
    Binnacle.CornerRadiusPx    = 68.0f;
    Binnacle.BorderThicknessPx = 2.0f;
    Binnacle.ChamferCorners    = true;
    Binnacle.Gradient          = BoxGradientDirection::VerticalLinear;
    Binnacle.PrimaryColor      = { 0.042f, 0.068f, 0.102f, 0.98f };
    Binnacle.SecondaryColor    = { 0.11f, 0.17f, 0.25f, 0.90f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Binnacle);

    DirectionalHeaderStripDescriptor HeaderStrip {};
    HeaderStrip.CenterX        = 640.0f;
    HeaderStrip.CenterY        = 28.0f;
    HeaderStrip.LeftTurnLit    = true;
    HeaderStrip.RightTurnLit   = Reading.EscIntervening;
    HeaderStrip.StatusHeadline = "2018.01.31    12:36       16^C";
    ReusableClusterWidgets::AppendDirectionalHeaderStrip(OutBuffer, Typeface, HeaderStrip);

    const float SpeedFrac = std::clamp(SmoothedSpeedKph / 180.0f, 0.0f, 1.0f);
    NeonRadarDialDescriptor LeftDial {};
    LeftDial.CenterX             = LeftCx;
    LeftDial.CenterY             = DialCy;
    LeftDial.NormalizedSweep01   = SpeedFrac;
    LeftDial.EnableRedlineSector = false;
    ReusableClusterWidgets::AppendNeonRadarDial(OutBuffer, LeftDial);

    for (int Idx = 0; Idx <= 9; ++Idx)
    {
        const int   SpeedMark = Idx * 20;
        const float Frac      = static_cast<float>(Idx) / 9.0f;
        const float Ang       = StartRad + FullSweep * Frac;
        const bool  Lit       = (static_cast<float>(SpeedMark) <= SmoothedSpeedKph + 1.5f);
        char MarkBuf[8] {};
        std::snprintf(MarkBuf, sizeof(MarkBuf), "%d", SpeedMark);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, MarkBuf,
            LeftCx + std::cos(Ang) * 126.0f, DialCy + std::sin(Ang) * 126.0f, 15.5f,
            Lit ? RgbaColor{ 0.96f, 0.99f, 1.0f, 1.0f } : RgbaColor{ 0.27f, 0.34f, 0.43f, 0.90f },
            TextHorizontalAlign::Center, 0.4f, Lit ? 0.02f : 0.0f, 0.0f, {}, 0.88f);
    }

    char SpdCenterBuf[16] {};
    std::snprintf(SpdCenterBuf, sizeof(SpdCenterBuf), "%d", std::max(0, static_cast<int>(std::lround(SmoothedSpeedKph))));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, SpdCenterBuf, LeftCx, DialCy - 10.0f, 38.0f,
        { 0.99f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 1.0f, 0.035f, 0.0f, {}, 0.90f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Km/h", LeftCx, DialCy + 23.0f, 14.5f,
        { 0.82f, 0.90f, 0.97f, 0.94f }, TextHorizontalAlign::Center, 0.8f, 0.0f, 0.0f, {}, 0.90f);

    char OdoKmBuf[24] {};
    std::snprintf(OdoKmBuf, sizeof(OdoKmBuf), "%d Km", std::max(0, static_cast<int>(std::lround(Reading.OdometerKm))));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, OdoKmBuf, LeftCx, DialCy + 137.0f, 13.5f,
        CyanElectric, TextHorizontalAlign::Center, 0.6f, 0.01f, 0.0f, {}, 0.88f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, LeftCx - 48.0f, DialCy + 153.0f, LeftCx + 48.0f, DialCy + 153.0f,
        1.6f, { 0.12f, 0.68f, 0.96f, 0.82f }, 0.6f, 4.0f);

    CurvedSegmentArcDescriptor FuelArc {};
    FuelArc.CenterX          = LeftCx;
    FuelArc.CenterY          = DialCy;
    FuelArc.InnerRadiusPx    = 189.0f;
    FuelArc.OuterRadiusPx    = 196.0f;
    FuelArc.OriginAngleDeg   = 126.0f;
    FuelArc.StepAngleDeg     = 8.2f;
    FuelArc.SegmentSweepDeg  = 6.4f;
    FuelArc.SegmentCount     = 4u;
    FuelArc.NormalizedFill01 = Reading.FuelFraction01;
    FuelArc.ActiveTint       = { 0.24f, 0.86f, 0.74f, 0.98f };
    ReusableClusterWidgets::AppendCurvedSegmentArc(OutBuffer, FuelArc);
    ReusableClusterWidgets::AppendFuelDispenserIcon(
        OutBuffer, 198.0f, 438.0f, 0.72f, { 0.22f, 0.78f, 0.92f, 0.95f }, { 0.04f, 0.07f, 0.10f, 1.0f }, false);

    const float RpmThousands = std::clamp(SmoothedRpm / 1000.0f, 0.0f, 9.0f);
    const float RpmFrac      = RpmThousands / 9.0f;
    NeonRadarDialDescriptor RightDial {};
    RightDial.CenterX             = RightCx;
    RightDial.CenterY             = DialCy;
    RightDial.NormalizedSweep01   = RpmFrac;
    RightDial.EnableRedlineSector = true;
    ReusableClusterWidgets::AppendNeonRadarDial(OutBuffer, RightDial);

    for (int Idx = 0; Idx <= 9; ++Idx)
    {
        const float Frac = static_cast<float>(Idx) / 9.0f;
        const float Ang  = StartRad + FullSweep * Frac;
        const bool  Red  = (Idx >= 7);
        const bool  Lit  = (static_cast<float>(Idx) <= RpmThousands + 0.08f);
        const RgbaColor NumCol = Red
            ? CrimsonNeon
            : (Lit ? RgbaColor{ 0.96f, 0.99f, 1.0f, 1.0f } : RgbaColor{ 0.27f, 0.34f, 0.43f, 0.90f });
        char MarkBuf[4] = { static_cast<char>('0' + Idx), '\0' };
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, MarkBuf,
            RightCx + std::cos(Ang) * 126.0f, DialCy + std::sin(Ang) * 126.0f, 16.0f,
            NumCol, TextHorizontalAlign::Center, 0.0f, (Lit || Red) ? 0.02f : 0.0f, 0.0f, {}, 0.90f);
    }

    char RpmCenterBuf[16] {};
    std::snprintf(RpmCenterBuf, sizeof(RpmCenterBuf), "%0.1f", RpmThousands);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, RpmCenterBuf, RightCx, DialCy - 10.0f, 38.0f,
        { 0.99f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 1.0f, 0.035f, 0.0f, {}, 0.90f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "x 1000rmp", RightCx, DialCy + 23.0f, 13.5f,
        { 0.82f, 0.90f, 0.97f, 0.94f }, TextHorizontalAlign::Center, 0.6f, 0.0f, 0.0f, {}, 0.88f);

    ReusableClusterWidgets::AppendCurvedGearArc(OutBuffer, Typeface, RightCx, DialCy, Reading.ActiveGear);

    CurvedSegmentArcDescriptor CoolantArc {};
    CoolantArc.CenterX          = RightCx;
    CoolantArc.CenterY          = DialCy;
    CoolantArc.InnerRadiusPx    = 189.0f;
    CoolantArc.OuterRadiusPx    = 196.0f;
    CoolantArc.OriginAngleDeg   = 54.0f - 8.2f;
    CoolantArc.StepAngleDeg     = -8.2f;
    CoolantArc.SegmentSweepDeg  = 6.4f;
    CoolantArc.SegmentCount     = 4u;
    CoolantArc.NormalizedFill01 = (Reading.CoolantTempCelsius - 40.0f) / 80.0f;
    CoolantArc.ActiveTint       = { 0.22f, 0.82f, 0.66f, 0.98f };
    ReusableClusterWidgets::AppendCurvedSegmentArc(OutBuffer, CoolantArc);
    ReusableClusterWidgets::AppendCoolantThermometerIcon(OutBuffer, 1082.0f, 438.0f, 0.72f, { 0.22f, 0.78f, 0.92f, 0.95f });

    ReusableClusterWidgets::AppendIsoTelltaleStrip(OutBuffer, Typeface, 416.0f, 444.0f, 64.0f);
}

void InstrumentClusterEncoder::EncodeGrandTourerQuadWing(
    InstrumentPrimitiveBuffer&      OutBuffer,
    const ProceduralTypefaceSheet&  Typeface,
    const VehicleInstrumentReading& Reading,
    float                           SmoothedRpm,
    float                           SmoothedSpeedKph)
{
    // Pure pitch-black OLED binnacle canvas
    PanelBoxParameters BlackBackdrop {};
    BlackBackdrop.CenterX        = 640.0f;
    BlackBackdrop.CenterY        = 240.0f;
    BlackBackdrop.WidthPx        = 1280.0f;
    BlackBackdrop.HeightPx       = 480.0f;
    BlackBackdrop.CornerRadiusPx = 18.0f;
    BlackBackdrop.PrimaryColor   = { 0.0f, 0.0f, 0.0f, 1.0f };
    BlackBackdrop.SecondaryColor = BlackBackdrop.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, BlackBackdrop);

    const RgbaColor IconWhite { 0.90f, 0.92f, 0.96f, 0.94f };

    // 1. Top-Left Wing: Coolant Temperature (100 .. 160 .. 210 .. 265°F)
    constexpr WingScaleMark CoolantMarks[4] = {
        { 0.00f, "100"   },
        { 0.36f, "160"   },
        { 0.67f, "210"   },
        { 1.00f, "265^F" },
    };
    const float CoolantF = Reading.CoolantTempCelsius * 1.8f + 32.0f;

    ConcentricWingGaugeDescriptor CoolantWing {};
    CoolantWing.CenterX                = 640.0f;
    CoolantWing.CenterY                = 240.0f;
    CoolantWing.InnerRadiusPx          = 342.0f;
    CoolantWing.OuterRadiusPx          = 351.5f;
    CoolantWing.BottomAngleDeg         = 189.5f;
    CoolantWing.SweepAngleDeg          = 27.5f;
    CoolantWing.FillFraction01         = (CoolantF - 100.0f) / 165.0f;
    CoolantWing.LeftSideWing           = true;
    CoolantWing.HighWarningZoneEnabled = true;
    CoolantWing.ScaleMarks             = CoolantMarks;
    CoolantWing.ScaleMarkCount         = 4u;
    ReusableClusterWidgets::AppendConcentricWingGauge(OutBuffer, Typeface, CoolantWing);
    ReusableClusterWidgets::AppendCoolantThermometerIcon(OutBuffer, 384.0f, 134.0f, 0.78f, IconWhite);

    // 2. Bottom-Left Wing: Fuel Level (E .. 1/1)
    constexpr WingScaleMark FuelMarks[2] = {
        { 0.00f, "E"   },
        { 1.00f, "1/1" },
    };
    const float Fuel01 = std::clamp(Reading.FuelFraction01, 0.0f, 1.0f);

    ConcentricWingGaugeDescriptor FuelWing {};
    FuelWing.CenterX          = 640.0f;
    FuelWing.CenterY          = 240.0f;
    FuelWing.InnerRadiusPx    = 342.0f;
    FuelWing.OuterRadiusPx    = 351.5f;
    FuelWing.BottomAngleDeg   = 143.0f;
    FuelWing.SweepAngleDeg    = 27.5f;
    FuelWing.FillFraction01   = Fuel01;
    FuelWing.LeftSideWing     = true;
    FuelWing.LowWarningActive = (Fuel01 < 0.14f);
    FuelWing.ScaleMarks       = FuelMarks;
    FuelWing.ScaleMarkCount   = 2u;
    ReusableClusterWidgets::AppendConcentricWingGauge(OutBuffer, Typeface, FuelWing);
    ReusableClusterWidgets::AppendFuelDispenserIcon(
        OutBuffer, 388.0f, 346.0f, 0.88f, IconWhite, { 0.0f, 0.0f, 0.0f, 1.0f }, true);

    // 3. Top-Right Wing: Engine Oil Temperature (100 .. 210 .. 320°F)
    constexpr WingScaleMark OilTempMarks[4] = {
        { 0.00f, "100"   },
        { 0.50f, "210"   },
        { 0.75f, ""      },
        { 1.00f, "320^F" },
    };
    const float WarmFactor = std::clamp((Reading.CoolantTempCelsius - 40.0f) / 50.0f, 0.0f, 1.0f);
    const float OilTempF   = 100.0f + WarmFactor * 108.0f + std::clamp(SmoothedRpm / 10000.0f, 0.0f, 1.0f) * 34.0f;

    ConcentricWingGaugeDescriptor OilTempWing {};
    OilTempWing.CenterX                = 640.0f;
    OilTempWing.CenterY                = 240.0f;
    OilTempWing.InnerRadiusPx          = 342.0f;
    OilTempWing.OuterRadiusPx          = 351.5f;
    OilTempWing.BottomAngleDeg         = 350.5f;
    OilTempWing.SweepAngleDeg          = -27.5f;
    OilTempWing.FillFraction01         = (OilTempF - 100.0f) / 220.0f;
    OilTempWing.LeftSideWing           = false;
    OilTempWing.HighWarningZoneEnabled = true;
    OilTempWing.ScaleMarks             = OilTempMarks;
    OilTempWing.ScaleMarkCount         = 4u;
    ReusableClusterWidgets::AppendConcentricWingGauge(OutBuffer, Typeface, OilTempWing);
    ReusableClusterWidgets::AppendOilTemperatureIcon(OutBuffer, 892.0f, 136.0f, 40.0f, IconWhite);

    // 4. Bottom-Right Wing: Engine Oil Pressure (x100kPa  0 .. 4 .. 8)
    constexpr WingScaleMark OilPressMarks[5] = {
        { 0.00f, "x100kPa  0" },
        { 0.25f, ""           },
        { 0.50f, "4"          },
        { 0.75f, ""           },
        { 1.00f, "8"          },
    };
    const float OilPressUnits = WarmFactor * 4.15f + std::clamp(SmoothedRpm / 10000.0f, 0.0f, 1.0f) * 3.10f
                              + std::max(0.0f, Reading.TurboBoostBar) * 0.45f;

    ConcentricWingGaugeDescriptor OilPressWing {};
    OilPressWing.CenterX        = 640.0f;
    OilPressWing.CenterY        = 240.0f;
    OilPressWing.InnerRadiusPx  = 342.0f;
    OilPressWing.OuterRadiusPx  = 351.5f;
    OilPressWing.BottomAngleDeg = 37.0f;
    OilPressWing.SweepAngleDeg  = -27.5f;
    OilPressWing.FillFraction01 = OilPressUnits / 8.0f;
    OilPressWing.LeftSideWing   = false;
    OilPressWing.ScaleMarks     = OilPressMarks;
    OilPressWing.ScaleMarkCount = 5u;
    ReusableClusterWidgets::AppendConcentricWingGauge(OutBuffer, Typeface, OilPressWing);
    ModularGaugeComponents::AppendComplicationMotif(
        OutBuffer, 28u, 892.0f, 346.0f, 42.0f, 42.0f, IconWhite, IconWhite, 0.0f, 0.15f, 5.0f, 0.0f);

    // 5. Symmetrical Mid-Line Ambient Temperature (70 °F) & Clock (10:10)
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "70 ^F", 322.0f, 240.0f, 19.5f,
        { 0.94f, 0.96f, 0.99f, 0.98f }, TextHorizontalAlign::Center, 1.0f, 0.01f, 0.0f, {}, 0.90f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "10:10", 958.0f, 240.0f, 19.5f,
        { 0.94f, 0.96f, 0.99f, 0.98f }, TextHorizontalAlign::Center, 1.2f, 0.01f, 0.0f, {}, 0.90f);

    // 6. Central Brushed-Titanium 0..10 x1000 RPM Tachometer
    BrushedCentralTachometerDescriptor CentralTach {};
    CentralTach.CenterX          = 640.0f;
    CentralTach.CenterY          = 240.0f;
    CentralTach.SmoothedRpm      = SmoothedRpm;
    CentralTach.SmoothedSpeedKph = SmoothedSpeedKph;
    CentralTach.ActiveGear       = Reading.ActiveGear;
    CentralTach.OdometerKm       = Reading.OdometerKm;
    ReusableClusterWidgets::AppendBrushedCentralTachometer(OutBuffer, Typeface, CentralTach);
}

} // namespace Frontier::Components::Instrumentation
