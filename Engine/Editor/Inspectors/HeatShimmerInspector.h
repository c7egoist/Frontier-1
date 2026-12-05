/*============================================================================================================================================
                                                        HEATSHIMMERINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Heat Shimmer Inspector (?inspect=heat-shimmer, PostEffects.jsx Refraction profile + Settings)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class HeatShimmerInspector
{
public:
    HeatShimmerInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Rising-air refraction near hot ground"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, HeatShimmerInstanceData& Instance,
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
