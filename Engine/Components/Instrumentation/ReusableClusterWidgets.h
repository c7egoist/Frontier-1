/*============================================================================================================================================
                                                    REUSABLECLUSTERWIDGETS.H
============================================================================================================================================*/
// 🧩 Modular reusable C++20 automotive gauge, dial, ribbon, gear, status & telemetry UI widgets built atop ModularGaugeComponents

#pragma once

#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"
#include "Engine/Components/Instrumentation/ModularGaugeComponents.h"
#include "Engine/Components/Instrumentation/VehicleInstrumentReading.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace Frontier::Components::Instrumentation
{

//------------------------------------------------------------------------------------------------------------------------
//                                             REUSABLE WIDGET DESCRIPTORS
//------------------------------------------------------------------------------------------------------------------------

struct SegmentedLevelBarDescriptor
{
    float     OriginX              = 82.0f;  // [px] - Center X of segment 0
    float     CenterY              = 95.0f;  // [px] - Vertical center Y of segments
    float     SegmentPitchPx       = 48.0f;  // [px] - Center-to-center spacing
    float     SegmentWidthPx       = 43.0f;  // [px] - Width of each bar segment
    float     SegmentHeightPx      = 5.5f;   // [px] - Height of each bar segment
    uint32_t  SegmentCount         = 4u;     // [-]  - Number of segments
    float     NormalizedFill01     = 0.5f;   // [0..1]
    RgbaColor ActiveTint           { 0.84f, 0.87f, 0.91f, 0.98f };
    RgbaColor InactiveTint         { 0.24f, 0.26f, 0.30f, 0.90f };
    bool      EnableLeftUnderline  = false;
    float     LeftUnderlineStartX  = 60.5f;
    float     LeftUnderlineEndX    = 82.5f;
    RgbaColor LeftUnderlineTint    { 0.80f, 0.16f, 0.16f, 0.96f };
    bool      EnableRightUnderline = false;
    float     RightUnderlineStartX = 226.5f;
    float     RightUnderlineEndX   = 248.5f;
    RgbaColor RightUnderlineTint   { 0.82f, 0.16f, 0.16f, 0.96f };
    float     UnderlineOffsetY     = 8.0f;
};

struct CurvedFlankGaugeDescriptor
{
    float     ArcCenterX        = 0.0f;   // [px]
    float     ArcCenterY        = 248.0f; // [px]
    float     ArcRadiusPx       = 292.0f; // [px]
    float     TopAngleRad       = -0.34f; // [rad]
    float     BottomAngleRad    =  0.34f; // [rad]
    float     TickLeftOffsetPx  = -6.0f;  // [px]
    float     TickRightOffsetPx =  2.0f;  // [px]
    float     FillHalfWidthPx   =  2.6f;  // [px]
    float     FillGlareRadiusPx =  3.0f;  // [px]
    float     NormalizedFill01  =  0.5f;  // [0..1]
    bool      SuppressNearZero  = false;
    RgbaColor TrackTint         { 0.35f, 0.41f, 0.48f, 0.88f };
    RgbaColor ActiveFillTint    { 0.97f, 0.98f, 1.00f, 0.98f };
};

struct CurvedSegmentArcDescriptor
{
    float     CenterX           = 258.0f; // [px]
    float     CenterY           = 246.0f; // [px]
    float     InnerRadiusPx     = 189.0f; // [px]
    float     OuterRadiusPx     = 196.0f; // [px]
    float     OriginAngleDeg    = 126.0f; // [deg]
    float     StepAngleDeg      = 8.2f;   // [deg]
    float     SegmentSweepDeg   = 6.4f;   // [deg]
    uint32_t  SegmentCount      = 4u;     // [-]
    float     NormalizedFill01  = 0.75f;  // [0..1]
    RgbaColor ActiveTint        { 0.24f, 0.86f, 0.74f, 0.98f };
    RgbaColor InactiveTint      { 0.12f, 0.20f, 0.26f, 0.85f };
};

struct ConcentricSportDialDescriptor
{
    float               CenterX          = 294.0f;
    float               CenterY          = 248.0f;
    float               SmoothedRpm      = 0.0f;
    float               MaximumRpm       = 8500.0f;
    float               SmoothedSpeedKph = 0.0f;
    int32_t             ActiveGear       = 0;
    VehicleDriveProfile DriveProfile     = VehicleDriveProfile::Sport;
    RgbaColor           AccentTint       { 0.95f, 0.31f, 0.21f, 1.0f };
};

struct LateralLoadTargetDescriptor
{
    float     CenterX               = 992.0f;
    float     CenterY               = 248.0f;
    float     OuterRadiusPx         = 104.0f;
    float     TitleAnchorX          = 790.0f;
    float     TitleCenterY          = 114.0f;
    float     PeakReadoutCenterY    = 434.0f;
    float     SmoothedLateralG      = 0.0f;
    float     SmoothedLongitudinalG = 0.0f;
    float     PeakCombinedG         = 0.0f;
    RgbaColor AccentTint            { 0.95f, 0.31f, 0.21f, 1.0f };
};

struct VerticalIndicatorColumnDescriptor
{
    float    CenterX        = 1234.0f;
    float    CenterY        = 248.0f;
    float    VerticalStepPx = 26.0f;
    uint32_t TotalCount     = 3u;
    uint32_t ActiveIndex    = 1u;
};

struct CurvedRibbonTachometerDescriptor
{
    float SmoothedRpm        = 0.0f;
    bool  RedlineAlertActive = false;
};

struct EllipticalProfileSelectorDescriptor
{
    float               CenterX      = 348.0f;
    float               CenterY      = 318.0f;
    float               RadiusX      = 20.0f;
    float               RadiusY      = 76.0f;
    VehicleDriveProfile DriveProfile = VehicleDriveProfile::Sport;
};

struct OctagonalGearReadoutDescriptor
{
    float   CenterX      = 638.0f;
    float   CenterY      = 314.0f;
    float   GuideLineY   = 318.0f;
    float   CaptionY     = 444.0f;
    int32_t ActiveGear   = 0;
};

struct HorologicalMedallionDescriptor
{
    float   CenterX          = 640.0f;
    float   CenterY          = 264.0f;
    float   InnerRadiusPx    = 110.0f;
    float   OuterRadiusPx    = 216.0f;
    float   SmoothedRpm      = 0.0f;
    float   SmoothedSpeedKph = 0.0f;
    int32_t ActiveGear       = 0;
};

struct NeonRadarDialDescriptor
{
    float CenterX             = 258.0f;
    float CenterY             = 246.0f;
    float NormalizedSweep01   = 0.0f;
    bool  EnableRedlineSector = false;
};

struct DirectionalHeaderStripDescriptor
{
    float            CenterX        = 640.0f;
    float            CenterY        = 28.0f;
    bool             LeftTurnLit    = true;
    bool             RightTurnLit   = false;
    std::string_view StatusHeadline = "2018.01.31    12:36       16^C";
};

struct WingScaleMark
{
    float       Fraction01 = 0.0f;
    const char* LabelText  = "";
};

struct ConcentricWingGaugeDescriptor
{
    float                CenterX                = 640.0f;
    float                CenterY                = 240.0f;
    float                InnerRadiusPx          = 342.0f;
    float                OuterRadiusPx          = 352.0f;
    float                BottomAngleDeg         = 189.5f;
    float                SweepAngleDeg          = 27.5f;
    float                FillFraction01         = 0.5f;
    bool                 LeftSideWing           = true;
    bool                 HighWarningZoneEnabled = false;
    bool                 LowWarningActive       = false;
    const WingScaleMark* ScaleMarks             = nullptr;
    uint32_t             ScaleMarkCount         = 0u;
};

struct BrushedCentralTachometerDescriptor
{
    float   CenterX          = 640.0f;
    float   CenterY          = 240.0f;
    float   SmoothedRpm      = 0.0f;
    float   SmoothedSpeedKph = 0.0f;
    int32_t ActiveGear       = 0;
    float   OdometerKm       = 0.0f;
};

enum class ClusterBootPhase : uint8_t
{
    Inactive               = 0u,
    BlackScreenStartup     = 1u, // 0.00..2.35s: Pure black OLED screen with bespoke per-cluster startup & diagnostics
    ClusterMaterialize     = 2u, // 2.35..2.85s: Startup finished; cluster emerges cleanly from black
    GaugeCalibrationSweep  = 3u, // 2.85..4.00s: Unobstructed full-scale gauge calibration settling into live telemetry
};

struct ClusterBootCalibrationReading
{
    ClusterBootPhase    ActivePhase              = ClusterBootPhase::Inactive;
    bool                BootSequenceActive       = false;
    bool                RenderClusterSurface     = true;
    float               ElapsedBootSeconds       = 0.0f;
    float               OverallProgress01        = 1.0f;
    float               ClusterReveal01          = 1.0f;
    float               SweepEnvelope01          = 0.0f;
    float               LiveBlend01              = 1.0f;
    float               CalibratedRpm            = 850.0f;
    float               CalibratedSpeedKph       = 0.0f;
    float               CalibratedCoolantCelsius = 90.0f;
    float               CalibratedFuel01         = 0.5f;
    float               CalibratedLateralG       = 0.0f;
    float               CalibratedLongitudinalG  = 0.0f;
    float               CalibratedPeakG          = 0.0f;
    int32_t             CalibratedGear           = 0;
    VehicleDriveProfile CalibratedDriveProfile   = VehicleDriveProfile::Sport;
    bool                CalibrationRedlineAlert  = false;
};

//------------------------------------------------------------------------------------------------------------------------
//                                           REUSABLE CLUSTER WIDGET ENCODERS
//------------------------------------------------------------------------------------------------------------------------

class ReusableClusterWidgets
{
public:
    [[nodiscard]] static const char* ResolveDriveProfileTitle(VehicleDriveProfile Profile) noexcept;

    static void FormatTransmissionGearLabel(int32_t ActiveGear, char OutLabel[8]) noexcept;

    [[nodiscard]] static std::string ConvertDigitsToChiseledCodes(std::string_view AsciiDigits);

    static void AppendFuelDispenserIcon(
        InstrumentPrimitiveBuffer& Buffer,
        float                      CenterX,
        float                      CenterY,
        float                      ScaleFactor,
        const RgbaColor&           ForegroundTint,
        const RgbaColor&           CutoutTint,
        bool                       EnableLeftDoorArrow);

    static void AppendCoolantThermometerIcon(
        InstrumentPrimitiveBuffer& Buffer,
        float                      CenterX,
        float                      CenterY,
        float                      ScaleFactor,
        const RgbaColor&           ForegroundTint);

    static void AppendSegmentedLevelBar(
        InstrumentPrimitiveBuffer&         Buffer,
        const SegmentedLevelBarDescriptor& Descriptor);

    static void AppendCurvedFlankGauge(
        InstrumentPrimitiveBuffer&        Buffer,
        const CurvedFlankGaugeDescriptor& Descriptor);

    static void AppendCurvedSegmentArc(
        InstrumentPrimitiveBuffer&        Buffer,
        const CurvedSegmentArcDescriptor& Descriptor);

    static void AppendAdjacentGearRow(
        InstrumentPrimitiveBuffer&     Buffer,
        const ProceduralTypefaceSheet& Typeface,
        int32_t                        ActiveGear,
        float                          CenterX,
        float                          CenterY,
        const RgbaColor&               ActiveTint,
        const RgbaColor&               AdjacentTint);

    static void AppendConcentricSportDial(
        InstrumentPrimitiveBuffer&           Buffer,
        const ProceduralTypefaceSheet&       Typeface,
        const ConcentricSportDialDescriptor& Descriptor);

    static void AppendLateralLoadTarget(
        InstrumentPrimitiveBuffer&         Buffer,
        const ProceduralTypefaceSheet&     Typeface,
        const LateralLoadTargetDescriptor& Descriptor);

    static void AppendVerticalIndicatorColumn(
        InstrumentPrimitiveBuffer&               Buffer,
        const VerticalIndicatorColumnDescriptor& Descriptor);

    static void EvaluateCurvedRibbonRails(
        float  StationUnits,
        float& OutTopX,
        float& OutTopY,
        float& OutBottomX,
        float& OutBottomY) noexcept;

    static void AppendCurvedRibbonTachometer(
        InstrumentPrimitiveBuffer&              Buffer,
        const ProceduralTypefaceSheet&          Typeface,
        const CurvedRibbonTachometerDescriptor& Descriptor);

    static void AppendEllipticalProfileSelector(
        InstrumentPrimitiveBuffer&                 Buffer,
        const ProceduralTypefaceSheet&             Typeface,
        const EllipticalProfileSelectorDescriptor& Descriptor);

    static void AppendOctagonalGearGraphic(
        InstrumentPrimitiveBuffer& Buffer,
        int32_t                    ActiveGear,
        float                      CenterX,
        float                      CenterY,
        float                      HalfWidthPx,
        float                      HalfHeightPx,
        float                      StrokeWidthPx,
        const RgbaColor&           PrimaryTint);

    static void AppendOctagonalGearReadout(
        InstrumentPrimitiveBuffer&            Buffer,
        const ProceduralTypefaceSheet&        Typeface,
        const OctagonalGearReadoutDescriptor& Descriptor);

    static void AppendLinearGearRow(
        InstrumentPrimitiveBuffer&     Buffer,
        const ProceduralTypefaceSheet& Typeface,
        int32_t                        ActiveGear,
        float                          OriginX,
        float                          CenterY,
        float                          StepPx);

    static void AppendHorologicalMedallion(
        InstrumentPrimitiveBuffer&            Buffer,
        const ProceduralTypefaceSheet&        Typeface,
        const HorologicalMedallionDescriptor& Descriptor);

    static void AppendNeonRadarDial(
        InstrumentPrimitiveBuffer&       Buffer,
        const NeonRadarDialDescriptor&   Descriptor);

    static void AppendCurvedGearArc(
        InstrumentPrimitiveBuffer&     Buffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        int32_t                        ActiveGear);

    static void AppendDirectionalHeaderStrip(
        InstrumentPrimitiveBuffer&              Buffer,
        const ProceduralTypefaceSheet&          Typeface,
        const DirectionalHeaderStripDescriptor& Descriptor);

    static void AppendIsoTelltaleStrip(
        InstrumentPrimitiveBuffer&     Buffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          OriginX,
        float                          CenterY,
        float                          StepPx);

    static void AppendOilTemperatureIcon(
        InstrumentPrimitiveBuffer& Buffer,
        float                      CenterX,
        float                      CenterY,
        float                      ExtentPx,
        const RgbaColor&           ForegroundTint);

    static void AppendConcentricWingGauge(
        InstrumentPrimitiveBuffer&           Buffer,
        const ProceduralTypefaceSheet&       Typeface,
        const ConcentricWingGaugeDescriptor& Descriptor);

    static void AppendBrushedCentralTachometer(
        InstrumentPrimitiveBuffer&                Buffer,
        const ProceduralTypefaceSheet&            Typeface,
        const BrushedCentralTachometerDescriptor& Descriptor);

    [[nodiscard]] static ClusterBootCalibrationReading ComputeBootCalibrationReading(
        float                              ElapsedBootSeconds,
        float                              TotalBootDurationSeconds,
        ClusterDesignTheme                 ThemeVariant,
        const VehicleInstrumentReading&    LiveReading,
        const HmiInteractiveConfiguration& LiveConfiguration,
        float                              LiveSmoothedRpm,
        float                              LiveSmoothedSpeedKph,
        float                              LiveSmoothedLateralG,
        float                              LiveSmoothedLongitudinalG,
        float                              LivePeakCombinedG) noexcept;

    static void AppendCheckSymbol(
        InstrumentPrimitiveBuffer& Buffer,
        float                      CenterX,
        float                      CenterY,
        float                      ExtentPx,
        const RgbaColor&           SymbolTint);

    static void AppendSportChronoStartupScreen(
        InstrumentPrimitiveBuffer&     Buffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          ElapsedBootSeconds);

    static void AppendTrackRibbonStartupScreen(
        InstrumentPrimitiveBuffer&     Buffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          ElapsedBootSeconds);

    static void AppendHorologicalStartupScreen(
        InstrumentPrimitiveBuffer&     Buffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          ElapsedBootSeconds);

    static void AppendCobaltDualStartupScreen(
        InstrumentPrimitiveBuffer&     Buffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          ElapsedBootSeconds);

    static void AppendGrandTourerStartupScreen(
        InstrumentPrimitiveBuffer&     Buffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          ElapsedBootSeconds);

    static void AppendThemeStartupScreen(
        InstrumentPrimitiveBuffer&     Buffer,
        const ProceduralTypefaceSheet& Typeface,
        ClusterDesignTheme             ThemeVariant,
        float                          ElapsedBootSeconds);

    static void AppendClusterEmergenceVeil(
        InstrumentPrimitiveBuffer& Buffer,
        ClusterDesignTheme         ThemeVariant,
        float                      ClusterReveal01);
};

} // namespace Frontier::Components::Instrumentation
