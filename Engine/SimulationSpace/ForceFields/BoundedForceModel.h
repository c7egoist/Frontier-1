/*============================================================================================================================================
                                                          BOUNDEDFORCEMODEL.H
============================================================================================================================================*/
// 🧩 1:1 C++20 port of the 17 bounded particle force models, Ambient Wind, Fluid-to-Particle force adapter, and 3D Effector SDF volumes
// Reference: Experimental/FluidEditor/Engine/ParticleCore/ForceFieldCatalogue.js & ParticleEngineHost.js & shaders.js (effShapeSdf)

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/SimulationSpace/ForceFields/ForceModelTypes.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Frontier::SimulationSpace::ForceFields
{

//------------------------------------------------------------------------------------------------------------------------
//                                                       CONSTANTS
//------------------------------------------------------------------------------------------------------------------------

inline constexpr uint32_t kBoundedForceModelCount     = 17u; // [-] - Total bounded particle force models (0..16)
inline constexpr uint32_t kEffectorVolumeShapeCount   = 5u;  // [-] - Placeable effector SDF shapes (0..4)
inline constexpr uint32_t kMaximumBoundedGpuSources   = 64u; // [-] - Maximum bounded sources uploaded to GPU SSBO

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class BoundedForceContributionOrdinal : uint8_t
{
    AirStream    = 0u, // [m/s]   - Target velocity vector relaxed toward by aerodynamic particles (JS: "Flow")
    Acceleration = 1u, // [m/s^2] - Direct body acceleration vector (JS: "Accelerate")
    Damping      = 2u, // [1/s]   - Scalar exponential velocity attenuation rate (JS: "Damp")
};

enum class BoundedForceReachOrdinal : uint8_t
{
    Sphere = 0u, // [-] - Finite spherical reach
    Column = 1u, // [-] - Finite vertical cylinder reach
    Box    = 2u, // [-] - Oriented rectangular box reach
};

enum class BoundedForceFalloffOrdinal : uint8_t
{
    Smooth        = 0u, // [-] - (1 - q^2)^2
    Linear        = 1u, // [-] - 1 - q
    InverseSquare = 2u, // [-] - (1 - q^2) / (1 + 8 q^2)
    Uniform       = 3u, // [-] - 1 inside bounds, 0 outside (JS: "None")
};

enum class BoundedForceActivationOrdinal : uint8_t
{
    Always  = 0u, // [-] - Continuously active while enabled
    Window  = 1u, // [-] - Active within [Begins, Begins + Lasts] with optional Repeats
    Trigger = 2u, // [-] - Armed until TriggeredAtSeconds is assigned
};

enum class BoundedForceModelOrdinal : uint32_t
{
    WindGenerator  = 0u,  // [-] - Localized directional blower with gusts and curl eddies (JS: "WindGenerator")
    TwisterColumn  = 1u,  // [-] - Burgers-Rott swirl funnel with inflow and core updraft (JS: "Tornado")
    JetCorridor    = 2u,  // [-] - Focussed Venturi air tunnel (JS: "Jet")
    GustFront      = 3u,  // [-] - Advancing convective surge crest with leading-edge curl (JS: "GustFront")
    Microburst     = 4u,  // [-] - Descending shaft fanning radially along ground plane (JS: "Microburst")
    ThermalPlume   = 5u,  // [-] - Buoyant rising chimney with base entrainment (JS: "Thermal")
    WindPuff       = 6u,  // [-] - Compact Gaussian ellipsoid gust packet (JS: "Puff")
    BlastWave      = 7u,  // [-] - Expanding spherical pressure pulse ring (JS: "Blast")
    VehicleWake    = 8u,  // [-] - Counter-rotating trailing wake pair and slipstream (JS: "Wake")
    CurrentZone    = 9u,  // [-] - Steady laminar stream inside oriented box (JS: "Current")
    PointAttractor = 10u, // [-] - Radial pull with optional azimuthal swirl (JS: "Attractor")
    PointRepulsor  = 11u, // [-] - Radial exclusion dome (JS: "Repulsor")
    OrbitSpin      = 12u, // [-] - Pure azimuthal orbital acceleration (JS: "Orbit")
    LiftColumn     = 13u, // [-] - Vertical buoyancy chimney (JS: "Lift")
    MagneticDipole = 14u, // [-] - Toroidal dipole field-line acceleration (JS: "Magnetic")
    GravityWell    = 15u, // [-] - Bounded downward gravity override (JS: "Gravity")
    DragVolume     = 16u, // [-] - Viscous exponential braking volume (JS: "Drag")
};

enum class EffectorVolumeShapeOrdinal : uint32_t
{
    Sphere = 0u, // [-] - Sphere of radius ExtentMeters
    Box    = 1u, // [-] - Axis-aligned cube of half-extent ExtentMeters
    Torus  = 2u, // [-] - Ring of major radius ExtentMeters and tube 0.32 * ExtentMeters
    Disc   = 3u, // [-] - Flat disc of radius ExtentMeters and half-height 0.12 * ExtentMeters
    Cone   = 4u, // [-] - Cone of base radius ExtentMeters at -Y and apex at +Y
};

//------------------------------------------------------------------------------------------------------------------------
//                                                    DATA STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct AmbientWindParameters
{
    bool   Enabled           = false;   // [-]     - Ambient wind active switch
    bool   Bounded           = true;    // [-]     - Enforce smooth radial RegionRadiusMeters cutoff
    float  RegionRadiusMeters = 8.5f;   // [m]     - Horizontal radial cutoff when Bounded is true
    float  BearingDegrees    = 68.0f;   // [deg]   - Compass blow heading (0 = -Z, 90 = +X)
    float  SpeedMps          = 0.0f;    // [m/s]   - Base wind speed
    float  GustStrength      = 0.0f;    // [-]     - Fractional sinusoidal gust modulation
    float  GustFrequencyHz   = 0.14f;   // [Hz]    - Primary gust wave frequency
    float  Shear             = 0.14f;   // [1/km]  - Altitude speed gain per km
    float  VeerDegrees       = 6.0f;    // [deg/km]- Altitude bearing veer per km
    float  Turbulence        = 0.0f;    // [-]     - Curl eddy turbulence multiplier
    float  TurbulenceScaleM  = 2.2f;    // [m]     - Eddy noise length scale
    int32_t NoiseSeed        = 7331;    // [-]     - Deterministic gradient noise seed
    float  GroundHeightM     = 0.0f;    // [m]     - Reference floor Y elevation
    float  MesoscaleScaleM   = 16.0f;   // [m]     - Mesoscale meander wavelength
    float  MesoscaleStrength = 0.0f;    // [-]     - Mesoscale speed and heading meander amplitude
    bool   IncludeTurbulence = true;    // [-]     - Global field turbulence switch
};

struct BoundedForceSource
{
    std::string                   Token              {};                                      // [-]     - Unique source identifier
    BoundedForceModelOrdinal      ModelCode          = BoundedForceModelOrdinal::WindGenerator; // [-]   - Analytic bounded force model
    std::string                   Name               { "Wind Generator" };                    // [-]     - Display label
    bool                          Enabled            = true;                                  // [-]     - Evaluation switch
    std::array<float, 3>          CentreMeters       = { 0.0f, 0.0f, 0.0f };                  // [m]     - World-space centre
    BoundedForceReachOrdinal      Reach              = BoundedForceReachOrdinal::Column;      // [-]     - Finite spatial bound geometry
    float                         RadiusMeters       = 3.6f;                                  // [m]     - Spherical or cylindrical reach radius
    float                         RadiusYMeters      = 1.6f;                                  // [m]     - Vertical ellipsoid radius (WindPuff)
    float                         HeightMeters       = 5.5f;                                  // [m]     - Column or box vertical span
    float                         HalfXMeters        = 2.8f;                                  // [m]     - Box X half-extent
    float                         HalfZMeters        = 3.4f;                                  // [m]     - Box Z half-extent
    BoundedForceFalloffOrdinal    Falloff            = BoundedForceFalloffOrdinal::Smooth;    // [-]     - Radial attenuation curve
    BoundedForceActivationOrdinal Activation         = BoundedForceActivationOrdinal::Always; // [-]     - Temporal gating mode
    float                         BeginsSeconds      = 0.0f;                                  // [s]     - Window start time
    float                         LastsSeconds       = 0.0f;                                  // [s]     - Window active duration (0 = infinite)
    float                         RepeatsSeconds     = 0.0f;                                  // [s]     - Window cycle repeat period
    float                         RampInSeconds      = 1.0f;                                  // [s]     - Smoothstep ramp-in duration
    float                         RampOutSeconds     = 1.5f;                                  // [s]     - Smoothstep ramp-out duration
    bool                          TriggerArmed       = false;                                 // [-]     - True when TriggeredAtSeconds is valid
    float                         TriggeredAtSeconds = 0.0f;                                  // [s]     - Trigger launch timestamp

    // Model-specific physical parameters (matching ForceFieldCatalogue.js verbatim)
    float                         Strength           = 8.5f;                                  // [m/s | m/s^2 | 1/s] - Primary magnitude
    float                         BearingDegrees     = 72.0f;                                 // [deg]   - Horizontal heading
    float                         GustStrength       = 0.25f;                                 // [-]     - WindGenerator gust amplitude
    float                         GustFrequencyHz    = 0.18f;                                 // [Hz]    - WindGenerator gust frequency
    float                         Turbulence         = 0.42f;                                 // [-]     - WindGenerator curl turbulence
    float                         TurbulenceScaleM   = 2.2f;                                  // [m]     - WindGenerator eddy length scale
    float                         InnerRadiusMeters  = 0.85f;                                 // [m]     - Core / shaft / jet half-width
    float                         CollarRadiusMeters = 1.75f;                                 // [m]     - TwisterColumn upper flare radius
    float                         InflowMps          = 4.5f;                                  // [m/s]   - TwisterColumn / ThermalPlume radial pull
    float                         UpdraftMps         = 6.5f;                                  // [m/s]   - TwisterColumn vertical updraft
    float                         DowndraftMps       = 9.0f;                                  // [m/s]   - Microburst central downdraft
    float                         RingRadiusMeters   = 1.8f;                                  // [m]     - Microburst radial outflow ring peak
    float                         TrackBearingDeg    = 55.0f;                                 // [deg]   - TwisterColumn translation bearing
    float                         TrackSpeedMps      = 0.0f;                                  // [m/s]   - TwisterColumn translation speed
    float                         SpinSign           = 1.0f;                                  // [-]     - TwisterColumn handedness (+1 / -1)
    float                         LengthMeters       = 4.2f;                                  // [m]     - JetCorridor / VehicleWake length
    float                         FrontSpeedMps      = 1.8f;                                  // [m/s]   - GustFront advance speed
    float                         CrestDepthMeters   = 2.2f;                                  // [m]     - GustFront crest depth
    float                         HalfWidthMeters    = 4.0f;                                  // [m]     - GustFront / VehicleWake lateral half-span
    float                         LiftMps            = 2.2f;                                  // [m/s]   - WindPuff vertical loft
    float                         DriftFactor        = 0.35f;                                 // [-]     - WindPuff ambient advection ratio
    float                         InitialRadiusM     = 0.35f;                                 // [m]     - BlastWave start radius
    float                         ExpansionMps       = 2.6f;                                  // [m/s]   - BlastWave wavefront speed
    float                         ThicknessMeters    = 0.7f;                                  // [m]     - BlastWave wavefront thickness
    float                         CraftSpeedMps      = 10.0f;                                 // [m/s]   - VehicleWake craft speed
    float                         CirculationMps     = 2.4f;                                  // [m/s]   - VehicleWake tip circulation
    float                         SwirlAcceleration  = 4.8f;                                  // [m/s^2] - PointAttractor tangential swirl
    float                         SwallowRadiusM     = 0.12f;                                 // [m]     - PointAttractor core swallow radius
    float                         GuideRate          = 2.4f;                                  // [1/s]   - MagneticDipole field-line guide
};

struct BoundedForceActivationReading
{
    float Envelope   = 0.0f; // [-] - Temporal amplitude in [0, 1]
    float AgeSeconds = 0.0f; // [s] - Elapsed time since activation start
};

struct PreparedBoundedForce
{
    BoundedForceSource              Source          {};
    BoundedForceContributionOrdinal Contribution    = BoundedForceContributionOrdinal::AirStream;
    float                           Envelope        = 0.0f;
    float                           AgeSeconds      = 0.0f;
    std::array<float, 3>            ResolvedCentre  = { 0.0f, 0.0f, 0.0f };
    float                           BoundX          = 0.0f;
    float                           BoundZ          = 0.0f;
    float                           BoundSquared    = 0.0f;
};

struct BoundedForceFieldSample
{
    std::array<float, 3> AirStreamMps        = { 0.0f, 0.0f, 0.0f }; // [m/s]   - Combined ambient + bounded air velocity
    std::array<float, 3> AccelerationMps2    = { 0.0f, 0.0f, 0.0f }; // [m/s^2] - Combined direct acceleration
    float                DampingRatePerSec   = 0.0f;                 // [1/s]   - Combined scalar viscous damping rate
};

/// 64-byte GPU-aligned record for bounded particle force evaluation in BoundedForceEvaluation.slang.
struct alignas(16) BoundedForceGpuRecord
{
    float CentreRadius[4]   = { 0.0f, 0.0f, 0.0f, 3.0f }; // xyz = resolved centre (m), w = radius (m)
    float ModelReachBox[4]  = { 0.0f, 0.0f, 0.0f, 0.0f }; // x = modelCode, y = reach, z = falloff, w = envelope
    float MotionParamsA[4]  = { 0.0f, 0.0f, 0.0f, 0.0f }; // x = strength, y = bearingRad, z = height, w = ageSeconds
    float MotionParamsB[4]  = { 0.0f, 0.0f, 0.0f, 0.0f }; // x = innerRadius/halfX, y = collar/halfZ/swirl, z = inflow/length/lift, w = updraft/thickness
};
static_assert(sizeof(BoundedForceGpuRecord) == 64u, "BoundedForceGpuRecord must remain exactly 64 bytes.");

/// Placeable 3D Effector volume matching Experimental/FluidEditor/Engine/ParticleCore/shaders.js (effShapeSdf + evalGridParticle).
struct EffectorVolumeParameters
{
    bool                       Enabled      = false;                             // [-] - Active only when toggled ON
    EffectorVolumeShapeOrdinal Shape        = EffectorVolumeShapeOrdinal::Sphere;// [-] - 0 Sphere .. 4 Cone
    std::array<float, 3>       CentreMeters = { 0.0f, 1.5f, 0.0f };              // [m] - World-space effector position
    float                      SizeMeters   = 0.9f;                              // [m] - Volume radius / half-extent
};

struct EffectorDisplacementResult
{
    float                Weight          = 0.0f;                   // [-] - Combined smooth falloff weight in [0, 1]
    std::array<float, 3> DisplacedMeters = { 0.0f, 0.0f, 0.0f };   // [m] - Displaced 3D world position
};

//------------------------------------------------------------------------------------------------------------------------
//                                               CONSTRUCTION & ADAPTERS
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] BoundedForceContributionOrdinal QueryBoundedForceContribution(BoundedForceModelOrdinal modelCode) noexcept;
[[nodiscard]] std::string_view QueryBoundedForceTomlId(BoundedForceModelOrdinal modelCode) noexcept;
[[nodiscard]] bool ParseBoundedForceTomlId(std::string_view tomlId, BoundedForceModelOrdinal& outModelCode) noexcept;

