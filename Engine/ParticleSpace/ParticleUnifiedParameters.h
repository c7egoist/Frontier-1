/*============================================================================================================================================
                                                      PARTICLEUNIFIEDPARAMETERS.H
============================================================================================================================================*/
// 🧩 Complete 1:1 C++20 parameter layout, GPU uniform ABI (240B Glob / 352B Sys / 80B Part), ColourRamp math, and 102-preset registry
// Reference: Experimental/FluidEditor/Engine/ParticleCore/{presets.js, engine.js, shaders.js, pe.js}

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/SimulationSpace/ForceFields/BoundedForceModel.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Frontier::ParticleSpace
{

//------------------------------------------------------------------------------------------------------------------------
//                                                       CONSTANTS
//------------------------------------------------------------------------------------------------------------------------

inline constexpr uint32_t kUnifiedPresetCount         = 102u; // [-] - Full ParticleEditor Final preset suite
inline constexpr uint32_t kUnifiedCategoryCount       = 15u;  // [-] - VFX categories across the 102 presets
inline constexpr uint32_t kMaximumRampStops           = 8u;   // [-] - Colour ramp stop slots matching GPU buffer
inline constexpr uint32_t kUnifiedShapeCount          = 20u;  // [-] - Procedural sprite & cutout shapes (0..19)
inline constexpr uint32_t kUnifiedGridSurfaceCount    = 17u;  // [-] - Procedural 3D object placer surfaces (0..16)
inline constexpr uint32_t kUnifiedRibbonSegmentLimit  = 20u;  // [-] - Ribbon history samples per trail particle

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class ParticleBlendModeOrdinal : uint8_t
{
    Alpha    = 0u, // [-] - Standard alpha blending
    Additive = 1u, // [-] - Additive emissive blending
};

enum class ParticleColourDriverOrdinal : uint32_t
{
    ModeDefault  = 0u,  // [-] - Preset-defined native attribute driver
    AgeFraction  = 1u,  // [-] - Normalized particle lifetime age/life
    AgeSeconds   = 2u,  // [s] - Raw elapsed age
    Speed        = 3u,  // [m/s] - Velocity magnitude |v|
    VerticalVel  = 4u,  // [m/s] - Velocity Y component
    Azimuth      = 5u,  // [-] - Orbital angle around release origin
    HeadingAngle = 6u,  // [-] - Horizontal velocity heading angle
    Distance     = 7u,  // [m] - Distance from release origin
    Height       = 8u,  // [m] - World elevation Y
    Noise3D      = 9u,  // [-] - 3D spatial value noise
    Seed         = 10u, // [-] - Per-particle deterministic hash
    SpinAngle    = 11u, // [-] - Normalized particle rotation angle
    CameraDist   = 12u, // [m] - Distance from camera
    Size         = 13u, // [m] - Particle visual radius
    Lifetime     = 14u, // [s] - Total particle lifetime
};

enum class ParticleColourWrapOrdinal : uint32_t
{
    Clamp  = 0u, // [-] - Clamp to [0, 1]
    Repeat = 1u, // [-] - Periodic fract wrap
    Mirror = 2u, // [-] - Ping-pong triangle wrap
};

enum class ParticleColourInterpOrdinal : uint32_t
{
    Linear  = 0u, // [-] - Piecewise linear interpolation
    Smooth  = 1u, // [-] - Smoothstep cubic interpolation
    Stepped = 2u, // [-] - Quantized nearest lower stop
};

enum class ParticleExecutionModeOrdinal : uint32_t
{
    Ballistic        = 0u,  // [-] - Standard ballistic / sprite / shield / mist
    PlanarCurl       = 1u,  // [-] - curlMode == 1
    SphericalCurl    = 2u,  // [-] - curlMode == 2
    BokehRibbon      = 3u,  // [-] - curlMode == 3 (tapered Catmull-Rom ribbons + bokeh heads + surface pour)
    OrbWeaveWeb      = 4u,  // [-] - webMode == 1
    DrapedCobweb     = 5u,  // [-] - webMode == 2
    ClothStrandBase  = 6u,  // [-] - dynMode 1..9 (packed 6..15 in Sys.Mol.x)
    MographGrid      = 13u, // [-] - gridMode 1..2 (3D Object Placer & Effector Grids)
    MudSplash        = 16u, // [-] - mudSplashMode 1..3
    Ferrofluid       = 17u, // [-] - ferroMode 1..2
    GroundFracture   = 18u, // [-] - crackMode 1..2
    HangingBeads     = 19u, // [-] - beadsMode 1..3
    SeedHead         = 20u, // [-] - seedHeadMode 1..2
    SoftBodyJelly    = 21u, // [-] - jellyMode 1..2
    FlareCounter     = 22u, // [-] - flareMode 1..2
    FireworkShow     = 23u, // [-] - fireworkMode 1..2
};

//------------------------------------------------------------------------------------------------------------------------
//                                                    NESTED STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct ParticleColourStop
{
    float                Position = 0.0f;                              // [-] - Normalized stop coordinate in [0, 1]
    std::array<float, 4> LinearRgba { 1.0f, 1.0f, 1.0f, 1.0f };        // [-] - Linear RGBA colour
};

struct ParticleColourRamp
{
    uint32_t                                        StopCount  = 2u;
    ParticleColourDriverOrdinal                     Driver     = ParticleColourDriverOrdinal::ModeDefault;
    float                                           MinRange   = 0.0f;
    float                                           MaxRange   = 1.0f;
    float                                           Repeat     = 1.0f;
    ParticleColourWrapOrdinal                       Wrap       = ParticleColourWrapOrdinal::Clamp;
    float                                           Phase      = 0.0f;
    ParticleColourInterpOrdinal                     Interp     = ParticleColourInterpOrdinal::Linear;
    std::array<ParticleColourStop, kMaximumRampStops> Stops    {};
};

struct ParticleTransitionParameters
{
    bool        Enabled    = false;
    std::string Wave       { "dissolve" }; // "dissolve" | "melt" | "glitch"
    std::string After      {};             // "" | "butterfly"
    int32_t     Assemble   = 0;            // 0 hold/burst | 1 rebuild shell | 2 stack column
    bool        Fragment   = false;
    float       HoldBase   = 0.5f;
    float       HoldSpread = 1.5f;
    float       BurstShare = 0.5f;
    float       ChildLife  = 1.2f;
    float       RadiusSpan = 3.0f;         // JS: transition.shell
};

struct ParticleBlackHoleParameters
{
    bool  Enabled        = false;
    float HorizonMeters  = 0.42f;
    float EinsteinRadius = 0.72f;
};

struct ParticleHeatShimmerParameters
{
    bool  Enabled      = false;
    float RadiusMeters = 1.8f;
    float Strength     = 0.018f;
    float Frequency    = 14.0f;
    float Rate         = 2.6f;
};

struct ParticleLocalAttractorParameters
{
    bool  Enabled        = false;
    float Strength       = 0.0f;
    float RadiusMeters   = 3.0f;
    float Swirl          = 0.0f;
    float SwallowRadiusM = 0.0f;
};

struct ParticleMagneticFieldParameters
{
    bool  Enabled      = false;
    float Strength     = 0.0f;
    float Guide        = 0.0f;
    float RadiusMeters = 3.0f;
};

struct ParticleWindLinkParameters
{
    bool  Present       = false;
    int32_t ForceIndex  = 0;
    bool  LocalOrigin   = false;
    float RadiusMeters  = 0.0f;
    float Strength      = 0.0f;
    float BearingDeg    = 0.0f;
};

//------------------------------------------------------------------------------------------------------------------------
//                                              UNIFIED 151-KEY PARAMETERS
//------------------------------------------------------------------------------------------------------------------------

/// Complete 1:1 C++20 representation of Experimental/FluidEditor/Engine/ParticleCore/presets.js (all 102 presets).
struct ParticleUnifiedParameters
{
    bool                     Visible          = true;
    uint32_t                 Species          = 0u;    // JS: kind (0 spark, 1 leaf, 2 smoke, 3 atom, 4 chem, 5 vfx, 6 boid)
    uint32_t                 Capacity         = 1200u;
    uint32_t                 ReleaseShape     = 0u;    // JS: emitShape (0 point, 1 sphere, 2 disc, 3 box, 4 boxSurface)
    uint32_t                 SpriteShape      = 0u;    // JS: shape (0..19)
    uint32_t                 LeafMode         = 0u;
    ParticleBlendModeOrdinal BlendMode        = ParticleBlendModeOrdinal::Additive;

    std::array<float, 3>     OriginMeters     { 0.0f, 0.5f, 0.0f };
    float                    RadiusMeters     = 0.15f;
    std::array<float, 3>     Direction        { 0.0f, 1.0f, 0.0f };
    float                    SpreadRadians    = 0.65f;
    std::array<float, 3>     BoxHalfMeters    { 0.6f, 0.6f, 0.6f };
    float                    SimDt            = 1.0f / 60.0f;

    float                    RatePerSecond    = 180.0f;
    uint32_t                 BurstCount       = 0u;
    float                    BurstEverySec    = 0.0f;
    bool                     BurstAtOrigin    = false;

    float                    SpeedMinMps      = 1.5f;
    float                    SpeedMaxMps      = 4.0f;
    float                    Drag             = 0.35f;
    float                    Gravity          = 1.0f;
    float                    LifeMinSec       = 1.0f;
    float                    LifeMaxSec       = 2.2f;
    float                    SizeStartMeters  = 0.08f;
    float                    SizeEndMeters    = 0.02f;
    float                    SizeScale        = 1.0f;
    float                    StreakThin       = 1.0f;

    float                    WindCoupling     = 0.5f;
    float                    Bounce           = 0.35f;
    float                    Buoyancy         = 0.0f;
    float                    Flutter          = 0.0f;
    float                    Damping          = 0.0f;

    // Colour & Ramp
    std::array<float, 4>     ColourA          { 1.0f, 0.85f, 0.45f, 1.0f };
    std::array<float, 4>     ColourB          { 1.0f, 0.2f, 0.05f, 0.0f };
    std::array<float, 4>     ColourC          { 0.5f, 0.5f, 0.5f, 1.0f };
    ParticleColourRamp       ColourRamp       {};

    // Molecular / Chemistry (Species 3..4)
    float                    Temperature      = 1.0f;
    float                    Epsilon          = 1.0f;
    float                    Sigma            = 0.35f;
    float                    ReactRate        = 0.3f;
    float                    ReactRadius      = 0.55f;
    float                    Dissociation     = 0.04f;
    float                    FractionA        = 0.5f;

    // Flocking Boids (Species 6)
    float                    BoidsSeparate    = 2.85f;
    float                    BoidsCohere      = 1.15f;
    float                    BoidsAlign       = 1.65f;
    float                    BoidsSpeed       = 3.4f;
    float                    SwarmRadiusM     = 1.4f;
    float                    PulseHz          = 0.0f;
    float                    PulseDepth       = 0.0f;

    // Curl Manifolds, Ribbons & Surface Pour
    uint32_t                 CurlMode         = 0u;
    float                    CurlFreq         = 0.85f;
    float                    CurlAmp          = 2.2f;
    float                    CurlRate         = 0.24f;
    uint32_t                 TrailMode        = 0u;
    float                    HeadScale        = 1.0f;
    uint32_t                 HeadStyle        = 0u;
    float                    EnvelopeRadiusM  = 1.75f; // JS: shellRadius
    uint32_t                 SurfaceSolid     = 0u;    // JS: objectShape
    uint32_t                 PulseMode        = 0u;
    uint32_t                 PulseAxis        = 0u;
    float                    PulseSpeed       = 0.34f;
    float                    PulseWidth       = 0.22f;

    // Spiderwebs
    uint32_t                 WebMode          = 0u;
    uint32_t                 WebSpokes        = 18u;
    uint32_t                 WebRings         = 14u;
    float                    WebSag           = 0.16f;
    float                    WebDew           = 0.85f;
    float                    WebSpinRate      = 1.0f;

    // Cloth, Strands & Flora (dynMode 1..9)
    uint32_t                 DynMode          = 0u;
    uint32_t                 DynRows          = 28u;
    uint32_t                 DynSegs          = 16u;
    float                    DynHeightM       = 2.4f;
    float                    DynSag           = 0.35f;
    float                    DynStiff         = 1.0f;
    uint32_t                 DynSub           = 0u;
    float                    DynTearThresh    = 0.0f;
    float                    DynWaveSpeed     = 2.2f;
    float                    DynAnemThick     = 1.0f;
    bool                     DynCurveDebug    = false;

    // Mograph / Effector Grids & 3D Object Placer
    uint32_t                 GridMode         = 0u;
    uint32_t                 GridSurface      = 0u;
    uint32_t                 GridShape        = 2u;
    uint32_t                 GridCols         = 24u;
    uint32_t                 GridRows         = 24u;
    uint32_t                 GridEffector     = 0u;
    float                    GridContrast     = 1.85f;
    float                    GridMinScale     = 0.10f;
    float                    GridMaxHeightM   = 0.95f;
    uint32_t                 GridBillboard    = 0u;
    std::array<float, 3>     SolidRotationDeg { 0.0f, 0.0f, 0.0f }; // JS: objRot
    uint32_t                 SolidSampleMode  = 0u;                 // JS: objSampleMode
    uint32_t                 SolidVisualStyle = 0u;                 // JS: objStyle
    bool                     ShowSolidBacking = true;               // JS: showObject
    std::string              CustomSolidId    {};                   // JS: customMeshId
    std::string              CustomSolidName  {};                   // JS: customMeshName

    // Placeable Effectors A & B
    SimulationSpace::ForceFields::EffectorVolumeParameters EffectorA {};
    SimulationSpace::ForceFields::EffectorVolumeParameters EffectorB {};
    bool                     EffectorBlend    = false;

    // Hanging Beads, Seed Heads, Soft-Body Jelly
    uint32_t                 BeadsMode        = 0u;
    uint32_t                 SeedHeadMode     = 0u;
    uint32_t                 JellyMode        = 0u;

    // Ferrofluid, Fracture, Mud Splashes
    uint32_t                 FerroMode        = 0u;
    uint32_t                 FerroSpikes      = 520u;
    float                    FerroMagnetSpeed = 1.35f;
    bool                     FerroMagnetFree  = false;
    uint32_t                 CrackMode        = 0u;
    float                    CrackSpeed       = 2.6f;
    float                    CrackDepth       = 0.44f;
    uint32_t                 MudSplashMode    = 0u;
    float                    CarSpeedMps      = 4.2f;
    float                    CarTrackRadiusM  = 3.15f;

    // Fireworks & Flares
    uint32_t                 FireworkMode     = 0u;
    float                    FireworkScale    = 2.6f;
    uint32_t                 FireworkShape    = 0u;
    std::string              FireworkText     { "FRONTIER" };
    uint32_t                 FlareMode        = 0u;

    // Arcs, Beams & Energy Shields
    int32_t                  ArcMode          = -1; // -1 disabled, 0..3 active arc modes
    uint32_t                 ArcCount         = 0u;
    float                    ArcBow           = 0.35f;
    float                    ArcHoldSec       = 0.18f;
    float                    ArcIntervalSec   = 0.32f;
    float                    ArcJitter        = 0.25f;
    bool                     ArcLoop          = true;
    float                    ArcRate          = 1.0f;
    bool                     ShowElectrodes   = false;
    uint32_t                 BeamMode         = 0u;
    float                    BeamPulse        = 6.0f;
    float                    BeamWidthM       = 0.048f;
    std::array<float, 3>     TargetPosMeters  { 4.0f, 1.0f, 0.0f };
    float                    TargetRadiusM    = 0.45f;
    uint32_t                 ShieldForm       = 0u;
    uint32_t                 ShieldMask       = 1u;
    float                    ShieldSpin       = 0.20f;
    float                    GlitchRate       = 14.0f;

    // Nested Optical / Field / Transition Blocks
    ParticleTransitionParameters     Transition    {};
    ParticleBlackHoleParameters      BlackHole     {};
    ParticleHeatShimmerParameters    HeatShimmer   {};
    ParticleLocalAttractorParameters LocalAttractor{};
    ParticleMagneticFieldParameters  MagneticField {};
};

//------------------------------------------------------------------------------------------------------------------------
//                                             GPU ABI STRUCTURES (EXACT SIZES)
//------------------------------------------------------------------------------------------------------------------------

/// Matches WGSL `Glob` / Slang `ParticleGlobalUniformBlock` byte-for-byte (240 bytes, 16-byte aligned).
struct alignas(16) ParticleGlobalUniformBlock
{
    std::array<float, 16> ViewProjMatrix  {};
    std::array<float, 4>  CamRight        { 1.0f, 0.0f, 0.0f, 0.0f };
    std::array<float, 4>  CamUp           { 0.0f, 1.0f, 0.0f, 0.0f };
    std::array<float, 4>  CamPos          { 0.0f, 3.0f, 8.0f, 0.0f };
    std::array<float, 4>  WindMin         { -6.0f, 0.0f, -6.0f, 0.0f };
    std::array<float, 4>  WindSize        { 12.0f, 8.0f, 12.0f, 0.0f };
    std::array<float, 4>  WindDim         { 24.0f, 12.0f, 24.0f, 0.0f };
    std::array<float, 4>  Timing          { 0.0f, 1.0f / 60.0f, 0.0f, 0.0f };
    std::array<float, 4>  Viz             { 1.0f, 1.0f, 0.0f, 0.0f };
    std::array<float, 4>  Swirl           { 0.0f, 0.5f, 0.5f, 0.0f };
    std::array<float, 4>  BallPosRadius   { 0.0f, 1.8f, 0.0f, 0.0f }; // w <= 0 inactive
    std::array<float, 4>  BallVelImpulse  { 0.0f, 0.0f, 0.0f, 1.0f };
};
static_assert(sizeof(ParticleGlobalUniformBlock) == 240u, "ParticleGlobalUniformBlock must remain 240 bytes.");

/// Matches WGSL `Sys` / Slang `ParticleUnifiedUniformBlock` byte-for-byte (352 bytes, 22 x float4).
struct alignas(16) ParticleUnifiedUniformBlock
{
    std::array<float, 4> Origin     {}; // 0
    std::array<float, 4> Dir        {}; // 1
    std::array<float, 4> Speed      {}; // 2
    std::array<float, 4> Life       {}; // 3
    std::array<float, 4> ColA       {}; // 4
    std::array<float, 4> ColB       {}; // 5
    std::array<float, 4> ColC       {}; // 6
    std::array<float, 4> Phys       {}; // 7
    std::array<float, 4> Phys2      {}; // 8
    std::array<float, 4> Phys3      {}; // 9
    std::array<float, 4> Phys4      {}; // 10
    std::array<float, 4> Mol        {}; // 11
    std::array<float, 4> Mol2       {}; // 12
    std::array<float, 4> Mol3       {}; // 13
    std::array<float, 4> Release    {}; // 14 (WGSL: emit)
    std::array<float, 4> Misc       {}; // 15
    std::array<float, 4> ColourCfg  {}; // 16
    std::array<float, 4> ColourCfg2 {}; // 17
    std::array<float, 4> Extra0     {}; // 18
    std::array<float, 4> Extra1     {}; // 19
    std::array<float, 4> Extra2     {}; // 20
    std::array<float, 4> Extra3     {}; // 21
};
static_assert(sizeof(ParticleUnifiedUniformBlock) == 352u, "ParticleUnifiedUniformBlock must remain 352 bytes.");

/// Matches WGSL `Part` / Slang `ParticleRecord` byte-for-byte (80 bytes, 5 x float4).
struct alignas(16) ParticleRecord
{
    std::array<float, 4> PosAge     { 0.0f, 0.0f, 0.0f, 0.0f }; // xyz = world pos (m), w = age (s)
    std::array<float, 4> VelLife    { 0.0f, 0.0f, 0.0f, 0.0f }; // xyz = velocity (m/s), w = lifetime (s)
    std::array<float, 4> Colour     { 1.0f, 1.0f, 1.0f, 1.0f }; // rgba linear colour
    std::array<float, 4> Metrics    { 0.05f, 0.0f, 0.0f, 0.0f };// x = size, y = angle/shape, z = spin/weight, w = seed/species
    std::array<float, 4> Auxiliary  { 0.0f, 0.0f, 0.0f, 0.0f }; // x = hold/normX, y = impact/normY, z = normZ, w = cubeH
};
static_assert(sizeof(ParticleRecord) == 80u, "ParticleRecord must remain 80 bytes.");

struct ParticleRuntimeStepInputs
{
    std::array<float, 3> OriginMeters      { 0.0f, 1.0f, 0.0f };
    float                DeltaSeconds      = 1.0f / 60.0f;
    float                SimTimeSeconds    = 0.0f;
    uint32_t             StepIndex         = 0u;
    uint32_t             Capacity          = 1200u;
    uint32_t             ReleaseCount      = 0u;
    uint32_t             RingHead          = 0u;
    uint32_t             SeedBase          = 0u;
    uint32_t             FireworkBurstIdx  = 0u;
    float                FireworkBurstX    = 0.0f;
    float                FireworkBurstZ    = 0.0f;
    bool                 CrackHitActive    = false;
    float                CrackHitX         = 0.0f;
    float                CrackHitZ         = 0.0f;
    float                CrackHitTimeSec   = -1.0f;
    bool                 PreseedCurtain    = false;
};

//------------------------------------------------------------------------------------------------------------------------
//                                           COLOUR RAMP, SIZING & UNIFORM PACKING
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] ParticleUnifiedParameters ConstructDefaultUnifiedParameters() noexcept;

