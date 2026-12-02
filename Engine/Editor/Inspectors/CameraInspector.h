/*============================================================================================================================================
                                                            CAMERAINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Editor Camera (5 tabs) & Scene / Cine Camera (6 tabs with Mount)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

#include <string_view>

namespace Frontier
{

class CameraInspector
{
public:
    CameraInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Permanent editor navigation camera \xC2\xB7 not a scene render camera"; }

    static OutlinerSlotToken AttachCameraComponent(
        OutlinerPanel&                                  Outliner,
        InspectorInstanceRegister&                      Instances,
        const GeometricRaster::WorldSceneSpecification& Scene,
        OutlinerSlotToken                               CameraToken,
        std::string_view                                ComponentTag);

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, CameraInstanceData& Instance,
        OutlinerPanel& Outliner, InspectorInstanceRegister& Instances,
        const GeometricRaster::WorldSceneSpecification& Scene,
        ViewportDisplaySettings* DisplaySettings,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex) noexcept { Carousel.SelectPage(PageIndex, 6u, false); }

    void ConfigureSimulatedSlide(uint32_t FromPage, uint32_t ToPage, int32_t Direction, float Progress) noexcept
    {
        Carousel.ConfigureSimulatedSlide(FromPage, ToPage, Direction, Progress);
    }

    void ClearSimulation() noexcept { Carousel.ClearSimulation(); }

    [[nodiscard]] bool     QueryCarouselAnimating() const noexcept { return Carousel.QuerySliding(); }
    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }
    [[nodiscard]] uint32_t QueryPreviewUploads() const noexcept { return BodyPreview.QueryUploadCount(); }
    [[nodiscard]] uint32_t QueryMountUploads()   const noexcept { return BodyPreview.QueryUploadCount(); }

private:
    void UpdateCameraBodySurface(uint32_t RigPresetIndex);

    InspectorPageCarouselState Carousel               {};
    uint32_t                   ActiveDragId           = 0u;
    bool                       AddComponentDrawerOpen = false;
    InspectorPreviewSurface    BodyPreview            {};
};

} // namespace Frontier
