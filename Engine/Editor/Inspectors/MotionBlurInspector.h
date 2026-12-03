/*============================================================================================================================================
                                                         MOTIONBLURINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Motion Blur Inspector (2 tabs: Overview, Settings + PageCarousel + PostEffects.jsx Shutter study)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class MotionBlurInspector
{
public:
    MotionBlurInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Shutter-based blur \xC2\xB7 camera and object motion"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, MotionBlurInstanceData& Instance,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex) noexcept { Carousel.SelectPage(PageIndex, 2u, false); }
    [[nodiscard]] InspectorPageCarouselState&       AccessCarousel() noexcept { return Carousel; }
    [[nodiscard]] const InspectorPageCarouselState& QueryCarousel() const noexcept { return Carousel; }

private:
    InspectorPageCarouselState Carousel     {};
    uint32_t                   ActiveDragId = 0u;
    bool                       DraggingDiag = false;
};

} // namespace Frontier
