/*============================================================================================================================================
                                                              EDITORLIFECYCLE.H
============================================================================================================================================*/
// 🧩 Editor-only authoring loop orchestrating WorkspaceDockContainer, ControlCentrePanel, WorkspaceLifecycle, and GPU .slang overlay hooks

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Configuration/BuildConfiguration.h"

#if FRONTIER_EDITOR_ENABLED

#include "Engine/Codecs/ComponentSpaceCodec.h"
#include "Engine/ComponentClass/ComponentClassDefinition.h"
#include "Engine/ComponentClass/ComponentClassValidator.h"
#include "Engine/ComponentClass/ComponentWorldPlacement.h"
#include "Engine/SimulationSpace/EditorSimulationAdapter.h"
#include "Engine/SimulationSpace/WorldSimulationSession.h"
#include "Engine/ComponentClass/ControlVehicleClassBuilder.h"
#include "Engine/Components/Appearance/TypographyRepository.h"
#include "Engine/Components/Camera/CameraLagComponent.h"
#include "Engine/Components/ControlCentre/ControlCentrePanel.h"
#include "Engine/Components/Diagnostics/ViewportTimingTelemetry.h"
#include "Engine/Components/Docking/WorkspaceDockContainer.h"
#include "Engine/Editor/Explorer/ContentBrowser.h"
#include "Engine/Editor/Inspectors/InspectorRegistry.h"
#include "Engine/Editor/WorldEnvironmentRegistry.h"
#include "Engine/Editor/WorldInstanceEditorBridge.h"
#include "Engine/GeometricRaster/Gizmo/TransformGizmo.h"
#include "Engine/GeometricRaster/Gizmo/WorldGizmoOverlayRasterization.h"
#include "Engine/GeometricRaster/GlobalIllumination/ApocalypticCityBuilder.h"
#include "Engine/GeometricRaster/GlobalIllumination/ShowcaseGalleryScene.h"
#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/Input/InputExtension.h"
#include "Engine/Lifecycle/LifecycleSequence.h"
#include "Engine/Lifecycle/WorkspaceLifecycle.h"
#include "Engine/Windowing/PlatformWindow.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <thread>
#include <memory>
#include <string_view>
#include <vector>

namespace Frontier::GeometricRaster
{
class ImGuiOverlayRasterization;
}

namespace Frontier
{
class ThumbnailSheetRepository;
}

namespace Frontier::Workspaces::Fracture
{
class FractureWorkspaceHost;
}

