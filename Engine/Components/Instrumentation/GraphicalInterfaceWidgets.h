/*============================================================================================================================================
                                                  GRAPHICALINTERFACEWIDGETS.H
============================================================================================================================================*/
// 🧩 Domain-agnostic C++20 Material-style graphical interface widgets, system bars, switches, sliders, squircle icons & vector illustrations

#pragma once

#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"
#include "Engine/Components/Instrumentation/ModularGaugeComponents.h"
#include "Engine/Components/Instrumentation/VehicleInstrumentReading.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace Frontier::Components::Instrumentation
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class ApplicationIconMotif : uint8_t
{
    RoutePin           = 0u,
    VehicleSliders     = 1u,
    PrismMarket        = 2u,
    EditorialLayers    = 3u,
    ArcadeGamepad      = 4u,
    HeadphoneAudio     = 5u,
    RadioDial          = 6u,
    ClimateBreeze      = 7u,
    FolderDirectory    = 8u,
    AppearanceSwatches = 9u,
    CameraAperture     = 10u,
    ChronoGauge        = 11u,
    WeatherSunCloud    = 12u,
    VideoCinema        = 13u,
    ChargingBolt       = 14u,
    RadarShield        = 15u,
    AppDrawerDots      = 16u,
    MessengerBubble    = 17u,
    Count              = 18u,
};

//------------------------------------------------------------------------------------------------------------------------
//                                                 WIDGET DESCRIPTORS
//------------------------------------------------------------------------------------------------------------------------

struct SurfaceContainerDescriptor
{
    float     CenterX            = 0.0f;
    float     CenterY            = 0.0f;
    float     WidthPx            = 240.0f;
    float     HeightPx           = 120.0f;
    float     CornerRadiusPx     = 20.0f;
    RgbaColor PrimaryTint        { 0.075f, 0.078f, 0.085f, 0.98f };
    RgbaColor SecondaryTint      { 1.000f, 1.000f, 1.000f, 0.055f };
    float     OutlineThicknessPx = 1.0f;
    bool      ElevatedShadow     = true;
};

struct CommandCapsuleDescriptor
{
    float            CenterX        = 0.0f;
    float            CenterY        = 0.0f;
    float            WidthPx        = 128.0f;
    float            HeightPx       = 38.0f;
    std::string_view LabelText      {};
    bool             FilledPrimary  = false;
    bool             SelectedActive = false;
    bool             HoveredFocus   = false;
    RgbaColor        AccentTint     { 0.42f, 0.68f, 0.98f, 1.0f };
    float            TextScalePx    = 13.5f;
};

struct ToggleSwitchDescriptor
{
    float     CenterX         = 0.0f;
    float     CenterY         = 0.0f;
    bool      EngagedActive   = false;
    bool      HoveredFocus    = false;
    RgbaColor ActiveTrackTint { 0.52f, 0.75f, 1.00f, 1.0f };
};

struct ContinuousSliderDescriptor
{
    float     CenterX              = 0.0f;
    float     CenterY              = 0.0f;
    float     TrackWidthPx         = 220.0f;
    float     NormalizedFraction01 = 0.5f;
    bool      HoveredFocus         = false;
    RgbaColor ActiveTrackTint      { 0.52f, 0.75f, 1.00f, 1.0f };
};

struct SquircleIconDescriptor
{
    float                CenterX         = 0.0f;
    float                CenterY         = 0.0f;
    float                DimensionPx     = 76.0f;
    ApplicationIconMotif Motif           = ApplicationIconMotif::PrismMarket;
    std::string_view     CaptionText     {};
    bool                 HoveredFocus    = false;
    bool                 NotificationDot = false;
};

struct TopStatusBarDescriptor
{
    float            OriginX           = 0.0f;
    float            OriginY           = 0.0f;
    float            WidthPx           = 1280.0f;
    std::string_view ClockText         = "10:24";
    std::string_view DateText          = "Mon, Nov 30";
    std::string_view CenterStatusText  = "Parked  ·  Neutral";
    uint32_t         BatteryPercent    = 84u;
    bool             WirelessConnected = true;
    uint32_t         CellularBars      = 4u;
};

