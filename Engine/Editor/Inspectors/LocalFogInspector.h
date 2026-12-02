/*============================================================================================================================================
                                                           LOCALFOGINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Local Fog Inspector (FogOverviewStats + FogGraph + FogBeamChamber + complete 8-shape FogShapePanel)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

class LocalFogInspector
{
public:
    LocalFogInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Local volumetric fog \xC2\xB7 bounded medium"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, LocalFogInstanceData& Instance,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex, bool Animate = false) noexcept
    {
        Carousel.SelectPage(PageIndex, 3u, Animate);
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
    void UpdateShapeGlowSurface(const LocalFogInstanceData& Instance);

    InspectorPageCarouselState Carousel            {};
    uint32_t                   ActiveDragId        = 0u;
    float                      ProbeDistanceMeters = 200.0f;
    InspectorPreviewSurface    ShapeGlowPreview    {};
};

} // namespace Frontier