namespace Frontier::Lifecycle
{

struct ProjectEditorSceneAdapter;

enum class EditorAuthoringWorkspace : uint8_t
{
    Scene    = 0u,
    Fracture = 1u,
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct EditorStartupConfiguration
{
    Windowing::WindowConfigurationDescriptor WindowDescriptor =
        Windowing::WindowConfigurationDescriptor::ConstructApplicationWindow("Frontier", 1600u, 980u); // [-] - Primary editor window
    std::filesystem::path FontRepositoryRoot {};                                                      // [-] - Optional EngineContent/FontsArchives path
    std::filesystem::path ProjectSpacePath {};                                                         // [-] - Optional .projectspace persistence path
    uint32_t              ProjectSceneVariantIndex = 0u;                                              // [idx]- Selected project scene/lobby variant ordinal
    OutlinerTitleVariant                  OutlinerHeading         = OutlinerTitleVariant::Outliner; // [-] - Outliner vs LayerStack heading
    double                                MaximumStep             = 0.100;                          // [s] - Upper Δt clamp per authoring tick
    bool                                        PopulateShowcaseScene   = false;                          // [-] - Populate default ControlVehicle scene in Outliner & GTX Viewport
    bool                                        PopulateBlankPlaneSkyScene = false;                       // [-] - Populate blank Ground Plane & Clear Sky scene instead of the default scene
    bool                                        PopulateApocalypticCityScene = false;                     // [-] - Populate procedural Apocalyptic City Racing Level
    GeometricRaster::VulkanInterchange*         VulkanDevice            = nullptr;                        // [-] - Optional hardware Vulkan device for GPU .slang World & Gizmo passes
    GeometricRaster::ImGuiOverlayRasterization* ImGuiPresenter          = nullptr;                        // [-] - Optional ImGui Vulkan presenter for zero-readback GPU viewport
    std::filesystem::path                       CompiledShaderDirectory {};                               // [-] - Optional CompiledShaders/ path for GPU .slang SPIR-V modules
    std::function<void()>                       EventPumpCallback       {};                               // [-] - Optional OS window message pump invoked between shader compiles
};

struct EditorLifecycleReading
{
    LifecyclePhase                 SequencePhase       = LifecyclePhase::Dormant; // [-]     - GPU overlay / editor participant phase
    LifecycleStepMetrics           SequenceMetrics     {};                        // [-]     - Authoring tick counters
    uint32_t                       ActiveWindowCount   = 0u;                      // [count] - Active OS / headless host windows
    uint32_t                       RegisteredPaneCount = 0u;                      // [count] - Registered trapezoidal dock panes
    uint32_t                       OpenWorkspaceCount  = 0u;                      // [count] - Open multi-document sessions
    uint32_t                       GpuOverlayCount     = 0u;                      // [count] - Registered GPU .slang overlay hooks
    bool                           ControlCentreOpen   = false;                   // [-]     - True while top Control Centre shade is open
    bool                           ContentBrowserOpen  = false;                   // [-]     - True while bottom ContentBrowser drawer is open
    bool                           AuthoringActive     = false;                   // [-]     - True between Initialize and Finalize
};

//------------------------------------------------------------------------------------------------------------------------
//                                                  FUNCTION PROTOTYPES
//------------------------------------------------------------------------------------------------------------------------

class EditorLifecycle
{
public:
    EditorLifecycle() noexcept;
    ~EditorLifecycle() noexcept;

    EditorLifecycle(const EditorLifecycle&)            = delete;
    EditorLifecycle& operator=(const EditorLifecycle&) = delete;

    // 📝 Registers GPU .slang viewport overlay participants (NavigationOverlay, TransformGizmo, AnnotationExtension).
    template <LifecycleParticipant OverlayParticipantType>
    [[nodiscard]] uint32_t RegisterGpuViewportOverlay(std::string_view Identifier, OverlayParticipantType& OverlayParticipant)
    {
        ++RegisteredGpuOverlays;
        return EditorSequence.RegisterParticipant(Identifier, OverlayParticipant);
    }

    [[nodiscard]] bool Initialize(const EditorStartupConfiguration& Configuration = {}) noexcept;
    [[nodiscard]] bool ActivateAuthoringWorkspace(EditorAuthoringWorkspace Workspace);
    [[nodiscard]] EditorAuthoringWorkspace QueryActiveAuthoringWorkspace() const noexcept { return ActiveAuthoringWorkspace; }
    [[nodiscard]] bool AttachVulkanGizmoOverlay(
        GeometricRaster::VulkanInterchange* BoundDevice,
        const std::filesystem::path&        CompiledShaderDirectory);
    void               AssignReturnToProjectBrowserCallback(std::function<void()> Callback);
    void               ConfigureActiveProjectTitle(std::string_view ProjectTitle);
    void               PopulateShowcaseGallerySession(uint32_t RenderWidthPx = 640u, uint32_t RenderHeightPx = 384u);
    void               PopulateBlankPlaneSkySession(uint32_t RenderWidthPx = 640u, uint32_t RenderHeightPx = 384u);
    void               OpenBlankProjectSpaceSession(
        const std::filesystem::path& ProjectSpaceFile,
        uint32_t                     RenderWidthPx  = 640u,
        uint32_t                     RenderHeightPx = 384u);
    void               PopulateApocalypticCitySession(uint32_t RenderWidthPx = 1280u, uint32_t RenderHeightPx = 720u);
    void               OpenProjectSpaceSession(
        const std::filesystem::path& ProjectSpaceFile,
        uint32_t                     RenderWidthPx     = 640u,
        uint32_t                     RenderHeightPx    = 384u,
        uint32_t                     SceneVariantIndex = 0u);
    bool               CaptureAndSaveActiveLevelScreenshot();
    [[nodiscard]] std::filesystem::path QueryActiveLevelScreenshotPath() const noexcept { return ActiveLevelScreenshotPath; }
    void               RefreshShowcaseViewportRaster();
    void               FrameShowcaseCameraSelection() noexcept;

