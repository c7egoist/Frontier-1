/*============================================================================================================================================
                                                  EDITORSIMULATIONADAPTER.H
============================================================================================================================================*/
// 🧩 Isolated Editor <-> SimulationSpace adapter keeping EditorLifecycle.cpp merge footprint minimal and conflict-free
//    with WorldInstanceRegister / WorldSceneSyncBridge / RuntimeWorldHost. Owns Vulkan attachment, Play/Pause/Step/Stop
//    toolbar synchronization, and live Vulkan SimulationViewportOverlayPass compositing.

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/SimulationSpace/SimulationViewportOverlayPass.h"
#include "Engine/SimulationSpace/WorldPhysicsExchange.h"
#include "Engine/SimulationSpace/WorldSimulationSession.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>

namespace Frontier::SimulationSpace
{

struct EditorSimulationToolbarState
{
    bool                 PlayOrSimulateActive = false;
    bool                 Paused               = false;
    bool                 StepRequested        = false;
    double               DeltaSeconds         = 0.0;
    std::array<float, 3> CameraWorldMeters    { 4.10f, 2.35f, 4.95f };
    GeometricRaster::WorldSceneSpecification* BoundWorldScene          = nullptr;
    OutlinerPanel*                            BoundOutliner            = nullptr;
    uint32_t                                  ActiveGizmoDraggedCluster= UINT32_MAX;
    bool                                      EnableVehicleDriverInput = false;
    PhysicsSpace::VehicleControlDirective     VehicleDriverInput       {};
    std::filesystem::path                     RepositoryRootPath       {};
};

class EditorSimulationAdapter
{
public:
    EditorSimulationAdapter() = default;
    ~EditorSimulationAdapter() = default;

    EditorSimulationAdapter(const EditorSimulationAdapter&)            = delete;
    EditorSimulationAdapter& operator=(const EditorSimulationAdapter&) = delete;

#if FRONTIER_SIM_OVERLAY_HAS_VULKAN
    /// Attaches a live VulkanInterchange to both `worldSession` and the live `SimulationViewportOverlayPass`.
    [[nodiscard]] bool AttachVulkanDevice(
        WorldSimulationSession&             worldSession,
        GeometricRaster::VulkanInterchange* boundDevice,
        const std::filesystem::path&        compiledShaderDirectory);

    /// Records the live Vulkan device and shader directory for deferred on-demand compilation when simulation starts,
    /// avoiding eager startup compilation of all 31 Fluid/Particle/Deformable/Overlay shaders while the editor is Idle.
    void DeferVulkanAttachment(
        GeometricRaster::VulkanInterchange* boundDevice,
        const std::filesystem::path&        compiledShaderDirectory) noexcept;

    /// Ensures deferred Vulkan simulation & overlay pipelines are compiled once simulation actually activates.
    [[nodiscard]] bool EnsureVulkanAttached(WorldSimulationSession& worldSession);

    /// Composites active GPU simulation domains (Fluid 3D volume, Particle cloud, Deformable mesh) over `worldSourceView`
    /// with zero CPU readback. Returns `worldSourceView` unchanged when no GPU simulation domain is active.
    [[nodiscard]] VkImageView CompositeOverWorldImage(
        const WorldSimulationSession&  worldSession,
        VkImageView                    worldSourceView,
        uint32_t                       widthPx,
        uint32_t                       heightPx,
        const SimulationOverlayCamera& camera) noexcept;
#endif

    /// Synchronizes Editor Viewport toolbar Play / Pause / Step / Stop state with `worldSession`.
    /// Returns true if a simulation tick or single-step ran this frame (triggering viewport refresh).
    [[nodiscard]] bool SynchronizeToolbarControls(
        WorldSimulationSession&            worldSession,
        const EditorSimulationToolbarState& toolbarState,
        const std::function<bool()>&       beginPlayCallback);

    /// Cleanly stops any active Play / Simulate session before tearing down or replacing the bound WorldScene.
    void StopActiveSession(
        WorldSimulationSession&                   worldSession,
        GeometricRaster::WorldSceneSpecification* sceneToRestore,
        OutlinerPanel*                            outlinerToRestore,
        bool                                      restoreEditPoses) noexcept;

    void Teardown() noexcept;

    [[nodiscard]] bool QueryOverlayReady() const noexcept { return OverlayPass_.QueryReady(); }
    [[nodiscard]] const SimulationViewportOverlayPass& InspectOverlayPass() const noexcept { return OverlayPass_; }
    [[nodiscard]] SimulationViewportOverlayPass&       AccessOverlayPass() noexcept { return OverlayPass_; }
    [[nodiscard]] const WorldPhysicsExchange&          InspectWorldExchange() const noexcept { return WorldExchange_; }
    [[nodiscard]] WorldPhysicsExchange&                AccessWorldExchange() noexcept { return WorldExchange_; }

private:
    SimulationViewportOverlayPass        OverlayPass_              {};
    WorldPhysicsExchange                 WorldExchange_            {};
    SimulationGpuRenderFeedPacket        ReusableFeedPacket_       {};
    GeometricRaster::VulkanInterchange*  DeferredDevice_           = nullptr;
    std::filesystem::path                DeferredShaderDir_        {};
    bool                                 VulkanAttached_           = false;
    bool                                 LastToolbarActive_        = false;
    bool                                 LastToolbarPaused_        = false;
    bool                                 HeroSurfaceUploaded_      = false;
};

} // namespace Frontier::SimulationSpace
