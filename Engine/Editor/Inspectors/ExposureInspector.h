/*============================================================================================================================================
                                                          EXPOSUREINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Exposure Inspector (2 tabs: Overview, Settings + PageCarousel + ACES Filmic Exposure study)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class ExposureInspector
{
public:
    ExposureInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Camera exposure \xC2\xB7 EV compensation & tone curve"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, ExposureInstanceData& Instance,
        ViewportDisplaySettings* DisplaySettings,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex) noexcept { Carousel.SelectPage(PageIndex, 2u, false); }
    [[nodiscard]] InspectorPageCarouselState&       AccessCarousel() noexcept { return Carousel; }
    [[nodiscard]] const InspectorPageCarouselState& QueryCarousel() const noexcept { return Carousel; }

private:
    InspectorPageCarouselState Carousel     {};
    uint32_t                   ActiveDragId = 0u;
    bool                       DraggingEv   = false;
};

} // namespace Frontier
