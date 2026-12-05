/*============================================================================================================================================
                                                      SIMULATIONWORKSPACEHOST.H
============================================================================================================================================*/
// 🧩 Gate 3 & Gate 6 — Complete 1:1 Project Zero Simulation Workspace Host assembling Outliner, TabStrip/Notch, Viewport Chrome,
//    Timeline Dock, Content Directory Drawer, Inspector, and Status Bar (Viewport 3D rendering stays decoupled behind host interface).

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Components/PixelSpace.h"
#include "Engine/Workspaces/Simulation/SimulationDrawerPane.h"
#include "Engine/Workspaces/Simulation/SimulationInspectorPane.h"
#include "Engine/Workspaces/Simulation/SimulationOutlinerPane.h"
#include "Engine/Workspaces/Simulation/SimulationTimelinePane.h"
#include "Engine/Workspaces/Simulation/SimulationWorkspaceSession.h"

namespace Frontier::Workspaces::Simulation
{

//------------------------------------------------------------------------------------------------------------------------
//                                                 SIMULATIONWORKSPACEHOST
//------------------------------------------------------------------------------------------------------------------------

class SimulationWorkspaceHost
{
public:
    SimulationWorkspaceHost() noexcept = default;

    [[nodiscard]] bool Initialize(
        std::string_view ParticlePresetsDirectory = "EngineContent/Simulation/ParticlePresets",
        std::string*     OutError                 = nullptr);

    void RenderWorkspace(
        PixelSpace&             Surface,
        Rectangle2D             WindowBounds,
        const PaneInputReading& Input,
        double                  DeltaSeconds = 1.0 / 60.0) noexcept;

    [[nodiscard]] SimulationWorkspaceSession&       AccessSession() noexcept       { return Session; }
    [[nodiscard]] const SimulationWorkspaceSession& InspectSession() const noexcept { return Session; }

private:
    void RenderDockTabBar(
        PixelSpace& surface,
        Rectangle2D barRect,
        const char* tabTitle,
        bool        showCentreNotch,
        const char* notchTitle) const noexcept;

    void RenderViewportArea(
        PixelSpace&             Surface,
        Rectangle2D             ViewportBounds,
        const PaneInputReading& Input,
        double                  DeltaSeconds) noexcept;

    void RenderStatusBar(
        PixelSpace& Surface,
        Rectangle2D StatusBounds) const noexcept;

    SimulationWorkspaceSession Session   {};
    SimulationOutlinerPane     Outliner  {};
    SimulationInspectorPane    Inspector {};
    SimulationTimelinePane     Timeline  {};
    SimulationDrawerPane       Drawer    {};
    uint32_t                   ShadingViewIndex = 0u;
};

} // namespace Frontier::Workspaces::Simulation
