/*============================================================================================================================================
                                                             SOLARINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity Sun (Solar) Inspector (5 sliding carousel tabs: Overview, Temperature, Sun disc, Dynamic, Baking)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class SolarInspector
{
public:
    SolarInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Directional light"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, SolarInstanceData& Instance,
        const GeometricRaster::AtmosphericMediumConfiguration& ActiveMedium,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex, bool Animate = false) noexcept
    {
        Carousel.SelectPage(PageIndex, 5u, Animate);
    }
    void ConfigureSimulatedSlide(uint32_t FromPage, uint32_t ToPage, int32_t Direction, float Progress01) noexcept
    {
        Carousel.ConfigureSimulatedSlide(FromPage, ToPage, Direction, Progress01);
    }
    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }
    [[nodiscard]] bool     QueryCarouselAnimating() const noexcept { return Carousel.QuerySliding(); }
    [[nodiscard]] uint32_t QuerySkyViewUploads() const noexcept
    {
        return LightingBakeSurface.QueryUploadCount() + DiskBakeSurface.QueryUploadCount();
    }

private:
    void UpdateLightingBakeSurface(
        const GeometricRaster::SolarCelestialConfiguration& Solar,
        uint32_t                                            ResolutionIndex,
        uint64_t                                            BakedRevision);
    void UpdateDiskBakeSurface(
        const GeometricRaster::SolarCelestialConfiguration& Solar,
        uint32_t                                            ResolutionIndex,
        uint64_t                                            BakedRevision);

    InspectorPageCarouselState Carousel            {};
    uint32_t                   ActiveDragId        = 0u;
    float                      PlanckProbeNm       = 550.0f;
    InspectorPreviewSurface    LightingBakeSurface {};
    InspectorPreviewSurface    DiskBakeSurface     {};
};

} // namespace Frontier