    [[nodiscard]] OutlinerSlotToken SpawnComponentClassPlacement(
        std::string_view             ClassTitle,
        Mathematics::Axis3D          WorldPosition,
        OutlinerSlotToken            ExplicitEnclosure = {},
        const std::filesystem::path& OptionalAssetPath = {});
    void SynchronizeComponentPlacementOverrides();
    [[nodiscard]] const ComponentClass::ComponentWorldPlacementRegister& QueryWorldPlacements() const noexcept { return WorldPlacements; }
    [[nodiscard]] World::WorldInstanceRegister&                          AccessWorldRegister() noexcept { return WorldRegister; }
    [[nodiscard]] const World::WorldInstanceRegister&                    InspectWorldRegister() const noexcept { return WorldRegister; }
    [[nodiscard]] Editor::WorldInstanceEditorBridge&                     AccessInstanceEditorBridge() noexcept { return InstanceEditorBridge; }
    [[nodiscard]] World::WorldSceneSyncBridge&                           AccessSceneSyncBridge() noexcept { return SceneSyncBridge; }
    [[nodiscard]] const std::vector<ComponentClass::ComponentClassDefinition>& QueryComponentDefinitions() const noexcept { return ComponentDefinitions; }
    [[nodiscard]] bool BeginWorldSimulationPlay(std::string* OutError = nullptr);
    [[nodiscard]] bool BeginWorldSimulationFromSceneFile(const std::filesystem::path& ScenePath, std::string* OutError = nullptr);
    [[nodiscard]] bool PauseWorldSimulationPlay() noexcept { return WorldSimulation.Pause(); }
    [[nodiscard]] bool ResumeWorldSimulationPlay() noexcept { return WorldSimulation.Resume(); }
    [[nodiscard]] bool StepWorldSimulationTick(double FixedDeltaSeconds = 1.0 / 60.0) noexcept
    {
        return WorldSimulation.StepSingleTick(
            FixedDeltaSeconds, { DesiredCameraOrigin.X, DesiredCameraOrigin.Y, DesiredCameraOrigin.Z });
    }
    void               StopWorldSimulationPlay() noexcept { WorldSimulation.Stop(); }
    [[nodiscard]] const SimulationSpace::WorldSimulationSession& InspectWorldSimulation() const noexcept { return WorldSimulation; }

    [[nodiscard]] GeometricRaster::ShowcaseWorldSceneBundle* AccessShowcaseScene() noexcept { return ShowcaseBundle.get(); }
    [[nodiscard]] WorldEnvironmentRegistry&                  AccessEnvironmentRegistry() noexcept { return EnvironmentRegistry; }
    [[nodiscard]] InspectorRegistry&                         AccessInspectorRegistry() noexcept { return Inspectors; }
    [[nodiscard]] float QueryCameraFlySpeedScalar() const noexcept { return CameraFlySpeedScalar; }
    [[nodiscard]] Components::CameraLagComponent& AccessEditorCameraLag() noexcept { return EditorCameraLag; }
    [[nodiscard]] const Components::CameraLagComponent& InspectEditorCameraLag() const noexcept { return EditorCameraLag; }
    [[nodiscard]] Editor::TransformGizmo&                    AccessTransformGizmo() noexcept { return WorldTransformGizmo; }
    [[nodiscard]] bool ExecuteAuthoringTick(double Δt);
    [[nodiscard]] bool ExecuteExternalDesktopTick(double Δt);
    [[nodiscard]] bool Suspend() noexcept;
    [[nodiscard]] bool Resume() noexcept;
    void               RequestTermination() noexcept;
    void               Finalize() noexcept;