struct BottomNavigationBarDescriptor
{
    float     OriginX                 = 0.0f;
    float     OriginY                 = 664.0f;
    float     WidthPx                 = 1280.0f;
    float     HeightPx                = 56.0f;
    float     DriverTempCelsius       = 20.5f;
    float     PassengerTempCelsius    = 21.5f;
    uint32_t  CabinFanLevel           = 3u;
    bool      HomeActive              = false;
    bool      RecentsActive           = false;
    bool      BackHovered             = false;
    bool      HomeHovered             = false;
    bool      RecentsHovered          = false;
    bool      DriverDownHovered       = false;
    bool      DriverUpHovered         = false;
    bool      PassengerDownHovered    = false;
    bool      PassengerUpHovered      = false;
    bool      FanHovered              = false;
    RgbaColor AccentTint              { 0.52f, 0.75f, 1.00f, 1.0f };
};

//------------------------------------------------------------------------------------------------------------------------
//                                              GRAPHICAL INTERFACE WIDGETS
//------------------------------------------------------------------------------------------------------------------------

class GraphicalInterfaceWidgets
{
public:
    [[nodiscard]] static RgbaColor QueryAmbientAccentTint(uint8_t SwatchIndex) noexcept;

    static void RegisterInteractiveZone(
        std::vector<TouchHitRegion>* OutHitRegions,
        HmiTouchCommand                    Command,
        float                              CenterX,
        float                              CenterY,
        float                              WidthPx,
        float                              HeightPx);

    static void AppendAuroraSilkWallpaper(
        InstrumentPrimitiveBuffer& OutBuffer,
        float                      OriginX,
        float                      OriginY,
        float                      WidthPx,
        float                      HeightPx,
        RgbaColor                  AccentTint);

    static void AppendSurfaceContainer(
        InstrumentPrimitiveBuffer&        OutBuffer,
        const SurfaceContainerDescriptor& Descriptor);

    static void AppendCommandCapsule(
        InstrumentPrimitiveBuffer&         OutBuffer,
        std::vector<TouchHitRegion>* OutHitRegions,
        const ProceduralTypefaceSheet&     Typeface,
        HmiTouchCommand                    Command,
        const CommandCapsuleDescriptor&     Descriptor);

    static void AppendFilterChip(
        InstrumentPrimitiveBuffer&         OutBuffer,
        std::vector<TouchHitRegion>* OutHitRegions,
        const ProceduralTypefaceSheet&     Typeface,
        HmiTouchCommand                    Command,
        float                              CenterX,
        float                              CenterY,
        float                              WidthPx,
        float                              HeightPx,
        std::string_view                   LabelText,
        bool                               SelectedActive,
        bool                               HoveredFocus,
        RgbaColor                          AccentTint);

    static void AppendToggleSwitch(
        InstrumentPrimitiveBuffer&         OutBuffer,
        std::vector<TouchHitRegion>* OutHitRegions,
        HmiTouchCommand                    Command,
        const ToggleSwitchDescriptor&      Descriptor);

    static void AppendContinuousSlider(
        InstrumentPrimitiveBuffer&        OutBuffer,
        const ContinuousSliderDescriptor& Descriptor);

    static void AppendSearchFieldCapsule(
        InstrumentPrimitiveBuffer&         OutBuffer,
        std::vector<TouchHitRegion>* OutHitRegions,
        const ProceduralTypefaceSheet&     Typeface,
        HmiTouchCommand                    Command,
        float                              CenterX,
        float                              CenterY,
        float                              WidthPx,
        float                              HeightPx,
        std::string_view                   PlaceholderText,
        bool                               HoveredFocus);

    static void AppendDegreeTemperatureText(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          TemperatureCelsius,
        float                          CenterX,
        float                          CenterY,
        float                          FontSizePx,
        RgbaColor                      TextTint);

    static void AppendRatingStarGraphic(
        InstrumentPrimitiveBuffer& OutBuffer,
        float                      CenterX,
        float                      CenterY,
        float                      OuterRadiusPx,
        RgbaColor                  StarTint);

    static void AppendTopStatusHeaderBar(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        const TopStatusBarDescriptor&  Descriptor);

    static void AppendBottomNavigationDockBar(
        InstrumentPrimitiveBuffer&           OutBuffer,
        std::vector<TouchHitRegion>&   OutHitRegions,
        const ProceduralTypefaceSheet&       Typeface,
        const BottomNavigationBarDescriptor& Descriptor);

