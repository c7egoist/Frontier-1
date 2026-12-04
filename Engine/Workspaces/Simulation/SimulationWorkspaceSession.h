/*============================================================================================================================================
                                                      SIMULATIONWORKSPACESESSION.H
============================================================================================================================================*/
// 🧩 Authoritative C++20 Simulation Workspace session unifying Fluids, 20+17 ForceFields, 102 Particle Presets, Outliner Folders, and Inspector pages
//    (Viewport integration is intentionally decoupled via QueryGizmoTargets / InspectParticleSimulators until user specifies Viewport wiring.)

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/ParticleSpace/ParticleUnifiedParameters.h"
#include "Engine/ParticleSpace/ParticleUnifiedSimulator.h"
#include "Engine/SimulationSpace/Fluid/FluidGpuSolver.h"
#include "Engine/SimulationSpace/Fluid/FluidRegionTypes.h"
#include "Engine/SimulationSpace/ForceFields/BoundedForceModel.h"
#include "Engine/SimulationSpace/ForceFields/ForceModelTypes.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Frontier::Workspaces::Simulation
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class SelectionCategoryOrdinal : uint8_t
{
    Folder        = 0u, // [-] - Project Zero Simulation Folder selected
    FluidRegion   = 1u, // [-] - Gas Region selected (4 pages: Stack / Grid / Shading / Solver)
    FluidSource   = 2u, // [-] - Gas Release Source selected
    FluidForce    = 3u, // [-] - 20-model Fluid Force selected (3 pages: Field / Transform / Timing)
    ParticleCloud = 4u, // [-] - 102-preset Unified Particle Cloud selected (4 pages: Effect / Wind & FX / Presets / Timing)
    BoundedForce  = 5u, // [-] - 17-model Bounded Particle Force selected
};

enum class GizmoTargetCategoryOrdinal : uint8_t
{
    FluidRegion   = 0u,
    FluidSource   = 1u,
    FluidForce    = 2u,
    ParticleCloud = 3u,
    EffectorA     = 4u,
    EffectorB     = 5u,
};

//------------------------------------------------------------------------------------------------------------------------
//                                                    SESSION ENTRIES
//------------------------------------------------------------------------------------------------------------------------

struct WorkspaceParticleCloudEntry
{
    std::string                               Id         {};
    std::string                               PresetId   {};
    std::string                               Name       {};
    std::string                               Category   {};
    bool                                      Enabled    = true;
    bool                                      GlobalScope = false;
    ParticleSpace::ParticleUnifiedSimulator   Simulator  {};
};

struct WorkspaceSimulationFolder
{
    std::string Id          {};
    std::string Name        {};
    bool        GlobalScope = false;
    bool        Expanded    = true;
};

struct WorkspaceGizmoTarget
{
    GizmoTargetCategoryOrdinal Category       = GizmoTargetCategoryOrdinal::FluidRegion;
    std::string                TargetId       {};
    std::string                Label          {};
    std::array<float, 3>       PositionMeters { 0.0f, 0.0f, 0.0f };
    bool                       Active         = false;
};

struct WorkspaceOutlinerRow
{
    uint32_t                 Depth       = 0u;
    SelectionCategoryOrdinal Category    = SelectionCategoryOrdinal::Folder;
    std::string              Id          {};
    std::string              Label       {};
    std::string              Subtitle    {};
    bool                     Enabled     = true;
    bool                     Selected    = false;
    bool                     Expanded    = true;
    bool                     GlobalScope = false;
};

//------------------------------------------------------------------------------------------------------------------------
//                                                 SIMULATIONWORKSPACESESSION
//------------------------------------------------------------------------------------------------------------------------

class SimulationWorkspaceSession
{
public:
    SimulationWorkspaceSession() noexcept = default;

    /// Loads all 102 unified `.ParticleSpace` presets and initializes the default Fluid + Particle workspace scene.
    [[nodiscard]] bool Initialize(
        std::string_view particlePresetsDirectory = "EngineContent/Simulation/ParticlePresets",
        std::string* outError = nullptr);

