/*============================================================================================================================================
                                                               VIEWPORTPANEL.H
============================================================================================================================================*/
// 🧩 Workspace Viewport pane with Edit/Simulate/Play-Pause strip, Construct sheet, Split Viewport, Diagnostics, and Settings

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Controls/CapsuleButton.h"
#include "Engine/Components/Controls/ExecutionModeStrip.h"
#include "Engine/Components/Diagnostics/DiagnosticsOverlay.h"
#include "Engine/Components/Diagnostics/ViewportTimingTelemetry.h"
#include "Engine/Components/Panes/OutlinerPanel.h"

#include <imgui.h>

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace Frontier
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class ViewportExecutionMode : uint8_t
{
    Edit     = 0, // [-] - Authoring & manipulation mode
    Simulate = 1, // [-] - In-place physics/world simulation mode
    Play     = 2, // [-] - Runtime play session mode (supports Play/Pause)
};

enum class DiagnosticsTabCategory : uint8_t
{
    Timing   = 0, // [-] - Frame time sparkline & percentile statistics
    Scene    = 1, // [-] - Constructed/visible slot breakdown
    Render   = 2, // [-] - Quality, raytracing & render scale telemetry
    Profiler = 3, // [-] - Detailed per-stage GPU + CPU millisecond breakdown
    Physics  = 4, // [-] - Jolt physics step timing, triggers & PhysicsDebugLog feed
    Vehicle  = 5, // [-] - Live VehiclePhysicsRig telemetry (speed, RPM, boost, surface, tire temp)
};

enum class ConstructCategoryRail : uint8_t
{
    All             = 0, // [-] - All constructable entries
    Environment     = 1, // [-] - Atmosphere, Sun, Moon, Stars
    Weather         = 2, // [-] - Clouds, Wind, Fog, Precipitation, God Rays, Rainbow
    Cameras         = 3, // [-] - Perspective, Orthographic, Cinematic cameras
    Geometry        = 4, // [-] - Primitive meshes and volumes
    Lighting        = 5, // [-] - Point, Spot, Directional, Area luminaires
    Vehicle         = 6, // [-] - Wheeled and airborne vehicles
    ScenePrimitives = 7, // [-] - Legacy generic fallback rail (WorkspacePanesValidation)
    Organization    = 8, // [-] - Legacy organizational folders rail (WorkspacePanesValidation)
};

