/*============================================================================================================================================
                                                         POSTPROCESSINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Post Process Inspector (Overview SheetPages: Exposure, Tone mapping, Lens effects, Components, Quick, Tags, Notes)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class PostProcessInspector
{
public:
    PostProcessInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Post processing"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, PostProcessInstanceData& Instance,
        OutlinerPanel& Outliner, ViewportDisplaySettings* DisplaySettings,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex) noexcept { Carousel.SelectPage(0u, 1u, false); (void)PageIndex; }
    [[nodiscard]] InspectorPageCarouselState&       AccessCarousel() noexcept { return Carousel; }
    [[nodiscard]] const InspectorPageCarouselState& QueryCarousel() const noexcept { return Carousel; }

private:
    InspectorPageCarouselState Carousel     {};
    uint32_t                   ActiveDragId = 0u;
};

} // namespace Frontier
