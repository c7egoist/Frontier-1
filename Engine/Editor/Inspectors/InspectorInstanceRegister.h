/*============================================================================================================================================
                                                       INSPECTORINSTANCEREGISTER.H
============================================================================================================================================*/
// 🧩 Per-entry multi-instance parameter register keyed by OutlinerSlotToken + scene combination pass (zero hardcoded singletons or folders)

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Components/Panes/OutlinerPanel.h"
#include "Engine/Components/Panes/ViewportPanel.h"
#include "Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace Frontier
{

struct SunBakeSlotState
{
    bool     Baked           = false;
    bool     SettingsOpen    = false;
    bool     UseBakedLut     = true;
    uint32_t ResolutionIndex = 2u; // 0 = 64x16 / 64x64, 1 = 128x32 / 128x128, 2 = 256x64 / 192x192 (default), 3 = 512x128 / 256x256
    uint64_t BakedRevision   = 0u;
};

struct AtmosphereInstanceData
{
    GeometricRaster::AtmosphericMediumConfiguration Medium                {};
    float                                           SunAtLimbDeg          = 6.0f;
    float                                           WhiteLineIntensity    = 1.0f;
    float                                           Turbidity             = 3.4f;
    bool                                            LineAtCivilOnly       = true;
    uint32_t                                        WindSourceIndex       = 0u;
    bool                                            FetchBakedDome        = false;
    float                                           SpaceAltitudeKm       = 15000.0f;
    float                                           SpaceSunAngleDeg      = 35.0f;
    float                                           SpaceLimbExaggeration = 8.0f;
    float                                           SpaceYawDeg           = 25.0f;
    float                                           SpacePitchDeg         = 15.0f;
    bool                                            AnimateOrbit          = false;
    std::vector<std::string>                        Tags                  { "environment", "sky" };
    std::vector<InspectorNoteCardItem>              NoteCards             { InspectorNoteCardItem{} };
    SunBakeSlotState                                TransmittanceBake     {};
    SunBakeSlotState                                SkyViewBake           {};
};

struct SolarInstanceData
{
    GeometricRaster::SolarCelestialConfiguration Solar         {};
    uint32_t                                     DesignIndex   = 0u;
    bool                                         RealTime      = false;
    std::vector<std::string>                     Tags          { "environment", "sky", "light" };
    std::vector<InspectorNoteCardItem>           NoteCards     { InspectorNoteCardItem{} };
    SunBakeSlotState                             LightingBake  {};
    SunBakeSlotState                             DiskBake      {};
};

struct CloudInstanceData
{
    GeometricRaster::CloudDeckConfiguration Clouds           {};
    float                                   ShadowCeilMeters = 4000.0f;
    float                                   ShadowTimeSec    = 1.0f;
    float                                   ShadowWindMps    = 1.0f;
    float                                   ShadowDirDeg     = 1.0f;
    std::vector<std::string>                Tags             { "environment", "weather" };
    std::vector<InspectorNoteCardItem>      NoteCards        { InspectorNoteCardItem{} };
};

struct LocalCloudInstanceData
{
    GeometricRaster::BoundedCloudVolume Volume           {};
    uint32_t                            ShapeChoiceIndex = 0u; // 0 = Box, 1 = Prism
    std::vector<std::string>            Tags             { "environment", "weather" };
    std::vector<InspectorNoteCardItem>  NoteCards        { InspectorNoteCardItem{} };
};

struct LunarInstanceData
{
    GeometricRaster::LunarBodyConfiguration                 Moon                {};
    std::array<GeometricRaster::LunarBodyConfiguration, 6u> Slots               {};
    uint32_t                                                ActiveSlotIndex     = 0u;
    bool                                                    SlotsInitialized    = false;
    bool                                                    AtlasShowGrid       = true;
    bool                                                    AtlasShowLabels     = true;
    bool                                                    AtlasShowTerminator = true;
    float                                                   SkyTrackHour        = 21.0f;
    float                                                   CatalogueScrollX    = 0.0f;
    std::vector<std::string>                                Tags                { "environment", "sky", "night" };
    std::vector<InspectorNoteCardItem>                      NoteCards           { InspectorNoteCardItem{} };
};

struct StarfieldInstanceData
{
    GeometricRaster::StarfieldConfiguration Stars         {};
    std::vector<std::string>                Tags          { "environment", "sky", "night" };
    std::vector<InspectorNoteCardItem>      NoteCards     { InspectorNoteCardItem{} };
    SunBakeSlotState                        StarMapBake   { false, false, true, 1u, 0u };
};

struct WindInstanceData
{
    GeometricRaster::AtmosphericWindParameters Wind      {};
    std::vector<std::string>                   Tags      { "environment", "air" };
    std::vector<InspectorNoteCardItem>         NoteCards { InspectorNoteCardItem{} };
};

struct HeightFogInstanceData
{
    GeometricRaster::HeightFogConfiguration HeightFog {};
    std::vector<std::string>                Tags      { "environment", "fog" };
    std::vector<InspectorNoteCardItem>      NoteCards { InspectorNoteCardItem{} };
};

struct AtmosphericFogInstanceData
{
    GeometricRaster::AerialFogConfiguration AerialFog {};
    std::vector<std::string>                Tags      { "environment", "fog" };
    std::vector<InspectorNoteCardItem>      NoteCards { InspectorNoteCardItem{} };
};

struct LocalFogInstanceData
{
    GeometricRaster::LocalFogVolume    LocalFog         {};
    uint32_t                           ShapeChoiceIndex = 0u; // 0=Box, 1=Sphere, 2=Ellipsoid, 3=Diamond, 4=Cylinder, 5=Cone, 6=Prism, 7=Custom
    std::vector<std::string>           Tags             { "environment", "fog" };
    std::vector<InspectorNoteCardItem> NoteCards        { InspectorNoteCardItem{} };
};

struct GodRaysInstanceData
{
    GeometricRaster::GodRayConfiguration GodRays   {};
    std::vector<std::string>             Tags      { "environment", "light" };
    std::vector<InspectorNoteCardItem>   NoteCards { InspectorNoteCardItem{} };
};

struct PrecipitationInstanceData
{
    bool                               Enabled            = false;
    uint32_t                           ModeIndex          = 0u;    // [0..4] - Rain, Drizzle, Hail, Snow, Sleet
    bool                               FollowWind         = true;
    bool                               SpawnFromClouds    = true;
    bool                               GroundCollision    = true;
    float                              IntensityMmPerHour = 12.0f;
    float                              DensityScale       = 1.5f;
    float                              ParticleSizeScale  = 1.0f;
    float                              WindDrift          = 0.35f;
    float                              Accumulation       = 0.4f;
    float                              RateMultiplier     = 1.5f;  // [0..5] - Fall rate density
    float                              DropSizeMm         = 3.0f;  // [mm]   - Hydrometeor diameter
    float                              WindSlantScale     = 0.35f; // [0..1] - Advection deflection
    std::vector<std::string>           Tags               { "environment", "weather" };
    std::vector<InspectorNoteCardItem> NoteCards          { InspectorNoteCardItem{} };
};

struct RainbowInstanceData
{
    bool                               Enabled            = true;
    bool                               AlexanderBand      = true;
    float                              PrimaryIntensity   = 1.0f;   // [0..2.5]  - Intensity (default 1 x)
    float                              SupernumeraryWidth = 1.0f;   // [0.25..3] - Width (default 1 x)
    float                              SecondaryIntensity = 1.0f;   // [0..1]    - Secondary (default 1)
    float                              MinimumPathMeters  = 250.0f; // [20..1500]- Minimum Path (default 250 m)
    float                              DropletRadiusUm    = 500.0f; // [um]      - Mean water droplet radius
    std::vector<std::string>           Tags               { "environment", "optics" };
    std::vector<InspectorNoteCardItem> NoteCards          { InspectorNoteCardItem{} };
};

struct CameraInstanceData
{
    float                              FocalLengthMm       = 35.0f;
    float                              SensorWidthMm       = 36.0f;
    uint32_t                           SensorGateIndex     = 0u;    // [0..4] - Full frame, Super 35, Medium format, APS-C, Micro 4/3
    float                              ApertureFStop       = 2.8f;
    float                              FocusDistanceMeters = 10.0f;
    uint32_t                           RigPresetIndex      = 2u;    // [0..2] - 0=Film, 1=Digital, 2=Mirrorless
    bool                               RigInitialized      = false;
    bool                               TripodMounted       = true;  // [-]    - true = On tripod (fixed), false = Floating (crane/drone/rig)
    float                              MountHeightMeters   = 1.30f; // [m]    - Camera mount height above ground
    float                              CameraRollDegrees   = 0.0f;  // [deg]  - Dutch roll angle (Floating mount)
    Mathematics::Axis3D                MountPositionMeters { -2.5f, 1.3f, 1.7f };
    Mathematics::Axis3D                MountAngleDegrees   { -8.0f, -34.0f, 0.0f };
    bool                               MountPositionCustom = false;
    bool                               MountAngleCustom    = false;
    bool                               AimAtShowcase       = true;  // [-]    - Auto-aim pitch & yaw at scene focal subject
    bool                               DepthOfFieldEnabled = false;
    bool                               VignetteEnabled     = false;
    bool                               LagAuthored         = false;
    bool                               LocationLagEnabled  = false;
    bool                               RotationLagEnabled  = false;
    bool                               MotionBlurEnabled   = false;
    float                              ShutterAngleDegrees = 180.0f;

    // Render tab toggles + XeGTAO strength
    bool                               ToggleReflections   = true;
    bool                               ToggleAntiAliasing  = true;
    bool                               ToggleRaytracing    = true;
    bool                               ToggleXeGtao        = true;
    bool                               ToggleAtmosphere    = true;
    bool                               ToggleClouds        = true;
    bool                               ToggleCloudShadows  = true;
    bool                               ToggleStars         = true;
    float                              XeGtaoStrength      = 1.00f;

    // §9 Specification controls
    uint32_t                           CameraModeIndex     = 0u; // Orbit, Fly, Follow
    uint32_t                           ProjectionIndex     = 0u; // Perspective, Orthographic
    uint32_t                           ProjPresetIndex     = 0u; // Free, Isometric, Top, Front, Right
    float                              OrthoWidthM         = 20.0f;
    float                              NearClipM           = 0.1f;
    float                              FarClipM            = 20000.0f;
    float                              FlySpeed            = 1.0f;
    float                              SprintMultiplier    = 3.0f;
    float                              PitchLimitDeg       = 87.0f;
    float                              MoveSmoothing       = 10.0f;
    float                              LookSmoothing       = 14.0f;
    float                              FollowSpring        = 8.0f;
    float                              LocationLagSpeed    = 10.0f;
    float                              RotationLagSpeed    = 10.0f;
    float                              MaxLagDistanceM     = 2.0f;
    float                              MaxBlurRadiusPx     = 16.0f;
    float                              BokehBlades         = 0.0f;
    float                              VignetteIntensity   = 0.35f;
    float                              VignetteSmoothness  = 0.50f;
    float                              VignetteRoundness   = 1.00f;

    GeometricRaster::LensFlareConfiguration LensFlare      {};
    std::vector<std::string>           Tags                { "camera" };
    std::vector<InspectorNoteCardItem> NoteCards           { InspectorNoteCardItem{} };
};

// Camera Settings (F77/F78): linked end-to-end to ViewportDisplaySettings -> WorldRenderConfiguration -> WorldViewportRadiometricCompute.slang
struct CameraSettingsData
{
    uint32_t RendererIndex           = 0u;     // [0..3] - 0=PBR (OpenPbrDirect), 1=Surfel GI (SurfelGi), 2=Ray (CWBVH8/PathTracer), 3=MatCap
    uint32_t QualityTierIndex        = 3u;     // [0..4] - Low, Medium, Standard, High, Ultra (ViewportDisplaySettings::QualityTier)

    // PBR raster settings (OpenPbrDirect)
    uint32_t PbrShadowIndex          = 0u;     // [0..4] - 0=Contact PCSS, 1=Plane PCSS, 2=SMRT, 3=PCF, 4=BVH RayQuery
    float    SmrtShadowRays          = 4.0f;   // [cnt]  - SMRT shadow rays [1..8] (.slang EvaluateSolarShadow Alg 2)
    float    SmrtMarchSteps          = 10.0f;  // [cnt]  - SMRT march steps per ray [4..16] (.slang EvaluateSolarShadow Alg 2)
    bool     PbrReflectionsEnabled   = true;   // [-]    - Specular reflections toggle
    uint32_t ReflectionSourceIndex   = 0u;     // [0..1] - 0=BVH4 Raytrace, 1=Sky Environment
    float    PbrFillGain             = 1.00f;  // [x]    - Sky dome fill gain [0..3] (.slang EvaluateSkyDome)

    // Real Hi-Z GTAO screen-space ambient occlusion (.slang EvaluateGroundTruthAmbientOcclusion)
    bool     HiZGtaoEnabled          = true;   // [-]    - Enable Hi-Z GTAO screen-space AO + bent normals
    float    HiZGtaoStrength         = 1.00f;  // [x]    - Hi-Z GTAO power exponent [0..2]
    float    HiZGtaoSliceCount       = 4.0f;   // [cnt]  - Hi-Z GTAO directional slices [2..8]
    float    HiZGtaoStepsPerSide     = 4.0f;   // [cnt]  - Hi-Z GTAO horizon march steps per side [2..8]
    float    HiZGtaoSearchRadiusM    = 0.85f;  // [m]    - Hi-Z GTAO world-space search radius [0.25..3.0]

    // Surfel GI settings (WorldRenderEngine::SurfelGi — 6-Pass Adaptive 3D Surfel GI)
    uint32_t SurfelGiTierIndex        = 1u;     // [0..2] - 0=LowStaticBaked, 1=MidDynamicHiZ, 2=HighFullDynamic
    uint32_t GiCandidateIndex         = 1u;     // [0..1] - 0=StokesContour, 1=SurfelRadiosity
    uint32_t SurfelGiRenderMode       = 0u;     // [0..8] - 0=Full, 1=GI, 2=Shadows, 3=Direct, 4=Discs, 5=Refl, 6=Coverage, 7=Split, 8=LOD
    bool     SurfelFreezeRadiosity    = false;  // [-]    - Freeze Pass 2b surfel radiosity (0 ms GI)
    bool     SurfelContactRayEnabled  = true;   // [-]    - Short-range CWBVH8 contact AO ray
    float    SurfelContactRayRangeM   = 0.42f;  // [m]    - Contact ray reach [0..1.5]
    bool     SurfelDynamicSceneMode   = false;  // [-]    - Faster history decay for dynamic motion
    float    SurfelReflectionStrength = 1.00f;  // [x]    - CWBVH8 glossy/clearcoat reflection multiplier [0..2]
    float    SurfelShadowSoftness     = 1.00f;  // [x]    - Area/emissive penumbra softness [0.2..2.5]
    float    SurfelSplitRatio         = 0.50f;  // [0-1]  - Mode 7 split-screen wipe position [0.05..0.95]
    float    SurfelLodDetail          = 1.00f;  // [x]    - Adaptive Surfel LOD detail multiplier [0.25..2.0]
    float    SurfelBaseSpacingM       = 0.24f;  // [m]    - Finest Surfel lattice spacing [0.10..0.60]
    float    SurfelGiIntensity        = 1.00f;  // [x]    - Surfel GI indirect bounce intensity [0..2.5]
    float    SurfelMaxTraceDistanceM  = 18.0f;  // [m]    - Surfel hemisphere BVH gather reach [4..64]
    float    EmissiveShadowRayBudget  = 2.0f;   // [cnt]  - Emissive ReSTIR shadow/visibility ray budget [1..8]
    float    SurfelFillGain           = 1.00f;  // [x]    - Sky dome ambient fill [0..3]

    // Ray traced & Path Tracer settings (RealTimeGiHighEnd=3, PathTracerGameRealtime=4, PathTracerSceneFinalRender=5)
    uint32_t RayTracerIndex          = 1u;     // [0..2] - 0=BVH4 High-End GI, 1=Path Tracer Realtime, 2=Path Tracer Final
    bool     RaytracingEnabled       = true;   // [-]    - Hardware/BVH4 raytracing toggle
    float    PathTraceBatchSpp       = 1.0f;   // [spp]  - Samples accumulated per frame [1..8]
    float    PathTraceTargetSpp      = 256.0f; // [spp]  - Convergence target [0..1024] (0 = continuous)
    float    PathTraceMaxBounces     = 3.0f;   // [cnt]  - Path tracer bounce depth [1..8] (.slang EvaluateProgressiveViewportPath)
    uint32_t RayShadowIndex          = 4u;     // [0..4] - Shadow algorithm for BVH4 High-End GI
    bool     RayReflectionsEnabled   = true;   // [-]    - Traced specular reflections toggle

    // MatCap shading settings
    uint32_t MatcapShadowIndex       = 1u;     // [0..2] - None, Contact, Soft
    float    MatcapLightAngleDeg     = 38.0f;  // [deg]  - Key light angle
    float    MatcapRimGain           = 0.35f;  // [0-1]  - Grazing silhouette rim boost
    uint32_t MatcapChannelIndex      = 0u;     // [0..3] - Clay, Ceramic, Metallic, Normal
    bool     MatcapCavityEnabled     = true;   // [-]    - Studio crevice & ridge cavity shading
    float    MatcapCavityStrength    = 1.00f;  // [0-2]  - Cavity contrast strength

    // Output & Cluster-LOD settings (shared across all 4 renderers -> ViewportDisplaySettings)
    float    RenderScalePercent      = 100.0f; // [%]    - Internal resolution scale [50..200]
    uint32_t TraceResolutionIndex    = 0u;     // [0..2] - 0=Full, 1=1/2 Trace, 2=1/4 Trace
    float    ExposureGain            = 1.00f;  // [x]    - ACES display exposure gain [0.1..4.0] (.slang ApplyAcesFilmicGpu)
    bool     SpatialAntiAliasing     = true;   // [-]    - Spatial bilateral shadow/AA filter
    bool     ClusterLodEnabled       = true;   // [-]    - View-dependent Cluster-LOD BVH cut
    float    ClusterLodPixelError    = 1.25f;  // [px]   - Screen-space LOD error budget [0.25..8.0]
    int32_t  ClusterForcedLodLevel   = -1;     // [idx]  - -1=Auto, 0..3=Forced LOD tier
    bool     ClusterWireframeOverlay = false;  // [-]    - Analytical triangle edge wireframe overlay
    uint32_t DebugChannelIndex       = 0u;     // [0..22]- Shader debug inspection channel

    // Project Zero PBR / CameraSettings authored additions
    bool     LtcAreaLightsEnabled    = true;
    bool     HalfResShadows          = false;
    bool     PlaneFilterEnabled      = true;
    uint32_t ShadowMapResIndex       = 1u;     // 0 = 1024^2, 1 = 2048^2
    float    PenumbraSoftness        = 1.00f;
    float    PcssTaps                = 16.0f;
    float    ContactTraceRays        = 2.0f;
    uint32_t AreaEmittersMode        = 0u;     // 0 = Shadowed, 1 = Unshadowed
    std::vector<InspectorNoteCardItem> NoteCards { InspectorNoteCardItem{} };
};

struct LensFlareInstanceData
{
    GeometricRaster::LensFlareConfiguration Flare {};
    uint32_t                                TypeIndex           = 0u;     // [idx] - 0=Cinematic, 1=Anamorphic, 2=Starburst, 3=Halo, 4=Custom layers
    float                                   PreviewX            = 0.28f;  // [0-1] - Interactive sun preview X pose [0.06..0.94]
    float                                   PreviewY            = 0.43f;  // [0-1] - Interactive sun preview Y pose [0.08..0.92]
    bool                                    AnamorphicEnabled   = true;   // [-]   - Anamorphic horizontal smear layer switch
    bool                                    StreaksEnabled      = true;   // [-]   - Radial streak pairs layer switch
    bool                                    StarburstEnabled    = true;   // [-]   - Aperture blade diffraction starburst switch
    float                                   LayerRotationDeg    = 0.0f;   // [deg] - Overall layer rotation [0..180]
    uint32_t                                RayPairs            = 6u;     // [cnt] - Streak ray pair count [2..12]
    float                                   StreakGain          = 1.0f;   // [x]   - Streak brightness multiplier [0..3]
    uint32_t                                ApertureBlades      = 6u;     // [cnt] - Aperture blade count shaping starburst [3..12]
    float                                   HaloRadius          = 0.28f;  // [-]   - Halo ring radius [0.1..1.2]
    float                                   HaloWidth           = 0.035f; // [-]   - Halo radial thickness [0.005..0.2]
    float                                   Chromatic           = 0.60f;  // [0-1] - Lateral + radial RGB dispersion [0..1]
    float                                   HaloRotationDegrees = 0.0f;   // [deg] - Halo colour fringe rotation [0..360]
    bool                                    FollowLight         = false;  // [-]   - Rotate streaks & halo towards light angle from frame centre
    SunBakeSlotState                        FlareAtlasBake      {};
    std::vector<std::string>                Tags                { "camera", "optics" };
    std::vector<InspectorNoteCardItem>      NoteCards           { InspectorNoteCardItem{} };
};

struct MotionBlurInstanceData
{
    bool                               Enabled              = true;
    uint32_t                           StyleIndex           = 0u;     // [idx] - 0=CameraVelocity, 1=DirectionalShutter, 2=RadialZoom
    float                              ShutterAngleDegrees  = 180.0f; // [deg] - Rotary shutter open angle [0..360]
    float                              VelocityScale        = 1.0f;   // [x]   - Preview speed / blur velocity intensity [0..2.0]
    float                              MaxBlurPercentWidth  = 6.0f;   // [%]   - Max blur cap in % of frame width [0..15]
    float                              MaxSampleRadiusPx    = 24.0f;  // [px]  - Derived / native max sample radius [2..48]
    uint32_t                           SampleCount          = 12u;    // [cnt] - Blur gather samples [2..32]
    float                              DirectionalAngleDeg  = 0.0f;   // [deg] - Directional shutter angle [-180..180]
    bool                               ObjectMotionEnabled  = true;   // [-]   - Object motion blur toggle
    bool                               CameraMotionEnabled  = true;   // [-]   - Camera motion blur toggle
    uint32_t                           FrameRateIndex       = 0u;     // [idx] - 0=24fps, 1=30fps, 2=60fps, 3=120fps
    std::vector<std::string>           Tags                 { "camera", "effect" };
    std::vector<InspectorNoteCardItem> NoteCards            { InspectorNoteCardItem{} };
};

struct ExposureInstanceData
{
    bool                               Enabled          = true;
    float                              ExposureEv       = 0.0f;  // [EV]  - Photographic stop compensation [-4..+4]
    float                              BiasMultiplier   = 1.0f;  // [x]   - Direct linear gain multiplier [0.25..4.0]
    float                              SaturationGain   = 1.0f;  // [x]   - Colour saturation [0..2.0]
    float                              ContrastGain     = 1.0f;  // [x]   - Tonal contrast [0.5..2.0]
    float                              VignetteStrength = 0.0f;  // [0-1] - Optical vignette falloff [0..1.0]
    std::vector<std::string>           Tags             { "post process", "exposure" };
    std::vector<InspectorNoteCardItem> NoteCards        { InspectorNoteCardItem{} };
};

struct HeatShimmerInstanceData
{
    bool                               Enabled             = true;
    float                              Strength            = 0.45f; // [0-1] - Refraction distortion strength [0..1]
    float                              Scale               = 1.0f;  // [x]   - Convection cell frequency scale [0.25..4]
    float                              Speed               = 1.0f;  // [x]   - Rising air advection speed [0..4]
    float                              StartDistanceMeters = 40.0f; // [m]   - Distance from lens to shimmer onset [0..400]
    float                              HeightFalloff       = 0.55f; // [0-1] - Vertical decay above hot ground [0..1]
    bool                               ShowMask            = false; // [-]   - Show refraction mask preview
    std::vector<std::string>           Tags                { "post process", "effect" };
    std::vector<InspectorNoteCardItem> NoteCards           { InspectorNoteCardItem{} };
};

struct GlitchInstanceData
{
    bool                               Enabled        = true;
    float                              Intensity      = 0.45f; // [0-1] - Signal break-up intensity [0..1]
    float                              FrequencyHz    = 3.0f;  // [Hz]  - Glitch burst frequency [0..10]
    float                              BlockSizePx    = 14.0f; // [px]  - Displaced row band height [2..64]
    float                              RgbSplitPx     = 5.0f;  // [px]  - Channel separation during burst [0..24]
    float                              ScanlineJitter = 0.30f; // [0-1] - Baseline horizontal scanline jitter [0..1]
    bool                               ColourDrift    = true;  // [-]   - Chromatic tint drift on hit bands
    std::vector<std::string>           Tags           { "post process", "effect" };
    std::vector<InspectorNoteCardItem> NoteCards      { InspectorNoteCardItem{} };
};

struct ChromaticAberrationInstanceData
{
    bool                               Enabled    = true;
    float                              StrengthPx = 4.0f; // [px]  - Corner colour separation [0..12]
    float                              Falloff    = 2.0f; // [-]   - Centre-to-corner power exponent [0.5..4]
    uint32_t                           ModeIndex  = 0u;   // [idx] - 0=Radial, 1=Lateral
    std::vector<std::string>           Tags       { "post process", "effect" };
    std::vector<InspectorNoteCardItem> NoteCards  { InspectorNoteCardItem{} };
};

struct FilmGrainInstanceData
{
    bool                               Enabled           = true;
    float                              Amount            = 0.30f; // [0-1] - Overall photographic grain strength [0..1]
    float                              SizePx            = 1.4f;  // [px]  - Grain particle diameter [1..4]
    float                              LuminanceResponse = 0.70f; // [0-1] - Shadow/highlight suppression weighting [0..1]
    bool                               Coloured          = false; // [-]   - RGB colour dye grain vs monochrome silver
    bool                               Animated          = true;  // [-]   - Advance random grain seed every frame
    std::vector<std::string>           Tags              { "post process", "effect" };
    std::vector<InspectorNoteCardItem> NoteCards         { InspectorNoteCardItem{} };
};

struct LensDistortionInstanceData
{
    bool                               Enabled    = true;
    float                              Distortion = -0.15f; // [-1..1]   - Barrel (<0) / pincushion (>0) radial warp
    float                              Scale      = 1.0f;   // [0.5..1.5]- Post-warp overscan zoom multiplier
    float                              CentreX    = 0.0f;   // [-0.5..0.5]- Optical distortion centre X offset
    float                              CentreY    = 0.0f;   // [-0.5..0.5]- Optical distortion centre Y offset
    std::vector<std::string>           Tags       { "post process", "effect" };
    std::vector<InspectorNoteCardItem> NoteCards  { InspectorNoteCardItem{} };
};

struct ScanlinesInstanceData
{
    bool                               Enabled      = true;
    float                              LineCount    = 90.0f; // [lines] - CRT horizontal scanline count [32..144]
    float                              Intensity    = 0.45f; // [0-1]   - Scanline gap darkening [0..1]
    float                              Curvature    = 0.12f; // [0-0.4] - Tube glass barrel curvature [0..0.4]
    float                              Flicker      = 0.15f; // [0-1]   - Refresh cadence luminance flicker [0..1]
    bool                               PhosphorMask = true;  // [-]     - Subpixel RGB aperture grille triad mask
    std::vector<std::string>           Tags         { "post process", "effect" };
    std::vector<InspectorNoteCardItem> NoteCards    { InspectorNoteCardItem{} };
};

struct SharpenInstanceData
{
    bool                               Enabled   = true;
    float                              Amount    = 0.90f; // [x]   - Unsharp-mask edge contrast boost [0..3]
    float                              RadiusPx  = 1.0f;  // [px]  - Gaussian blur kernel radius [1..3]
    float                              Threshold = 0.02f; // [0-0.2]- Minimum local contrast delta boosted [0..0.2]
    std::vector<std::string>           Tags      { "post process", "effect" };
    std::vector<InspectorNoteCardItem> NoteCards { InspectorNoteCardItem{} };
};

// Luminaire 1: Omnidirectional Point Light
struct PointLightData
{
    float                              IntensityCandela   = 22.0f;    // [cd]  - Authored luminous intensity
    float                              KelvinTemperature  = 5600.0f;  // [K]   - Blackbody colour temperature
    Mathematics::LinearRGB             RadiantTint        { 0.1499f, 0.1845f, 1.0000f }; // #6C77FF
    float                              ReachMeters        = 30.0f;    // [m]   - Smooth attenuation reach
    float                              DecayExponent      = 2.00f;    // [-]   - Distance falloff exponent (2.0 = inverse square)
    float                              SourceRadiusMeters = 0.08f;    // [m]   - Emitter sphere radius
    bool                               ShowGlow           = true;     // [-]   - Show emitter glow helper in viewport
    std::vector<std::string>           Tags               { "lighting" };
    std::vector<InspectorNoteCardItem> NoteCards          { InspectorNoteCardItem{} };
};

// Luminaire 2: Conical Spot Light
struct SpotLightData
{
    float                              IntensityCandela   = 90.0f;    // [cd]  - Authored axial luminous intensity
    float                              KelvinTemperature  = 5400.0f;  // [K]   - Blackbody colour temperature
    Mathematics::LinearRGB             RadiantTint        { 1.0000f, 0.8879f, 0.7231f }; // #FFF2DD
    float                              FullConeDegrees    = 22.0f;    // [deg] - Outer full beam cone angle
    float                              Penumbra           = 0.42f;    // [0-1] - Soft outer edge transition ratio
    float                              ReachMeters        = 35.0f;    // [m]   - Smooth attenuation cutoff distance
    float                              SourceRadiusMeters = 0.14f;    // [m]   - Lens aperture radius
    bool                               CastShadows        = true;     // [-]   - Cast viewport shadows
    bool                               ShowCone           = true;     // [-]   - Show beam cone helper in viewport
    std::vector<std::string>           Tags               { "lighting" };
    std::vector<InspectorNoteCardItem> NoteCards          { InspectorNoteCardItem{} };
};

// Luminaire 3: IES Photometric Distribution Light (LM-63 / PhotometricPointRadiator)
struct IesLightData
{
    float                              LuminousFlux       = 1600.0f;  // [lm]  - Profile source luminous flux
    float                              ProfileMultiplier  = 1.00f;    // [x]   - Output scale multiplier
    float                              KelvinTemperature  = 4000.0f;  // [K]   - Blackbody colour temperature
    Mathematics::LinearRGB             RadiantTint        { 1.0000f, 0.8879f, 0.6240f }; // #FFF2CF
    uint32_t                           ProfilePresetIndex = 0u;       // [0..7]- Downlight, Wall wash, Batwing, ECE Low, SAE Low, High Beam, Fog, Parking
    float                              FieldAngleDegrees  = 60.0f;    // [deg] - Photometric field beam angle
    float                              CutoffPitchDegrees = 0.0f;     // [deg] - Cut-off pitch tilt [-5..+5 deg]
    float                              RangeMeters        = 30.0f;    // [m]   - Photometric range cutoff
    bool                               CastShadows        = true;     // [-]   - Cast viewport shadows
    bool                               ShowDistribution   = true;     // [-]   - Show polar distribution wire in viewport
    std::vector<std::string>           Tags               { "lighting" };
    std::vector<InspectorNoteCardItem> NoteCards          { InspectorNoteCardItem{} };
};

// Luminaire 4: Polygonal Area / Softbox Light (Heitz LTC PolygonalAreaQuadLight)
struct AreaLightData
{
    float                              LuminousFlux       = 2400.0f;  // [lm]  - Authored luminous flux
    float                              KelvinTemperature  = 5600.0f;  // [K]   - Blackbody colour temperature
    Mathematics::LinearRGB             RadiantTint        { 1.0000f, 0.8796f, 0.6724f }; // #FFF1D6
    uint32_t                           ApertureFormIndex  = 0u;       // [idx] - 0=Rectangle, 1=Disk
    float                              WidthMeters        = 2.00f;    // [m]   - Aperture horizontal width
    float                              HeightMeters       = 1.00f;    // [m]   - Aperture vertical height
    float                              SpreadDegrees      = 120.0f;   // [deg] - Beam spread angle
    bool                               TwoSidedRadiator   = false;    // [-]   - Emit from both front & back faces
    bool                               ShowFixture        = true;     // [-]   - Show glowing aperture face in viewport
    std::vector<std::string>           Tags               { "lighting" };
    std::vector<InspectorNoteCardItem> NoteCards          { InspectorNoteCardItem{} };
};

// Luminaire 5: Linear Tube Light
struct TubeLightData
{
    float                              LuminousFlux       = 1800.0f;  // [lm]  - Total linear luminous flux
    float                              KelvinTemperature  = 5600.0f;  // [K]   - Blackbody colour temperature
    Mathematics::LinearRGB             RadiantTint        { 0.8069f, 0.8879f, 1.0000f }; // #E8F2FF
    float                              LengthMeters       = 1.50f;    // [m]   - Linear emitter length
    float                              TubeRadiusMeters   = 0.04f;    // [m]   - Cylindrical glass radius
    float                              ReachMeters        = 24.0f;    // [m]   - Smooth attenuation cutoff distance
    bool                               ShowFixture        = true;     // [-]   - Show glowing tube body in viewport
    std::vector<std::string>           Tags               { "lighting" };
    std::vector<InspectorNoteCardItem> NoteCards          { InspectorNoteCardItem{} };
};

// Luminaire 6: Solid-State LED Emitter (COB / Star Board)
struct LedLightData
{
    float                              DriverWatts        = 10.0f;    // [W]   - Electrical driver input power
    float                              EfficacyLmPerW     = 110.0f;   // [lm/W]- Luminous efficacy target
    float                              Dimmer             = 1.00f;    // [0-1] - Dimmer output level
    float                              KelvinTemperature  = 4000.0f;  // [K]   - Phosphor colour temperature
    Mathematics::LinearRGB             RadiantTint        { 1.0000f, 1.0000f, 1.0000f }; // #FFFFFF
    float                              PackageDiameterMm  = 40.0f;    // [mm]  - Emitter package diameter
    float                              OpticAngleDeg      = 120.0f;   // [deg] - Primary lens optic angle
    bool                               ShowFixture        = true;     // [-]   - Show emitter fixture in viewport
    std::vector<std::string>           Tags               { "lighting" };
    std::vector<InspectorNoteCardItem> NoteCards          { InspectorNoteCardItem{} };
};

// Luminaire 7: Linear LED Strip / Ribbon
struct LedStripData
{
    float                              LumensPerMetre     = 1000.0f;  // [lm/m]- Luminous flux per metre
    float                              WattsPerMetre      = 14.4f;    // [W/m] - Electrical load per metre
    float                              Dimmer             = 1.00f;    // [0-1] - Dimmer output level
    float                              KelvinTemperature  = 3000.0f;  // [K]   - Warm/cool phosphor temperature
    Mathematics::LinearRGB             RadiantTint        { 1.0000f, 1.0000f, 1.0000f }; // #FFFFFF
    float                              LengthMeters       = 2.40f;    // [m]   - Continuous ribbon run length
    float                              DiodesPerMetre     = 60.0f;    // [/m]  - SMD LED density per metre
    float                              SupplyVolts        = 24.0f;    // [V]   - DC bus supply voltage
    bool                               OpalDiffuser       = false;    // [-]   - Opal polycarbonate diffuser channel
    bool                               ShowFixture        = true;     // [-]   - Show lit channel in viewport
    std::vector<std::string>           Tags               { "lighting" };
    std::vector<InspectorNoteCardItem> NoteCards          { InspectorNoteCardItem{} };
};

// Luminaire 8: Environment Sky / HDRI Light
struct EnvironmentLightInstanceData
{
    uint32_t                           SourcePresetIndex  = 0u;       // [0..4]- Sky atmosphere, HDRI · studio, HDRI · overcast, HDRI · sunset, Uniform colour
    Mathematics::LinearRGB             SkyRadiance        { 0.3467f, 0.4564f, 0.6038f }; // #9FB4CC
    float                              RotationDegrees    = 0.0f;     // [deg] - Environment azimuth rotation
    float                              GainScale          = 1.0f;     // [x]   - Intensity multiplier
    float                              ExposureEv         = 0.0f;     // [EV]  - Exposure offset [-4..+4]
    float                              Saturation         = 1.0f;     // [x]   - Chromatic saturation [0..2]
    float                              GroundBounce       = 0.30f;    // [0-1] - Lower hemisphere bounce reflectance
    bool                               IndirectGi         = true;     // Diffuse
    bool                               SpecularEnabled    = true;
    bool                               AmbientOcclusion   = true;
    bool                               VisibleToCamera    = false;
    std::vector<std::string>           Tags               { "lighting", "sky" };
    std::vector<InspectorNoteCardItem> NoteCards          { InspectorNoteCardItem{} };
};

struct PostProcessInstanceData
{
    bool                               Enabled          = true;
    float                              ExposureEv       = 0.0f;
    float                              ContrastGain     = 1.0f;
    float                              BloomIntensity   = 0.05f;
    float                              VignetteStrength = 0.15f;
    float                              SaturationGain   = 1.0f;
    float                              ChromaticShift   = 0.0f;
    std::vector<std::string>           Tags             { "post process" };
    std::vector<InspectorNoteCardItem> NoteCards        { InspectorNoteCardItem{} };
};

// Category 1: Analytical Primitive (Sphere, Box, Cylinder, Cone, Torus, Capsule, Plane)
struct AnalyticPrimitiveData
{
    GeometrySurfaceBinding Surface          {};
    uint32_t               FormIndex        = 0u;     // [idx] - 0=Sphere, 1=Box, 2=Cylinder, 3=Cone, 4=Torus, 5=Capsule, 6=Plane
    float                  RadiusMeters     = 0.50f;  // [m]   - Primary radius / half-extent
    float                  HeightMeters     = 1.00f;  // [m]   - Vertical span (Box/Cylinder/Cone/Capsule)
    float                  MinorRadiusMeters= 0.18f;  // [m]   - Tube radius (Torus) or bevel cap
    uint32_t               RadialSegments   = 32u;    // [cnt] - Analytic tessellation rings
    float                  BevelMillimeters = 2.0f;   // [mm]  - Edge fillet bevel
    bool                   Watertight       = true;   // [-]   - Closed watertight solid sewing
};

// Category 2: Native Engine Geometry (.GeometrySpace / ClusterPyramid / LocalSDF / OpenPBR)
struct NativeGeometryData
{
    GeometrySurfaceBinding Surface            {};
    std::string            PackageReference   { "EngineContent/Geometry/ShowcaseSpecimen.GeometrySpace" };
    uint32_t               TriangleCount      = 12480u;
    uint32_t               ClusterCount       = 98u;
    uint32_t               LodTierCount       = 3u;
    float                  LodPixelError      = 1.25f;  // [px]  - Per-instance cluster LOD cut budget
    float                  CreaseAngleDegrees = 49.0f;  // [deg] - Smooth normal crease threshold
    bool                   DoubleSided        = false;  // [-]   - Disable backface culling
};

// Category 3: Imported Geometry (STEP, STL, glTF, FBX, OBJ, USD exchange pipeline)
struct ImportedGeometryData
{
    GeometrySurfaceBinding Surface             {};
    std::string            SourcePath          { "Imports/ChassisAssembly.gltf" };
    uint32_t               ExchangeFormatIndex = 0u;     // [idx] - 0=glTF, 1=FBX, 2=OBJ, 3=USD, 4=STEP, 5=STL
    uint32_t               SourceUnitIndex     = 2u;     // [idx] - 0=mm, 1=cm, 2=m, 3=in
    uint32_t               UpAxisIndex         = 0u;     // [idx] - 0=Z-Up, 1=Y-Up
    float                  ImportScaleFactor   = 1.00f;  // [x]   - Multiplier applied on import
    float                  CreaseAngleDegrees  = 45.0f;  // [deg] - Imported normal split angle
    uint32_t               TriangleCount       = 48200u;
    uint32_t               UvChannelCount      = 2u;
    bool                   BuildClusterPyramid = true;
    bool                   RecomputeNormals    = false;
    uint32_t               ImportRevision      = 1u;
};

// Category 4: Procedural Geometry (Parametric Sweep, Terrain Field, Boolean Solid, Spline Surface, Voronoi Partition)
struct ProceduralGeometryData
{
    GeometrySurfaceBinding Surface            {};
    uint32_t               GeneratorIndex     = 0u;     // [idx] - 0=Parametric Sweep, 1=Terrain Field, 2=Boolean Solid, 3=Spline Surface, 4=Voronoi Partition
    uint32_t               RandomSeed         = 42u;    // [id]  - Deterministic procedural seed
    uint32_t               SubdivisionLevel   = 4u;     // [lvl] - Generator tessellation level [1..8]
    float                  ChordToleranceMm   = 0.50f;  // [mm]  - Parametric curve/surface chord tolerance
    float                  FeatureScaleMeters = 2.40f;  // [m]   - Primary spatial wavelength / profile width
    float                  AmplitudeMeters    = 0.85f;  // [m]   - Extrusion depth / elevation relief
    bool                   AutoRebuild        = true;   // [-]   - Regenerate automatically on parameter change
    uint32_t               BuildRevision      = 1u;     // [rev] - Incremented on every procedural rebuild
};

class InspectorInstanceRegister
{
public:
    InspectorInstanceRegister() noexcept = default;

    void Clear() noexcept;
    void EraseEntry(OutlinerSlotToken Token) noexcept;
    void CloneEntry(OutlinerSlotToken Source, OutlinerSlotToken Destination);

    // Access or lazily initialize per-entry instance data (seeding from Scene on first access)
    AtmosphereInstanceData&       AccessAtmosphere(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    SolarInstanceData&            AccessSolar(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    CloudInstanceData&            AccessCloud(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    LocalCloudInstanceData&       AccessLocalCloud(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    LunarInstanceData&            AccessLunar(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene, uint32_t SeedSlot = 0u);
    StarfieldInstanceData&        AccessStarfield(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    WindInstanceData&             AccessWind(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    HeightFogInstanceData&        AccessHeightFog(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    AtmosphericFogInstanceData&   AccessAtmosphericFog(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    LocalFogInstanceData&         AccessLocalFog(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    GodRaysInstanceData&          AccessGodRays(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    PrecipitationInstanceData&    AccessPrecipitation(OutlinerSlotToken Token);
    RainbowInstanceData&          AccessRainbow(OutlinerSlotToken Token);
    CameraInstanceData&           AccessCamera(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    CameraSettingsData&           AccessCameraSettings(OutlinerSlotToken Token);
    LensFlareInstanceData&        AccessLensFlare(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    MotionBlurInstanceData&       AccessMotionBlur(OutlinerSlotToken Token);
    ExposureInstanceData&         AccessExposure(OutlinerSlotToken Token);
    HeatShimmerInstanceData&      AccessHeatShimmer(OutlinerSlotToken Token);
    GlitchInstanceData&           AccessGlitch(OutlinerSlotToken Token);
    ChromaticAberrationInstanceData& AccessChromaticAberration(OutlinerSlotToken Token);
    FilmGrainInstanceData&        AccessFilmGrain(OutlinerSlotToken Token);
    LensDistortionInstanceData&   AccessLensDistortion(OutlinerSlotToken Token);
    ScanlinesInstanceData&        AccessScanlines(OutlinerSlotToken Token);
    SharpenInstanceData&          AccessSharpen(OutlinerSlotToken Token);
    [[nodiscard]] const LensFlareInstanceData*  FindLensFlare(OutlinerSlotToken Token) const noexcept;
    [[nodiscard]] const MotionBlurInstanceData* FindMotionBlur(OutlinerSlotToken Token) const noexcept;
    [[nodiscard]] const ExposureInstanceData*   FindExposure(OutlinerSlotToken Token) const noexcept;
    [[nodiscard]] const PostProcessInstanceData* FindPostProcess(OutlinerSlotToken Token) const noexcept;
    [[nodiscard]] const HeatShimmerInstanceData* FindHeatShimmer(OutlinerSlotToken Token) const noexcept;
    [[nodiscard]] const GlitchInstanceData*      FindGlitch(OutlinerSlotToken Token) const noexcept;
    [[nodiscard]] const ChromaticAberrationInstanceData* FindChromaticAberration(OutlinerSlotToken Token) const noexcept;
    [[nodiscard]] const FilmGrainInstanceData*   FindFilmGrain(OutlinerSlotToken Token) const noexcept;
    [[nodiscard]] const LensDistortionInstanceData* FindLensDistortion(OutlinerSlotToken Token) const noexcept;
    [[nodiscard]] const ScanlinesInstanceData*   FindScanlines(OutlinerSlotToken Token) const noexcept;
    [[nodiscard]] const SharpenInstanceData*     FindSharpen(OutlinerSlotToken Token) const noexcept;
    PointLightData&               AccessPointLight(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    SpotLightData&                AccessSpotLight(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    IesLightData&                 AccessIesLight(OutlinerSlotToken Token, const OutlinerRecordEntry& Entry);
    AreaLightData&                AccessAreaLight(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    TubeLightData&                AccessTubeLight(OutlinerSlotToken Token);
    LedLightData&               AccessLedLight(OutlinerSlotToken Token);
    LedStripData&                 AccessLedStrip(OutlinerSlotToken Token);
    EnvironmentLightInstanceData& AccessEnvironmentLight(OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene);
    PostProcessInstanceData&      AccessPostProcess(OutlinerSlotToken Token);
    AnalyticPrimitiveData&        AccessAnalyticPrimitive(OutlinerSlotToken Token, const OutlinerRecordEntry& Entry, const GeometricRaster::WorldSceneSpecification& Scene);
    NativeGeometryData&           AccessNativeGeometry(OutlinerSlotToken Token, const OutlinerRecordEntry& Entry, const GeometricRaster::WorldSceneSpecification& Scene);
    ImportedGeometryData&         AccessImportedGeometry(OutlinerSlotToken Token, const OutlinerRecordEntry& Entry, const GeometricRaster::WorldSceneSpecification& Scene);
    ProceduralGeometryData&       AccessProceduralGeometry(OutlinerSlotToken Token, const OutlinerRecordEntry& Entry, const GeometricRaster::WorldSceneSpecification& Scene);

    // Removes any Inspector instance state whose OutlinerSlotToken no longer exists in Outliner (prevents ghost Inspector entries)
    uint32_t PruneOrphanedEntries(const OutlinerPanel& Outliner) noexcept;

    // Total number of live per-entry Inspector records across all categories
    [[nodiscard]] uint32_t QueryTrackedEntryCount() const noexcept;

    // Combines ALL visible Outliner instances across ALL folders into WorldSceneSpecification & ViewportDisplaySettings
    void CombineIntoScene(
        const OutlinerPanel&                      Outliner,
        GeometricRaster::WorldSceneSpecification& Scene,
        ViewportDisplaySettings*                  DisplaySettings = nullptr) const;

    // Push active CameraSettingsData live into ViewportDisplaySettings -> WorldRenderConfiguration -> .slang GPU uniforms
    static void SyncCameraSettingsToDisplay(
        const CameraSettingsData& Data,
        ViewportDisplaySettings*  DisplaySettings) noexcept;

    // Builds an uppercase breadcrumb dynamically from the enclosing folder hierarchy in Outliner (never hardcoded)
    [[nodiscard]] static std::string ResolveEnclosingBreadcrumb(
        const OutlinerPanel& Outliner,
        OutlinerSlotToken    EntryToken);

private:
    std::unordered_map<uint64_t, AtmosphereInstanceData>       Atmospheres       {};
    std::unordered_map<uint64_t, SolarInstanceData>            Suns              {};
    std::unordered_map<uint64_t, CloudInstanceData>            Clouds            {};
    std::unordered_map<uint64_t, LocalCloudInstanceData>       LocalClouds       {};
    std::unordered_map<uint64_t, LunarInstanceData>            Moons             {};
    std::unordered_map<uint64_t, StarfieldInstanceData>        Starfields        {};
    std::unordered_map<uint64_t, WindInstanceData>             Winds             {};
    std::unordered_map<uint64_t, HeightFogInstanceData>        HeightFogs        {};
    std::unordered_map<uint64_t, AtmosphericFogInstanceData>   AtmosphericFogs   {};
    std::unordered_map<uint64_t, LocalFogInstanceData>         LocalFogs         {};
    std::unordered_map<uint64_t, GodRaysInstanceData>          GodRays           {};
    std::unordered_map<uint64_t, PrecipitationInstanceData>    Precipitations    {};
    std::unordered_map<uint64_t, RainbowInstanceData>          Rainbows          {};
    std::unordered_map<uint64_t, CameraInstanceData>           Cameras           {};
    std::unordered_map<uint64_t, CameraSettingsData>           CameraSettingsEntries {};
    std::unordered_map<uint64_t, LensFlareInstanceData>        LensFlares        {};
    std::unordered_map<uint64_t, MotionBlurInstanceData>       MotionBlurs       {};
    std::unordered_map<uint64_t, ExposureInstanceData>         Exposures         {};
    std::unordered_map<uint64_t, HeatShimmerInstanceData>      HeatShimmers      {};
    std::unordered_map<uint64_t, GlitchInstanceData>           Glitches          {};
    std::unordered_map<uint64_t, ChromaticAberrationInstanceData> ChromaticAberrations {};
    std::unordered_map<uint64_t, FilmGrainInstanceData>        FilmGrains        {};
    std::unordered_map<uint64_t, LensDistortionInstanceData>   LensDistortions   {};
    std::unordered_map<uint64_t, ScanlinesInstanceData>        ScanlinesEntries  {};
    std::unordered_map<uint64_t, SharpenInstanceData>          Sharpens          {};
    std::unordered_map<uint64_t, PointLightData>               PointLights       {};
    std::unordered_map<uint64_t, SpotLightData>                SpotLights        {};
    std::unordered_map<uint64_t, IesLightData>                 IesLights         {};
    std::unordered_map<uint64_t, AreaLightData>                AreaLights        {};
    std::unordered_map<uint64_t, TubeLightData>                TubeLights        {};
    std::unordered_map<uint64_t, LedLightData>               LedLights       {};
    std::unordered_map<uint64_t, LedStripData>                 LedStrips         {};
    std::unordered_map<uint64_t, EnvironmentLightInstanceData> EnvironmentLights {};
    std::unordered_map<uint64_t, PostProcessInstanceData>      PostProcesses     {};
    std::unordered_map<uint64_t, AnalyticPrimitiveData>        AnalyticPrimitives{};
    std::unordered_map<uint64_t, NativeGeometryData>           NativeGeometries  {};
    std::unordered_map<uint64_t, ImportedGeometryData>         ImportedGeometries{};
    std::unordered_map<uint64_t, ProceduralGeometryData>       ProceduralGeometries{};

    // Tracks whether a category was ever present in Outliner so deleting the last entry cleanly resets Scene state
    mutable bool EverObservedAtmo        = false;
    mutable bool EverObservedSun         = false;
    mutable bool EverObservedClouds      = false;
    mutable bool EverObservedLocalClouds = false;
    mutable bool EverObservedMoons       = false;
    mutable bool EverObservedStars       = false;
    mutable bool EverObservedWind        = false;
    mutable bool EverObservedPointLights = false;
    mutable bool EverObservedAreaLights  = false;
};

} // namespace Frontier