enum class ConstructModalStage : uint8_t
{
    Entities   = 0, // [-] - Step 01: browse & search entity grid
    Properties = 1, // [-] - Step 02: edit display name & add to scene
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct ConstructRegistryEntry
{
    std::string               RegistryKey    {};                                         // [-] - Stable key (e.g. "env:sun")
    std::string               Title          {};                                         // [-] - Tile display title ("Sun")
    std::string               DefaultTitle   {};                                         // [-] - Initial Step 02 editable title ("Sun" / "Moon 2")
    std::string               CategoryLabel  {};                                         // [-] - Subtitle shown in Step 02 ("Environment")
    std::string               Description    {};                                         // [-] - Short summary shown in Step 02
    std::string               FolderCaption  {};                                         // [-] - Target folder label ("Environment")
    ConstructCategoryRail     Rail           = ConstructCategoryRail::Environment;       // [-] - Left rail membership
    EnvironmentSymbolCategory Symbol         = EnvironmentSymbolCategory::None;          // [-] - Dedicated environment vector icon
    ConstructSlotCategory     FallbackIcon   = ConstructSlotCategory::GeometryVolume;    // [-] - Fallback icon when Symbol == None
    bool                      Disabled       = false;                                    // [-] - Greyed out (already added or not yet implemented)
    std::string               BadgeText      {};                                         // [-] - Optional short pill ("Added", "1 / 6", "Soon")
    std::string               DisabledReason {};                                         // [-] - Hover tooltip explanation when Disabled == true
};

struct ViewportDisplaySettings
{
    uint32_t QualityTier           = 3u;     // [idx] - 0=Low, 1=Medium, 2=Standard, 3=High, 4=Ultra
    uint32_t DebugChannelIndex     = 0u;     // [idx] - 0=Off, 1..22=Modular/Nanite, 28..29=Hi-Z GTAO, 30..37=3D Surfel GI Debug Views
    uint32_t RenderEngineIndex     = 2u;     // [idx] - 0=MatCap, 1=OpenPbrDirect, 2=SurfelGi, 3=HighEndCwbvh8Gi, 4=PtRealtime, 5=PtFinal
    uint32_t ShadowAlgorithmIndex  = 0u;     // [idx] - 0=ContactPcss, 1=PcssPlaneAware, 2=ShadowRayMarch, 3=PcfBilinear, 4=WideTreeRayQuery
    uint32_t SurfelGiTierIndex     = 1u;     // [idx] - 0=LowStaticBaked, 1=MidDynamicHiZ, 2=HighFullDynamic
    uint32_t ReflectionSourceIndex = 0u;     // [idx] - 0=WideTreeRaytrace, 1=SkyEnvironment
    uint32_t SurfelReflectionMethodIndex = 0u; // [idx] - 0=GI 1/2 RIS, 1=BVH Full Direct, 2=GI Cache Fast (0-Ray)
    uint32_t SurfelDirectLightingIndex   = 0u; // [idx] - 0=4-Tier Hybrid (Default), 1=Exact Top-4, 2=Sun+Analytical Fast
    uint32_t TraceResolutionIndex  = 0u;     // [idx] - 0=Full Trace, 1=1/2 Trace, 2=1/4 Trace
    float    RenderScalePercent    = 100.0f; // [%]   - Internal resolution percentage [50..200]
    bool     ReflectionsEnabled    = true;   // [-]   - Specular reflections toggle
    bool     AntiAliasingEnabled   = true;   // [-]   - Spatial shadow filter / AA toggle
    bool     RaytracingEnabled     = true;   // [-]   - Hardware CWBVH8 raytracing toggle
    bool     HiZGtaoEnabled        = true;   // [-]   - Hi-Z GTAO screen-space horizon AO + bent normals
    float    HiZGtaoStrength       = 1.0f;   // [x]   - Hi-Z GTAO occlusion strength [0..2]
    uint32_t HiZGtaoSliceCount     = 4u;     // [cnt] - Hi-Z GTAO directional slices [2..8]
    uint32_t HiZGtaoStepsPerSide   = 4u;     // [cnt] - Hi-Z GTAO horizon march steps per side [2..8]
    float    HiZGtaoSearchRadiusM  = 0.85f;  // [m]   - Hi-Z GTAO world-space search radius [0.25..3.0]
    uint32_t GiCandidateIndex         = 1u;     // [idx] - 0=StokesContour, 1=SurfelRadiosity
    uint32_t SurfelGiRenderMode       = 0u;     // [0..8]- HTML 3D Surfel GI render/diagnostic mode
    bool     SurfelFreezeRadiosity    = false;  // [-]   - Freeze Pass 2b surfel radiosity (0 ms GI)
    bool     SurfelContactRayEnabled  = true;   // [-]   - Short-range CWBVH8 contact AO ray
    float    SurfelContactRayRangeM   = 0.42f;  // [m]   - Contact ray reach [0..1.5]
    bool     SurfelDynamicSceneMode   = false;  // [-]   - Dynamic scene responsiveness mode
    float    SurfelReflectionStrength = 1.0f;   // [x]   - CWBVH8 glossy/clearcoat reflection multiplier [0..2]
    float    SurfelShadowSoftness     = 1.0f;   // [x]   - Area/emissive penumbra softness [0.2..2.5]
    float    SurfelSplitRatio         = 0.50f;  // [0-1] - Mode 7 split-screen wipe position [0.05..0.95]
    float    SurfelLodDetail          = 1.0f;   // [x]   - Adaptive Surfel LOD detail multiplier [0.25..2.0]
    float    SurfelBaseSpacingM       = 0.24f;  // [m]   - Finest Surfel lattice spacing [0.10..0.60]
    float    SurfelGiIntensity        = 1.0f;   // [x]   - Surfel GI indirect bounce intensity [0..2.5]
    float    SurfelMaxTraceDistanceM  = 18.0f;  // [m]   - Surfel hemisphere BVH gather reach [4..64]
    uint32_t EmissiveShadowRayBudget = 2u;   // [cnt] - Emissive shadow/visibility ray budget [1..8]
    uint32_t GizmoCoordinateSpaceIndex = 0u; // [idx] - 0=Local (default), 1=Global, 2=World
    uint32_t MatcapChannelIndex    = 0u;     // [idx] - 0=Clay, 1=Ceramic, 2=Metallic, 3=Normal
    uint32_t MatcapShadowIndex     = 1u;     // [0..2]- 0=None, 1=Contact, 2=Soft BVH shadow
    bool     MatcapCavityEnabled   = true;   // [-]   - Studio crevice & ridge cavity shading toggle
    float    MatcapCavityStrength  = 1.0f;   // [0-2] - Cavity contrast multiplier
    float    MatcapRimGain         = 0.35f;  // [0-1] - MatCap silhouette rim boost
    float    CameraFocalLengthMm   = 35.0f;  // [mm]  - Active viewport camera focal length [12..200]
    float    CameraSensorWidthMm   = 36.0f;  // [mm]  - Active viewport camera sensor width [12..70]
    float    CameraApertureFStop   = 2.8f;   // [f/]  - Active viewport camera aperture [1.2..22]
    float    CameraFocusDistanceM  = 6.0f;   // [m]   - Active viewport camera focus distance [0.3..100]
    float    CameraRollDegrees     = 0.0f;   // [deg] - Active viewport camera Dutch roll [-45..45]
    float    CameraNearClipMeters  = 0.10f;  // [m]   - Active viewport camera near clip plane [0.01..5]
    float    CameraFarClipMeters   = 5000.0f;// [m]   - Active viewport camera far clip plane [50..50000]
    float    CameraFlySpeedMps     = 6.0f;   // [m/s] - Viewport WASD fly speed [0.5..60]
    float    CameraSprintMultiplier = 2.5f;  // [x]   - Shift sprint fly speed multiplier [1..8]
    float    CameraPitchLimitDeg   = 89.0f;  // [deg] - Pitch clamp angle [45..89.5]
    bool     CameraLagAuthored         = false; // [-] - True once user explicitly edits Camera Lag in CameraInspector
    bool     CameraLocationLagEnabled  = false; // [-] - Smooth camera position lag toggle
    float    CameraLocationLagSpeed    = 10.0f; // [Hz]- Smooth camera position lag rate [0.5..30]
    bool     CameraRotationLagEnabled  = false; // [-] - Smooth camera rotation lag toggle
    float    CameraRotationLagSpeed    = 10.0f; // [Hz]- Smooth camera rotation lag rate [0.5..30]
    float    CameraMaxLagDistanceM     = 0.0f;  // [m] - Optional maximum lag tether distance (0 = unclamped)
    uint32_t PathTraceTargetSpp    = 256u;   // [spp] - Progressive PT convergence target (0 = render continuously, no cap)
    uint32_t PathTraceBatchSpp     = 1u;     // [spp] - PT samples accumulated per frame (1/2/4/8, HTML lab parity)
    uint32_t PathTraceMaxBounces   = 3u;     // [cnt] - Path tracer maximum bounce depth [1..8]
    uint32_t SmrtShadowRays        = 4u;     // [cnt] - SMRT quadratic shadow ray count [1..8]
    uint32_t SmrtMarchSteps        = 10u;    // [cnt] - SMRT quadratic march steps per ray [4..16]
    float    SkyFillGain           = 1.0f;   // [x]   - Sky dome fill gain multiplier [0..3.0]
    float    ExposureGain          = 1.0f;   // [x]   - Final ACES display exposure gain [0.0625..16.0]
    float    PostProcessSaturation = 1.0f;   // [x]   - Post-process colour saturation [0..2.0]
    float    PostProcessContrast   = 1.0f;   // [x]   - Post-process tonal contrast [0.5..2.0]
    float    PostProcessVignette   = 0.0f;   // [0-1] - Post-process optical vignette darkening [0..1.0]
    float    PostProcessBloomIntensity = 0.0f; // [0-2] - Post-process highlight glow shoulder [0..2.0]
    float    ChromaticAberrationAmount = 0.0f; // [0-1] - Radial RGB dispersion amount [0..1.0]
    bool     ChromaticRadialFalloff    = true; // [-]   - Radial edge weighting for chromatic fringe
    float    FilmGrainAmount           = 0.0f; // [0-1] - Luminance-weighted film grain strength [0..1.0]
    float    FilmGrainSize             = 1.0f; // [px]  - Film grain texel scale [0.5..3.0]
    bool     FilmGrainColor            = false;// [-]   - Independent RGB dye grain vs monochrome silver
    float    FilmGrainLumaWeight       = 0.65f;// [0-1] - Midtone/shadow weighting of grain [0..1.0]
    float    LensDistortionK1          = 0.0f; // [-]   - Barrel (<0) / pincushion (>0) radial warp [-0.5..0.5]
    float    LensDistortionScale       = 1.0f; // [x]   - Post-warp zoom compensation [0.5..1.5]
    float    ScanlinesAmount           = 0.0f; // [0-1] - CRT scanline & phosphor mask strength [0..1.0]
    float    ScanlinesDensity          = 1.0f; // [x]   - Scanline vertical frequency multiplier [0.25..4.0]
    float    SharpenAmount             = 0.0f; // [0-2] - Unsharp-mask edge contrast boost [0..2.0]
    float    SharpenRadius             = 1.0f; // [px]  - Unsharp-mask sample radius [0.5..3.0]
    float    SharpenThreshold          = 0.02f;// [0-1] - Edge luma delta threshold [0..0.25]
    float    HeatShimmerAmount         = 0.0f; // [0-1] - Rising-air thermal UV refraction [0..1.0]
    float    HeatShimmerSpeed          = 1.2f; // [Hz]  - Thermal plume upward speed [0..5.0]
    float    HeatShimmerScale          = 1.0f; // [x]   - Thermal eddy spatial frequency [0.2..4.0]
    float    GlitchAmount              = 0.0f; // [0-1] - Digital scanblock tear & channel split [0..1.0]
    float    GlitchBlockSize           = 16.0f;// [px]  - Digital tear block height [2..64]
    float    GlitchColorSplit          = 0.35f;// [0-1] - Glitch RGB channel separation [0..1.0]
    float    RainbowIntensity          = 0.0f; // [0-2] - Antisolar primary/secondary spectral bow gain [0..2.0]
    float    RainbowPrimaryRadiusDeg   = 42.0f;// [deg] - Antisolar primary rainbow cone angle [36..48]
    float    RainbowSecondaryStrength  = 0.35f;// [0-1] - Secondary 51-deg bow relative intensity [0..1.0]
    bool     MotionBlurEnabled     = false;  // [-]   - GPU motion blur pass toggle
    uint32_t MotionBlurStyleIndex  = 0u;     // [idx] - 0=CameraVelocity, 1=DirectionalShutter, 2=RadialZoom
    float    MotionBlurShutterAngleDeg = 180.0f; // [deg] - Rotary shutter angle [1..360]
    float    MotionBlurIntensity   = 1.0f;   // [x]   - Motion blur velocity strength [0..2.5]
    float    MotionBlurMaxRadiusPx = 24.0f;  // [px]  - Max velocity streak radius [2..48]
    uint32_t MotionBlurSampleCount = 12u;    // [cnt] - Velocity gather sample count [4..16]
    float    MotionBlurDirectionalAngleRad = 0.0f; // [rad] - Directional shutter blur angle
    bool     ClusterLodEnabled       = true;   // [-]   - Nanite-like cluster LOD drives the viewport BVH
    float    ClusterLodPixelError    = 1.25f;  // [px]  - Screen-space LOD error budget (0.5 quality / 1.25 balanced / 2.5 / 5 aggressive)
    int32_t  ClusterForcedLodLevel   = -1;     // [lvl] - -1 = automatic view cut, >= 0 = force exact pyramid level
    bool     ClusterWireframeOverlay = false;  // [-]   - Analytical triangle wireframe overlay across active viewport view
    bool     AtmosphereSkyEnabled  = true;   // [-]   - Physical Bruneton/Hillaire atmospheric sky toggle
    bool     VolumetricCloudsEnabled = false;// [-]   - Raymarched volumetric cloud deck toggle (default off for Clear Sky)
    bool     CloudShadowsEnabled   = false;  // [-]   - Volumetric cloud ground shadow casting toggle
    bool     CelestialStarsEnabled = true;   // [-]   - Sun disc, moons & nocturnal starfield toggle
    bool     DayCyclePlaying       = false;  // [-]   - Advances solar ephemeris time of day
    float    SolarTimeOfDayHours   = 10.5f;  // [h]   - Solar time of day [0..24]
    float    CloudFraction         = 0.34f;  // [0-1] - Cloud sky fraction [0..1]
    float    CloudWindSpeedMps     = 0.0f;   // [m/s] - Static cloud deck by default (0 = no fake movement)
};

struct ViewportPaneSurfaceSpecification
{
    uint32_t                 PaneIndex     = 0u;
    uint32_t                 WidthPx       = 0u;
    uint32_t                 HeightPx      = 0u;
    ViewportProjectionPreset Projection    = ViewportProjectionPreset::Perspective;
    ViewportExecutionMode    ExecutionMode = ViewportExecutionMode::Edit;
    bool                     PlayPaused    = false;
    ViewportDisplaySettings  Display       {};
};

struct ViewportRasterSurface
{
    const void* SoftwareTextureData = nullptr; // [-] - Optional ImTextureData* for headless / CPU readback display
    uint64_t    NativeTextureHandle = 0ull;    // [-] - Optional GPU ImTextureID handle
};

using ViewportPaneRasterCallback      = std::function<ViewportRasterSurface(const ViewportPaneSurfaceSpecification&)>;
using ViewportPaneInteractionCallback = std::function<void(uint32_t PaneIndex, Rectangle2D PaneBounds, const PaneInputReading& Input)>;

//------------------------------------------------------------------------------------------------------------------------
//                                                  FUNCTION PROTOTYPES
//------------------------------------------------------------------------------------------------------------------------

class ViewportPanel
{
public:
    using NavigationCallback          = std::function<void(ViewportNavigationDirective)>;
    using ConstructCanvasDropCallback = std::function<void(int32_t TemplateIndex, int32_t PresetIndex, Point2D CanvasLogicalPos)>;
    using ConstructApplyCallback      = std::function<void(std::string_view RegistryKey, std::string_view CustomTitle)>;
    using WorkspaceSwitchCallback     = std::function<void(uint32_t WorkspaceIndex)>;

