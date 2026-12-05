/*============================================================================================================================================
                                                      SIMULATIONOUTLINERPANE.H
============================================================================================================================================*/
// 🧩 Gate 2 — 1:1 Project Zero Simulation Outliner Pane mirroring Experimental/FluidEditor/UI/Experimental/FluidEditor UI panels & FluidEditor.css
//    Built on Frontier PixelSpace, TypographyRepository (Inter OFL), CapsuleButton, SmoothScrollView, and WorkspaceSurfaceColors.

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
//                                                 SIMULATIONOUTLINERPANE
//------------------------------------------------------------------------------------------------------------------------

class SimulationOutlinerPane
{
public:
    SimulationOutlinerPane() noexcept = default;

    void Render(
        PixelSpace&                 Surface,
        Rectangle2D                 Bounds,
        SimulationWorkspaceSession& Session,
        const PaneInputReading&     Input,
        double                      DeltaSeconds = 1.0 / 60.0) noexcept;

private:
    SmoothScrollView ScrollView {};
};

} // namespace Frontier::Workspaces::Simulation
