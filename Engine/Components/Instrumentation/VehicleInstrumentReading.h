/*============================================================================================================================================
                                                    VEHICLEINSTRUMENTREADING.H
============================================================================================================================================*/
// 🧩 Decoupled vehicle telemetry reading, cluster design selector & interactive HMI parameters for GPU instrumentation units

#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace Frontier::Components::Instrumentation
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class ClusterDesignTheme : uint8_t
{
    SportChronoGForce       = 0u, // Single concentric sport dial + curved fuel/temp flanks + dedicated right G-Meter
    ApexHockeyRibbon        = 1u, // Curved-to-horizontal dot-matrix hockey-stick RPM bar + octagonal gear & mode drum
    LuxuryFiligreeMedallion = 2u, // Haute-horlogerie 18k champagne-gold & midnight mandala guilloche medallion
    CobaltDualDialShowcase  = 3u, // Electric cobalt-blue dual dials + swept cyan radar fans & ISO telltales
    GrandTourerQuadWing     = 4u, // Brushed-titanium 10,000-RPM central tachometer + 4 concentric wing fluid/fuel arcs
    Count                   = 5u,
};

enum class HmiPageCategory : uint8_t
{
    RouteNavigation       = 0u,  // GPU vector road network, animated Bezier route, compass & turn maneuvers
    VehicleDynamics       = 1u,  // Drive modes, suspension stiffness, ESC/TCS/ABS, 4-wheel thermal chassis & torque curve
    CabinClimate          = 2u,  // Dual-zone cabin temperature, animated Bezier cabin air streams, seat heat & HUD setup
    CameraTelemetry       = 3u,  // Zero-readback GPU camera viewport + Ackermann Bezier guidelines + 4-ch oscilloscope
    MediaAcoustics        = 4u,  // Spinning vinyl LP, FM/DAB radio tuner, 24-band spectrum & 2D cabin soundstage
    AppLauncherHome       = 5u,  // Full-bleed Android Material You tablet home screen, widgets & 16 squircle apps
    VehicleCustomizerApp  = 6u,  // Interactive Android Car Settings: Lights, Air Suspension, Seating & Paint Finish
    EditorialFeedApp      = 7u,  // Interactive Android Discover Magazine & Feed reader with direct story selection
    ApplicationMarketApp  = 8u,  // Interactive Android Play Market with live animated download/install progress
    ArcadeRacerApp        = 9u,  // Playable 60-FPS 3-lane Apex GT Rush game with direct lane & nitro touch controls
    AppearanceThemeApp    = 10u, // Live Instrument Cluster, Cockpit Widget & Ambient Appearance Settings
    TelemetryStorageApp   = 11u, // Android Files browser for Drive Recorder, ECU Dyno Logs & Lossless Media
    RecentAppsOverview    = 12u, // Android Recents multitasking app switcher overview
    MessagingChatApp      = 13u, // 3-Column Messenger Conversation, Group Call & Shared Gallery App
    VehicleSensorsApp     = 14u, // X-Ray Chassis Scanner, Radar Cones, Doors/Trunk & 4-Wheel Steer Angles
    TyreDiagnosticsApp    = 15u, // 4-Corner Tyre TPMS, Tread Thermal Readout, PSI Calibration & 3D Wheel Focus
    OsSettingsApp         = 16u, // Android 14 Vehicle OS Display, Sound, Wallpaper, Screensaver & Security
    Count                 = 17u,
};

enum class OsLifecyclePhase : uint8_t
{
    Boot        = 0u,
    LockScreen  = 1u,
    Active      = 2u,
    Screensaver = 3u,
    Count       = 4u,
};

enum class VehicleCustomizerSection : uint8_t
{
    ExteriorCabinLighting = 0u,
    AdaptiveAirSuspension = 1u,
    CabinSeatingLayout    = 2u,
    ExteriorPaintFinish   = 3u,
    Count                 = 4u,
};

enum class ExteriorHeadlampMode : uint8_t
{
    Off        = 0u,
    LowBeam    = 1u,
    MatrixAuto = 2u,
    LaserHigh  = 3u,
    Count      = 4u,
};