    ViewportPanel() noexcept;
    ~ViewportPanel() noexcept;

    ViewportPanel(const ViewportPanel&)            = delete;
    ViewportPanel& operator=(const ViewportPanel&) = delete;

    void AttachOutliner(OutlinerPanel* SourceOutliner) noexcept;
    void AssignNavigationCallback(NavigationCallback Callback);
    void AssignCanvasRasterImage(const uint8_t* RgbaPixels, uint32_t WidthPx, uint32_t HeightPx);
    void AssignCanvasGpuTexture(uint64_t NativeTextureHandle, uint32_t WidthPx, uint32_t HeightPx) noexcept;
    void ClearCanvasRasterImage() noexcept;
    void ConfigureConstructCanvasDropCallback(ConstructCanvasDropCallback Callback);
    void ConfigureConstructRegistry(std::vector<ConstructRegistryEntry> Entries);
    void ConfigureConstructApplyCallback(ConstructApplyCallback Callback);
    void ConfigureConstructRail(ConstructCategoryRail Rail) noexcept;
    void SelectConstructPreviewEntry(std::string_view RegistryKey);
    void ConfigureOpenContentBrowserCallback(std::function<void()> Callback);
    void ConfigureRasterCallback(ViewportPaneRasterCallback Callback);
    void ConfigureInteractionCallback(ViewportPaneInteractionCallback Callback);
    void ConfigureViewportTimingBreakdown(const ViewportTimingBreakdown& Breakdown) noexcept;
    void ConfigurePhysicsTelemetry(const PhysicsTelemetryReading& Reading);
    void ConfigureDiagnosticsCategory(DiagnosticsTabCategory Category) noexcept { DiagnosticsCategory = Category; }
    [[nodiscard]] DiagnosticsTabCategory         QueryDiagnosticsCategory() const noexcept { return DiagnosticsCategory; }
    [[nodiscard]] const PhysicsTelemetryReading& QueryLastPhysicsTelemetry() const noexcept { return LastPhysicsTelemetry; }
    void ConfigureProbeReadoutText(std::string_view ReadoutText);
    void ConfigureSceneTitle(std::string_view Title);
    void ConfigureWorkspaceSwitchCallback(WorkspaceSwitchCallback Callback);
    void ConfigureExecutionMode(ViewportExecutionMode Mode, bool Paused = false) noexcept;
    void TogglePlayPause() noexcept;
    void RequestSimulationStep() noexcept { StepRequested = true; }
    [[nodiscard]] bool ConsumeSimulationStepRequest() noexcept
    {
        const bool pending = StepRequested;
        StepRequested = false;
        return pending;
    }
    void ConfigureSplitViewport(bool SplitEnabled) noexcept;
    void ConfigureDiagnosticsVisible(bool Visible) noexcept;
    void AdvanceDebugChannelCycle() noexcept;
    void ConfigureRenderSettingsSheetOpen(bool Open) noexcept;
    void ConfigureSurfelTierDropdownOpen(bool Open) noexcept { SurfelTierDropdownOpen = Open; }
    void ConfigureConstructSheetOpen(bool Open) noexcept;
    void ConfigureProjectionDropdownOpen(bool Open) noexcept;
    void ConfigurePrimaryProjection(ViewportProjectionPreset Preset) noexcept;
    void ConfigureSecondaryProjection(ViewportProjectionPreset Preset) noexcept;

