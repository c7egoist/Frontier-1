/*============================================================================================================================================
                                                         TIEREDWORLDRENDERSEQUENCE.H
============================================================================================================================================*/
// 🧩 Dual-Engine Non-GI World Render Sequence (MatCap & OpenPbrDirect + WideTreeRayQuery Shadow Lab & BVH4 Specular Reflections)

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/GeometricRaster/Atmosphere/VolumetricCloudSequence.h"
#include "Engine/GeometricRaster/DirectLighting/LinearCosineLightIntegration.h"
#include "Engine/GeometricRaster/GlobalIllumination/SpecularReflectionSequence.h"
#include "Engine/GeometricRaster/GlobalIllumination/StokesContourIrradianceSequence.h"
#include "Engine/GeometricRaster/GlobalIllumination/SurfelRadiosityLatticeSequence.h"
#include "Engine/World/PortalSystem.h"
#include "Engine/MaterialSpace/CompactMaterialRegister.h"
#include "Engine/MaterialSpace/MaterialSurfaceLayer/BounceLayerSummary.h"
#include "Engine/SpatialAcceleration/ClusterPyramid.h"
#include "Engine/SpatialAcceleration/CompressedWideTree.h"
#include "Engine/SpatialAcceleration/WideBoundingTree.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace Frontier::GeometricRaster
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class WorldRenderTier : uint8_t
{
    Tier1GtxCalibrated    = 0u, // [-] - OpenPbrDirect + ContactPcss shadows + BVH/Sky reflections (Zero GI)
    Tier2RtxDeterministic = 1u, // [-] - OpenPbrDirect + WideTreeRayQuery shadows + BVH/Sky reflections (Zero GI)
};

enum class WorldRenderEngine : uint8_t
{
    MatCap                     = 0u, // [-] - Order 1: Studio MatCap Normal/Roughness Shading (Zero GI)
    OpenPbrDirect              = 1u, // [-] - Order 1: Standalone Direct OpenPBR + LTC + .ies + Deterministic Direct Shadows
    SurfelGi                   = 2u, // [-] - Order 2: Adaptive 3D Surfel GI + Hi-Z GTAO + 4-Tier Hybrid Direct + SVGF (Zero SDF)
    RealTimeGiHighEnd          = 3u, // [-] - Order 2: High-End CWBVH8 Real-Time GI + Temporal SVGF (Zero SDF)
    PathTracerGameRealtime     = 4u, // [-] - Order 3: Unified Deterministic Path Tracer (GameRealtime: Blue-Noise (0,m,2) + A-Trous + Reprojection)
    PathTracerSceneFinalRender = 5u, // [-] - Order 3: Unified Deterministic Path Tracer (SceneFinalRender: Exact progressive convergence)
};

enum class SurfelGiQualityTier : uint8_t
{
    LowStaticBaked  = 0u, // [-] - Low: Baked .Irradiance surfel lookup + Hi-Z GTAO
    MidDynamicHiZ   = 1u, // [-] - Mid: Dynamic adaptive 3D Surfel GI + Hi-Z GTAO + bent normals
    HighFullDynamic = 2u, // [-] - High: High-density dynamic Surfel GI + glossy CWBVH8 specular GI + SVGF
};

enum class RealTimeGiCandidate : uint8_t
{
    StokesContour   = 0u, // [-] - Candidate 1: Closed-form Stokes contour + virtual diffuse bounce patches
    SurfelRadiosity = 1u, // [-] - Candidate 2: Adaptive 3D Surfel Radiosity GI
};

enum class SurfelReflectionMode : uint8_t
{
    GlossyHalfResRis = 0u, // [-] - Half-res 2x2 blue-noise M=4 GGX RIS + full-res BRDF denoiser (P3 default)
    BvhDirectFullRes = 1u, // [-] - Full-res 1-ray direct CWBVH8 mirror/lobe reflection (zero Pass 4d denoise overhead)
    SurfelCacheFast  = 2u, // [-] - 0-ray 3D Surfel SH1 directional specular cache (fastest low-end mode)
};

