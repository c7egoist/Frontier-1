/*============================================================================================================================================
                                                        CAMERASETTINGSINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Camera Settings Inspector (PBR, Surfel GI, Ray traced, MatCap)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class CameraSettingsInspector
{
public:
    CameraSettingsInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Per-camera render engine, shadows, GI, AO & output"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, CameraSettingsData& Data,
        OutlinerPanel& Outliner,
        ViewportDisplaySettings* DisplaySettings,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex) noexcept { Carousel.SelectPage(PageIndex, 7u, false); }

    void ConfigureSimulatedSlide(uint32_t FromPage, uint32_t ToPage, int32_t Direction, float Progress) noexcept
    {
        Carousel.ConfigureSimulatedSlide(FromPage, ToPage, Direction, Progress);
    }

    void ClearSimulation() noexcept { Carousel.ClearSimulation(); }

    [[nodiscard]] bool     QueryCarouselAnimating() const noexcept { return Carousel.QuerySliding(); }
    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }
    [[nodiscard]] uint32_t QueryPreviewUploads() const noexcept { return RendererHeroPreview.QueryUploadCount(); }

private:
    void UpdateRendererHeroSurface(const CameraSettingsData& Data);

    InspectorPageCarouselState Carousel            {};
    uint32_t                   ActiveDragId        = 0u;
    InspectorPreviewSurface    RendererHeroPreview {};
};

} // namespace Frontier