enum class SuspensionHeightPreset : uint8_t
{
    TrackLowered = 0u, // -20 mm aero lowered stance
    NormalRoad   = 1u, //   0 mm balanced grand-touring ride height
    RampLift     = 2u, // +30 mm nose/chassis clearance lift
    Count        = 3u,
};

enum class CabinSeatingPreset : uint8_t
{
    DriverSport     = 0u, // Bolstered 18-deg upright sport driving posture
    ExecutiveLounge = 1u, // 42-deg zero-gravity lounge recline + ottoman extension
    CargoFlatFold   = 2u, // Rear row folded flat (1,180 L luggage deck)
    CampRelax       = 3u, // Dual-row flat cabin lounge arrangement
    Count           = 4u,
};

enum class ArcadeGameSelection : uint8_t
{
    HighwayOutrun    = 0u, // Wangan 3D night highway traffic weaver + near-miss slipstream + twin nitro
    TougeDriftArena  = 1u, // Real slip-angle 3D ControlVehicle drift gymkhana & glowing clipping zones
    ParktronicSlalom = 2u, // Ultrasonic radar 3D precision slalom & target-bay parking challenge
    Count            = 3u,
};

enum class VehicleDriveProfile : uint8_t
{
    Comfort = 0u,
    Sport   = 1u,
    Track   = 2u,
    Drift   = 3u,
    Count   = 4u,
};

enum class CameraViewpointSource : uint8_t
{
    RearReverse   = 0u,
    FrontSplitter = 1u,
    QuarterWheel  = 2u,
    Count         = 3u,
};

enum class DashboardWidgetLayout : uint8_t
{
    CircularComplications    = 0u, // 8 Watch-Ultra circular liquid/radar/thermal/V2X/compass/SOS complications
    HorologicalComplications = 1u, // 16 Horological & Biometric Watch-Ultra complications (4x4 matrix)
    EvDynamicsCards          = 2u, // 6 EV Charging, Fuel/Oil Ring, Roll Clinometer & Liquid-Lightning tiles
    VehicleTelltaleGrid      = 3u, // 43 ISO glowing vehicle informational telltale lamps (9x5 matrix)
    BentoTelemetryCards      = 4u, // Dark-glass bento forecast curve, reaction bar, 3-wedge risk & recovery tiles
    HybridDriverDock         = 5u, // Compact left complications + right bento status tiles + transient alerts
    TransientPopupsOnly      = 6u, // Clean display; only 1-5s animated self-destructing warning/fuel/chat alerts
    Hidden                   = 7u, // All dashboard display widgets on standby
    Count                    = 8u,
};

enum class DashboardPopupKind : uint8_t
{
    FuelLowWarning        = 0u, // Amber liquid-wave fuel reserve toast (1-5s animated -> destroyed)
    CrewChatMessage       = 1u, // Cobalt-blue V2X / crew radio speech-bubble toast (1-5s animated -> destroyed)
    HazardProximityAlert  = 2u, // Crimson ring + warning triangle proximity toast (1-5s animated -> destroyed)
    TirePressureWarning   = 3u, // Amber acoustic/tick fan + triangle PSI toast (1-5s animated -> destroyed)
    EmergencySosReady     = 4u, // Chamfered double-border crimson SOS octagon toast (1-5s animated -> destroyed)
    RangeForecastAdvisory = 5u, // Bento lightning range/energy advisory toast (1-5s animated -> destroyed)
    Count                 = 6u,
};

