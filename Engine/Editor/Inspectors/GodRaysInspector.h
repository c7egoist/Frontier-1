/*============================================================================================================================================
                                                           GODRAYSINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of God Rays Inspector (2 sliding tabs: Overview, Settings)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class GodRaysInspector
{
public:
    GodRaysInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Sun component \xC2\xB7 volumetric light shafts that clouds and fog occlude"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, GodRaysInstanceData& Instance,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex, bool Animate = false) noexcept
    {
        Carousel.SelectPage(PageIndex, 2u, Animate);
    }

    void ConfigureSimulatedSlide(uint32_t FromPage, uint32_t ToPage, int32_t Direction, float Progress01) noexcept
    {
        Carousel.ConfigureSimulatedSlide(FromPage, ToPage, Direction, Progress01);
    }

    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }
    [[nodiscard]] bool     QueryCarouselAnimating() const noexcept { return Carousel.QuerySliding(); }

private:
    InspectorPageCarouselState Carousel     {};
    uint32_t                   ActiveDragId = 0u;
};

} // namespace Frontier
