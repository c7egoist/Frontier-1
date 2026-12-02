/*============================================================================================================================================
                                                           RAINBOWINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Rainbow Inspector (3 sliding tabs: Overview, Bow, Baking)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class RainbowInspector
{
public:
    RainbowInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Rainbow \xC2\xB7 liquid-water optics"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, RainbowInstanceData& Instance,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex, bool Animate = false) noexcept
    {
        Carousel.SelectPage(PageIndex, 3u, Animate);
    }

    void ConfigureSimulatedSlide(uint32_t FromPage, uint32_t ToPage, int32_t Direction, float Progress01) noexcept
    {
        Carousel.ConfigureSimulatedSlide(FromPage, ToPage, Direction, Progress01);
    }

    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }
    [[nodiscard]] bool     QueryCarouselAnimating() const noexcept { return Carousel.QuerySliding(); }
    [[nodiscard]] uint32_t QueryPreviewUploads() const noexcept { return RainbowPreview.QueryUploadCount(); }

private:
    void UpdateRainbowSurface(const RainbowInstanceData& Instance, bool Visible);

    InspectorPageCarouselState Carousel       {};
    uint32_t                   ActiveDragId   = 0u;
    InspectorPreviewSurface    RainbowPreview {};
};

} // namespace Frontier
