/*============================================================================================================================================
                                                      SIMULATIONTIMELINEPANE.H
============================================================================================================================================*/
// 🧩 Gate 4 — 1:1 Project Zero Timeline Dock (Dope Sheet + Curves + Keyframe Diamonds + Red Playhead) mirroring Experimental/FluidEditor/UI/TimelinePanel.js

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Controls/ControlAppearance.h"
#include "Engine/Components/Controls/SimulationTimelineFooter.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Components/PixelSpace.h"
#include "Engine/Workspaces/Simulation/SimulationWorkspaceSession.h"

namespace Frontier::Workspaces::Simulation
{

//------------------------------------------------------------------------------------------------------------------------
//                                                 SIMULATIONTIMELINEPANE
//------------------------------------------------------------------------------------------------------------------------

class SimulationTimelinePane
{
public:
    SimulationTimelinePane() noexcept = default;

    void Render(
        PixelSpace&                 Surface,
        Rectangle2D                 Bounds,
        SimulationWorkspaceSession& Session,
        const PaneInputReading&     Input) noexcept;

    void SetCurvesMode(bool Enabled) noexcept { CurvesMode = Enabled; }
    void SetAutoKey(bool Enabled) noexcept    { AutoKeyEnabled = Enabled; }

private:
    bool                            CurvesMode     = false;
    bool                            AutoKeyEnabled = false;
    SimulationTimelineFooterSession FooterSession  {};
};

} // namespace Frontier::Workspaces::Simulation