/// Constructs a chamber-scale or macro-scale BoundedForceSource with exact ForceFieldCatalogue.js defaults.
[[nodiscard]] BoundedForceSource ConstructBoundedForceSource(
    BoundedForceModelOrdinal modelCode,
    bool chamberScale = true) noexcept;

/// Adapts a Fluid Studio 20-model ForceModelNode into a bounded particle force source (1:1 ParticleEngineHost.js).
[[nodiscard]] bool ConvertFluidForceToBoundedSource(
    const ForceModelNode& fluidForce,
    float simulationTimeSeconds,
    float floorElevationMeters,
    BoundedForceSource& outSource) noexcept;

//------------------------------------------------------------------------------------------------------------------------
//                                             CPU BIT-ACCURATE EVALUATION
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] float EvaluateBoundedFalloff(
    BoundedForceFalloffOrdinal falloff,
    float distanceMeters,
    float reachMeters) noexcept;

[[nodiscard]] BoundedForceActivationReading EvaluateBoundedActivation(
    const BoundedForceSource& source,
    float simulationTimeSeconds) noexcept;

[[nodiscard]] PreparedBoundedForce PrepareBoundedForceSource(
    const BoundedForceSource& source,
    const AmbientWindParameters& wind,
    float simulationTimeSeconds) noexcept;