enum class HmiTouchCommand : uint8_t
{
    None                       = 0u,
    SelectPageNavigation       = 1u,
    SelectPageDynamics         = 2u,
    SelectPageClimate          = 3u,
    SelectPageCamera           = 4u,
    SelectPageMedia            = 5u,
    SelectDriveComfort         = 6u,
    SelectDriveSport           = 7u,
    SelectDriveTrack           = 8u,
    SelectDriveDrift           = 9u,
    ToggleStabilityEsc         = 10u,
    ToggleTractionTcs          = 11u,
    ToggleAeroWing             = 12u,
    CycleClusterTheme          = 13u,
    DriverTempUp               = 14u,
    DriverTempDown             = 15u,
    PassengerTempUp            = 16u,
    PassengerTempDown          = 17u,
    FanSpeedStep               = 18u,
    ToggleSeatHeatLeft         = 19u,
    ToggleSeatHeatRight        = 20u,
    ToggleWindshieldHud        = 21u,
    CycleCameraSource          = 22u,
    RouteZoomIn                = 23u,
    RouteZoomOut               = 24u,
    ToggleMediaPlayback        = 25u,
    NextMediaTrack             = 26u,
    OpenAppLauncherGrid        = 27u,
    AndroidNavigateBack        = 28u,
    LaunchCarCustomizerApp     = 29u,
    LaunchEditorialFeedApp     = 30u,
    LaunchApplicationMarket    = 31u,
    LaunchArcadeGameApp        = 32u,
    LaunchAppearanceApp        = 33u,
    LaunchStorageFilesApp      = 34u,
    SelectCustomizerLighting   = 35u,
    SelectCustomizerSuspension = 36u,
    SelectCustomizerSeating    = 37u,
    CycleHeadlampMode          = 38u,
    ToggleDaytimeSignature     = 39u,
    ToggleWelcomeCarpet        = 40u,
    SelectAmbientSwatch0       = 41u,
    SelectAmbientSwatch1       = 42u,
    SelectAmbientSwatch2       = 43u,
    SelectAmbientSwatch3       = 44u,
    SelectAmbientSwatch4       = 45u,
    SelectRideHeightLow        = 46u,
    SelectRideHeightNormal     = 47u,
    SelectRideHeightLift       = 48u,
    ToggleAntiRollBar          = 49u,
    SelectSeatingSport         = 50u,
    SelectSeatingLounge        = 51u,
    SelectSeatingCargo         = 52u,
    SelectSeatingCamp          = 53u,
    SeatReclineDecrease        = 54u,
    SeatReclineIncrease        = 55u,
    SeatSlideForward           = 56u,
    SeatSlideRearward          = 57u,
    CycleSeatMassageMode       = 58u,
    FeedPreviousStory          = 59u,
    FeedNextStory              = 60u,
    FeedToggleLike             = 61u,
    FeedToggleBookmark         = 62u,
    FeedToggleReader           = 63u,
    MarketFilterAll            = 64u,
    MarketFilterDriving        = 65u,
    MarketFilterMedia          = 66u,
    MarketTriggerSlot0         = 67u,
    MarketTriggerSlot1         = 68u,
    MarketTriggerSlot2         = 69u,
    MarketTriggerSlot3         = 70u,
    MarketTriggerSlot4         = 71u,
    MarketTriggerSlot5         = 72u,
    ArcadeSteerLeft            = 73u,
    ArcadeSteerRight           = 74u,
    ArcadeTriggerBoost         = 75u,
    ArcadePlayAgain            = 76u,
    ThemeSelectCluster0        = 77u,
    ThemeSelectCluster1        = 78u,
    ThemeSelectCluster2        = 79u,
    ThemeSelectCluster3        = 80u,
    ThemeSelectCluster4        = 81u,
    ThemeCycleDashWidgets      = 82u,
    RadioStepStationDown       = 83u,
    RadioStepStationUp         = 84u,
    StorageSelectSlot0         = 85u,
    StorageSelectSlot1         = 86u,
    StorageSelectSlot2         = 87u,
    StorageSelectSlot3         = 88u,
    StorageSelectSlot4         = 89u,
    OpenRecentAppsOverview     = 90u,
    SelectHeadlampOff          = 91u,
    SelectHeadlampLow          = 92u,
    SelectHeadlampMatrix       = 93u,
    SelectHeadlampLaser        = 94u,
    SuspensionSoften           = 95u,
    SuspensionStiffen          = 96u,
    FeedSelectStory0           = 97u,
    FeedSelectStory1           = 98u,
    FeedSelectStory2           = 99u,
    FeedSelectStory3           = 100u,
    ArcadeSelectLane0          = 101u,
    ArcadeSelectLane1          = 102u,
    ArcadeSelectLane2          = 103u,
    OpenAndroidHomeScreen      = 104u,
    OpenAllAppsDrawer          = 105u,
    RideHeightDecrease         = 106u,
    RideHeightIncrease         = 107u,
    ToggleSuspensionBounceDemo = 108u,
    ArcadeSelectGameOutrun     = 109u,
    ArcadeSelectGameDrift      = 110u,
    ArcadeSelectGameSlalom     = 111u,
    ArcadeToggleGearReverse    = 112u,
    PreviousMediaTrack         = 113u,
    ToggleMediaShuffle         = 114u,
    ToggleMediaMute            = 115u,
    ToggleMediaRepeat          = 116u,
    LaunchMessagingApp         = 117u,
    MessengerSelectThread0     = 118u,
    MessengerSelectThread1     = 119u,
    MessengerSelectThread2     = 120u,
    MessengerSelectThread3     = 121u,
    MessengerSelectThread4     = 122u,
    MessengerSelectThread5     = 123u,
    MessengerSelectThread6     = 124u,
    MessengerSelectThread7     = 125u,
    MessengerToggleLightTheme  = 126u,
    MessengerCycleAccentTint   = 127u,
    MessengerCycleEmojiSymbol  = 128u,
    MessengerSendQuickMessage  = 129u,
    MessengerToggleVoiceCall   = 130u,
    MessengerToggleVideoCall   = 131u,
    MessengerCyclePhotoOffset  = 132u,
    SystemUnlockScreen         = 141u,
    SystemLockScreenNow        = 142u,
    SystemReplayBoot           = 143u,
    SystemToggleControlShade   = 144u,
    SystemWakeScreensaver      = 145u,
    SystemTriggerScreensaver   = 146u,
    SystemSelectHomePage0      = 147u,
    SystemSelectHomePage1      = 148u,
    SystemSelectHomePage2      = 149u,
    SystemOpenOsSettings       = 150u,
    SystemCycleWallpaper       = 151u,
    SystemCycleAnimSpeed       = 152u,
    SystemToggleMicroAnims     = 153u,
    SystemCycleScreensaverTime = 154u,
    SelectCustomizerPaint      = 155u,
    SelectPaintPreset0         = 156u,
    SelectPaintPreset1         = 157u,
    SelectPaintPreset2         = 158u,
    SelectPaintPreset3         = 159u,
    SelectPaintPreset4         = 160u,
    SelectPaintPreset5         = 161u,
    SelectPaintPreset6         = 162u,
    SelectPaintPreset7         = 163u,
    LaunchVehicleSensorsApp    = 164u,
    SensorsToggleXrayScan      = 165u,
    SensorsToggleOverheadView  = 166u,
    SensorsToggleDoorsLock     = 167u,
    SensorsToggleFrunkLatch    = 168u,
    SensorsToggleTailgateLatch = 169u,
    SensorsCycleParkAlert      = 170u,
    LaunchTyreDiagnosticsApp   = 171u,
    TyreSelectCorner0          = 172u,
    TyreSelectCorner1          = 173u,
    TyreSelectCorner2          = 174u,
    TyreSelectCorner3          = 175u,
    TyrePressureDecrease       = 176u,
    TyrePressureIncrease       = 177u,
    TyreResetCalibration       = 178u,
    DynamicsSelectGearPark     = 179u,
    DynamicsSelectGearReverse  = 180u,
    DynamicsSelectGearNeutral  = 181u,
    DynamicsSelectGearDrive    = 182u,
    DynamicsCycleRegenLevel    = 183u,
    DynamicsCycleSteerWeight   = 184u,
    AppearanceHudUp            = 185u,
    AppearanceHudDown          = 186u,
    LaunchPaintFinishApp       = 187u,
};

