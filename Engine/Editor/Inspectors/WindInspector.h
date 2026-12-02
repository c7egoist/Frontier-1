/*============================================================================================================================================
                                                             WINDINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Wind Inspector (Overview: Duo + Streaming Flow Hero + Anemometer + Rail + Quick + Tags + Notes; Air)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class WindInspector
{
public:
    WindInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Wind / Air \xC2\xB7 shared advection field"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, WindInstanceData& Instance,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex, bool Animate = false) noexcept
    {
        Carousel.SelectPage(PageIndex, 2u, Animate);
    }

    void ConfigureSimulatedSlide(uint32_t FromPage, uint32_t ToPage, int32_t Direction, float Progress) noexcept
    {
        Carousel.ConfigureSimulatedSlide(FromPage, ToPage, Direction, Progress);
    }

    void ClearSimulation() noexcept { Carousel.ClearSimulation(); }

    [[nodiscard]] bool     QueryCarouselAnimating() const noexcept { return Carousel.QuerySliding(); }
    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }
    [[nodiscard]] uint32_t QueryHeroFieldUploads() const noexcept { return HeroFieldPreview.QueryUploadCount(); }

private:
    void UpdateHeroFieldSurface(const WindInstanceData& Instance);

    InspectorPageCarouselState Carousel         {};
    uint32_t                   ActiveDragId     = 0u;
    bool                       TallTrace        = false;
    InspectorPreviewSurface    HeroFieldPreview {};
};

} // namespace Frontier