/// Evaluates ambient wind with bounded radius cutoff, vertical shear/veer, gusts, mesoscale meander, and curl eddies.
void EvaluateAmbientWind(
    const AmbientWindParameters& wind,
    const std::array<float, 3>& worldPositionMeters,
    float simulationTimeSeconds,
    float cellSpanMeters,
    std::array<float, 3>& inOutAirStreamMps) noexcept;

/// Evaluates a single prepared bounded force source into airStream / acceleration / damping.
[[nodiscard]] bool EvaluatePreparedBoundedForce(
    const PreparedBoundedForce& prepared,
    const AmbientWindParameters& wind,
    const std::array<float, 3>& worldPositionMeters,
    float simulationTimeSeconds,
    BoundedForceFieldSample& inOutSample) noexcept;

/// Evaluates ambient wind plus all prepared bounded sources at one 3D sample point.
[[nodiscard]] BoundedForceFieldSample EvaluateBoundedForceField(
    const AmbientWindParameters& wind,
    std::span<const PreparedBoundedForce> preparedSources,
    const std::array<float, 3>& worldPositionMeters,
    float simulationTimeSeconds,
    float cellSpanMeters = 0.5f) noexcept;

/// Packs a PreparedBoundedForce into a 64-byte GPU record for BoundedForceEvaluation.slang.
[[nodiscard]] BoundedForceGpuRecord PackBoundedForceGpuRecord(const PreparedBoundedForce& prepared) noexcept;

