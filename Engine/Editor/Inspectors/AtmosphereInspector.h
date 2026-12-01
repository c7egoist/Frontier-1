/*============================================================================================================================================
                                                          ATMOSPHEREINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity Atmosphere Inspector (6 sliding carousel tabs: Overview, Scattering, Density, Sky colour, View, Baking)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class AtmosphereInspector
{
public:
    AtmosphereInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Procedural sky"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, AtmosphereInstanceData& Instance,
        const GeometricRaster::SolarCelestialConfiguration& ActiveSolar,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex, bool Animate = false) noexcept
    {
        Carousel.SelectPage(PageIndex, 6u, Animate);
    }
    void ConfigureSimulatedSlide(uint32_t FromPage, uint32_t ToPage, int32_t Direction, float Progress01) noexcept
    {
        Carousel.ConfigureSimulatedSlide(FromPage, ToPage, Direction, Progress01);
    }
    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }
    [[nodiscard]] bool     QueryCarouselAnimating() const noexcept { return Carousel.QuerySliding(); }
    [[nodiscard]] uint32_t QueryTransmittanceLutUploads() const noexcept { return TransmittanceLut.QueryUploadCount(); }
    [[nodiscard]] uint32_t QuerySkyViewLutUploads() const noexcept { return SkyViewLut.QueryUploadCount(); }

private:
    void UpdateSkyStudySurface(const AtmosphereInstanceData& Instance);
    void UpdateSpaceGlobeSurface(const AtmosphereInstanceData& Instance);
    void UpdateTransmittanceSurface(
        const GeometricRaster::AtmosphericMediumConfiguration& Medium,
        uint32_t                                               ResolutionIndex,
        uint64_t                                               BakedRevision);
    void UpdateSkyViewSurface(
        const GeometricRaster::AtmosphericMediumConfiguration& Medium,
        const GeometricRaster::SolarCelestialConfiguration&    Solar,
        uint32_t                                               ResolutionIndex,
        uint64_t                                               BakedRevision);

    InspectorPageCarouselState Carousel          {};
    uint32_t                   ActiveDragId      = 0u;
    float                      ScatterProbeNm    = 550.0f;
    float                      HazeProbePath     = 10.0f;
    float                      OzoneProbeNm      = 550.0f;
    float                      DensityProbeM     = 8000.0f;
    Point2D                    LastOrbitDragPos  {};
    float                      OrbitStartYawDeg  = 25.0f;
    float                      OrbitStartPitchDeg= 15.0f;
    float                      SchemDragStartY   = 0.0f;
    float                      SchemStartVal     = 0.0f;
    InspectorPreviewSurface    SkyStudyPreview   {};
    InspectorPreviewSurface    SpaceGlobePreview {};
    InspectorPreviewSurface    TransmittanceLut  {};
    InspectorPreviewSurface    SkyViewLut        {};
};

} // namespace Frontier
