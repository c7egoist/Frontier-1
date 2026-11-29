/*============================================================================================================================================
                                                         TIEREDWORLDRENDERSEQUENCE.H
============================================================================================================================================*/
// 🧩 Dual-Engine Non-GI World Render Sequence (MatCap & OpenPbrDirect + WideTreeRayQuery Shadow Lab & BVH4 Specular Reflections)

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/DistanceFieldSpace/ArticulatedCapsuleRig.h"
#include "Engine/DistanceFieldSpace/LocalSignedDistanceVolume.h"
#include "Engine/GeometricRaster/Atmosphere/VolumetricCloudSequence.h"
#include "Engine/GeometricRaster/DirectLighting/HybridConeShadowSequence.h"
#include "Engine/GeometricRaster/DirectLighting/LinearCosineLightIntegration.h"
#include "Engine/GeometricRaster/DirectLighting/SdfEmissivePenumbraSequence.h"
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
    Tier1GtxCalibrated    = 0u, // [-] - OpenPbrDirect + ContactPcss shadows + BVH4/Sky reflections (Zero GI)
    Tier2RtxDeterministic = 1u, // [-] - OpenPbrDirect + WideTreeRayQuery shadows + BVH4/Sky reflections (Zero GI)
};

enum class WorldRenderEngine : uint8_t
{
    MatCap                     = 0u, // [-] - Order 1: Studio MatCap Normal/Roughness Shading (Zero GI, Zero SDF)
    OpenPbrDirect              = 1u, // [-] - Order 1: Standalone Direct OpenPBR + LTC + .ies + Shadow Lab (Zero GI, Zero SDF)
    RealTimeGiGtxLowEnd        = 2u, // [-] - Order 2: GtxLowEnd Hybrid Cone Shadow (<=3.7 MB C0 SDF + Capsule Rig) + Stokes/Surfel GI
    RealTimeGiHighEnd          = 3u, // [-] - Order 2: HighEnd 0 MB SDF + BVH4 Vogel Shadows + Skinned BVH4 Refit + Dual-Cascade GI
    PathTracerGameRealtime     = 4u, // [-] - Order 3: Unified Deterministic Path Tracer (GameRealtime: Blue-Noise (0,m,2) + A-Trous + Reprojection)
    PathTracerSceneFinalRender = 5u, // [-] - Order 3: Unified Deterministic Path Tracer (SceneFinalRender: Shared (0,m,2) exact convergence)
};

enum class RealTimeGiCandidate : uint8_t
{
    StokesContour   = 0u, // [-] - Candidate 1: Sutherland-Hodgman Clipped Spherical-Polygon Stokes Contour + Bounce Patches
    SurfelRadiosity = 1u, // [-] - Candidate 2: 2-Bounce Bunnell Disk Radiosity + Dual-Cascade C1-Hermite Octahedral Lattice
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct WorldRenderConfiguration
{
    WorldRenderEngine                     Engine              = WorldRenderEngine::OpenPbrDirect;
    SolarShadowAlgorithm                  ShadowAlgorithm     = SolarShadowAlgorithm::WideTreeRayQuery;
    SpecularReflectionSource              ReflectionSource    = SpecularReflectionSource::WideTreeRaytrace;
    RealTimeGiCandidate                   GiCandidate         = RealTimeGiCandidate::SurfelRadiosity;
    DirectLighting::SdfShadowPenumbraMode SdfPenumbraMode     = DirectLighting::SdfShadowPenumbraMode::AnalyticSdfConePenumbra;
    uint32_t                              DebugChannel           = 0u;   // [0..27] - 0=Lit, 1..16=Modular, 17..22=Nanite, 23=LightErrorX8, 24=ToroidalClipmap, 25=StaticVsDynamic, 26=CubeGridPodsLod, 27=SplitCompare
    UnifiedLightingMode                   LightingMode           = UnifiedLightingMode::UnifiedAll3;
    LightClipmapScalePreset               LightClipmapScale      = LightClipmapScalePreset::Auto;
    bool                                  AutoBakeStaticClipmap  = true;  // [-]    - Automatically re-bake dirty static clipmap slabs on static edit or toroidal scroll
    float                                 NaniteLightErrorBudget = 0.24f; // [rad]  - Dynamic agglomerative light BVH split budget
    float                                 StaticClipmapErrorGate = 0.18f; // [-]    - Static toroidal clipmap high-error cell promotion gate
    float                                 LightErrorHeatmapGain  = 8.0f;  // [x]    - Amplification factor for DebugChannel 23 (Error x8)
    bool                                  ReflectionsEnabled     = true;  // [-]    - Specular reflection toggle
    bool                                  RaytracingEnabled      = true; // [-]     - Hardware/BVH raytracing toggle
    bool                                  XeGtaoEnabled          = false; // [-]    - XeGTAO screen-space AO for direct PBR (no GI contribution)
    float                                 XeGtaoStrength         = 1.0f;  // [x]    - XeGTAO occlusion strength multiplier [0..2]
    uint32_t                              XeGtaoSliceCount       = 4u;    // [cnt]  - XeGTAO directional slices [2..8]
    uint32_t                              XeGtaoStepsPerSide     = 4u;    // [cnt]  - XeGTAO horizon march steps per side [2..8]
    float                                 XeGtaoSearchRadiusM    = 0.85f; // [m]    - XeGTAO world-space search radius [0.25..3.0]
    uint32_t                              SdfConeSteps           = 6u;    // [cnt]  - GDF voxel cone GI march steps [3..12]
    uint32_t                              SdfShadowMarchSteps    = 22u;   // [cnt]  - Signed SDF cone shadow march steps [16..96], UI [16..96], default 22
    float                                 SdfGiIntensity         = 1.0f;  // [x]    - GDF voxel cone GI indirect scale [0..2.5]
    float                                 SdfAoRadiusM           = 1.55f; // [m]    - SDF UDF ambient occlusion reach [0.35..3.0]
    float                                 SdfAoContrast          = 1.50f; // [x]    - SDF UDF ambient occlusion contrast exponent [0.40..3.0]
    uint32_t                              MatcapChannelIndex     = 0u;    // [idx]  - MatCap channel: 0=Clay, 1=Ceramic, 2=Metallic, 3=Normal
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
    std::array<CockpitDisplaySurfaceSpec, 4u>                   CockpitDisplays               {};
    std::vector<uint32_t>                                       CockpitDisplayAtlasRgba8      {};
    uint64_t                                                    CockpitDisplayAtlasGeneration = 0ull;

    // Exact multi-world 2D planar portals (Rectangle / Circle / Hexagon / RegularPolygon / CustomCutout)
    std::vector<World::PortalPairSpecification>                 Portals                       {};

    // Order 2 GtxLowEnd-ONLY optional distance-field & capsule rig bindings (strictly ignored / 0 MB on RealTimeGiHighEnd)
    DistanceFieldSpace::RigidLocalVolumePlacement               GtxVehicleVolume    {};
    DistanceFieldSpace::ArticulatedCapsuleRig                   GtxCharacterRig     {};
    std::vector<DistanceFieldSpace::ClosedOccluderBox>          GtxInteriorBoxes    {};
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