enum class SurfelDirectLightingMode : uint8_t
{
    HybridFourTier      = 0u, // [-] - 4-Tier Deterministic Hybrid: Dedicated Sun + Near Top-4 + CubeGridPodAtlas + StaticToroidalClipmap (default)
    ExactDirectAll      = 1u, // [-] - Dedicated Sun + Exact Near Top-4 Local Lights (disables mid/far pod/clipmap substitution for A/B reference)
    SunAndAnalytical    = 2u, // [-] - Dedicated Sun ray + analytical LTC/IES + baked Pods/Clipmap + GTAO micro-shadows (ultra-fast GTX mode)
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct WorldRenderConfiguration
{
    WorldRenderEngine                     Engine                 = WorldRenderEngine::OpenPbrDirect;
    SolarShadowAlgorithm                  ShadowAlgorithm        = SolarShadowAlgorithm::WideTreeRayQuery;
    SpecularReflectionSource              ReflectionSource       = SpecularReflectionSource::WideTreeRaytrace;
    SurfelReflectionMode                  SurfelReflectionMethod = SurfelReflectionMode::GlossyHalfResRis;
    SurfelDirectLightingMode              SurfelDirectLighting   = SurfelDirectLightingMode::HybridFourTier;
    RealTimeGiCandidate                   GiCandidate         = RealTimeGiCandidate::SurfelRadiosity;
    SurfelGiQualityTier                   SurfelGiTier        = SurfelGiQualityTier::MidDynamicHiZ;
    uint32_t                              DebugChannel           = 0u;   // [0..37] - 0=Lit, 1..16=Modular, 17..22=Nanite, 23..27=UnifiedLight, 28=HiZGtaoVis, 29=HiZGtaoBentN, 30..37=SurfelGI Modes 1..8
    UnifiedLightingMode                   LightingMode           = UnifiedLightingMode::UnifiedAll3;
    LightClipmapScalePreset               LightClipmapScale      = LightClipmapScalePreset::Auto;
    bool                                  AutoBakeStaticClipmap  = true;  // [-]    - Automatically re-bake dirty static clipmap slabs on static edit or toroidal scroll
    float                                 NaniteLightErrorBudget = 0.24f; // [rad]  - Dynamic agglomerative light BVH split budget
    float                                 StaticClipmapErrorGate = 0.18f; // [-]    - Static toroidal clipmap high-error cell promotion gate
    float                                 LightErrorHeatmapGain  = 8.0f;  // [x]    - Amplification factor for DebugChannel 23 (Error x8)
    bool                                  ReflectionsEnabled     = true;  // [-]    - Specular reflection toggle
    bool                                  RaytracingEnabled      = true;  // [-]    - Hardware/BVH raytracing toggle
    bool                                  HiZGtaoEnabled         = true;  // [-]    - Hi-Z GTAO screen-space horizon AO + bent normals
    float                                 HiZGtaoStrength        = 1.0f;  // [x]    - Hi-Z GTAO occlusion strength multiplier [0..2]
    uint32_t                              HiZGtaoSliceCount      = 4u;    // [cnt]  - Hi-Z GTAO directional slices [2..8]
    uint32_t                              HiZGtaoStepsPerSide    = 4u;    // [cnt]  - Hi-Z GTAO horizon march steps per side [2..8]
    float                                 HiZGtaoSearchRadiusM   = 0.85f; // [m]    - Hi-Z GTAO world-space search radius [0.25..3.0]
    float                                 SurfelGiIntensity      = 1.0f;  // [x]    - Surfel GI indirect bounce intensity [0..2.5]
    float                                 SurfelMaxTraceDistanceM = 18.0f; // [m]   - Surfel hemisphere BVH gather reach [4..64]
    uint32_t                              SurfelGiRenderMode      = 0u;    // [0..8] - Adaptive 3D Surfel GI Diagnostic/Render Mode: 0=Full, 1=GI, 2=Shadows, 3=Direct, 4=Discs, 5=Refl, 6=Coverage, 7=Split, 8=LOD
    bool                                  SurfelFreezeRadiosity   = false; // [-]    - Freeze Pass 2b surfel radiosity integration (0 ms GI compute)
    bool                                  SurfelContactRayEnabled = true;  // [-]    - Short-range CWBVH8 sub-surfel crevice contact AO ray
    float                                 SurfelContactRayRangeM  = 0.42f; // [m]    - Short-range crevice contact ray reach [0..1.5]
    bool                                  SurfelDynamicSceneMode  = false; // [-]    - Dynamic scene responsiveness mode (faster history decay)
    float                                 SurfelReflectionStrength = 1.0f; // [x]    - Hybrid CWBVH8 glossy/clearcoat reflection multiplier [0..2]
    float                                 SurfelShadowSoftness    = 1.0f;  // [x]    - Area/emissive penumbra softness multiplier [0.2..2.5]
    float                                 SurfelSplitRatio        = 0.50f; // [0-1]  - Mode 7 split-screen wipe position [0.05..0.95]
    float                                 SurfelLodDetail         = 1.0f;  // [x]    - Adaptive Nanite-style Surfel LOD detail multiplier [0.25..2.0]
    float                                 SurfelBaseSpacingM      = 0.24f; // [m]    - Adaptive Surfel finest lattice spacing [0.10..0.60]
    uint32_t                              SurfelWarmupBounces     = 8u;    // [cnt]  - Initial multi-bounce warmup sweeps on scene load [2..12]
    uint32_t                              EmissiveShadowRayBudget = 2u;   // [cnt]  - Emissive shadow/visibility ray budget [1..8]
    uint32_t                              MatcapChannelIndex     = 0u;    // [idx]  - MatCap channel: 0=Clay, 1=Ceramic, 2=Metallic, 3=Normal
    uint32_t                              MatcapShadowIndex      = 1u;    // [0..2] - MatCap shadow mode: 0=None, 1=Contact, 2=Soft
    bool                                  MatcapCavityEnabled    = true;  // [-]    - MatCap crevice & ridge cavity shading toggle
    float                                 MatcapCavityStrength   = 1.0f;  // [0-2]  - MatCap cavity contrast multiplier
    float                                 MatcapRimGain          = 0.35f; // [0-1]  - MatCap grazing rim boost [0..1]
    uint32_t                              QualityTier            = 1u;    // [0..4] - Quality tier
    uint32_t                              PathTraceSamples       = 4u;    // [spp]  - Progressive/realtime sample batch when Order 3 is active
    uint32_t                              PathTraceTargetSpp     = 0u;    // [spp]  - Convergence target for progressive PT (0 = continuous, no cap)
    uint32_t                              PathTraceMaxBounces    = 3u;    // [cnt]  - Path tracer maximum bounce depth [1..8]
    uint32_t                              SmrtShadowRays         = 4u;    // [cnt]  - SMRT quadratic shadow ray count [1..8]
    uint32_t                              SmrtMarchSteps         = 10u;   // [cnt]  - SMRT quadratic march steps per ray [4..16]
    float                                 SkyFillGain            = 1.0f;  // [x]    - Sky dome fill gain multiplier [0..3.0]
    float                                 ExposureGain           = 1.0f;  // [x]    - Final ACES display exposure gain [0.0625..16.0]
    float                                 PostProcessSaturation  = 1.0f;  // [x]    - Post-process colour saturation [0.0..2.0]
    float                                 PostProcessContrast    = 1.0f;  // [x]    - Post-process tonal contrast [0.5..2.0]
    float                                 PostProcessVignette    = 0.0f;  // [0-1]  - Post-process optical vignette darkening [0.0..1.0]
    float                                 PostProcessBloomIntensity = 0.0f; // [0-2] - Post-process highlight glow shoulder [0..2.0]
    float                                 ChromaticAberrationAmount = 0.0f; // [0-1] - Radial RGB dispersion amount [0..1.0]
    bool                                  ChromaticRadialFalloff    = true; // [-]   - Radial edge weighting for chromatic fringe
    float                                 FilmGrainAmount           = 0.0f; // [0-1] - Luminance-weighted film grain strength [0..1.0]
    float                                 FilmGrainSize             = 1.0f; // [px]  - Film grain texel scale [0.5..3.0]
    bool                                  FilmGrainColor            = false;// [-]   - Independent RGB dye grain vs monochrome silver
    float                                 FilmGrainLumaWeight       = 0.65f;// [0-1] - Midtone/shadow weighting of grain [0..1.0]
    float                                 LensDistortionK1          = 0.0f; // [-]   - Barrel (<0) / pincushion (>0) radial warp [-0.5..0.5]
    float                                 LensDistortionScale       = 1.0f; // [x]   - Post-warp zoom compensation [0.5..1.5]
    float                                 ScanlinesAmount           = 0.0f; // [0-1] - CRT scanline & phosphor mask strength [0..1.0]
    float                                 ScanlinesDensity          = 1.0f; // [x]   - Scanline vertical frequency multiplier [0.25..4.0]
    float                                 SharpenAmount             = 0.0f; // [0-2] - Unsharp-mask edge contrast boost [0..2.0]
    float                                 SharpenRadius             = 1.0f; // [px]  - Unsharp-mask sample radius [0.5..3.0]
    float                                 SharpenThreshold          = 0.02f;// [0-1] - Edge luma delta threshold [0..0.25]
    float                                 HeatShimmerAmount         = 0.0f; // [0-1] - Rising-air thermal UV refraction [0..1.0]
    float                                 HeatShimmerSpeed          = 1.2f; // [Hz]  - Thermal plume upward speed [0..5.0]
    float                                 HeatShimmerScale          = 1.0f; // [x]   - Thermal eddy spatial frequency [0.2..4.0]
    float                                 GlitchAmount              = 0.0f; // [0-1] - Digital scanblock tear & channel split [0..1.0]
    float                                 GlitchBlockSize           = 16.0f;// [px]  - Digital tear block height [2..64]
    float                                 GlitchColorSplit          = 0.35f;// [0-1] - Glitch RGB channel separation [0..1.0]
    float                                 RainbowIntensity          = 0.0f; // [0-2] - Antisolar primary/secondary spectral bow gain [0..2.0]
    float                                 RainbowPrimaryRadiusDeg   = 42.0f;// [deg] - Antisolar primary rainbow cone angle [36..48]
    float                                 RainbowSecondaryStrength  = 0.35f;// [0-1] - Secondary 51-deg bow relative intensity [0..1.0]
    bool                                  MotionBlurEnabled      = false; // [-]    - GPU post-process motion blur pass toggle
    uint32_t                              MotionBlurStyleIndex   = 0u;    // [idx]  - 0=CameraVelocity, 1=DirectionalShutter, 2=RadialZoom
    float                                 MotionBlurShutterAngleDeg = 180.0f; // [deg] - Rotary camera shutter angle [1..360]
    float                                 MotionBlurIntensity    = 1.0f;  // [x]    - Motion blur strength multiplier [0.0..2.5]
    float                                 MotionBlurMaxRadiusPx  = 24.0f; // [px]   - Maximum blur streak radius in pixels [2..48]
    uint32_t                              MotionBlurSampleCount  = 12u;   // [cnt]  - Velocity gather sample taps [4..16]
    float                                 MotionBlurDirectionalAngleRad = 0.0f; // [rad] - Directional shutter blur angle
    float                                 MotionBlurVelocityUvOverrideX = 0.0f; // [uv] - Optional deterministic velocity override X
    float                                 MotionBlurVelocityUvOverrideY = 0.0f; // [uv] - Optional deterministic velocity override Y
    bool                                  NaniteLodEnabled       = true;  // [-]    - Viewport traces the per-camera Cluster LOD cut
    float                                 NanitePixelError       = 1.25f; // [px]   - Screen-space error budget driving the monotonic LOD cut
    int32_t                               NaniteForcedLodLevel   = -1;    // [lvl]  - -1 = automatic cut, >= 0 = force exact pyramid level
    bool                                  NaniteWireframeOverlay = false; // [-]    - Analytical triangle edge wireframe overlay across active view
    uint32_t                              SelectedClusterInstanceIndex = UINT32_MAX;          // [idx] - Highlighted ClusterInstances[] index (UINT32_MAX => none)
    Mathematics::Scalar3D                 SelectionOutlineColor        { 1.00f, 0.58f, 0.08f }; // [rgb] - Linear/sRGB-calibrated selection silhouette color
    float                                 SelectionOutlineWidthPx      = 2.0f;                // [px]  - Silhouette outline thickness in pixels [1..3]
};

// Pixel-exact GPU Object-ID + Linear-Depth pick result (Unreal HitProxy / Blender GPU-ID architecture)
struct GpuViewportPickResult
{
    bool     Valid                = false;       // [-]   - True when GPU ID/depth buffer was read back cleanly
    bool     Hit                  = false;       // [-]   - True when a scene cluster instance was hit (false = Sky)
    bool     UsedNeighborhoodPick = false;       // [-]   - True when resolved via 5x5 spiral tolerance around cursor
    uint32_t ClusterInstanceIndex = UINT32_MAX;  // [idx] - Exact Scene.ClusterInstances[] index
    float    DepthMeters          = 1.0e6f;      // [m]   - Linear view/ray hit depth in meters
    float    WorldHitX            = 0.0f;        // [m]   - World-space hit position X (exact when available)
    float    WorldHitY            = 0.0f;        // [m]   - World-space hit position Y
    float    WorldHitZ            = 0.0f;        // [m]   - World-space hit position Z
    uint32_t SampledPixelX        = 0u;          // [px]  - Pixel coordinate that produced the hit
    uint32_t SampledPixelY        = 0u;          // [px]  - Pixel coordinate that produced the hit
    float    ReadbackMs           = 0.0f;        // [ms]  - End-to-end GPU readback latency for this click
};

struct CockpitDisplaySurfaceSpec
{
    bool                 Enabled          = false;                  // [-]   - Activates display surface sampling / optical composite
    bool                 AdditiveOptical  = false;                  // [-]   - True for windshield additive optical glass HUD
    Mathematics::Axis3D  OriginWorld      { 0.0f, 0.0f, 0.0f };     // [m]   - World bottom-left corner of display rectangle
    Mathematics::Axis3D  RightAxisWorld   { 1.0f, 0.0f, 0.0f };     // [-]   - Unit vector from left (u=0) to right (u=1)
    Mathematics::Axis3D  UpAxisWorld      { 0.0f, 0.0f, 1.0f };     // [-]   - Unit vector from bottom (v=0) to top (v=1)
    float                WidthMeters      = 0.36f;                  // [m]   - Physical width along RightAxisWorld
    float                HeightMeters     = 0.20f;                  // [m]   - Physical height along UpAxisWorld
    float                LuminanceGain    = 1.65f;                  // [x]   - Linear HDR screen emission multiplier
    uint32_t             WidthPx          = 0u;                     // [px]  - Texture region width in CockpitDisplayAtlasRgba8
    uint32_t             HeightPx         = 0u;                     // [px]  - Texture region height in CockpitDisplayAtlasRgba8
    uint32_t             TexelOffset      = 0u;                     // [idx] - Starting uint32 RGBA8 offset inside CockpitDisplayAtlasRgba8
};

struct WorldSceneSpecification
{
    std::vector<RigidClusterInstance>                           ClusterInstances    {};
    MaterialSpace::CompactMaterialRegister                      MaterialRegister    {};
    std::vector<MaterialSpace::BounceSlabEntry>                 BounceSummaries     {};
    SpatialAcceleration::WideBoundingTree                       SceneTree           {};
    SpatialAcceleration::CompressedWideTree                     CompressedSceneTree {}; // 64 B quantized 4-wide BVH4 (Order 2 & 3)
    std::vector<DirectPointLightSpec>                           PointLights         {};
    std::vector<PhotometricPointRadiator>                        PhotometricRadiators {};
    std::vector<Codecs::ResampledPhotometricProfile>            PhotometricProfiles {};
    SolarDirectionalSource                                      Sun                 {};
    std::vector<PolygonalAreaQuadLight>                         AreaLights          {};
    uint64_t                                                    StaticLightGeneration  = 1ull; // [gen] - Incremented ONLY when static lights change (triggers toroidal clipmap re-bake)
    uint64_t                                                    DynamicLightGeneration = 1ull; // [gen] - Incremented on dynamic light edits/motion (0 static clipmap invalidation)
    Mathematics::LinearRGB                                      SkyRadiance         { 0.15f, 0.21f, 0.32f };
    WorldAtmosphereConfiguration                                Atmosphere          {};