    // Scene & Preset Operations
    [[nodiscard]] std::string AddParticleCloud(std::string_view presetId);
    bool ReplaceParticlePreset(std::string_view cloudId, std::string_view newPresetId);
    bool RemoveParticleCloud(std::string_view cloudId);
    void AddFluidForce(SimulationSpace::ForceFields::ForceModelOrdinal modelCode);
    void AddBoundedParticleForce(SimulationSpace::ForceFields::BoundedForceModelOrdinal modelCode);
    void PromoteSelectionToGlobal(bool globalScope);

    // Live Parameter & Effector / Ball / Gizmo Operations
    void TranslateFluidRegion(const std::array<float, 3>& targetCentreMeters);
    void ToggleParticleEffectorA(std::string_view cloudId, bool enabled, float sizeMeters = 1.25f);
    void ToggleParticleEffectorB(std::string_view cloudId, bool enabled, float sizeMeters = 1.0f);
    void MoveParticleEffectorA(std::string_view cloudId, const std::array<float, 3>& centreMeters);
    void LaunchBallAtSelectedParticle(const std::array<float, 3>& cameraPosMeters);
    void ClearBallOnSelectedParticle();

    // Playback & Step (evaluates Mograph/Grid Effectors live even when paused!)
    void SetPlaying(bool playing) noexcept { Playing = playing; }
    void SetTimeScale(float scale) noexcept { TimeScale = scale; }
    void SetLoopEnabled(bool loop) noexcept { LoopEnabled = loop; }
    void Tick(float deltaSeconds);          // [s] - Per-frame update; advances only while Playing
    void StepSimulation(float deltaSeconds); // [s] - Explicit single-step; advances even while paused
    void ResetSimulation();

    // Selection & UI Navigation
    void Select(SelectionCategoryOrdinal category, std::string_view targetId);
    void SetFluidInspectorPage(uint32_t pageIndex) noexcept { FluidInspectorPage = pageIndex % 4u; }
    void SetForceInspectorPage(uint32_t pageIndex) noexcept { ForceInspectorPage = pageIndex % 3u; }
    void SetParticleInspectorPage(uint32_t pageIndex) noexcept { ParticleInspectorPage = pageIndex % 4u; }
    void SetDrawerOpen(bool open) noexcept { DrawerOpen = open; }
    void SetDrawerTab(uint32_t tabIndex) noexcept { DrawerTab = tabIndex % 5u; }
    void SetGizmoVisible(bool visible) noexcept { GizmoVisible = visible; }
    void SetOutlinerSearch(std::string searchText) { OutlinerSearch = std::move(searchText); }

    // Queries
    [[nodiscard]] std::vector<WorkspaceOutlinerRow> BuildOutlinerRows() const;
    [[nodiscard]] std::vector<WorkspaceGizmoTarget> QueryGizmoTargets() const;
    [[nodiscard]] WorkspaceParticleCloudEntry* FindParticleCloud(std::string_view cloudId) noexcept;
    [[nodiscard]] const WorkspaceParticleCloudEntry* FindParticleCloud(std::string_view cloudId) const noexcept;
    [[nodiscard]] const WorkspaceParticleCloudEntry* QuerySelectedParticleCloud() const noexcept;

    [[nodiscard]] const ParticleSpace::ParticleUnifiedPresetRegistry& QueryPresetRegistry() const noexcept { return PresetRegistry; }
    [[nodiscard]] const SimulationSpace::Fluid::FluidRegionParameters& QueryFluidRegion() const noexcept { return FluidRegion; }
    [[nodiscard]] std::span<const SimulationSpace::Fluid::FluidReleaseSourceParameters> QueryFluidSources() const noexcept { return FluidSources; }
    [[nodiscard]] std::span<const SimulationSpace::ForceFields::ForceModelNode> QueryFluidForces() const noexcept { return FluidForces; }
    [[nodiscard]] const SimulationSpace::ForceFields::AmbientWindParameters& QueryAmbientWind() const noexcept { return AmbientWind; }
    [[nodiscard]] std::span<const SimulationSpace::ForceFields::BoundedForceSource> QueryBoundedForces() const noexcept { return BoundedForces; }
    [[nodiscard]] std::span<const WorkspaceParticleCloudEntry> QueryParticleClouds() const noexcept { return ParticleClouds; }

