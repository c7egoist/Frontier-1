/*============================================================================================================================================
                                                          HEIGHTFOGINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Height Fog Inspector (Overview ReferenceCards + Inline Controls + Density + Light)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class HeightFogInspector
{
public:
    HeightFogInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Height fog \xC2\xB7 exponential vertical density"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, HeightFogInstanceData& Instance,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex, bool Animate = false) noexcept
    {
        Carousel.SelectPage(PageIndex, 3u, Animate);
    }

    void ConfigureSimulatedSlide(uint32_t FromPage, uint32_t ToPage, int32_t Direction, float Progress) noexcept
    {
        Carousel.ConfigureSimulatedSlide(FromPage, ToPage, Direction, Progress);
    }

    void ClearSimulation() noexcept { Carousel.ClearSimulation(); }

    [[nodiscard]] bool     QueryCarouselAnimating() const noexcept { return Carousel.QuerySliding(); }
    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }

private:
    void UpdateLightStudySurfaces(const HeightFogInstanceData& Instance);

    InspectorPageCarouselState Carousel           {};
    uint32_t                   ActiveDragId       = 0u;
    bool                       TallVis            = false;
    InspectorPreviewSurface    TowardsSunPreview  {};
    InspectorPreviewSurface    AwayFromSunPreview {};
};

} // namespace Frontier
