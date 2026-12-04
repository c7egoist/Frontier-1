/*============================================================================================================================================
                                                          GODRAYSINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of God Rays Inspector (2 sliding tabs: Overview, Settings)

#include "Engine/Editor/Inspectors/GodRaysInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Frontier
{

float GodRaysInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, GodRaysInstanceData& Instance,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    using namespace InspectorPrimitives;

    static constexpr std::array<const char*, 2u> Pages = {{ "Overview", "Settings" }};
    const float PageTopY = ConstructPageStrip(Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    return ConstructCarouselPages(
        Surface, LeftX, PageTopY, InnerWidth, static_cast<uint32_t>(Pages.size()),
        Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIndex, float PageLeftX, const PaneInputReading& PageInput) -> float
    {
        auto&       Rays    = Instance.GodRays;
        const float PadX    = 24.0f;
        const float BodyX   = PageLeftX + PadX;
        const float BodyW   = std::max(100.0f, InnerWidth - PadX * 2.0f);
        float       CursorY = PageTopY;

        if (PageIndex == 0u)
        {
            // TAB 1: OVERVIEW — .world-quick-presence (Enabled, Cloud interaction, Fog interaction), Tags, Notes
            const std::array<InspectorQuickSwitchSpec, 3u> Quick = {{
                { "Enabled",           InspectorSwitchSymbol::Sun,   Entry.VisibilityEnabled, false },
                { "Cloud interaction", InspectorSwitchSymbol::Cloud, Rays.InteractWithClouds, false },
                { "Fog interaction",   InspectorSwitchSymbol::Fog,   Rays.InteractWithFog,    false },
            }};
            int32_t Clicked = -1;
            CursorY = ConstructWorldPresenceQuickControls(Surface, PageLeftX, CursorY, InnerWidth, Quick, PageInput, Clicked);
            if (Clicked == 0)
            {
                Entry.VisibilityEnabled = !Entry.VisibilityEnabled;
                Rays.Enabled            = Entry.VisibilityEnabled;
                OutMutated              = true;
            }
            else if (Clicked == 1)
            {
                Rays.InteractWithClouds = !Rays.InteractWithClouds;
                OutMutated              = true;
            }
            else if (Clicked == 2)
            {
                Rays.InteractWithFog = !Rays.InteractWithFog;
                OutMutated           = true;
            }

            CursorY = ConstructInteractiveTagsCard(
                Surface, PageLeftX, CursorY, InnerWidth,
                Instance.Tags, PageInput, OutMutated);
            CursorY = ConstructInteractiveNotesCard(
                Surface, PageLeftX, CursorY, InnerWidth,
                Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
        }
        else
        {
            // TAB 2: SETTINGS — Card 1 Shafts (h = 379), Card 2 March (h = 235), Card 3 Interaction (h = 137, Shaft tint #FFF1D6)
            const Rectangle2D ShaftsCard { PageLeftX, CursorY, InnerWidth, 379.0f };
            ConstructSectionSurface(Surface, ShaftsCard, "Shafts");
            float FY = ShaftsCard.Y + 70.0f;
            FY = ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6701u, "Intensity",  "\xC3\x97", "%.2g", 0.0f, 4.0f,  Rays.Intensity,   ActiveDragId, PageInput, OutMutated);
            FY = ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6702u, "Anisotropy", "g",        "%.2g", 0.0f, 0.95f, Rays.AnisotropyG, ActiveDragId, PageInput, OutMutated);
            FY = ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6703u, "Decay",      "",         "%.2g", 0.0f, 1.0f,  Rays.Decay,       ActiveDragId, PageInput, OutMutated);
            (void)ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6704u, "Density",   "\xC3\x97", "%.2g", 0.0f, 3.0f,  Rays.Density,     ActiveDragId, PageInput, OutMutated);
            CursorY = ShaftsCard.Bottom() + InspectorMetrics::SectionGap;

            const Rectangle2D MarchCard { PageLeftX, CursorY, InnerWidth, 235.0f };
            ConstructSectionSurface(Surface, MarchCard, "March");
            float MY = MarchCard.Y + 70.0f;
            MY = ConstructScalarFieldRow(Surface, BodyX, MY, BodyW, 6705u, "Maximum distance", "m", "%.0f", 10.0f, 2000.0f, Rays.MaxDistanceMeters, ActiveDragId, PageInput, OutMutated);
            float StepsF = static_cast<float>(Rays.SampleSteps);
            bool StepsChanged = false;
            (void)ConstructScalarFieldRow(Surface, BodyX, MY, BodyW, 6706u, "Steps", "", "%.0f", 8.0f, 48.0f, StepsF, ActiveDragId, PageInput, StepsChanged);
            if (StepsChanged)
            {
                Rays.SampleSteps = static_cast<uint32_t>(std::clamp(std::lround(StepsF), 8l, 48l));
                OutMutated       = true;
            }
            CursorY = MarchCard.Bottom() + InspectorMetrics::SectionGap;

            const Rectangle2D TintCard { PageLeftX, CursorY, InnerWidth, 137.0f };
            ConstructSectionSurface(Surface, TintCard, "Interaction");
            (void)ConstructColourFieldRow(Surface, BodyX, TintCard.Y + 70.0f, BodyW, 6707u, "Shaft tint", Rays.ShaftTint, ActiveDragId, PageInput, OutMutated);
            CursorY = TintCard.Bottom() + InspectorMetrics::SectionGap;
        }

        return CursorY;
    });
}

} // namespace Frontier