    void Render(
        PixelSpace&             Surface,
        Rectangle2D             Bounds,
        const PaneInputReading& IncomingInput,
        double                  Δt,
        PixelSpace*             OverlaySurface = nullptr);

    void PresentInImGuiPane(double Δt, float ScaleFactor = 1.0f);

    [[nodiscard]] ViewportExecutionMode          QueryExecutionMode() const noexcept;
    [[nodiscard]] bool                           QueryPlayPaused() const noexcept;
    [[nodiscard]] bool                           QuerySplitViewportEnabled() const noexcept;
    [[nodiscard]] bool                           QueryDiagnosticsVisible() const noexcept;
    [[nodiscard]] bool                           QueryDiagnosticsPaused() const noexcept { return DiagnosticsPaused; }
    [[nodiscard]] bool                           QueryRenderSettingsSheetOpen() const noexcept;
    [[nodiscard]] bool                           QueryConstructSheetOpen() const noexcept;
    [[nodiscard]] ConstructCategoryRail          QueryConstructRail() const noexcept { return ConstructRail; }
    [[nodiscard]] ConstructModalStage            QueryConstructStage() const noexcept { return ConstructStage; }
    [[nodiscard]] bool                           QueryProjectionDropdownOpen() const noexcept;
    [[nodiscard]] bool                           QueryWorkspaceDropdownOpen() const noexcept { return WorkspaceDropdownOpen; }
    [[nodiscard]] ViewportProjectionPreset       QueryPrimaryProjection() const noexcept;
    [[nodiscard]] ViewportProjectionPreset       QuerySecondaryProjection() const noexcept;
    [[nodiscard]] uint32_t                       QueryActivePaneIndex() const noexcept;
    [[nodiscard]] float                          QueryViewportZoomScale() const noexcept;
    [[nodiscard]] Rectangle2D                    QueryLastCanvasPaneBounds() const noexcept;
    [[nodiscard]] Rectangle2D                    QueryLastCanvasPhysicalBounds() const noexcept;
    [[nodiscard]] const ViewportDisplaySettings& QueryDisplaySettings() const noexcept;
    [[nodiscard]] ViewportDisplaySettings&       AccessDisplaySettings() noexcept;
    [[nodiscard]] const ImTextureData&           QueryCanvasRasterTexture() const noexcept { return CanvasRasterTexture; }

private:
    void PushDiagnosticsSample(double Δt) noexcept;
    void RenderCanvasPane(
        PixelSpace&              Surface,
        Rectangle2D              PaneBounds,
        ViewportProjectionPreset Projection,
        uint32_t                 PaneIndex,
        uint32_t                 ConstructedCount,
        const PaneInputReading&  Input,
        bool                     OverlayCoversCanvas);
    void RenderDiagnosticsPanel(
        PixelSpace&             Surface,
        Rectangle2D             CanvasBounds,
        uint32_t                ConstructedCount,
        uint32_t                VisibleCount,
        const PaneInputReading& Input);
    [[nodiscard]] Rectangle2D QueryConstructDialogBounds(Rectangle2D Bounds) const noexcept;
    void RenderConstructDialog(
        PixelSpace&             Overlay,
        Rectangle2D             Bounds,
        const PaneInputReading& Input,
        double                  Δt);
    void RenderSettingsSheet(
        PixelSpace&             Overlay,
        Rectangle2D             Bounds,
        Point2D                 GearButtonRightBottom,
        const PaneInputReading& Input);