enum class HudTouchCommand : uint8_t
{
    None                   = 0u,
    ToggleFuelStationRoute = 1u,
    RefuelVehicleReserve   = 2u,
    AcknowledgeHazardAlert = 3u,
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct WheelInstrumentCorner
{
    float TreadTemperatureCelsius = 32.0f;  // [degC] - Ambient parked surface tread temperature
    float BrakeTemperatureCelsius = 36.0f;  // [degC] - Ambient parked brake rotor thermal reading
    float PressureBar             = 2.35f;  // [bar]  - Cold tyre inflation pressure
    float CombinedSlipRatio       = 0.0f;   // [0..1] - Normalized combined longitudinal/lateral slip
    float VerticalLoadNewtons     = 3400.0f;// [N]    - Static vertical contact load
};

struct NavigationTurnReading
{
    float       DistanceToTurnMeters = 280.0f; // [m]   - Distance until next maneuver
    float       TurnAngleDegrees     = 42.0f;  // [deg] - Positive = right turn, negative = left turn
    uint32_t    SpeedLimitKph        = 120u;   // [km/h]- Posted road speed limit
    float       LeadVehicleMeters    = 38.0f;  // [m]   - Radar lead-vehicle headway
    std::string NextStreetLabel      = "Grand Boulevard North";
    std::string EtaLabel             = "14 min";
};

struct AugmentedRealityHudReading
{
    bool  RoadCarpetEnabled           = true;   // [-]   - Projects perspective lane guidance chevrons onto road ahead
    float LaneCurveOffsetMeters       = 0.0f;   // [m]   - Lateral road curvature offset at 60 m horizon (+left, -right)
    bool  FuelStationNearby           = true;   // [-]   - Fuel station detected alongside road ahead
    float FuelStationForwardMeters    = 168.0f; // [m]   - Forward distance X to fuel station entrance
    float FuelStationLateralMeters    = -8.2f;  // [m]   - Lateral offset Y (-right side pit/station bay)
    bool  LeadVehicleDetected         = true;   // [-]   - Radar/vision target locked ahead in lane
    float LeadVehicleForwardMeters    = 75.0f;  // [m]   - Forward distance X
    float LeadVehicleLateralMeters    = 0.0f;   // [m]   - Lateral offset Y in vehicle frame
    float LeadVehicleClosingKph       = 0.0f;   // [km/h]- Relative speed
    bool  OncomingLaneThreatActive    = false;  // [-]   - Vehicle in opposing lane / wrong-way collision threat
    float OncomingForwardMeters       = 112.0f; // [m]   - Forward distance to oncoming vehicle
    float OncomingLateralMeters       = 2.6f;   // [m]   - Lateral offset Y of oncoming vehicle
    float OncomingTimeToCollisionSec  = 1.9f;   // [s]   - Estimated time to collision
    bool  AnimalCrossingActive        = false;  // [-]   - Bio-LiDAR animal detected crossing roadway ahead
    float AnimalForwardMeters         = 54.0f;  // [m]   - Forward distance X to crossing animal
    float AnimalLateralMeters         = 1.1f;   // [m]   - Live lateral position Y as animal crosses lane
    float AnimalStridePhase           = 0.0f;   // [rad] - Animation phase for bounding gait & LiDAR scan
};

struct HmiInteractiveConfiguration
{
    HmiPageCategory            ActivePage               = HmiPageCategory::AppLauncherHome;
    ClusterDesignTheme         ClusterTheme             = ClusterDesignTheme::SportChronoGForce;
    VehicleDriveProfile        DriveProfile             = VehicleDriveProfile::Sport;
    CameraViewpointSource      CameraSource             = CameraViewpointSource::RearReverse;
    bool                       WindshieldHudEnabled     = true;
    bool                       StabilityEscEnabled      = true;
    bool                       TractionTcsEnabled       = true;
    bool                       ActiveAeroEnabled        = true;
    bool                       MediaPlaying             = true;
    float                      DriverTempCelsius        = 20.5f; // [degC]
    float                      PassengerTempCelsius     = 21.5f; // [degC]
    uint32_t                   CabinFanLevel            = 3u;    // [0..7]
    uint32_t                   LeftSeatHeatLevel        = 1u;    // [0..3]
    uint32_t                   RightSeatHeatLevel       = 0u;    // [0..3]
    float                      SuspensionStiffness01    = 0.68f; // [0..1]
    float                      HudBrightness01          = 0.90f; // [0..1]
    float                      HudElevationOffset01     = 0.50f; // [0..1]
    float                      NavigationZoomLevel      = 1.0f;  // [0.5..2.5]
    uint32_t                   MediaTrackIndex          = 0u;
    float                      SoundstageBalanceX       = 0.0f;  // [-1..+1]
    float                      SoundstageFadeY          = -0.08f;// [-1..+1]
    HmiTouchCommand            HoveredCommand           = HmiTouchCommand::None;
    HudTouchCommand            HoveredHudCommand        = HudTouchCommand::None;
    DashboardWidgetLayout      WidgetLayout             = DashboardWidgetLayout::HybridDriverDock;
    float                      PopupLifetimeSeconds     = 3.5f;  // [1.0..5.0 s] before transient alert self-destructs
    bool                       FuelStationRouteActive   = false;
    bool                       HazardAlertDismissed     = false;
    float                      TouchPulse01             = 0.0f;  // [0..1]

