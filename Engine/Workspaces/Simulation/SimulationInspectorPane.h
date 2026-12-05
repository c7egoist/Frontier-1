/*============================================================================================================================================
                                                      SIMULATIONINSPECTORPANE.H
============================================================================================================================================*/
// 🧩 Gate 1 — 1:1 Project Zero Simulation Inspector Pane built on Frontier's reusable PixelSpace & Engine/Components/Controls primitives
//    Covers Fluid Region (Stack / Grid / Shading / Solver), Force Field (Field / Transform / Timing), and 102-Preset Particle Cloud (Effect / Wind & FX / Presets / Timing)

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/ColourSpace/ColourSourceTypes.h"
#include "Engine/Components/Controls/ColourRampEditor.h"
#include "Engine/Components/Controls/ControlAppearance.h"
#include "Engine/Components/Controls/SmoothScrollView.h"
#include "Engine/Components/Controls/Vector3CapsuleInput.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Components/PixelSpace.h"
#include "Engine/Workspaces/Simulation/SimulationWorkspaceSession.h"

#include <cstdint>

namespace Frontier::Workspaces::Simulation
{

//------------------------------------------------------------------------------------------------------------------------
//                                                 SIMULATIONINSPECTORPANE
//------------------------------------------------------------------------------------------------------------------------

class SimulationInspectorPane
{
public:
    SimulationInspectorPane() noexcept;

    void Render(
        PixelSpace&                 Surface,
        Rectangle2D                 Bounds,
        SimulationWorkspaceSession& Session,
        const PaneInputReading&     Input,
        double                      DeltaSeconds = 1.0 / 60.0) noexcept;

private:
    float RenderEntityHeader(
        PixelSpace&                 Surface,
        float                       LeftX,
        float                       TopY,
        float                       InnerWidth,
        SimulationWorkspaceSession& Session,
        const ControlPointer&       Pointer) noexcept;

    float RenderLetteredTabBar(
        PixelSpace&                 Surface,
        float                       LeftX,
        float                       TopY,
        float                       InnerWidth,
        std::span<const char* const> Labels,
        uint32_t&                   InOutPage,
        const ControlPointer&       Pointer) noexcept;

    float RenderFluidRegionPages(
        PixelSpace&                 Surface,
        float                       LeftX,
        float                       TopY,
        float                       InnerWidth,
        SimulationWorkspaceSession& Session,
        const PaneInputReading&     Input,
        const ControlPointer&       Pointer,
        double                      DeltaSeconds) noexcept;

    float RenderForceFieldPages(
        PixelSpace&                 Surface,
        float                       LeftX,
        float                       TopY,
        float                       InnerWidth,
        SimulationWorkspaceSession& Session,
        const PaneInputReading&     Input,
        const ControlPointer&       Pointer,
        double                      DeltaSeconds) noexcept;

    float RenderParticleCloudPages(
        PixelSpace&                 Surface,
        float                       LeftX,
        float                       TopY,
        float                       InnerWidth,
        SimulationWorkspaceSession& Session,
        const PaneInputReading&     Input,
        const ControlPointer&       Pointer,
        double                      DeltaSeconds) noexcept;

    SmoothScrollView                 ScrollView          {};
    uint32_t                         ActiveSliderId      = 0u;
    Vector3CapsuleSession            PositionVectorEdit  {};
    Vector3CapsuleSession            SizeVectorEdit      {};
    ColourRampEditorSession          RampEditorSession   {};
    ColourSpace::ColourSourceProfile ActiveRampProfile   {};
};

} // namespace Frontier::Workspaces::Simulation