//------------------------------------------------------------------------------------------------------------------------
//                                           3D EFFECTOR VOLUME SDF & DISPLACEMENT
//------------------------------------------------------------------------------------------------------------------------

/// Signed distance (metres) to a placeable Effector volume (negative inside; 1:1 effShapeSdf in shaders.js).
[[nodiscard]] float EvaluateEffectorVolumeSdf(
    const std::array<float, 3>& offsetMeters,
    EffectorVolumeShapeOrdinal shape,
    float sizeMeters) noexcept;

/// Smooth falloff weight [0, 1] inside an Effector volume (0 when disabled or size <= 0.01 m).
[[nodiscard]] float EvaluateEffectorWeight(
    const EffectorVolumeParameters& effector,
    const std::array<float, 3>& worldPositionMeters) noexcept;

/// Evaluates live Effectors A and B and computes the 3D normal + radial particle displacement (1:1 evalGridParticle).
[[nodiscard]] EffectorDisplacementResult EvaluateDualEffectorDisplacement(
    const EffectorVolumeParameters& effectorA,
    const EffectorVolumeParameters& effectorB,
    const std::array<float, 3>& anchorPositionMeters,
    const std::array<float, 3>& anchorNormal,
    float maxHeightMeters) noexcept;

} // namespace Frontier::SimulationSpace::ForceFields