    // Android Home & 3D ControlVehicle Studio parameters
    bool                       LauncherAllAppsOpen      = false;
    float                      VehicleStudioYawRad      = 0.0f;  // [rad] Interactive turntable yaw offset
    float                      VehicleStudioPitchRad    = 0.0f;  // [rad] Interactive turntable pitch offset

    // Android Application Suite interactive parameters
    VehicleCustomizerSection   CustomizerSection        = VehicleCustomizerSection::ExteriorCabinLighting;
    ExteriorHeadlampMode       HeadlampMode             = ExteriorHeadlampMode::MatrixAuto;
    bool                       DaytimeSignatureAmber    = false;
    bool                       WelcomeLightCarpetActive = true;
    uint8_t                    CabinAmbientColorIndex   = 0u;    // [0..4] Obsidian Ember / Ice Cyan / Solar Gold / Mint / Violet
    SuspensionHeightPreset     RideHeightPreset         = SuspensionHeightPreset::NormalRoad;
    float                      RideHeightMillimeters    = 0.0f;  // [-45..+65 mm] Continuous air-spring target height
    bool                       SuspensionBounceDemoActive = false;// Live pneumatic heave/pitch demonstration cycle
    float                      SuspensionHeaveMeters    = 0.0f;  // [m] Live smoothed + oscillating vertical chassis offset
    float                      SuspensionPitchRad       = 0.0f;  // [rad] Live pneumatic nose-lift / dive pitch angle
    float                      SuspensionBouncePhaseRad = 0.0f;  // [rad] Phase accumulator for active heave demonstration
    bool                       AntiRollFirmActive       = true;
    CabinSeatingPreset         SeatingPreset            = CabinSeatingPreset::DriverSport;
    float                      SeatReclineDegrees       = 20.0f; // [14..46 deg]
    float                      SeatSlideNormalized      = 0.50f; // [0..1]
    uint8_t                    SeatMassageMode          = 1u;    // [0=Off, 1=Wave, 2=Pulse]
    bool                       MediaShuffleEnabled      = false;
    bool                       MediaMuted               = false;
    bool                       MediaRepeatEnabled       = true;

