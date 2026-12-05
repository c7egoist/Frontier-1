/*============================================================================================================================================
                                                     SIMULATIONWORKSPACESESSION.CPP
============================================================================================================================================*/
// 🧩 Authoritative C++20 Simulation Workspace session unifying Fluids, 20+17 ForceFields, 102 Particle Presets, Outliner Folders, and Inspector pages

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Workspaces/Simulation/SimulationWorkspaceSession.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace Frontier::Workspaces::Simulation
{
namespace
{

[[nodiscard]] bool ContainsCaseInsensitive(const std::string_view haystack, const std::string_view needle) noexcept
{
    if (needle.empty())
    {
        return true;
    }
    if (needle.size() > haystack.size())
    {
        return false;
    }
    for (size_t i = 0u; i + needle.size() <= haystack.size(); ++i)
    {
        bool matched = true;
        for (size_t j = 0u; j < needle.size(); ++j)
        {
            if (std::tolower(static_cast<unsigned char>(haystack[i + j])) !=
                std::tolower(static_cast<unsigned char>(needle[j])))
            {
                matched = false;
                break;
            }
        }
        if (matched)
        {
            return true;
        }
    }
    return false;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                    INITIALIZATION
//------------------------------------------------------------------------------------------------------------------------

bool SimulationWorkspaceSession::Initialize(
    const std::string_view particlePresetsDirectory,
    std::string* outError)
{
    if (!PresetRegistry.LoadFromDirectory(particlePresetsDirectory, outError))
    {
        return false;
    }

    Folders.clear();
    Folders.push_back({ "sim-folder-main", "Particle Workspace Showcase", false, true });

    FluidRegion = SimulationSpace::Fluid::FluidRegionParameters {};
    FluidRegion.RegionId   = "fluid-region-main";
    FluidRegion.RegionName = "Gas Region";
    FluidRegion.SizeMeters = { 4.0f, 6.0f, 4.0f };
    FluidRegion.MaxCells   = 96u;
    FluidRegion.Buoyancy   = 1.45f;
    FluidRegion.Vorticity  = 0.42f;
    FluidRegion.Combustion = 1.15f;
    SimulationSpace::Fluid::ResolveFluidRegionGrid(FluidRegion);

    FluidSources.clear();
    SimulationSpace::Fluid::FluidReleaseSourceParameters hearth {};
    hearth.SourceId       = "fluid-source-1";
    hearth.Enabled        = true;
    hearth.Shape          = SimulationSpace::Fluid::ReleaseSourceShapeOrdinal::Disc;
    hearth.PositionMeters = { 0.0f, 0.35f, 0.0f };
    hearth.RadiusMeters   = 0.55f;
    hearth.VelocityMps    = { 0.0f, 2.4f, 0.0f };
    hearth.Density        = 1.35f;
    hearth.Temperature    = 2.8f;
    hearth.Fuel           = 1.2f;
    FluidSources.push_back(hearth);

    FluidForces.clear();
    SimulationSpace::ForceFields::ForceModelNode windForce {};
    windForce.NodeId         = "force-wind-1";
    windForce.ModelCode      = SimulationSpace::ForceFields::ForceModelOrdinal::DirectionalWind;
    windForce.Name           = "Directional Wind";
    windForce.Enabled        = true;
    windForce.PositionMeters = { -1.6f, 1.5f, 0.0f };
    windForce.Direction      = { 1.0f, 0.12f, 0.0f };
    windForce.Strength       = 4.2f;
    windForce.RadiusMeters   = 4.5f;
    FluidForces.push_back(windForce);

    SimulationSpace::ForceFields::ForceModelNode swirlForce {};
    swirlForce.NodeId         = "force-swirl-2";
    swirlForce.ModelCode      = SimulationSpace::ForceFields::ForceModelOrdinal::RotationalColumn;
    swirlForce.Name           = "Swirl Column";
    swirlForce.Enabled        = true;
    swirlForce.PositionMeters = { 1.2f, 1.0f, -0.8f };
    swirlForce.Direction      = { 0.0f, 1.0f, 0.0f };
    swirlForce.Strength       = 6.8f;
    swirlForce.RadiusMeters   = 2.6f;
    FluidForces.push_back(swirlForce);

    AmbientWind = SimulationSpace::ForceFields::AmbientWindParameters {};
    AmbientWind.Enabled            = true;
    AmbientWind.Bounded            = true;
    AmbientWind.RegionRadiusMeters = 8.5f;
    AmbientWind.BearingDegrees     = 72.0f;
    AmbientWind.SpeedMps           = 2.4f;
    AmbientWind.GustStrength       = 0.22f;
    AmbientWind.Turbulence         = 0.36f;

    BoundedForces.clear();
    BoundedForces.push_back(SimulationSpace::ForceFields::ConstructBoundedForceSource(
        SimulationSpace::ForceFields::BoundedForceModelOrdinal::WindGenerator, true));
    BoundedForces.back().Token = "bounded-1";
    BoundedForces.push_back(SimulationSpace::ForceFields::ConstructBoundedForceSource(
        SimulationSpace::ForceFields::BoundedForceModelOrdinal::TwisterColumn, true));
    BoundedForces.back().Token = "bounded-2";

    ParticleClouds.clear();
    NextSerial = 1u;
    (void)AddParticleCloud("bokeh-stream-ribbons");
    (void)AddParticleCloud("confetti");
    (void)AddParticleCloud("effector-grid-cubes");

    SelectionCategory     = SelectionCategoryOrdinal::FluidRegion;
    SelectedId            = FluidRegion.RegionId;
    FluidInspectorPage    = 0u;
    ForceInspectorPage    = 0u;
    ParticleInspectorPage = 0u;
    ElapsedSeconds        = 0.0f;
    StepCount             = 0u;
    return true;
}

//------------------------------------------------------------------------------------------------------------------------
//                                              SCENE & PRESET MUTATIONS
//------------------------------------------------------------------------------------------------------------------------

std::string SimulationWorkspaceSession::AddParticleCloud(const std::string_view presetId)
{
    const ParticleSpace::ParticleUnifiedPresetEntry* entry = PresetRegistry.FindById(presetId);
    if (entry == nullptr && PresetRegistry.QueryPresetCount() > 0u)
    {
        entry = &PresetRegistry.QueryPresets()[0];
    }
    if (entry == nullptr)
    {
        return {};
    }

    WorkspaceParticleCloudEntry cloud {};
    cloud.Id       = "particle-cloud-" + std::to_string(NextSerial++);
    cloud.PresetId = entry->Id;
    cloud.Name     = entry->Name;
    cloud.Category = entry->Category;
    cloud.Enabled  = true;
    cloud.Simulator.Initialize(entry->Parameters, NextSerial * 17u);

    const std::string createdId = cloud.Id;
    ParticleClouds.push_back(std::move(cloud));
    return createdId;
}

bool SimulationWorkspaceSession::ReplaceParticlePreset(const std::string_view cloudId, const std::string_view newPresetId)
{
    WorkspaceParticleCloudEntry* cloud = FindParticleCloud(cloudId);
    const ParticleSpace::ParticleUnifiedPresetEntry* entry = PresetRegistry.FindById(newPresetId);
    if (cloud == nullptr || entry == nullptr)
    {
        return false;
    }
    cloud->PresetId = entry->Id;
    cloud->Name     = entry->Name;
    cloud->Category = entry->Category;
    cloud->Simulator.Initialize(entry->Parameters, NextSerial++ * 13u);
    return true;
}

bool SimulationWorkspaceSession::RemoveParticleCloud(const std::string_view cloudId)
{
    const auto it = std::find_if(ParticleClouds.begin(), ParticleClouds.end(), [&](const WorkspaceParticleCloudEntry& c) noexcept
    {
        return c.Id == cloudId;
    });
    if (it == ParticleClouds.end())
    {
        return false;
    }
    ParticleClouds.erase(it);
    if (SelectionCategory == SelectionCategoryOrdinal::ParticleCloud && SelectedId == cloudId)
    {
        SelectionCategory = SelectionCategoryOrdinal::FluidRegion;
        SelectedId        = FluidRegion.RegionId;
    }
    return true;
}

void SimulationWorkspaceSession::AddFluidForce(const SimulationSpace::ForceFields::ForceModelOrdinal modelCode)
{
    SimulationSpace::ForceFields::ForceModelNode forceEntry {};
    forceEntry.NodeId         = "force-" + std::to_string(NextSerial++);
    forceEntry.ModelCode      = modelCode;
    forceEntry.Name           = "Force Field " + std::to_string(FluidForces.size() + 1u);
    forceEntry.Enabled        = true;
    forceEntry.PositionMeters = { 0.0f, 1.4f, 0.0f };
    forceEntry.Direction      = { 0.0f, 1.0f, 0.0f };
    forceEntry.Strength       = 6.0f;
    forceEntry.RadiusMeters   = 3.0f;
    FluidForces.push_back(std::move(forceEntry));
}

void SimulationWorkspaceSession::AddBoundedParticleForce(const SimulationSpace::ForceFields::BoundedForceModelOrdinal modelCode)
{
    SimulationSpace::ForceFields::BoundedForceSource src =
        SimulationSpace::ForceFields::ConstructBoundedForceSource(modelCode, true);
    src.Token = "bounded-" + std::to_string(NextSerial++);
    BoundedForces.push_back(std::move(src));
}

void SimulationWorkspaceSession::PromoteSelectionToGlobal(const bool globalScope)
{
    if (SelectionCategory == SelectionCategoryOrdinal::ParticleCloud)
    {
        if (WorkspaceParticleCloudEntry* cloud = FindParticleCloud(SelectedId))
        {
            cloud->GlobalScope = globalScope;
        }
    }
    if (globalScope)
    {
        const bool exists = std::any_of(Folders.begin(), Folders.end(), [](const WorkspaceSimulationFolder& f) noexcept
        {
            return f.GlobalScope;
        });
        if (!exists)
        {
            Folders.insert(Folders.begin(), { "sim-folder-global", "Global", true, true });
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                         LIVE EFFECTORS, BALL & REGION SHIFT
//------------------------------------------------------------------------------------------------------------------------

void SimulationWorkspaceSession::TranslateFluidRegion(const std::array<float, 3>& targetCentreMeters)
{
    const std::array<float, 3> delta = SimulationSpace::Fluid::TranslateFluidRegionCentre(FluidRegion, targetCentreMeters);
    for (auto& src : FluidSources)
    {
        src.PositionMeters[0] += delta[0];
        src.PositionMeters[1] += delta[1];
        src.PositionMeters[2] += delta[2];
    }
    for (auto& col : FluidColliders)
    {
        col.CentreMeters[0] += delta[0];
        col.CentreMeters[1] += delta[1];
        col.CentreMeters[2] += delta[2];
    }
}

void SimulationWorkspaceSession::ToggleParticleEffectorA(const std::string_view cloudId, const bool enabled, const float sizeMeters)
{
    WorkspaceParticleCloudEntry* cloud = FindParticleCloud(cloudId);
    if (cloud == nullptr)
    {
        return;
    }
    ParticleSpace::ParticleUnifiedParameters p = cloud->Simulator.QueryParameters();
    p.EffectorA.Enabled    = enabled;
    p.EffectorA.SizeMeters = enabled ? std::max(0.25f, sizeMeters) : 0.0f;
    if (enabled && p.GridMode > 0u)
    {
        // Auto-snap onto particle origin (1:1 ParticleInspector.js)
        p.EffectorA.CentreMeters = p.OriginMeters;
    }
    cloud->Simulator.UpdateParameters(p);
    // Live update even while paused!
    cloud->Simulator.Step(0.0f, AmbientWind, {});
}

void SimulationWorkspaceSession::ToggleParticleEffectorB(const std::string_view cloudId, const bool enabled, const float sizeMeters)
{
    WorkspaceParticleCloudEntry* cloud = FindParticleCloud(cloudId);
    if (cloud == nullptr)
    {
        return;
    }
    ParticleSpace::ParticleUnifiedParameters p = cloud->Simulator.QueryParameters();
    p.EffectorB.Enabled    = enabled;
    p.EffectorB.SizeMeters = enabled ? std::max(0.25f, sizeMeters) : 0.0f;
    if (enabled && p.GridMode > 0u)
    {
        p.EffectorB.CentreMeters = { p.OriginMeters[0] + 1.2f, p.OriginMeters[1] + 0.2f, p.OriginMeters[2] };
    }
    cloud->Simulator.UpdateParameters(p);
    cloud->Simulator.Step(0.0f, AmbientWind, {});
}

void SimulationWorkspaceSession::MoveParticleEffectorA(const std::string_view cloudId, const std::array<float, 3>& centreMeters)
{
    WorkspaceParticleCloudEntry* cloud = FindParticleCloud(cloudId);
    if (cloud == nullptr)
    {
        return;
    }
    ParticleSpace::ParticleUnifiedParameters p = cloud->Simulator.QueryParameters();
    p.EffectorA.CentreMeters = centreMeters;
    cloud->Simulator.UpdateParameters(p);
    cloud->Simulator.Step(0.0f, AmbientWind, {});
}

void SimulationWorkspaceSession::LaunchBallAtSelectedParticle(const std::array<float, 3>& cameraPosMeters)
{
    WorkspaceParticleCloudEntry* cloud = FindParticleCloud(SelectedId);
    if (cloud == nullptr && !ParticleClouds.empty())
    {
        cloud = &ParticleClouds.front();
    }
    if (cloud == nullptr)
    {
        return;
    }
    cloud->Simulator.LaunchBall(cameraPosMeters, cloud->Simulator.QueryParameters().OriginMeters, 10.5f);
}

void SimulationWorkspaceSession::ClearBallOnSelectedParticle()
{
    if (WorkspaceParticleCloudEntry* cloud = FindParticleCloud(SelectedId))
    {
        cloud->Simulator.ClearBall();
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                                    STEPPING & QUERIES
//------------------------------------------------------------------------------------------------------------------------

void SimulationWorkspaceSession::Tick(const float deltaSeconds)
{
    // Continue evaluating zero-time effectors while paused, but only advance the timeline during playback.
    StepSimulation(Playing ? deltaSeconds : 0.0f);
}

void SimulationWorkspaceSession::StepSimulation(const float deltaSeconds)
{
    const float scaledDt = deltaSeconds * TimeScale;
    const float effectiveDt = std::isfinite(scaledDt) ? std::max(0.0f, scaledDt) : 0.0f;
    if (effectiveDt > 0.0f)
    {
        ElapsedSeconds += effectiveDt;
        if (LoopEnabled && TimelineDurationSec > 0.1f && ElapsedSeconds > TimelineDurationSec)
        {
            ElapsedSeconds = std::fmod(ElapsedSeconds, TimelineDurationSec);
        }
        ++StepCount;
    }

    // Prepare bounded particle forces + Fluid->Particle adapted forces
    std::vector<SimulationSpace::ForceFields::PreparedBoundedForce> prepared;
    prepared.reserve(BoundedForces.size() + FluidForces.size());
    for (const auto& src : BoundedForces)
    {
        if (src.Enabled)
        {
            prepared.push_back(SimulationSpace::ForceFields::PrepareBoundedForceSource(src, AmbientWind, ElapsedSeconds));
        }
    }
    const float floorY = FluidRegion.GridCentreMeters[1] - FluidRegion.SizeMeters[1] * 0.5f;
    for (const auto& fNode : FluidForces)
    {
        SimulationSpace::ForceFields::BoundedForceSource adapted {};
        if (SimulationSpace::ForceFields::ConvertFluidForceToBoundedSource(fNode, ElapsedSeconds, floorY, adapted))
        {
            prepared.push_back(SimulationSpace::ForceFields::PrepareBoundedForceSource(adapted, AmbientWind, ElapsedSeconds));
        }
    }

    for (auto& cloud : ParticleClouds)
    {
        if (cloud.Enabled)
        {
            cloud.Simulator.Step(effectiveDt, AmbientWind, prepared);
        }
    }
}

void SimulationWorkspaceSession::ResetSimulation()
{
    ElapsedSeconds = 0.0f;
    StepCount      = 0u;
    for (size_t i = 0u; i < ParticleClouds.size(); ++i)
    {
        ParticleClouds[i].Simulator.Reset(static_cast<uint32_t>(i + 1u) * 17u);
    }
}

void SimulationWorkspaceSession::Select(const SelectionCategoryOrdinal category, const std::string_view targetId)
{
    SelectionCategory = category;
    SelectedId        = std::string(targetId);
}

std::vector<WorkspaceOutlinerRow> SimulationWorkspaceSession::BuildOutlinerRows() const
{
    std::vector<WorkspaceOutlinerRow> rows;
    const auto matches = [&](const std::string_view label) noexcept
    {
        return ContainsCaseInsensitive(label, OutlinerSearch);
    };

    for (const auto& folder : Folders)
    {
        rows.push_back({
            0u, SelectionCategoryOrdinal::Folder, folder.Id, folder.Name,
            folder.GlobalScope ? "SHARED" : "SCENE", true,
            SelectionCategory == SelectionCategoryOrdinal::Folder && SelectedId == folder.Id,
            folder.Expanded, folder.GlobalScope
        });

        if (folder.GlobalScope)
        {
            for (const auto& cloud : ParticleClouds)
            {
                if (cloud.GlobalScope && matches(cloud.Name))
                {
                    rows.push_back({
                        1u, SelectionCategoryOrdinal::ParticleCloud, cloud.Id, cloud.Name, cloud.Category,
                        cloud.Enabled,
                        SelectionCategory == SelectionCategoryOrdinal::ParticleCloud && SelectedId == cloud.Id,
                        false, true
                    });
                }
            }
            continue;
        }

        if (matches(FluidRegion.RegionName))
        {
            rows.push_back({
                1u, SelectionCategoryOrdinal::FluidRegion, FluidRegion.RegionId, FluidRegion.RegionName,
                std::to_string(FluidRegion.Resolution[0]) + "x" + std::to_string(FluidRegion.Resolution[1]) + "x" + std::to_string(FluidRegion.Resolution[2]),
                true,
                SelectionCategory == SelectionCategoryOrdinal::FluidRegion && SelectedId == FluidRegion.RegionId,
                true, false
            });
            for (const auto& src : FluidSources)
            {
                if (matches(src.SourceId))
                {
                    rows.push_back({
                        2u, SelectionCategoryOrdinal::FluidSource, src.SourceId, "Gas Source", "Disc",
                        src.Enabled,
                        SelectionCategory == SelectionCategoryOrdinal::FluidSource && SelectedId == src.SourceId,
                        false, false
                    });
                }
            }
        }

        for (const auto& force : FluidForces)
        {
            if (matches(force.Name))
            {
                rows.push_back({
                    1u, SelectionCategoryOrdinal::FluidForce, force.NodeId, force.Name, "Fluid Force",
                    force.Enabled,
                    SelectionCategory == SelectionCategoryOrdinal::FluidForce && SelectedId == force.NodeId,
                    false, false
                });
            }
        }

        for (const auto& cloud : ParticleClouds)
        {
            if (!cloud.GlobalScope && matches(cloud.Name))
            {
                rows.push_back({
                    1u, SelectionCategoryOrdinal::ParticleCloud, cloud.Id, cloud.Name, cloud.Category,
                    cloud.Enabled,
                    SelectionCategory == SelectionCategoryOrdinal::ParticleCloud && SelectedId == cloud.Id,
                    false, false
                });
            }
        }
    }
    return rows;
}

std::vector<WorkspaceGizmoTarget> SimulationWorkspaceSession::QueryGizmoTargets() const
{
    std::vector<WorkspaceGizmoTarget> targets;
    targets.push_back({
        GizmoTargetCategoryOrdinal::FluidRegion, FluidRegion.RegionId, "FLUID",
        SimulationSpace::Fluid::ComputeGridWindowCentre(FluidRegion),
        SelectionCategory == SelectionCategoryOrdinal::FluidRegion && SelectedId == FluidRegion.RegionId
    });
    for (const auto& src : FluidSources)
    {
        targets.push_back({
            GizmoTargetCategoryOrdinal::FluidSource, src.SourceId, "SRC", src.PositionMeters,
            SelectionCategory == SelectionCategoryOrdinal::FluidSource && SelectedId == src.SourceId
        });
    }
    for (const auto& f : FluidForces)
    {
        targets.push_back({
            GizmoTargetCategoryOrdinal::FluidForce, f.NodeId, "FORCE", f.PositionMeters,
            SelectionCategory == SelectionCategoryOrdinal::FluidForce && SelectedId == f.NodeId
        });
    }
    for (const auto& cloud : ParticleClouds)
    {
        const ParticleSpace::ParticleUnifiedParameters& p = cloud.Simulator.QueryParameters();
        const bool selectedMatch = (SelectionCategory == SelectionCategoryOrdinal::ParticleCloud && SelectedId == cloud.Id);
        targets.push_back({
            GizmoTargetCategoryOrdinal::ParticleCloud, cloud.Id, "PARTICLE", p.OriginMeters, selectedMatch
        });
        // Gate EFF A / EFF B gizmos strictly to enabled state (1:1 revision 2eb7604e!)
        if (p.EffectorA.Enabled && p.EffectorA.SizeMeters > 0.01f)
        {
            targets.push_back({
                GizmoTargetCategoryOrdinal::EffectorA, cloud.Id + ":effA", "EFF A", p.EffectorA.CentreMeters, selectedMatch
            });
        }
        if (p.EffectorB.Enabled && p.EffectorB.SizeMeters > 0.01f)
        {
            targets.push_back({
                GizmoTargetCategoryOrdinal::EffectorB, cloud.Id + ":effB", "EFF B", p.EffectorB.CentreMeters, selectedMatch
            });
        }
    }
    return targets;
}

WorkspaceParticleCloudEntry* SimulationWorkspaceSession::FindParticleCloud(const std::string_view cloudId) noexcept
{
    for (auto& c : ParticleClouds)
    {
        if (c.Id == cloudId) return &c;
    }
    return nullptr;
}

const WorkspaceParticleCloudEntry* SimulationWorkspaceSession::FindParticleCloud(const std::string_view cloudId) const noexcept
{
    for (const auto& c : ParticleClouds)
    {
        if (c.Id == cloudId) return &c;
    }
    return nullptr;
}

const WorkspaceParticleCloudEntry* SimulationWorkspaceSession::QuerySelectedParticleCloud() const noexcept
{
    if (SelectionCategory == SelectionCategoryOrdinal::ParticleCloud)
    {
        return FindParticleCloud(SelectedId);
    }
    return ParticleClouds.empty() ? nullptr : &ParticleClouds.front();
}

uint32_t SimulationWorkspaceSession::QueryActiveEntryCount() const noexcept
{
    uint32_t count = 1u; // FluidRegion
    for (const auto& s : FluidSources) if (s.Enabled) ++count;
    for (const auto& f : FluidForces) if (f.Enabled) ++count;
    for (const auto& c : ParticleClouds) if (c.Enabled) ++count;
    return count;
}

uint32_t SimulationWorkspaceSession::QueryInactiveEntryCount() const noexcept
{
    uint32_t count = 0u;
    for (const auto& s : FluidSources) if (!s.Enabled) ++count;
    for (const auto& f : FluidForces) if (!f.Enabled) ++count;
    for (const auto& c : ParticleClouds) if (!c.Enabled) ++count;
    return count;
}

} // namespace Frontier::Workspaces::Simulation