    OutlinerPanel*             AttachedOutliner        = nullptr;                                 // [-]   - Bound Outliner / LayerStack
    std::string                SceneTitle              = "Scene";                                 // [-]   - Viewport identity heading
    ViewportExecutionMode      ExecutionMode           = ViewportExecutionMode::Edit;             // [-]   - Active Edit/Simulate/Play mode
    bool                       PlayPaused              = false;                                   // [-]   - Play session paused indicator
    bool                       StepRequested           = false;                                   // [-]   - One-shot single-tick step trigger from toolbar
    bool                       SplitViewportEnabled    = false;                                   // [-]   - Dual side-by-side viewport toggle
    bool                       DiagnosticsVisible      = false;                                   // [-]   - Diagnostics overlay active
    bool                       RenderSettingsSheetOpen       = false;                                   // [-]   - Dedicated Render Settings panel open
    bool                       RenderMenuOpen              = false;                                   // [-]   - Render header menu open
    uint32_t                   RenderSettingsSection       = 0u;                                      // [idx] - Render panel section (0 Renderer, 1 Lighting, 2 Path Tracing, 3 Nanite, 4 Atmosphere)
    Rectangle2D                RenderMenuButtonBounds      {};                                        // [px]  - Header Render menu button bounds
    bool                       ConstructSheetOpen      = false;                                   // [-]   - Construct dialog open
    bool                       ProjectionDropdownOpen  = false;                                   // [-]   - Projection selector open
    bool                       WorkspaceDropdownOpen       = false;                           // [-]   - Workspace selector open
    Rectangle2D                WorkspaceButtonBounds       {};                                // [px]  - Workspace selector trigger bounds
    WorkspaceSwitchCallback    WorkspaceSelectionCallback {};                                // [-]   - Scene/Fracture transition callback
    bool                       HeaderDebugDropdownOpen = false;                                   // [-]   - Header Debug View DropdownSelector open
    bool                       DebugDropdownOpen       = false;                                   // [-]   - Debug View DropdownSelector open
    bool                       EngineDropdownOpen      = false;                                   // [-]   - Render Engine DropdownSelector open
    bool                       ShadowDropdownOpen      = false;                                   // [-]   - Shadow Algorithm DropdownSelector open
    bool                       SurfelTierDropdownOpen  = false;                                   // [-]   - Surfel GI Quality Tier DropdownSelector open
    Rectangle2D                HeaderDebugButtonBounds {};                                        // [px]  - Last Header Debug button bounds
    Rectangle2D                ActiveProjectionAnchorBounds {};                                   // [px]  - Active Projection selector anchor (toolbar or pane chip)
    Rectangle2D                DebugButtonBounds       {};                                        // [px]  - Last Debug View button bounds
    Rectangle2D                EngineButtonBounds      {};                                        // [px]  - Last Engine selector button bounds
    Rectangle2D                ShadowButtonBounds      {};                                        // [px]  - Last Shadow selector button bounds
    Rectangle2D                SurfelTierButtonBounds  {};                                        // [px]  - Last Surfel Tier selector button bounds
    ViewportProjectionPreset   PrimaryProjection       = ViewportProjectionPreset::Perspective;   // [-]   - Primary pane projection
    ViewportProjectionPreset   SecondaryProjection     = ViewportProjectionPreset::Top;           // [-]   - Split secondary pane projection
    uint32_t                   ActivePaneIndex         = 0u;                                      // [idx] - Focused pane in split mode (0/1)
    ViewportDisplaySettings    DisplaySettings         {};                                        // [-]   - Quality, AA, GI, RT & scale
    DiagnosticsTabCategory     DiagnosticsCategory     = DiagnosticsTabCategory::Timing;          // [-]   - Active diagnostics view tab
    bool                       DiagnosticsPaused       = false;                                   // [-]   - Freeze sparkline sampling
    DiagnosticsOverlaySession  DiagnosticsSession      {};                                        // [-]   - Reusable DiagnosticsOverlay session
    std::array<float, 600>     IntervalHistoryMs      {};                                        // [ms]  - 10 Hz timing samples (600 = 60 s window)
    uint32_t                   HistoryWriteCursor      = 0u;                                      // [idx] - Ring buffer write cursor
    float                      HistoryPendingMs        = 0.0f;                                    // [ms]  - Frame-time accumulator for the next 10 Hz sample
    float                      HistoryPendingSeconds   = 0.0f;                                    // [s]   - Elapsed time inside the pending sample bucket
    uint32_t                   HistoryPendingFrames    = 0u;                                      // [cnt] - Frames inside the pending sample bucket
    ViewportTimingBreakdown       LastViewportTiming     {};                                        // [ms]  - Latest per-stage GPU/CPU telemetry
    PhysicsTelemetryReading       LastPhysicsTelemetry   {};                                        // [-]   - Latest Jolt Physics & Vehicle F3 telemetry
    std::array<float, 120>        PhysicsStepHistoryMs   {};                                        // [ms]  - Rolling physics step compute sparkline
    uint32_t                      PhysicsHistoryCursor   = 0u;                                      // [idx] - Rolling physics sparkline cursor
    ConstructCategoryRail      ConstructRail           = ConstructCategoryRail::All;              // [-]   - Active Construct category rail
    ConstructModalStage        ConstructStage          = ConstructModalStage::Entities;           // [-]   - Step 01 Entities vs Step 02 Properties
    float                      ConstructGridScrollY    = 0.0f;                                    // [px]  - Construct tile grid scroll offset
    TextEditBuffer             ConstructSearchEditor   {};                                        // [-]   - Construct Step 01 search filter buffer
    TextEditBuffer             ConstructTitleEditor    {};                                        // [-]   - Construct Step 02 editable title buffer
    std::string                ConstructSelectedKey    {};                                        // [-]   - RegistryKey chosen in Step 01
    std::vector<ConstructRegistryEntry> ConstructRegistry {};                                     // [-]   - Configured Construct modal entries (empty = legacy fallback)
    ConstructApplyCallback     OnConstructApply        {};                                        // [-]   - Invoked when Step 02 "Add to scene +" triggers
    float                      ViewportZoomScale       = 1.0f;                                    // [x]   - Interactive canvas zoom multiplier
    Rectangle2D                LastCanvasPaneBounds    {};                                        // [px]  - Last rendered active sub-viewport rect
    Rectangle2D                LastCanvasPhysicalBounds{};                                        // [px]  - Last rendered active sub-viewport physical rect
    NavigationCallback         OnNavigationDirective   {};                                        // [-]   - Optional callback when + / - / Fit triggers
    ConstructCanvasDropCallback OnConstructCanvasDrop  {};                                        // [-]   - Optional drag-to-canvas Construct drop callback
    std::function<void()>      OpenContentBrowserCallback {};                                     // [-]   - Callback invoked by Content Browser button
    bool                       ConstructTilePressed    = false;                                   // [-]   - Tile pressed inside Construct dialog
    bool                       ConstructDragActive     = false;                                   // [-]   - Tile dragged onto 3D canvas
    Point2D                    ConstructDragOrigin     {};                                        // [px]  - Press position for Construct drag deadzone
    int32_t                    ConstructDragTemplateIndex = -1;                                   // [idx] - Template index being dragged/clicked
    ConstructSlotCategory      ConstructDragCategory   = ConstructSlotCategory::GeometryVolume;
    std::string                ConstructDragLabel      {};                                        // [-]   - Label shown on floating Construct ghost