    void PresentPrimaryEditorImGui(double Δt);
    void RecordFramePresentationTiming(
        float DesktopPollAndUiMs,
        float SwapchainPresentMs,
        float TotalFrameMs,
        float DesktopEventPollMs = 0.0f) noexcept;
    [[nodiscard]] const ViewportTimingBreakdown& QueryLatestViewportTiming() const noexcept { return LatestViewportTiming; }
    [[nodiscard]] bool                           QueryRequiresContinuousRefresh() noexcept;

    [[nodiscard]] bool                                       QueryActive() const noexcept;
    [[nodiscard]] EditorLifecycleReading                     InspectReading() const noexcept;
    [[nodiscard]] Components::HeadlessWorkspaceDockContainer& AccessDockContainer() noexcept;
    [[nodiscard]] ControlCentrePanel&                        AccessControlCentre() noexcept;
    [[nodiscard]] Editor::Explorer::ContentBrowser&          AccessContentBrowser() noexcept;
    [[nodiscard]] WorkspaceLifecycle&                        AccessWorkspaces() noexcept;
    [[nodiscard]] Input::InputExtension&                     AccessInput() noexcept;
    [[nodiscard]] TypographyRepository&                      AccessTypography() noexcept;
    [[nodiscard]] Components::WorkspaceDockPaneToken         QueryOutlinerPaneToken() const noexcept;
    [[nodiscard]] Components::WorkspaceDockPaneToken         QueryViewportPaneToken() const noexcept;
    [[nodiscard]] Components::WorkspaceDockPaneToken         QueryInspectorPaneToken() const noexcept;

private:
    struct OutlinerPlacementLink
    {
        OutlinerSlotToken                      OutlinerSlot   {};
        ComponentClass::WorldPlacementToken    PlacementToken {};
        ComponentClass::ComponentInstanceToken ComponentToken {};
        uint32_t                               ClassIndex     = 0u;
    };

    void PopulateWorldSceneSession(uint32_t RenderWidthPx, uint32_t RenderHeightPx);
    [[nodiscard]] bool EnsureFractureWorkspaceReady();
    [[nodiscard]] bool AttachSelectedSceneGeometryToFracture(std::string& OutDiagnostic);
    void ConfigureSceneContentBrowserActivationCallback();
    void PresentFractureOutlinerInImGui();
    void PresentFractureViewportInImGui();
    void PresentFractureInspectorInImGui();
    void RefreshOutlinerFooterTelemetry() noexcept;
    void SynchronizeShowcaseGizmoAnchor() noexcept;
    void RefreshGizmoOverlayFromCachedWorld();
    void ComputeAspectFitViewportUv(
        float        RawNormU,
        float        RawNormV,
        Rectangle2D  PaneBounds,
        float&       OutNormU,
        float&       OutNormV,
        uint32_t&    OutSurfaceW,
        uint32_t&    OutSurfaceH) const noexcept;
    [[nodiscard]] OutlinerSlotToken ResolveOutlinerSlotForClusterInstance(
        const OutlinerPanel& Outliner,
        uint32_t             ClusterInstanceIndex,
        bool                 AllowGroundPlane = false) const noexcept;
    [[nodiscard]] OutlinerSlotToken PickViewportEntryAtScreenUv(
        WorkspaceSessionPanes& Panes,
        float                  RawNormU,
        float                  RawNormV,
        Rectangle2D            PaneBounds,
        const char*            TriggerTag);
    void LogSelectionChangeEvent(
        const OutlinerPanel& Outliner,
        OutlinerSlotToken    SelectedSlot,
        uint32_t             SelectedClusterInstanceIndex,
        const char*          ReasonTag);
    void ProcessShowcaseViewportInteraction(uint32_t PaneIndex, Rectangle2D PaneBounds, const PaneInputReading& Input);
    void ProcessShowcaseNavigationDirective(ViewportNavigationDirective Directive);
    void SynchronizeContentBrowserColourTargets();
    void SynchronizeShowcaseRendererAfterEdit(bool RebuildGeometry = false);
    void HandleContentDropOnViewport(const ContentRepositoryEntry& Entry, Point2D DropLogicalPos, Rectangle2D ViewportDropBounds);
    void HandleContentDropOnOutliner(const ContentRepositoryEntry& Entry, Point2D DropLogicalPos, Rectangle2D OutlinerDropBounds);
    [[nodiscard]] std::filesystem::path ResolveActiveLevelScreenshotPath() const;
    [[nodiscard]] GeometricRaster::WorldRenderConfiguration BuildViewportWorldRenderConfiguration(
        const WorkspaceSessionPanes& Panes) const noexcept;