    // Live dynamic cockpit & HUD display atlas: [0]=In-Car HMI, [1]=Dashboard Cluster, [2]=Windshield Glass HUD, [3]=On-Screen Overlay HUD
    std::array<CockpitDisplaySurfaceSpec, 4u>                   CockpitDisplays                 {};
    std::vector<uint32_t>                                       CockpitDisplayAtlasRgba8        {};
    uint64_t                                                    CockpitDisplayAtlasGeneration   = 0ull;
    uint32_t                                                    CockpitDisplayGpuOwnedSlotsMask = 0u; // Bitmask of slots written directly on GPU (e.g. bit 0=HMI, bit 1=Cluster)

    // Exact multi-world 2D planar portals (Rectangle / Circle / Hexagon / RegularPolygon / CustomCutout)
    std::vector<World::PortalPairSpecification>                 Portals                       {};
};

struct WorldRenderOutput
{
    uint32_t                            WidthPx            = 0u;   // [px]    - Viewport width
    uint32_t                            HeightPx           = 0u;   // [px]    - Viewport height
    WorldRenderTier                     ActiveTier         = WorldRenderTier::Tier2RtxDeterministic;
    WorldRenderEngine                   ActiveEngine       = WorldRenderEngine::OpenPbrDirect;
    std::size_t                         SdfAllocatedBytes  = 0u;   // [bytes] - Must equal 0 for Order 1 & RealTimeGiHighEnd
    std::vector<Mathematics::LinearRGB> CompositeLinearHdr {};     // [cd/m2] - Final Direct + Indirect GI + Specular + Glass HDR
    std::vector<Mathematics::LinearRGB> IndirectGiLinearHdr{};     // [cd/m2] - Isolated diffuse + emissive GI component (Order 2)
    std::vector<uint8_t>                DisplayRgba8       {};     // [rgba8] - ACES filmic + sRGB8 viewport output
    TwoPhaseCullReport                  VisibilityCull     {};     // [-]     - Cluster culling telemetry
    DirectLightingOutput                DirectLighting     {};     // [-]     - Solar shadow, LTC, & chassis AO telemetry
    SpecularReflectionBuffer            SpecularGlass      {};     // [-]     - Reflection & glass refraction telemetry
};

//------------------------------------------------------------------------------------------------------------------------
//                                            TIERED WORLD RENDER SEQUENCE
//------------------------------------------------------------------------------------------------------------------------

class DeterministicPathTraceSequence;

class TieredWorldRenderSequence
{
public:
    // Attaches an optional Vulkan 1.3 DeterministicPathTraceSequence for Order 3 (GameRealtime & SceneFinalRender)
    void AttachDeterministicPathTracer(DeterministicPathTraceSequence* Tracer) noexcept
    {
        AttachedPathTracer        = Tracer;
        SyncedPathTracerPrimCount = 0u;
        SyncedPathTracerMatCount  = 0u;
    }

