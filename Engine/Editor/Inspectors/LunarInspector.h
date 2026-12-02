/*============================================================================================================================================
                                                            LUNARINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero Editor parity for Moon (Lunar) Inspector (3 tabs: Overview, Appearance, Position across 6 moon slots + sliding PageCarousel)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

#include <array>

namespace Frontier
{

class LunarInspector
{
public:
    LunarInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Lunar bodies \xC2\xB7 six slots"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, LunarInstanceData& Instance,
        const GeometricRaster::SolarCelestialConfiguration& Solar,
        uint32_t DisplayOrdinal,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& Entry, LunarInstanceData& Instance, uint32_t DisplayOrdinal,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    void SetActivePage(uint32_t PageIndex) noexcept { Carousel.SelectPage(PageIndex, 3u, false); }
    [[nodiscard]] uint32_t QueryActivePage() const noexcept { return Carousel.ActivePage; }
    [[nodiscard]] InspectorPageCarouselState& AccessCarousel() noexcept { return Carousel; }
    [[nodiscard]] const InspectorPageCarouselState& QueryCarousel() const noexcept { return Carousel; }

    [[nodiscard]] uint32_t QueryPhasePreviewUploads() const noexcept { return PhaseGlobe.QueryUploadCount(); }
    [[nodiscard]] uint32_t QueryNightPreviewUploads() const noexcept { return NightPreview.QueryUploadCount(); }
    [[nodiscard]] uint32_t QueryTurnPreviewUploads() const noexcept { return TurnGlobe.QueryUploadCount(); }

private:
    static void RasterizeLunarGlobe(
        InspectorPreviewSurface& Target, const GeometricRaster::LunarBodyConfiguration& Moon,
        uint32_t WidthPx, uint32_t HeightPx, float DiscRadiusPx,
        bool ApplyPhaseShadow, bool IncludeNightBackdrop, uint8_t OverridePresetIndex);

    static void RasterizeLunarAtlasMap(
        InspectorPreviewSurface& Target, uint8_t PresetIndex, float SynodicPhase, bool ShowTerminator);

    InspectorPageCarouselState                 Carousel          {};
    uint32_t                                   ActiveDragId      = 0u;
    bool                                       SlotMenuOpen      = false;
    float                                      CatDragStartX     = 0.0f;
    float                                      CatDragOriginX    = 0.0f;
    GeometricRaster::LunarBodyConfiguration    LastObservedMoon  {};
    bool                                       HasObservedMoon   = false;
    InspectorPreviewSurface                    AtlasMap          {};
    InspectorPreviewSurface                    PhaseGlobe        {};
    std::array<InspectorPreviewSurface, 6u>    PresetGlobes      {};
    InspectorPreviewSurface                    NightPreview      {};
    InspectorPreviewSurface                    TurnGlobe         {};
};

} // namespace Frontier