    EditorStartupConfiguration                 StartupConfig          {};     // [-]     - Applied editor startup settings
    Components::HeadlessWorkspaceDockContainer DockContainer          {};     // [-]     - Intra-app trapezoidal docking container
    TypographyRepository                       Typography             {};     // [-]     - .FontSpace typeface & 13px tab-strip faces
    ControlCentrePanel                         ControlCentre          {};     // [-]     - Pull-down Control Centre & settings shade
    Editor::Explorer::ContentBrowser           ContentBrowserDrawer   {};     // [-]     - Pull-up ContentBrowser & ColourCodex drawer
    WorkspaceLifecycle                         Workspaces             {};     // [-]     - Multi-document workspace session loop
    Input::InputExtension                      InputParticipant       {};     // [-]     - Hardware input & OS feedback participant
    LifecycleSequence                          EditorSequence         {};     // [-]     - Registered GPU .slang overlay & editor hooks
    std::unique_ptr<GeometricRaster::ShowcaseWorldSceneBundle>       ShowcaseBundle       {}; // [-] - Mounted default world scene & Outliner tokens
    std::unique_ptr<::Frontier::Workspaces::Fracture::FractureWorkspaceHost> FractureWorkspaceHostPtr {}; // [-] - Lazily mounted integrated Fracture authoring host
    WorldEnvironmentRegistry                                         EnvironmentRegistry  {}; // [-] - Authoritative Environment Outliner & WorldScene registry
    World::WorldInstanceRegister                                     WorldRegister        {}; // [-] - Contiguous SoA world instance register
    World::WorldSceneSyncBridge                                      SceneSyncBridge      {}; // [-] - O(rebuilt) transform & atmosphere sync bridge
    Editor::WorldInstanceEditorBridge                                InstanceEditorBridge {}; // [-] - Outliner/WorldScene dual-profile bridge
    InspectorRegistry                                                Inspectors           {}; // [-] - Modular per-type Inspector registry & multi-instance register
    std::unique_ptr<GeometricRaster::TieredWorldRenderSequence>      ShowcaseRenderer     {}; // [-] - Calibrated MatCap / OpenPBR Direct world renderer
    std::unique_ptr<GeometricRaster::VulkanWorldRenderSequence>      GpuWorldRenderer     {}; // [-] - Hardware Vulkan .slang compute world render sequence
    std::unique_ptr<GeometricRaster::WorldGizmoOverlayRasterization> WorldGizmoRasterizer {}; // [-] - Vulkan .slang 3D Gizmo overlay rasterizer
    std::unique_ptr<ThumbnailSheetRepository>                        OutlinerIconSheet    {}; // [-] - GPU-baked 128x128 specimen icons for Outliner rows
    std::vector<uint8_t>                                             CachedWorldRgba8     {}; // [-] - Clean world RGBA8 buffer before gizmo overlay rasterization
    uint32_t                                                         CachedWorldWidthPx   = 0u;
    uint32_t                                                         CachedWorldHeightPx  = 0u;
    VkImageView                                                      LastWorldImageView   = VK_NULL_HANDLE;
    uint32_t                                                         LastTargetWidthPx        = 0u;
    uint32_t                                                         LastTargetHeightPx       = 0u;
    uint32_t                                                         WorldViewportFrameCounter = 1u;
    uint32_t                                                         LastCanvasPaneWidth  = 0u;
    uint32_t                                                         LastCanvasPaneHeight = 0u;
    uint32_t                                                         LastViewportTier     = UINT32_MAX;
    uint32_t                                                         LastViewportDebug    = UINT32_MAX;
    uint32_t                                                         LastRenderEngine     = UINT32_MAX;
    uint32_t                                                         LastShadowAlgorithm  = UINT32_MAX;
    uint32_t                                                         LastSurfelGiTier     = UINT32_MAX;
    uint32_t                                                         LastReflectionSource = UINT32_MAX;
    uint32_t                                                         LastSurfelReflectionMethodIdx = UINT32_MAX;
    uint32_t                                                         LastSurfelDirectLightingIdx   = UINT32_MAX;
    uint32_t                                                         LastTraceResolutionIdx = UINT32_MAX;
    bool                                                             LastClusterLodEnabled  = true;
    float                                                            LastClusterLodPixelError = 1.25f;
    int32_t                                                          LastClusterForcedLod   = -1;
    bool                                                             LastClusterWireframe   = false;
    uint32_t                                                         LastPathTraceTargetSpp = 256u;
    uint32_t                                                         LastPathTraceBatchSpp  = 1u;
    bool                                                             LastHiZGtaoEnabled   = true;
    float                                                            LastHiZGtaoStrength  = 1.0f;
    uint32_t                                                         LastHiZGtaoSlices    = 4u;
    uint32_t                                                         LastHiZGtaoSteps     = 4u;
    float                                                            LastHiZGtaoRadiusM   = 0.85f;
    uint32_t                                                         LastGiCandidate      = 1u;
    uint32_t                                                         LastSurfelRenderMode = 0u;
    bool                                                             LastSurfelFreezeRad  = false;
    bool                                                             LastSurfelContactRay = true;
    float                                                            LastSurfelContactM   = 0.42f;
    bool                                                             LastSurfelDynMode    = false;
    float                                                            LastSurfelReflStr    = 1.0f;
    float                                                            LastSurfelShadowSoft = 1.0f;
    float                                                            LastSurfelSplitRatio = 0.50f;
    float                                                            LastSurfelLodDetail  = 1.0f;
    float                                                            LastSurfelSpacingM   = 0.24f;
    float                                                            LastSurfelGiIntensity = 1.0f;
    float                                                            LastSurfelMaxTraceM  = 18.0f;
    uint32_t                                                         LastEmissiveShadowRays = 2u;
    uint32_t                                                         LastGizmoSpaceIndex    = 0u;
    uint32_t                                                         LastMatcapChannel    = 0u;
    uint32_t                                                         LastMatcapShadowIdx  = 1u;
    bool                                                             LastMatcapCavityOn   = true;
    float                                                            LastMatcapCavityStr  = 1.0f;
    float                                                            LastMatcapRimGain    = 0.35f;
    float                                                            LastCameraFocalMm    = 35.0f;
    float                                                            LastCameraSensorMm   = 36.0f;
    float                                                            LastCameraRollDeg    = 0.0f;
    uint32_t                                                         LastPtMaxBounces     = 3u;
    uint32_t                                                         LastSmrtShadowRays   = 4u;
    uint32_t                                                         LastSmrtMarchSteps   = 10u;
    float                                                            LastSkyFillGain      = 1.0f;
    float                                                            LastExposureGain     = 1.0f;
    float                                                            LastPostProcessSat   = 1.0f;
    float                                                            LastPostProcessCon   = 1.0f;
    float                                                            LastPostProcessVig   = 0.0f;
    bool                                                             LastMotionBlurOn     = false;
    uint32_t                                                         LastMotionBlurStyle  = 0u;
    float                                                            LastMotionBlurShutter = 180.0f;
    float                                                            LastMotionBlurIntensity = 1.0f;
    float                                                            LastMotionBlurRadius = 24.0f;
    uint32_t                                                         LastMotionBlurSamples = 12u;
    float                                                            LastMotionBlurAngle  = 0.0f;
    uint64_t                                                         LastPostProcessSubSig = 0ull;
    uint64_t                                                         LastOutlinerVisibilitySig = 0ull;
    bool                                                             LastReflectionsEnabled = true;
    bool                                                             LastAaEnabled        = true;
    bool                                                             LastRtEnabled        = true;
    bool                                                             LastAtmosphereSky      = true;
    bool                                                             LastCloudsEnabled      = true;
    bool                                                             LastCloudShadowsEnabled = true;
    bool                                                             LastCelestialsEnabled  = true;
    float                                                            LastSolarTimeHours     = 10.5f;
    float                                                            LastCloudFraction      = 0.34f;
    float                                                            LastCloudWindSpeedMps  = 7.0f;
    ViewportProjectionPreset                                         LastPrimaryProjection = ViewportProjectionPreset::Perspective;
    int32_t                                                          LastRenderScalePct   = 100;
    Editor::TransformGizmo                                           WorldTransformGizmo  {}; // [-] - 13-handle 3D Slate GizmoPRO manipulator
    Mathematics::SpatialTransform                                    GizmoActiveTransform {}; // [-] - Working SpatialTransform during active drag
    OutlinerSlotToken                                                LastGizmoSlot            {}; // [id]- Slot currently anchored by WorldTransformGizmo
    OutlinerSlotToken                                                LastOutlinedSlot         {}; // [id]- Slot currently highlighted by GPU silhouette outline
    uint32_t                                                         LastOutlinedClusterIndex = UINT32_MAX; // [idx] - Resolved cluster instance index for LastOutlinedSlot
    std::size_t                                                      LastOutlinedEntryCount   = 0u;         // [cnt] - Showcase entry count when LastOutlinedClusterIndex was resolved
    Point2D                                                          LastPointerPosition  {}; // [px]- Previous frame viewport pointer coordinate
    float                                                            CameraFlySpeedScalar = 1.0f; // [x] - Unreal RMB+Wheel dynamic fly-speed multiplier
    Components::CameraLagComponent                                   EditorCameraLag    {};     // [-] - Reusable lag trailing the desired editor camera pose
    Mathematics::Axis3D                                              DesiredCameraOrigin {};     // [m] - Undamped editor camera position requested by input
    Mathematics::Axis3D                                              DesiredCameraTarget {};     // [m] - Undamped editor camera target point requested by input
    bool                                                             DesiredCameraValid = false; // [-] - DesiredCameraOrigin/Target hold a live pose
    bool                                                             PointerTrackingValid = false;
    bool                                                             NavigationDragWasActive = false;
    bool                                                             RightMouseFlyActive  = false;
    bool                                                             BlankPlaneSkySessionActive = false;
    bool                                                             ApocalypticCitySessionActive = false;
    GeometricRaster::UnifiedLightingMode                             ActiveSceneLightingMode = GeometricRaster::UnifiedLightingMode::UnifiedAll3;
    bool                                                             ActiveSceneSkipStaticClipmapBake = false;
    GeometricRaster::ApocalypticCitySimulationRegister               ApocalypticCitySim   {};
    bool                                                             CameraInteractiveDrag = false;
    bool                                                             CameraLagSettling     = false;
    bool                                                             PendingInteractionWorldRefresh = false;
    bool                                                             PendingInteractionGizmoRefresh = false;
    bool                                                             PendingInteractionSceneSync    = false;
    bool                                                             PendingInteractionFastDrag     = false;
    std::function<void()>                                            ReturnToBrowserCallback {};
    std::string                                                      ActiveProjectTitle   {};
    std::string                                                      ActiveProjectVariantTitle {};
    const ProjectEditorSceneAdapter*                                 ActiveProjectSceneAdapter     = nullptr;
    uint32_t                                                         ActiveProjectSceneVariant     = 0u;
    double                                                           ProjectSceneSimSeconds        = 0.0;
    std::filesystem::path                                            ActiveLevelScreenshotPath     {};
    bool                                                             PendingInitialLevelScreenshot = false;
    uint32_t                                                         ActiveLevelRenderedFrames     = 0u;
    uint32_t                                                         LastCapturedScreenshotFrame   = 0u;
    std::vector<ComponentClass::ComponentClassDefinition> ComponentDefinitions {}; // [-] - Loaded .ComponentSpace definitions
    ComponentClass::ComponentWorldPlacementRegister     WorldPlacements     {};   // [-]  - Placed ComponentClass instances
    std::vector<OutlinerPlacementLink>                  PlacementLinks      {};   // [-]  - Outliner slot <-> ComponentWorldPlacement map
    SimulationSpace::WorldSimulationSession             WorldSimulation     {};   // [-]  - Live 5-domain Play-in-Editor simulation session
    SimulationSpace::EditorSimulationAdapter            SimulationAdapter   {};   // [-]  - Isolated Vulkan sim attachment, toolbar sync & overlay pass
    Components::WorkspaceDockPaneToken         OutlinerPaneToken      {};     // [idx]   - Registered left Outliner/LayerStack pane
    Components::WorkspaceDockPaneToken         ViewportPaneToken      {};     // [idx]   - Registered central Viewport pane
    Components::WorkspaceDockPaneToken         InspectorPaneToken     {};     // [idx]   - Registered right Inspector pane
    double                                     CurrentStepSeconds     = 0.016;// [s]     - Active authoring step passed to pane presenters
    uint32_t                                   RegisteredGpuOverlays = 0u;   // [count] - Registered GPU .slang viewport overlay hooks
    ViewportTimingBreakdown                    LatestViewportTiming      {};     // [ms]    - Latest per-stage GPU/CPU telemetry
    float                                      LastActiveWorldTotalMs = 0.0f; // [ms]    - Last active 3D frame wall-clock time
    float                                      EmaWorldFrameMs        = 0.0f; // [ms]    - Smoothed EMA frame time for jitter-free FPS display
    std::array<float, 120u>                    RecentWorldFrameMs     {};     // [ms]    - Rolling 120-frame window for 1% Low / P99 FPS
    uint32_t                                   RecentWorldFrameCount  = 0u;
    uint32_t                                   RecentWorldFrameCursor = 0u;
    double                                     FooterCooldownSeconds  = 0.0;  // [s]     - 4 Hz Outliner footer throttle
    mutable float                              LastShadeProgress      = 0.0f; // [0-1]   - Last ControlCentre shade progress
    bool                                       TimingLogInitialized   = false;
    uint64_t                                   TimingFrameCounter     = 0ull;
    EditorAuthoringWorkspace                   ActiveAuthoringWorkspace = EditorAuthoringWorkspace::Scene; // [-] - Integrated editor workspace (Scene is default)
    bool                                       SceneSimulationPausedForWorkspace = false;
    bool                                       ScenePhysicsPausedForWorkspace    = false;
    bool                                       Initialized            = false;// [-]     - True between Initialize and Finalize
    bool                                       TerminationRequested   = false;// [-]     - Latch stopping authoring loop
};

//------------------------------------------------------------------------------------------------------------------------
//                                                 INLINE IMPLEMENTATIONS
//------------------------------------------------------------------------------------------------------------------------

inline bool EditorLifecycle::QueryActive() const noexcept
{
    return Initialized && !TerminationRequested;
}

inline Components::HeadlessWorkspaceDockContainer& EditorLifecycle::AccessDockContainer() noexcept
{
    return DockContainer;
}

inline ControlCentrePanel& EditorLifecycle::AccessControlCentre() noexcept
{
    return ControlCentre;
}

inline Editor::Explorer::ContentBrowser& EditorLifecycle::AccessContentBrowser() noexcept
{
    return ContentBrowserDrawer;
}

inline WorkspaceLifecycle& EditorLifecycle::AccessWorkspaces() noexcept
{
    return Workspaces;
}

inline Input::InputExtension& EditorLifecycle::AccessInput() noexcept
{
    return InputParticipant;
}

inline TypographyRepository& EditorLifecycle::AccessTypography() noexcept
{
    return Typography;
}

inline Components::WorkspaceDockPaneToken EditorLifecycle::QueryOutlinerPaneToken() const noexcept
{
    return OutlinerPaneToken;
}

inline Components::WorkspaceDockPaneToken EditorLifecycle::QueryViewportPaneToken() const noexcept
{
    return ViewportPaneToken;
}

inline Components::WorkspaceDockPaneToken EditorLifecycle::QueryInspectorPaneToken() const noexcept
{
    return InspectorPaneToken;
}

} // namespace Frontier::Lifecycle

#endif // FRONTIER_EDITOR_ENABLED