    // Compiles compact 32 B BounceSlabEntries for every registered OpenPBR material slot
    static void CompileBounceSummaries(WorldSceneSpecification& InOutScene);

    // Precomputes static/cached scene structures (BounceSlabEntries & 2-Cascade Contact Shadow Clips)
    void PrepareWorldScene(WorldSceneSpecification& InOutScene);

    // Synchronizes Sun, SkyRadiance, and SkyView LUT from WorldAtmosphereConfiguration when AtmosphereEnabled is true
    void SynchronizeWorldAtmosphere(WorldSceneSpecification& InOutScene);

    // Executes the complete unified non-GI world render frame for MatCap or OpenPbrDirect
    [[nodiscard]] WorldRenderOutput RenderWorldFrameWithEngine(
        const WorldRenderConfiguration& Config,
        const PerspectiveCameraBasis&   CurrentCamera,
        const PerspectiveCameraBasis&   PreviousCamera,
        const WorldSceneSpecification&  PreparedScene);

    // Compatibility wrapper mapping WorldRenderTier -> OpenPbrDirect + Shadow Lab
    [[nodiscard]] WorldRenderOutput RenderWorldFrame(
        WorldRenderTier                Tier,
        const PerspectiveCameraBasis&  CurrentCamera,
        const PerspectiveCameraBasis&  PreviousCamera,
        const WorldSceneSpecification& PreparedScene);

    [[nodiscard]] const OrthographicShadowCascade& InspectFineContactClip() const noexcept   { return FineContactClip; }
    [[nodiscard]] const OrthographicShadowCascade& InspectCoarseContactClip() const noexcept { return CoarseContactClip; }
    [[nodiscard]] const AtmosphericSkySequence&    InspectSkySequence() const noexcept       { return SkySequence; }

private:
    DeterministicPathTraceSequence* AttachedPathTracer        = nullptr;
    std::size_t                     SyncedPathTracerPrimCount = 0u;
    uint32_t                        SyncedPathTracerMatCount  = 0u;
    OrthographicShadowCascade       FineContactClip           {};
    OrthographicShadowCascade       CoarseContactClip         {};
    DepthPyramidSequence            PreviousHiZ               {};
    AtmosphericSkySequence          SkySequence               {};
};

} // namespace Frontier::GeometricRaster
