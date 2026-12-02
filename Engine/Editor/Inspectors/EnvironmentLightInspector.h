/*============================================================================================================================================
                                                        ENVIRONMENTLIGHTINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Environment Light Inspector (2 tabs: Overview, Settings)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class EnvironmentLightInspector
{
public:
    EnvironmentLightInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Image-based sky light \xC2\xB7 HDRI or procedural sky"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, EnvironmentLightInstanceData& Instance,
        ViewportDisplaySettings* DisplaySettings,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex) noexcept { Carousel.SelectPage(PageIndex, 2u, false); }

    void ConfigureSimulatedSlide(uint32_t FromPage, uint32_t ToPage, int32_t Direction, float Progress) noexcept
    {
        Carousel.ConfigureSimulatedSlide(FromPage, ToPage, Direction, Progress);
    }

    void ClearSimulation() noexcept { Carousel.ClearSimulation(); }

    [[nodiscard]] bool     QueryCarouselAnimating() const noexcept { return Carousel.QuerySliding(); }
    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }
    [[nodiscard]] uint32_t QueryPreviewUploads() const noexcept { return HemispherePreview.QueryUploadCount(); }

private:
    void UpdateHemisphereSurface(const EnvironmentLightInstanceData& Instance);

    InspectorPageCarouselState Carousel          {};
    uint32_t                   ActiveDragId      = 0u;
    float                      DomeDragStartX    = 0.0f;
    float                      DomeDragStartRot  = 0.0f;
    InspectorPreviewSurface    HemispherePreview {};
};

} // namespace Frontier
