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
    PaintPalette       = 18u,
    TyreDiagnostic     = 19u,
    SettingsGear       = 20u,
    Count              = 21u,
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
    float     CornerRadiusPx     = 18.0f;
    RgbaColor PrimaryTint        { 0.075f, 0.080f, 0.094f, 0.88f };
    RgbaColor SecondaryTint      { 0.200f, 0.220f, 0.260f, 0.62f };
    float     OutlineThicknessPx = 0.9f;
    bool      ElevatedShadow     = true;
};

struct CommandCapsuleDescriptor
{
    float            CenterX        = 0.0f;
    float            CenterY        = 0.0f;
    float            WidthPx        = 128.0f;
    float            HeightPx       = 30.0f;
    std::string_view LabelText      {};
    bool             FilledPrimary  = false;
    bool             SelectedActive = false;
    bool             HoveredFocus   = false;
    RgbaColor        AccentTint     { 0.72f, 0.76f, 0.84f, 1.0f };
    float            TextScalePx    = 10.8f;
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
    float     OriginY                 = 674.0f;
    float     WidthPx                 = 1280.0f;
    float     HeightPx                = 46.0f;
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
        RgbaColor                  AccentTint,
        uint32_t                   WallpaperIndex = 0u);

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
};

} // namespace Frontier::Components::Instrumentation
