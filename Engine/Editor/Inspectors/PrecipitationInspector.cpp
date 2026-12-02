/*============================================================================================================================================
                                                        PRECIPITATIONINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Precipitation Inspector (3 tabs: Overview, Particles, Simulation)

#include "Engine/Editor/Inspectors/PrecipitationInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier
{

namespace
{

void ConstructWeatherCloudBase(PixelSpace& Surface, Point2D Center, float Scale, ColorRgba Ink) noexcept
{
    const float S = Scale;
    Surface.StrokeCircle({ Center.X - 3.6f * S, Center.Y - 1.0f * S }, 4.2f * S, Ink, 1.35f * std::min(1.8f, S));
    Surface.StrokeCircle({ Center.X + 2.6f * S, Center.Y - 3.0f * S }, 5.2f * S, Ink, 1.35f * std::min(1.8f, S));
    Surface.StrokeCircle({ Center.X + 7.2f * S, Center.Y - 0.2f * S }, 3.5f * S, Ink, 1.35f * std::min(1.8f, S));
    Surface.FillRectangle(
        { Center.X - 6.8f * S, Center.Y - 1.6f * S, 16.4f * S, 5.2f * S },
        ColorRgba{ 32u, 32u, 32u, 255u }, 0.0f);
    Surface.StrokeLine(
        { Center.X - 7.4f * S, Center.Y + 3.0f * S },
        { Center.X + 9.8f * S, Center.Y + 3.0f * S },
        Ink, 1.4f * std::min(1.8f, S));
}

void ConstructWeatherTypeGlyph(
    PixelSpace& Surface, Point2D Center, uint32_t TypeIdx, ColorRgba Ink, float Scale = 1.0f) noexcept
{
    const float S  = Scale;
    const float LW = 1.35f * std::min(1.75f, S);
    ConstructWeatherCloudBase(Surface, { Center.X, Center.Y - 3.2f * S }, S, Ink);
    const float BaseY = Center.Y + 4.2f * S;

    if (TypeIdx == 0u) // Rain: 3 slanted streaks
    {
        for (int I = -1; I <= 1; ++I)
        {
            const float X0 = Center.X + static_cast<float>(I) * 4.8f * S + 1.0f * S;
            Surface.StrokeLine({ X0, BaseY }, { X0 - 2.6f * S, BaseY + 6.4f * S }, Ink, LW);
        }
    }
    else if (TypeIdx == 1u) // Drizzle: fine broken mist droplets
    {
        for (int I = -1; I <= 1; ++I)
        {
            const float X0 = Center.X + static_cast<float>(I) * 4.8f * S + 0.8f * S;
            Surface.StrokeLine({ X0, BaseY + 0.4f * S }, { X0 - 0.9f * S, BaseY + 2.4f * S }, Ink, LW);
            Surface.StrokeLine({ X0 - 1.5f * S, BaseY + 4.4f * S }, { X0 - 2.4f * S, BaseY + 6.2f * S }, Ink, LW);
        }
    }
    else if (TypeIdx == 2u) // Hail: crisp ice pellets
    {
        Surface.FillCircle({ Center.X - 4.6f * S, BaseY + 3.4f * S }, 1.6f * S, Ink);
        Surface.FillCircle({ Center.X + 0.4f * S, BaseY + 5.6f * S }, 1.7f * S, Ink);
        Surface.FillCircle({ Center.X + 5.2f * S, BaseY + 3.0f * S }, 1.5f * S, Ink);
    }
    else if (TypeIdx == 3u) // Snow: 6-spoke ice crystal + flakes
    {
        const Point2D SC { Center.X + 0.5f * S, BaseY + 3.8f * S };
        for (int K = 0; K < 3; ++K)
        {
            const float A = static_cast<float>(K) * (Frontier::Constants::PiFloat / 3.0f);
            Surface.StrokeLine(
                { SC.X - std::cos(A) * 3.4f * S, SC.Y - std::sin(A) * 3.4f * S },
                { SC.X + std::cos(A) * 3.4f * S, SC.Y + std::sin(A) * 3.4f * S },
                Ink, LW * 0.9f);
        }
        Surface.FillCircle({ Center.X - 5.2f * S, BaseY + 2.4f * S }, 1.2f * S, Ink);
        Surface.FillCircle({ Center.X + 6.0f * S, BaseY + 5.0f * S }, 1.2f * S, Ink);
    }
    else // Sleet: mixed rain streak + ice pellet + flake
    {
        Surface.StrokeLine({ Center.X - 3.6f * S, BaseY }, { Center.X - 6.0f * S, BaseY + 6.0f * S }, Ink, LW);
        Surface.FillCircle({ Center.X + 1.0f * S, BaseY + 4.2f * S }, 1.6f * S, Ink);
        Surface.StrokeLine({ Center.X + 6.2f * S, BaseY }, { Center.X + 3.8f * S, BaseY + 6.0f * S }, Ink, LW);
    }
}

} // namespace

float PrecipitationInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, PrecipitationInstanceData& Instance,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 3u> Pages = {{ "Overview", "Particles", "Simulation" }};
    const float PageTopY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    Instance.Enabled = Entry.VisibilityEnabled;

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, PageTopY, InnerWidth, 3u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIdx, float PageLeftX, const PaneInputReading& PageInput) -> float
        {
            float CursorY = PageTopY;
            const float PadX  = 25.0f;
            const float BodyX = PageLeftX + PadX;
            const float BodyW = InnerWidth - PadX * 2.0f;
            const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };

            if (PageIdx == 0u)
            {
                // Card 1: Precipitation type (5-mode 2-col grid: Rain, Drizzle, Hail, Snow, Sleet)
                const Rectangle2D TypeCard { PageLeftX, CursorY, InnerWidth, 353.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, TypeCard, "Precipitation type");

                static constexpr std::array<const char*, 5u> TypeLabels = {{ "Rain", "Drizzle", "Hail", "Snow", "Sleet" }};
                const float GapX  = 10.0f, GapY = 10.0f;
                const float CellW = (BodyW - GapX) * 0.5f;
                const float CellH = 82.0f;
                const float GridY = TypeCard.Y + 68.0f;

                const uint32_t SelectedType = std::min(4u, Instance.ModeIndex);
                for (uint32_t I = 0u; I < 5u; ++I)
                {
                    const uint32_t Col = I % 2u;
                    const uint32_t Row = I / 2u;
                    const Rectangle2D Cell {
                        BodyX + static_cast<float>(Col) * (CellW + GapX),
                        GridY + static_cast<float>(Row) * (CellH + GapY),
                        CellW,
                        CellH
                    };
                    const bool Selected = (I == SelectedType);
                    const bool Hovered  = Cell.Contains(Cursor);
                    const ColorRgba Fill   = Selected ? ColorRgba{ 41u, 45u, 49u, 255u } : (Hovered ? ColorRgba{ 34u, 36u, 38u, 255u } : ColorRgba{ 26u, 27u, 28u, 255u });
                    const ColorRgba Border = Selected ? ColorRgba{ 168u, 198u, 224u, 165u } : ColorRgba{ 255u, 255u, 255u, 18u };
                    Surface.FillRectangle(Cell, Fill, 16.0f);
                    Surface.StrokeRectangle(Cell, Border, 16.0f, Selected ? 1.25f : 1.0f);

                    ConstructWeatherTypeGlyph(
                        Surface, { Cell.Center().X, Cell.Y + 31.0f }, I,
                        Selected ? ColorRgba{ 238u, 242u, 246u, 255u } : ColorRgba{ 196u, 202u, 208u, 235u },
                        1.0f);

                    const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.5f, TypeLabels[I]);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { Cell.Center().X - LW * 0.5f, Cell.Bottom() - 24.0f }, 11.5f,
                        Selected ? ColorRgba{ 242u, 244u, 246u, 255u } : ColorRgba{ 204u, 208u, 212u, 255u }, TypeLabels[I]);

                    if (Hovered && PageInput.PrimaryPointer.Pressed && I != SelectedType)
                    {
                        Instance.ModeIndex = I;
                        OutMutated         = true;
                    }
                }
                CursorY = TypeCard.Bottom() + InspectorMetrics::SectionGap;

                // Card 2: Quick controls (Enabled, Follow Wind, Spawn from Clouds, Ground Collision)
                const std::array<InspectorQuickSwitchSpec, 4u> Quick = {{
                    { "Enabled",           InspectorSwitchSymbol::Rain,       Entry.VisibilityEnabled,  false },
                    { "Follow Wind",       InspectorSwitchSymbol::Wind,       Instance.FollowWind,      false },
                    { "Spawn from Clouds", InspectorSwitchSymbol::CloudSpawn, Instance.SpawnFromClouds, false },
                    { "Ground Collision",  InspectorSwitchSymbol::Collision,  Instance.GroundCollision, false },
                }};
                int32_t Clicked = -1;
                CursorY = InspectorPrimitives::ConstructWorldPresenceQuickControls(
                    Surface, PageLeftX, CursorY, InnerWidth, Quick, PageInput, Clicked);
                if (Clicked == 0)
                {
                    Entry.VisibilityEnabled = !Entry.VisibilityEnabled;
                    Instance.Enabled        = Entry.VisibilityEnabled;
                    OutMutated              = true;
                }
                else if (Clicked == 1) { Instance.FollowWind      = !Instance.FollowWind;      OutMutated = true; }
                else if (Clicked == 2) { Instance.SpawnFromClouds = !Instance.SpawnFromClouds; OutMutated = true; }
                else if (Clicked == 3) { Instance.GroundCollision = !Instance.GroundCollision; OutMutated = true; }

                // Card 3 & 4: Tags + Notes
                CursorY = InspectorPrimitives::ConstructInteractiveTagsCard(
                    Surface, PageLeftX, CursorY, InnerWidth,
                    Instance.Tags, PageInput, OutMutated);
                CursorY = InspectorPrimitives::ConstructInteractiveNotesCard(
                    Surface, PageLeftX, CursorY, InnerWidth,
                    Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return CursorY;
            }

            if (PageIdx == 1u)
            {
                // Card 1: Fall + density (h = 379)
                const Rectangle2D FallCard { PageLeftX, CursorY, InnerWidth, 379.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, FallCard, "Fall + density");

                float FY = FallCard.Y + 70.0f;
                FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6701u, "Intensity",     "mm/h", "%.0f", 0.0f, 100.0f, Instance.IntensityMmPerHour, ActiveDragId, PageInput, OutMutated);
                FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6702u, "Density",       "x",    "%.2g", 0.0f,   5.0f, Instance.DensityScale,       ActiveDragId, PageInput, OutMutated);
                FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6703u, "Particle Size", "x",    "%.2g", 0.2f,   4.0f, Instance.ParticleSizeScale,  ActiveDragId, PageInput, OutMutated);
                (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6704u, "Wind Drift",   "",     "%.2g", 0.0f,   1.0f, Instance.WindDrift,          ActiveDragId, PageInput, OutMutated);

                Instance.RateMultiplier = Instance.DensityScale;
                Instance.DropSizeMm     = Instance.ParticleSizeScale * 3.0f;
                Instance.WindSlantScale = Instance.WindDrift;
                CursorY = FallCard.Bottom() + InspectorMetrics::SectionGap;

                // Card 2: Particle scale (h = 359: 3.00 mm + 96x96 magnified reference glyph + paragraph)
                const Rectangle2D ScaleCard { PageLeftX, CursorY, InnerWidth, 359.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, ScaleCard, "Particle scale");

                char MmStr[16]{};
                std::snprintf(MmStr, sizeof(MmStr), "%.2f", Instance.ParticleSizeScale * 3.0f);
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, ScaleCard.Y + 65.0f, MmStr, "mm", nullptr, 36.0f);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { BodyX, ScaleCard.Y + 118.0f }, 11.2f,
                    InspectorMetrics::MutedInk, "Nominal diameter \xC2\xB7 type radius \xC3\x97 size scale");

                // 96x96 magnified physical-size weather reference icon
                const float MagScale = std::clamp(2.2f + Instance.ParticleSizeScale * 0.55f, 1.8f, 3.3f);
                ConstructWeatherTypeGlyph(
                    Surface,
                    { PageLeftX + InnerWidth * 0.5f, ScaleCard.Y + 212.0f },
                    std::min(4u, Instance.ModeIndex),
                    ColorRgba{ 166u, 174u, 182u, 185u },
                    MagScale);

                (void)InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, BodyX, ScaleCard.Y + 292.0f, BodyW, 11.4f, 16.0f,
                    InspectorMetrics::MutedInk, "Magnified physical-size reference, not a particle count preview.");
                return ScaleCard.Bottom() + InspectorMetrics::SectionGap;
            }

            // PageIdx == 2u: SIMULATION — Simulation + settling (h = 263)
            const Rectangle2D SimCard { PageLeftX, CursorY, InnerWidth, 263.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, SimCard, "Simulation + settling");

            float FY = SimCard.Y + 70.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6710u, "Accumulation", "", "%.2g", 0.0f, 1.0f, Instance.Accumulation, ActiveDragId, PageInput, OutMutated);

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, FY + 8.0f }, 11.6f, InspectorMetrics::MutedInk, "Particles");
            Surface.StrokeLine({ BodyX + BodyW - 11.0f, FY + 14.5f }, { BodyX + BodyW - 2.0f, FY + 14.5f }, InspectorMetrics::MutedInk, 1.3f);

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, FY + 44.0f }, 11.6f, InspectorMetrics::MutedInk, "Snow Depth");
            Surface.StrokeLine({ BodyX + BodyW - 11.0f, FY + 50.5f }, { BodyX + BodyW - 2.0f, FY + 50.5f }, InspectorMetrics::MutedInk, 1.3f);
            return SimCard.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
