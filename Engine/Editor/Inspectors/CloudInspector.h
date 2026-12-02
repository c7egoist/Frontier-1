/*============================================================================================================================================
                                                            CLOUDINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Global Clouds Inspector (6 tabs: Overview, Coverage, Layer, Body, Wind, Quality)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

namespace Frontier
{

namespace CloudVisualPrimitives
{

void UpdateSwathPreview(
    InspectorPreviewSurface& Preview,
    float Coverage01, float Extinction, bool IsLocal);

void UpdateDeckSectionPreview(
    InspectorPreviewSurface& Preview,
    float BaseMeters, float ThicknessMeters, float BottomMeters, float DomainMeters, float Extinction);

void ConstructOverviewInstruments(
    PixelSpace& Surface, float LeftX, float& InOutCursorY, float InnerWidth,
    InspectorPreviewSurface& SwathPreview,
    float& InOutCoverage01, float& InOutExtinction, float BaseMeters, float DriftScale,
    bool IsLocal, uint32_t HeroDragId, uint32_t& InOutActiveDragId,
    const PaneInputReading& Input, bool& OutMutated) noexcept;

void ConstructCoverageHistogramCard(
    PixelSpace& Surface, float LeftX, float& InOutCursorY, float InnerWidth,
    float& InOutCoverage01, uint32_t HistDragId, uint32_t& InOutActiveDragId,
    const PaneInputReading& Input, bool& OutMutated) noexcept;

void ConstructDeckSectionOverlay(
    PixelSpace& Surface, Rectangle2D Box,
    InspectorPreviewSurface& DeckPreview,
    float& InOutBaseMeters, float ThicknessMeters, bool IsLocal,
    float MinBaseMeters, float MaxBaseMeters,
    uint32_t DeckDragId, uint32_t& InOutActiveDragId,
    const PaneInputReading& Input, bool& OutMutated) noexcept;

} // namespace CloudVisualPrimitives

class CloudInspector
{
public:
    CloudInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Global cloud layer"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, CloudInstanceData& Instance,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex) noexcept { Carousel.SelectPage(PageIndex, 6u, false); }

    void ConfigureSimulatedSlide(uint32_t FromPage, uint32_t ToPage, int32_t Direction, float Progress) noexcept
    {
        Carousel.ConfigureSimulatedSlide(FromPage, ToPage, Direction, Progress);
    }

    void ClearSimulation() noexcept { Carousel.ClearSimulation(); }

    [[nodiscard]] bool     QueryCarouselAnimating() const noexcept { return Carousel.QuerySliding(); }
    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }
    [[nodiscard]] uint32_t QuerySwathUploads() const noexcept { return SwathPreview.QueryUploadCount(); }
    void SetShadowsExpanded(bool Expanded) noexcept { ShadowsExpanded = Expanded; }

private:
    InspectorPageCarouselState Carousel              {};
    uint32_t                   ActiveDragId          = 0u;
    float                      DensityProbeAltitudeM = 1950.0f;
    bool                       ProbeInitialized      = false;
    bool                       ShadowsExpanded       = false;
    InspectorPreviewSurface    SwathPreview          {};
    InspectorPreviewSurface    DeckPreview           {};
};

} // namespace Frontier