    uint8_t                    FeedArticleIndex         = 0u;    // [0..3]
    bool                       FeedReaderExpanded       = false;
    uint8_t                    FeedLikedMask            = 0x02u;
    uint8_t                    FeedSavedMask            = 0x01u;

    uint8_t                    MarketCategoryIndex      = 0u;    // [0=All, 1=Driving, 2=Media]
    uint8_t                    MarketInstalledMask      = 0x05u; // Slots 0 & 2 pre-installed
    int8_t                     MarketDownloadingSlot    = -1;    // -1 = idle, [0..5] = active download
    float                      MarketDownloadProgress01 = 0.0f;  // [0..1]

    ArcadeGameSelection        ArcadeSelectedGame       = ArcadeGameSelection::HighwayOutrun;
    int8_t                     ArcadePlayerLane         = 1;     // [0=Left, 1=Center, 2=Right]
    float                      ArcadeLateralMeters      = 0.0f;  // [-4.8..+4.8 m] Continuous smooth lateral steering
    bool                       ArcadeRoundOver          = false;
    uint32_t                   ArcadeScorePoints        = 0u;
    uint32_t                   ArcadeBestPoints         = 1280u;
    uint8_t                    ArcadeShieldCount        = 3u;
    uint8_t                    ArcadeComboMultiplier    = 1u;    // [1..8x] Near-miss / drift / precision chain multiplier
    float                      ArcadeComboTimerSec      = 0.0f;
    float                      ArcadeNearMissFlashSec   = 0.0f;
    std::array<float, 3u>      ArcadeTrafficProgress01  { 0.10f, 0.46f, 0.78f };
    std::array<uint8_t, 3u>    ArcadeTrafficLane        { 0u, 2u, 0u };
    float                      ArcadeBonusOrbProgress01 = 0.30f;
    uint8_t                    ArcadeBonusOrbLane       = 1u;
    float                      ArcadeRoadScroll01       = 0.0f;
    float                      ArcadeBoostRemainingSec  = 0.0f;
    float                      ArcadeHitCooldownSec     = 0.0f;
    uint32_t                   ArcadeSpawnSeed          = 0x5A17C3u;