    ViewportPaneRasterCallback      RasterCallback               {};                                   // [-]   - Optional GPU / software surface feeder
    ViewportPaneInteractionCallback InteractionCallback          {};                                   // [-]   - Optional canvas pointer router
    int32_t                         CapturedInteractionPaneIndex = -1;                                 // [idx] - Pane holding pointer drag across borders
    std::string                     ProbeReadoutText        {};                                        // [-]   - Optional bottom strip readout
    ImTextureData                   CanvasRasterTexture     {};                                        // [-]   - Optional live GTX/RTX viewport texture
    uint64_t                        CanvasGpuTextureHandle  = 0ull;                                    // [-]   - GPU-resident ImTextureID (zero-copy viewport)
    uint32_t                        CanvasGpuWidthPx        = 0u;                                      // [px]  - GPU-resident viewport width
    uint32_t                        CanvasGpuHeightPx       = 0u;                                      // [px]  - GPU-resident viewport height
};

//------------------------------------------------------------------------------------------------------------------------
//                                                 INLINE IMPLEMENTATIONS
//------------------------------------------------------------------------------------------------------------------------

inline void ViewportPanel::AttachOutliner(OutlinerPanel* SourceOutliner) noexcept
{
    AttachedOutliner = SourceOutliner;
}

inline void ViewportPanel::AssignNavigationCallback(NavigationCallback Callback)
{
    OnNavigationDirective = std::move(Callback);
}

inline float ViewportPanel::QueryViewportZoomScale() const noexcept
{
    return ViewportZoomScale;
}

inline Rectangle2D ViewportPanel::QueryLastCanvasPaneBounds() const noexcept
{
    return LastCanvasPaneBounds;
}

inline Rectangle2D ViewportPanel::QueryLastCanvasPhysicalBounds() const noexcept
{
    return LastCanvasPhysicalBounds;
}

inline ViewportExecutionMode ViewportPanel::QueryExecutionMode() const noexcept
{
    return ExecutionMode;
}

inline bool ViewportPanel::QueryPlayPaused() const noexcept
{
    return PlayPaused;
}

inline bool ViewportPanel::QuerySplitViewportEnabled() const noexcept
{
    return SplitViewportEnabled;
}

inline bool ViewportPanel::QueryDiagnosticsVisible() const noexcept
{
    return DiagnosticsVisible;
}

inline bool ViewportPanel::QueryRenderSettingsSheetOpen() const noexcept
{
    return RenderSettingsSheetOpen;
}

inline bool ViewportPanel::QueryConstructSheetOpen() const noexcept
{
    return ConstructSheetOpen;
}

inline void ViewportPanel::ConfigureProjectionDropdownOpen(bool Enabled) noexcept
{
    ProjectionDropdownOpen = Enabled;
}

inline bool ViewportPanel::QueryProjectionDropdownOpen() const noexcept
{
    return ProjectionDropdownOpen;
}

inline ViewportProjectionPreset ViewportPanel::QueryPrimaryProjection() const noexcept
{
    return PrimaryProjection;
}

inline ViewportProjectionPreset ViewportPanel::QuerySecondaryProjection() const noexcept
{
    return SecondaryProjection;
}

inline uint32_t ViewportPanel::QueryActivePaneIndex() const noexcept
{
    return ActivePaneIndex;
}

inline const ViewportDisplaySettings& ViewportPanel::QueryDisplaySettings() const noexcept
{
    return DisplaySettings;
}

inline ViewportDisplaySettings& ViewportPanel::AccessDisplaySettings() noexcept
{
    return DisplaySettings;
}

} // namespace Frontier
