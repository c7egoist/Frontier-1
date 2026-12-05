/*============================================================================================================================================
                                                       SIMULATIONDRAWERPANE.H
============================================================================================================================================*/
// 🧩 Gate 5 — 1:1 Project Zero Content Directory Drawer (Scenes 38 / Particles 102 / Forces 20 / Sources / Flipbook) mirroring FluidEditor.css

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Controls/ControlAppearance.h"
#include "Engine/Components/Controls/SmoothScrollView.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Components/PixelSpace.h"
#include "Engine/Workspaces/Simulation/SimulationWorkspaceSession.h"

namespace Frontier::Workspaces::Simulation
{

//------------------------------------------------------------------------------------------------------------------------
//                                                 SIMULATIONDRAWERPANE
//------------------------------------------------------------------------------------------------------------------------

class SimulationDrawerPane
{
public:
    SimulationDrawerPane() noexcept = default;

    void RenderPullTab(
        PixelSpace&                 Surface,
        Rectangle2D                 ViewportBounds,
        SimulationWorkspaceSession& Session,
        const ControlPointer&       Pointer) noexcept;

    void RenderDrawer(
        PixelSpace&                 Surface,
        Rectangle2D                 Bounds,
        SimulationWorkspaceSession& Session,
        const PaneInputReading&     Input,
        double                      DeltaSeconds = 1.0 / 60.0) noexcept;

private:
    SmoothScrollView ScrollView {};
    uint32_t         CategoryFilterIndex = 0u;
};

} // namespace Frontier::Workspaces::Simulation
