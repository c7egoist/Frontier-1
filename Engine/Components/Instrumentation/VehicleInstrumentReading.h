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
    ChronoDualDial            = 0u, // Classic motorsport swept radial tachometer + boost/thermal secondary dial
    HorizontalRibbonTach      = 1u, // GT3 / Formula wide linear-to-swept LED ribbon tachometer & giant gear readout
    MinimalistPerformanceHalo = 2u, // Dual luminous concentric halo rings + clean tabular EV/hybrid performance layout
    Count                     = 3u,
};

enum class HmiPageCategory : uint8_t
{
    RouteNavigation   = 0u, // GPU vector road network, animated Bezier route, compass & turn maneuvers
    VehicleDynamics   = 1u, // Drive modes, suspension stiffness, ESC/TCS/ABS, 4-wheel thermal chassis & torque curve
    CabinClimate      = 2u, // Dual-zone cabin temperature, animated Bezier cabin air streams, seat heat & HUD setup
    CameraTelemetry   = 3u, // Zero-readback GPU camera viewport + Ackermann Bezier guidelines + 4-ch oscilloscope
    MediaAcoustics    = 4u, // 24-band GPU audio spectrum analyzer, transport & 2D cabin soundstage balance
    Count             = 5u,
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

enum class HmiTouchCommand : uint8_t
{
    None                 = 0u,
    SelectPageNavigation = 1u,
    SelectPageDynamics   = 2u,
    SelectPageClimate    = 3u,
    SelectPageCamera     = 4u,
    SelectPageMedia      = 5u,
    SelectDriveComfort   = 6u,
    SelectDriveSport     = 7u,
    SelectDriveTrack     = 8u,
    SelectDriveDrift     = 9u,
    ToggleStabilityEsc   = 10u,
    ToggleTractionTcs    = 11u,
    ToggleAeroWing       = 12u,
    CycleClusterTheme    = 13u,
    DriverTempUp         = 14u,
    DriverTempDown       = 15u,
    PassengerTempUp      = 16u,
    PassengerTempDown    = 17u,
    FanSpeedStep         = 18u,
    ToggleSeatHeatLeft   = 19u,
    ToggleSeatHeatRight  = 20u,
    ToggleWindshieldHud  = 21u,
    CycleCameraSource    = 22u,
    RouteZoomIn          = 23u,
    RouteZoomOut         = 24u,
    ToggleMediaPlayback  = 25u,
    NextMediaTrack       = 26u,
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
    float TreadTemperatureCelsius = 68.0f; // [degC] - Live Pacejka surface tread temperature
    float BrakeTemperatureCelsius = 210.0f;// [degC] - Brake rotor thermal reading
    float PressureBar             = 2.35f; // [bar]  - Cold/hot tyre inflation pressure
    float CombinedSlipRatio       = 0.04f; // [0..1] - Normalized combined longitudinal/lateral slip
    float VerticalLoadNewtons     = 3400.0f;// [N]   - Instantaneous vertical contact load
};

struct NavigationTurnReading
{
    float       DistanceToTurnMeters = 280.0f; // [m]   - Distance until next maneuver
    float       TurnAngleDegrees     = 42.0f;  // [deg] - Positive = right turn, negative = left turn
    uint32_t    SpeedLimitKph        = 120u;   // [km/h]- Posted road speed limit
    float       LeadVehicleMeters    = 38.0f;  // [m]   - Radar lead-vehicle headway
    std::string NextStreetLabel      = "APEX CIRCUIT SECTOR 2";
    std::string EtaLabel             = "04:18 REM";
};

struct AugmentedRealityHudReading
{
    bool  RoadCarpetEnabled           = true;   // [-]   - Projects perspective lane guidance chevrons onto road ahead
    float LaneCurveOffsetMeters       = 0.0f;   // [m]   - Lateral road curvature offset at 60 m horizon (+left, -right)
    bool  FuelStationNearby           = true;   // [-]   - Fuel station detected alongside road ahead
    float FuelStationForwardMeters    = 168.0f; // [m]   - Forward distance X to fuel station entrance
    float FuelStationLateralMeters    = -8.2f;  // [m]   - Lateral offset Y (-right side pit/station bay)
    bool  LeadVehicleDetected         = true;   // [-]   - Radar/vision target locked ahead in lane
    float LeadVehicleForwardMeters    = 75.0f;  // [m]   - Forward distance X (e.g. "75 M AHEAD")
    float LeadVehicleLateralMeters    = 0.0f;   // [m]   - Lateral offset Y in vehicle frame
    float LeadVehicleClosingKph       = -8.0f;  // [km/h]- Relative speed (negative = closing)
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
    HmiPageCategory       ActivePage            = HmiPageCategory::VehicleDynamics;
    ClusterDesignTheme    ClusterTheme          = ClusterDesignTheme::ChronoDualDial;
    VehicleDriveProfile   DriveProfile          = VehicleDriveProfile::Sport;
    CameraViewpointSource CameraSource          = CameraViewpointSource::RearReverse;
    bool                  WindshieldHudEnabled  = true;
    bool                  StabilityEscEnabled   = true;
    bool                  TractionTcsEnabled    = true;
    bool                  ActiveAeroEnabled     = true;
    bool                  MediaPlaying          = true;
    float                 DriverTempCelsius     = 20.5f; // [degC]
    float                 PassengerTempCelsius  = 21.5f; // [degC]
    uint32_t              CabinFanLevel         = 4u;    // [0..7]
    uint32_t              LeftSeatHeatLevel     = 2u;    // [0..3]
    uint32_t              RightSeatHeatLevel    = 1u;    // [0..3]
    float                 SuspensionStiffness01 = 0.68f; // [0..1]
    float                 HudBrightness01       = 0.90f; // [0..1]
    float                 HudElevationOffset01  = 0.50f; // [0..1]
    float                 NavigationZoomLevel   = 1.0f;  // [0.5..2.5]
    uint32_t              MediaTrackIndex       = 0u;
    float                 SoundstageBalanceX    = 0.0f;  // [-1..+1]
    float                 SoundstageFadeY       = -0.08f;// [-1..+1]
    HmiTouchCommand       HoveredCommand        = HmiTouchCommand::None;
    HudTouchCommand       HoveredHudCommand     = HudTouchCommand::None;
    bool                  FuelStationRouteActive= false;
    bool                  HazardAlertDismissed  = false;
    float                 TouchPulse01          = 0.0f;  // [0..1]
};

struct VehicleInstrumentReading
{
    float                                SpeedKph                = 0.0f;    // [km/h]
    float                                EngineRpm               = 850.0f;  // [rpm]
    float                                RedlineRpm              = 7200.0f; // [rpm]
    float                                MaximumRpm              = 8500.0f; // [rpm]
    int32_t                              ActiveGear              = 1;       // [-1=R, 0=N, 1..6]
    bool                                 ShiftInProgress         = false;
    float                                Throttle01              = 0.0f;    // [0..1]
    float                                Brake01                 = 0.0f;    // [0..1]
    float                                SteeringNormalized      = 0.0f;    // [-1..+1]
    float                                TurboBoostBar           = 0.0f;    // [bar]
    float                                EngineTorqueNm          = 240.0f;  // [N*m]
    float                                EnginePowerKw           = 95.0f;   // [kW]
    float                                CoolantTempCelsius      = 89.0f;   // [degC]
    float                                OilTempCelsius          = 98.0f;   // [degC]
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
