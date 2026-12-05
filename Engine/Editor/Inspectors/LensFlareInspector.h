/*============================================================================================================================================
                                                          LENSFLAREINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Lens Flare Inspector (4 tabs: Overview, Optics, Halo, Baking + PageCarousel + 3-state Flare atlas bake)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class LensFlareInspector
{
public:
    LensFlareInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Camera optical effect \xC2\xB7 sun-driven"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, LensFlareInstanceData& Instance,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex) noexcept { Carousel.SelectPage(PageIndex, 4u, false); }
    [[nodiscard]] InspectorPageCarouselState&       AccessCarousel() noexcept { return Carousel; }
    [[nodiscard]] const InspectorPageCarouselState& QueryCarousel() const noexcept { return Carousel; }

    [[nodiscard]] uint32_t QueryCompositeUploads() const noexcept { return FlareComposite.QueryUploadCount(); }
    [[nodiscard]] uint32_t QueryAtlasUploads() const noexcept { return FlareAtlas.QueryUploadCount(); }

private:
    void UpdateFlareComposite(const LensFlareInstanceData& Instance, bool MasterVisible);
    void UpdateFlareAtlas(const LensFlareInstanceData& Instance);

    InspectorPageCarouselState Carousel       {};
    uint32_t                   ActiveDragId   = 0u;
    bool                       DraggingSun    = false;
    InspectorPreviewSurface    FlareComposite {};
    InspectorPreviewSurface    FlareAtlas     {};
};

} // namespace Frontier
