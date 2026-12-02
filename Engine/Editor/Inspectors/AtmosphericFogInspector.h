/*============================================================================================================================================
                                                        ATMOSPHERICFOGINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Atmospheric Fog Inspector (FogOverviewStats + AerialRidges Overview + FogSpectrum Spectrum)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class AtmosphericFogInspector
{
public:
    AtmosphericFogInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Aerial perspective \xC2\xB7 surface-distance fog"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, AtmosphericFogInstanceData& Instance,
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
    [[nodiscard]] float    QueryProbeDistanceMeters() const noexcept { return ProbeDistanceMeters; }

private:
    void UpdateRidgesSurface(const AtmosphericFogInstanceData& Instance);

    InspectorPageCarouselState Carousel            {};
    uint32_t                   ActiveDragId        = 0u;
    float                      ProbeDistanceMeters = 200.0f;
    float                      SampleWavelengthNm  = 550.0f;
    InspectorPreviewSurface    RidgePreview        {};
};

} // namespace Frontier