    // Game 1: Touge Drift Gymkhana 3D physics state
    float                      ArcadeDriftPosX          = 0.0f;
    float                      ArcadeDriftPosY          = -8.2f;
    float                      ArcadeDriftVelX          = 9.5f;
    float                      ArcadeDriftVelY          = 0.0f;
    float                      ArcadeDriftHeadingRad    = 0.18f;
    float                      ArcadeDriftSlipDeg       = 0.0f;
    int8_t                     ArcadeDriftSteerInput    = 0;     // [-1=Left, 0=Straight, +1=Right]
    uint8_t                    ArcadeDriftTargetZone    = 0u;    // [0..3] Active glowing apex clipping zone

    // Game 2: Parktronic Slalom & Precision Bay 3D physics state
    float                      ArcadeSlalomPosX         = -10.5f;
    float                      ArcadeSlalomPosY         = -2.8f;
    float                      ArcadeSlalomSpeedMps     = 4.2f;
    float                      ArcadeSlalomHeadingRad   = 0.22f;
    int8_t                     ArcadeSlalomSteerInput   = 0;
    bool                       ArcadeSlalomReverseGear  = false;
    uint8_t                    ArcadeSlalomStageIndex   = 0u;    // [0..2] Chicane / Alley / Hairpin Dock
    float                      ArcadeSlalomFrontProx01  = 0.25f; // [0=Far, 1=Close] Ultrasonic front radar
    float                      ArcadeSlalomRearProx01   = 0.15f; // [0=Far, 1=Close] Ultrasonic rear radar

    float                      RadioFrequencyMhz        = 98.4f;
    uint8_t                    StorageSelectedSlot      = 0u;    // [0..4]

    // 3-Column Messenger Application interactive parameters
    uint8_t                    MessengerSelectedThread  = 3u;    // [0..7] Default 3 = "Alamos Apartment"
    bool                       MessengerLightTheme      = false; // false = Dark Mode (#242526), true = Light Mode
    uint8_t                    MessengerAccentTintIndex = 0u;    // [0..4] 0 = #0084FF Messenger Azure Blue
    uint8_t                    MessengerEmojiIndex      = 0u;    // [0..3] Quick reaction symbol selector
    uint8_t                    MessengerSentMessageCount= 0u;    // Appended live outgoing messages in active thread
    uint8_t                    MessengerPhotoPageOffset = 0u;    // [0..2] Shared photo 4x3 gallery offset
    bool                       MessengerVoiceCallActive = false;
    bool                       MessengerVideoCallActive = false;
    float                      MessengerCallTimerSec    = 0.0f;