    [[nodiscard]] SelectionCategoryOrdinal QuerySelectionCategory() const noexcept { return SelectionCategory; }
    [[nodiscard]] const std::string& QuerySelectedId() const noexcept { return SelectedId; }
    [[nodiscard]] const std::string& QueryActiveSceneName() const noexcept { return ActiveSceneName; }
    [[nodiscard]] uint32_t QueryFluidInspectorPage() const noexcept { return FluidInspectorPage; }
    [[nodiscard]] uint32_t QueryForceInspectorPage() const noexcept { return ForceInspectorPage; }
    [[nodiscard]] uint32_t QueryParticleInspectorPage() const noexcept { return ParticleInspectorPage; }
    [[nodiscard]] bool QueryDrawerOpen() const noexcept { return DrawerOpen; }
    [[nodiscard]] uint32_t QueryDrawerTab() const noexcept { return DrawerTab; }
    [[nodiscard]] bool QueryGizmoVisible() const noexcept { return GizmoVisible; }
    [[nodiscard]] bool QueryPlaying() const noexcept { return Playing; }
    [[nodiscard]] bool QueryLoopEnabled() const noexcept { return LoopEnabled; }
    [[nodiscard]] float QueryTimeScale() const noexcept { return TimeScale; }
    [[nodiscard]] float QueryElapsedSeconds() const noexcept { return ElapsedSeconds; }
    [[nodiscard]] float QueryTimelineDurationSeconds() const noexcept { return TimelineDurationSec; }
    [[nodiscard]] uint32_t QueryStepCount() const noexcept { return StepCount; }
    [[nodiscard]] uint32_t QueryActiveEntryCount() const noexcept;
    [[nodiscard]] uint32_t QueryInactiveEntryCount() const noexcept;

private:
    ParticleSpace::ParticleUnifiedPresetRegistry                         PresetRegistry       {};
    std::string                                                          ActiveSceneName      { "Particle Workspace Showcase" };
    std::vector<WorkspaceSimulationFolder>                               Folders              {};
    SimulationSpace::Fluid::FluidRegionParameters                        FluidRegion          {};
    std::vector<SimulationSpace::Fluid::FluidReleaseSourceParameters>    FluidSources         {};
    std::vector<SimulationSpace::Fluid::FluidColliderSphere>             FluidColliders       {};
    std::vector<SimulationSpace::ForceFields::ForceModelNode>            FluidForces          {};
    SimulationSpace::ForceFields::AmbientWindParameters                  AmbientWind          {};
    std::vector<SimulationSpace::ForceFields::BoundedForceSource>        BoundedForces        {};
    std::vector<WorkspaceParticleCloudEntry>                             ParticleClouds       {};

    SelectionCategoryOrdinal                                             SelectionCategory    = SelectionCategoryOrdinal::FluidRegion;
    std::string                                                          SelectedId           { "fluid-region-main" };
    std::string                                                          OutlinerSearch       {};
    uint32_t                                                             FluidInspectorPage   = 0u;
    uint32_t                                                             ForceInspectorPage   = 0u;
    uint32_t                                                             ParticleInspectorPage = 0u;
    uint32_t                                                             DrawerTab            = 1u;
    bool                                                                 DrawerOpen           = false;
    bool                                                                 GizmoVisible         = true;
    bool                                                                 Playing              = true;
    bool                                                                 LoopEnabled          = true;
    float                                                                TimeScale            = 1.0f;
    float                                                                ElapsedSeconds       = 0.0f;
    float                                                                TimelineDurationSec  = 12.0f;
    uint32_t                                                             StepCount            = 0u;
    uint32_t                                                             NextSerial           = 1u;
};

} // namespace Frontier::Workspaces::Simulation
