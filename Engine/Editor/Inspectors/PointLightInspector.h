/*============================================================================================================================================
                                                          POINTLIGHTINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Point Light Inspector (2 tabs: Overview, Source)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class PointLightInspector
{
public:
    PointLightInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Point light \xC2\xB7 HTML authoring"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, PointLightData& Instance,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex) noexcept { Carousel.SelectPage(PageIndex, 2u, false); }
    void ConfigureSimulatedSlide(uint32_t From, uint32_t To, int32_t Dir, float Prog) noexcept { Carousel.ConfigureSimulatedSlide(From, To, Dir, Prog); }
    void ClearSimulation() noexcept { Carousel.ClearSimulation(); }
    [[nodiscard]] bool     QueryCarouselAnimating() const noexcept { return Carousel.QuerySliding(); }
    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }
    [[nodiscard]] uint32_t QueryPreviewUploads() const noexcept { return FalloffPreview.QueryUploadCount(); }

private:
    void UpdateFalloffSurface(const PointLightData& Instance);

    InspectorPageCarouselState Carousel       {};
    uint32_t                   ActiveDragId   = 0u;
    InspectorPreviewSurface    FalloffPreview {};
};

} // namespace Frontier