/// Evaluates the packed colour ramp at normalized coordinate u (1:1 PE.evalColorRampAt).
[[nodiscard]] std::array<float, 4> EvaluateParticleColourRamp(
    const ParticleColourRamp& ramp,
    float normalizedCoordinate) noexcept;

/// Evaluates full attribute-driven particle colour (1:1 PE.evalParticleColorCPU / evalAttrColor).
[[nodiscard]] std::array<float, 4> EvaluateParticleAttributeColour(
    const ParticleUnifiedParameters& params,
    float defaultFactor,
    const std::array<float, 3>& worldPositionMeters,
    const std::array<float, 3>& velocityMps,
    float ageSeconds,
    float lifeSeconds,
    float sizeMeters,
    float seedReading,
    float angleRadians = 0.0f,
    const std::array<float, 3>& cameraPositionMeters = { 0.0f, 3.0f, 8.0f },
    float simTimeSeconds = 0.0f) noexcept;

/// Exact spline-radius-matched bokeh head radius (1:1 shaders.js / SoftwarePreviewEngine.js ribbon head parity).
[[nodiscard]] float EvaluateBokehHeadRadius(
    float particleSizeMeters,
    float sizeScale,
    float streakThin,
    float headScale) noexcept;

/// Resolves the packed execution mode code placed into `Sys.Mol.x` (0..23) (1:1 PE.fillSys).
[[nodiscard]] uint32_t ResolvePackedExecutionMode(const ParticleUnifiedParameters& params) noexcept;

