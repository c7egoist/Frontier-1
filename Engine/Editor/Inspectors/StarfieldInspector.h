/*============================================================================================================================================
                                                          STARFIELDINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero Editor parity for Stars (Starfield) Inspector (4 tabs: Overview, Motion, Renderer, Baking + sliding PageCarousel)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class StarfieldInspector
{
public:
    StarfieldInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Catalogue field \xC2\xB7 scintillation \xC2\xB7 celestial pole"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, StarfieldInstanceData& Instance,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex) noexcept { Carousel.SelectPage(PageIndex, 4u, false); }
    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }
    [[nodiscard]] InspectorPageCarouselState& AccessCarousel() noexcept { return Carousel; }
    [[nodiscard]] const InspectorPageCarouselState& QueryCarousel() const noexcept { return Carousel; }

    [[nodiscard]] uint32_t QueryStarChartUploads() const noexcept { return StarChart.QueryUploadCount(); }
    [[nodiscard]] uint32_t QueryStarSheetUploads() const noexcept { return StarSheetBake.QueryUploadCount(); }

private:
    void UpdateStarChartSurface(const GeometricRaster::StarfieldConfiguration& Stars);
    void UpdateStarSheetSurface(const GeometricRaster::StarfieldConfiguration& Stars, uint32_t ResolutionIndex, bool EntryVisible);

    InspectorPageCarouselState Carousel      {};
    uint32_t                   ActiveDragId  = 0u;
    float                      HeroDragLastX = 0.0f;
    InspectorPreviewSurface    StarChart     {};
    InspectorPreviewSurface    StarSheetBake {};
};

} // namespace Frontier
