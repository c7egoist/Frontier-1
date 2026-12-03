/*============================================================================================================================================
                                                          LOCALCLOUDINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Local Cloud Inspector (4 tabs: Overview, Coverage, Layer, Body)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class LocalCloudInspector
{
public:
    LocalCloudInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Bounded volumetric clouds"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, LocalCloudInstanceData& Instance,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex) noexcept { Carousel.SelectPage(PageIndex, 4u, false); }

    void ConfigureSimulatedSlide(uint32_t FromPage, uint32_t ToPage, int32_t Direction, float Progress) noexcept
    {
        Carousel.ConfigureSimulatedSlide(FromPage, ToPage, Direction, Progress);
    }

    void ClearSimulation() noexcept { Carousel.ClearSimulation(); }

    [[nodiscard]] bool     QueryCarouselAnimating() const noexcept { return Carousel.QuerySliding(); }
    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }

private:
    InspectorPageCarouselState Carousel              {};
    uint32_t                   ActiveDragId          = 0u;
    float                      DensityProbeAltitudeM = 130.0f;
    bool                       ProbeInitialized      = false;
    Point2D                    BoundsDragStart       {};
    float                      BoundsDragOriginVal   = 100.0f;
    float                      BoundsDragScale       = 1.0f;
    InspectorPreviewSurface    SwathPreview          {};
    InspectorPreviewSurface    DeckPreview           {};
};

} // namespace Frontier