/// Packs all 22 float4 slots of `ParticleUnifiedUniformBlock` byte-for-byte matching PE.fillSys().
[[nodiscard]] ParticleUnifiedUniformBlock PackUnifiedParticleUniforms(
    const ParticleUnifiedParameters& params,
    const ParticleRuntimeStepInputs& stepInputs) noexcept;

//------------------------------------------------------------------------------------------------------------------------
//                                              102-PRESET REGISTRY
//------------------------------------------------------------------------------------------------------------------------

struct ParticleUnifiedPresetEntry
{
    uint32_t                   Order      = 0u;
    std::string                Id         {};
    std::string                Name       {};
    std::string                Category   {};
    std::string                Group      {};
    std::string                Sublabel   {};
    std::string                Summary    {};
    ParticleUnifiedParameters  Parameters {};
    ParticleWindLinkParameters WindLink   {};
};

class ParticleUnifiedPresetRegistry
{
public:
    ParticleUnifiedPresetRegistry() noexcept = default;

    void Clear() noexcept { Presets.clear(); }

    /// Loads every `*.ParticleSpace` unified preset from `directoryPath`, sorted by `[Preset].Order`.
    [[nodiscard]] bool LoadFromDirectory(
        std::string_view directoryPath,
        std::string* outError = nullptr);

    [[nodiscard]] bool ParsePresetToml(
        std::string_view tomlText,
        ParticleUnifiedPresetEntry& outEntry,
        std::string* outError = nullptr) const;

    [[nodiscard]] std::span<const ParticleUnifiedPresetEntry> QueryPresets() const noexcept { return Presets; }
    [[nodiscard]] uint32_t QueryPresetCount() const noexcept { return static_cast<uint32_t>(Presets.size()); }
    [[nodiscard]] const ParticleUnifiedPresetEntry* FindById(std::string_view presetId) const noexcept;

private:
    std::vector<ParticleUnifiedPresetEntry> Presets {};
};

} // namespace Frontier::ParticleSpace