    static void AppendApplicationTopBar(
        InstrumentPrimitiveBuffer&         OutBuffer,
        std::vector<TouchHitRegion>& OutHitRegions,
        const ProceduralTypefaceSheet&     Typeface,
        float                              OriginX,
        float                              OriginY,
        float                              WidthPx,
        std::string_view                   TitleText,
        std::string_view                   SubtitleText,
        bool                               BackHovered,
        RgbaColor                          AccentTint);

    static void AppendSquircleApplicationIcon(
        InstrumentPrimitiveBuffer&         OutBuffer,
        std::vector<TouchHitRegion>* OutHitRegions,
        const ProceduralTypefaceSheet&     Typeface,
        HmiTouchCommand                    Command,
        const SquircleIconDescriptor&      Descriptor);

    static void AppendTopDownSportsCarGraphic(
        InstrumentPrimitiveBuffer& OutBuffer,
        float                      CenterX,
        float                      CenterY,
        float                      CarWidthPx,
        float                      CarLengthPx,
        RgbaColor                  BodyPrimaryTint,
        RgbaColor                  BodySecondaryTint,
        bool                       HeadlampsLit,
        bool                       TaillightsLit);

    static void AppendVehicleLightingIllustration(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          WidthPx,
        float                          HeightPx,
        ExteriorHeadlampMode           HeadlampMode,
        bool                           AmberSignatureEnabled,
        bool                           WelcomeCarpetEnabled,
        RgbaColor                      CabinAmbientTint);

    static void AppendVehicleSuspensionIllustration(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          WidthPx,
        float                          HeightPx,
        SuspensionHeightPreset         HeightPreset,
        float                          DamperStiffness01,
        bool                           AntiRollFirmEnabled,
        double                         ElapsedSeconds);

    static void AppendCabinSeatingIllustration(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          WidthPx,
        float                          HeightPx,
        CabinSeatingPreset             Preset,
        float                          ReclineDegrees,
        float                          SlideNormalized01,
        uint8_t                        MassageMode,
        double                         ElapsedSeconds);

    static void AppendEditorialCoverIllustration(
        InstrumentPrimitiveBuffer& OutBuffer,
        float                      CenterX,
        float                      CenterY,
        float                      WidthPx,
        float                      HeightPx,
        uint8_t                    StoryIndex,
        RgbaColor                  AccentTint);

    // Matte-Obsidian & Ember Precision Widgets (inspired by luxury minimalist studio instrumentation)
    static void AppendObsidianVignetteCanvas(
        InstrumentPrimitiveBuffer& OutBuffer,
        float                      OriginX,
        float                      OriginY,
        float                      WidthPx,
        float                      HeightPx,
        RgbaColor                  AccentTint);

    static void AppendFeatherCrescentSpeedo(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          RadiusPx,
        float                          SpeedKph,
        float                          MaxSpeedKph,
        float                          ReserveFraction01,
        RgbaColor                      AccentTint);

    static void AppendSeatClimateMedallion(
        InstrumentPrimitiveBuffer&     OutBuffer,
        std::vector<TouchHitRegion>*   OutHitRegions,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          RadiusPx,
        float                          TempCelsius,
        uint32_t                       SeatHeatLevel,
        uint32_t                       FanLevel,
        HmiTouchCommand                TempDownCmd,
        HmiTouchCommand                TempUpCmd,
        HmiTouchCommand                SeatHeatCmd,
        bool                           DownHovered,
        bool                           UpHovered,
        RgbaColor                      AccentTint);

    static void AppendUltrasonicParkRadar(
        InstrumentPrimitiveBuffer& OutBuffer,
        float                      CenterX,
        float                      CenterY,
        float                      RadiusPx,
        float                      FrontProximity01,
        float                      RearProximity01,
        bool                       DrawVehicleSilhouette,
        RgbaColor                  AccentTint);

    static void AppendSymmetricSoundwaveStrip(
        InstrumentPrimitiveBuffer& OutBuffer,
        float                      CenterX,
        float                      CenterY,
        float                      WidthPx,
        float                      MaxBarHeightPx,
        double                     ElapsedSeconds,
        bool                       PlayingActive,
        RgbaColor                  AccentTint);

    static void AppendMinimalistTurnCorridor(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          WidthPx,
        float                          HeightPx,
        std::string_view               StreetLabel,
        std::string_view               TurnTimeLabel,
        std::string_view               TotalTimeLabel,
        double                         ElapsedSeconds,
        RgbaColor                      AccentTint);