    // Android 14 Vehicle OS & 6-App Configurator Suite
    OsLifecyclePhase           LifecyclePhase           = OsLifecyclePhase::Active;
    float                      BootProgress01           = 1.0f;
    float                      LockSwipeProgress01      = 0.0f;
    bool                       ControlShadeOpen         = false;
    float                      ControlShadeSlide01      = 0.0f;
    float                      OsBrightness01           = 0.88f;
    float                      OsMediaVolume01          = 0.72f;
    uint8_t                    OsWallpaperIndex         = 0u;
    uint8_t                    OsAnimSpeedIndex         = 1u;
    bool                       OsMicroAnimsEnabled      = true;
    uint8_t                    OsScreensaverTimeIndex   = 1u;
    float                      OsIdleSeconds            = 0.0f;
    uint8_t                    HomePageIndex            = 0u;

    uint8_t                    PaintFinishIndex         = 0u;
    uint8_t                    PreviousPaintFinishIndex = 0u;
    std::array<float, 3u>      PaintWaveOriginMeters    { 0.0f, 0.35f, 0.0f };
    float                      PaintWaveRadiusMeters    = 12.0f;
    bool                       PaintWaveActive          = false;

    bool                       DoorsLocked              = true;
    bool                       FrunkOpen                = false;
    bool                       TailgateOpen             = false;
    bool                       SensorXrayActive         = true;
    bool                       SensorOverheadActive     = false;
    float                      SensorScanlineX          = -2.4f;
    float                      FrontAxleSteerDegrees    = 0.0f;
    float                      RearAxleSteerDegrees     = 0.0f;
    uint8_t                    ParkAlertSensitivity     = 1u;

    uint8_t                    SelectedTyreCorner       = 0u;
    std::array<float, 4u>      TyreTargetPressuresBar   { 2.5f, 2.5f, 2.7f, 2.7f };
    int32_t                    SelectedGearOverride     = 0;
    uint8_t                    RegenLevel               = 1u;
    uint8_t                    SteeringWeightIndex      = 1u;
};

struct VehicleInstrumentReading
{
    float                                SpeedKph                = 0.0f;    // [km/h] - Default 0 at startup
    float                                EngineRpm               = 0.0f;    // [rpm]  - Default 0 at startup
    float                                RedlineRpm              = 7200.0f; // [rpm]
    float                                MaximumRpm              = 8500.0f; // [rpm]
    int32_t                              ActiveGear              = 0;       // [-1=R, 0=N (Neutral default), 1..6]
    bool                                 ShiftInProgress         = false;
    float                                Throttle01              = 0.0f;    // [0..1]
    float                                Brake01                 = 0.0f;    // [0..1]
    float                                SteeringNormalized      = 0.0f;    // [-1..+1]
    float                                TurboBoostBar           = 0.0f;    // [bar]
    float                                EngineTorqueNm          = 0.0f;    // [N*m]  - Default 0 at startup
    float                                EnginePowerKw           = 0.0f;    // [kW]   - Default 0 at startup
    float                                CoolantTempCelsius      = 89.0f;   // [degC]
    float                                OilTempCelsius          = 94.0f;   // [degC]
    float                                FuelFraction01          = 0.78f;   // [0..1]
    float                                EstimatedRangeKm        = 342.0f;  // [km]
    float                                OdometerKm              = 1284.6f; // [km]
    float                                LongitudinalG           = 0.0f;    // [g]
    float                                LateralG                = 0.0f;    // [g]
    float                                ChassisPitchDegrees     = 0.0f;    // [deg]
    float                                ChassisRollDegrees      = 0.0f;    // [deg]
    float                                HeadingDegrees          = 0.0f;    // [deg]
    float                                AeroDownforceNewtons    = 0.0f;    // [N]
    bool                                 AbsIntervening          = false;
    bool                                 TcsIntervening          = false;
    bool                                 EscIntervening          = false;
    double                               ElapsedSeconds          = 0.0;     // [s]
    float                                DeltaSeconds            = 1.0f / 60.0f; // [s]
    std::array<WheelInstrumentCorner, 4> Corners                 {};        // [0=FL, 1=FR, 2=RL, 3=RR]
    NavigationTurnReading                Navigation              {};
    AugmentedRealityHudReading           AugmentedHud            {};
};

} // namespace Frontier::Components::Instrumentation