    static void AppendMessengerBrandSymbol(
        InstrumentPrimitiveBuffer& OutBuffer,
        float                      CenterX,
        float                      CenterY,
        float                      RadiusPx,
        RgbaColor                  BrandTint = { 0.00f, 0.518f, 1.00f, 1.0f });

    static void AppendPortraitAvatarDisc(
        InstrumentPrimitiveBuffer& OutBuffer,
        float                      CenterX,
        float                      CenterY,
        float                      RadiusPx,
        uint32_t                   VariantIndex,
        bool                       OnlineIndicator,
        RgbaColor                  CutoutTint = { 0.141f, 0.145f, 0.153f, 1.0f });

    static void AppendSharedGalleryTile(
        InstrumentPrimitiveBuffer& OutBuffer,
        float                      CenterX,
        float                      CenterY,
        float                      WidthPx,
        float                      HeightPx,
        uint32_t                   TileIndex);

    //----------------------------------------------------------------------------------------------------------------
    // 0bab2767 OBSIDIAN MONOCHROME + FLAGSHIP AUTOMOTIVE VISUALIZATION WIDGETS (Refs 1-5)
    //----------------------------------------------------------------------------------------------------------------
    struct PillTabEntry
    {
        std::string_view Label;
        HmiTouchCommand  Command = HmiTouchCommand::None;
        float            WidthPx = 96.0f;
    };

    static void AppendPillNavigationTabs(
        InstrumentPrimitiveBuffer&     OutBuffer,
        std::vector<TouchHitRegion>*   OutHitRegions,
        const ProceduralTypefaceSheet& Typeface,
        float                          StartX,
        float                          CenterY,
        const PillTabEntry*            Tabs,
        size_t                         TabCount,
        size_t                         ActiveIndex,
        HmiTouchCommand                HoveredCommand);

    static void AppendPrecisionKpiCard(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          WidthPx,
        float                          HeightPx,
        uint8_t                        StatusKind, // 0=ok(green), 1=warn(red), 2=amber
        std::string_view               LabelText,
        std::string_view               ValueText,
        std::string_view               UnitText,
        bool                           ShowExpandArrow = false);

    static void AppendOperationalEfficiencyChart(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          WidthPx,
        float                          HeightPx,
        std::string_view               TitleText,
        std::string_view               MajorValueText,
        std::string_view               MinorValueText,
        std::string_view               UnitText,
        std::string_view               TargetLabel,
        std::string_view               TargetValue,
        double                         PhaseSeconds);

    static void AppendCircularHudReticleStage(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          RadiusPx,
        float                          FrameWidthPx,
        float                          FrameHeightPx,
        float                          LeftArcFrac01,
        float                          RightArcFrac01,
        std::string_view               LeftLabel,
        std::string_view               RightLabel);

    static void AppendTopDownTpmsBlueprint(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          Scale,
        bool                           ShowDrivetrain,
        bool                           AmberTyres,
        bool                           ShowCallouts,
        double                         ScanPhaseSeconds,
        const VehicleInstrumentReading& Reading);

    static void AppendUltrasonicSensorRadar(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          RadiusPx,
        float                          SteerDegrees,
        float                          HeadingDegrees,
        float                          ObstacleDistCm,
        double                         PhaseSeconds);

    static void AppendVehicleAttitudeInclinometer(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          RadiusPx,
        float                          AngleRadians,
        bool                           IsPitchMode);

    static void AppendTopographicElevationCard(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          WidthPx,
        float                          HeightPx,
        float                          BaroKpa,
        float                          AltitudeMeters,
        int                            RideHeightMm,
        double                         PhaseSeconds);

    static void AppendWheelThermalGrid(
        InstrumentPrimitiveBuffer&      OutBuffer,
        const ProceduralTypefaceSheet&  Typeface,
        float                           CenterX,
        float                           CenterY,
        float                           WidthPx,
        float                           HeightPx,
        std::string_view                TitleText,
        std::string_view                BadgeText,
        const VehicleInstrumentReading& Reading);

    static void AppendCabinThermalHeatmap(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          CenterX,
        float                          CenterY,
        float                          WidthPx,
        float                          HeightPx,
        float                          DriverTempC,
        float                          PassengerTempC,
        float                          RearTempC,
        uint32_t                       DriverSeatHeat,
        uint32_t                       PassengerSeatHeat,
        uint32_t                       FanLevel);
};

} // namespace Frontier::Components::Instrumentation
