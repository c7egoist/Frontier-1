/*============================================================================================================================================
                                                       HEATSHIMMERINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Heat Shimmer Inspector matching ?inspect=heat-shimmer (PostEffects.jsx Refraction profile + Settings)

#include "Engine/Editor/Inspectors/HeatShimmerInspector.h"
#include "Engine/Editor/Inspectors/PostEffectStudyFoundation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace Frontier
{

float HeatShimmerInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, HeatShimmerInstanceData& Instance,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 2u> Pages = {{ "Overview", "Settings" }};
    const float CursorY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, CursorY, InnerWidth, 2u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIndex, float PageLeftX, const PaneInputReading& PageInput) -> float
        {
            float Y = CursorY;
            const float PadX  = InspectorMetrics::SectionPadX;
            const float BodyX = PageLeftX + PadX;
            const float BodyW = std::max(100.0f, InnerWidth - PadX * 2.0f);
            const bool  Active = Entry.VisibilityEnabled && Instance.Enabled;

            Instance.Strength            = std::clamp(Instance.Strength, 0.0f, 1.0f);
            Instance.Scale               = std::clamp(Instance.Scale, 0.25f, 4.0f);
            Instance.Speed               = std::clamp(Instance.Speed, 0.0f, 4.0f);
            Instance.StartDistanceMeters = std::clamp(Instance.StartDistanceMeters, 0.0f, 400.0f);
            Instance.HeightFalloff       = std::clamp(Instance.HeightFalloff, 0.0f, 1.0f);

            if (PageIndex == 0u)
            {
                const std::string WholeStr = PostEffectStudy::FixedNumber(Instance.StartDistanceMeters, 0);
                char StartsVal[24]{}, PeakVal[24]{}, RiseVal[24]{};
                std::snprintf(StartsVal, sizeof(StartsVal), "%s m", WholeStr.c_str());
                std::snprintf(PeakVal, sizeof(PeakVal), "%.1f px", Instance.Strength * 7.0f);
                std::snprintf(RiseVal, sizeof(RiseVal), "%ld%%", std::lround((1.0f - Instance.HeightFalloff) * 100.0f));

                const std::array<PostEffectStudy::ReadoutTileSpec, 3u> Readouts = {{
                    { "STARTS AT",  StartsVal },
                    { "PEAK SHIFT", PeakVal   },
                    { "RISE",       RiseVal   },
                }};

                Y = PostEffectStudy::ConstructEffectStudyCard(
                    Surface, PageLeftX, Y, InnerWidth, Active,
                    "Refraction profile", WholeStr.c_str(), "m to first shimmer", Readouts,
                    "Side view from the lens \xC2\xB7 drag to move where the shimmer starts",
                    Instance.StartDistanceMeters, 0.0f, 400.0f, DraggingDiag, PageInput, OutMutated,
                    [&](const PostEffectStudy::SvgChartCanvas& C)
                    {
                        constexpr float Left = 36.0f, Right = 308.0f, Ground = 142.0f, Top = 22.0f;
                        const auto Px = [&](float Metres) noexcept { return Left + (Metres / 400.0f) * (Right - Left); };
                        const float Start    = Instance.StartDistanceMeters;
                        const float Strength = Instance.Strength;
                        const float Scale    = std::max(0.25f, Instance.Scale);
                        const float Falloff  = Instance.HeightFalloff;
                        const auto Ramp = [&](float Metres) noexcept { return Strength * std::clamp((Metres - Start) / 60.0f, 0.0f, 1.0f); };

                        C.TextLeft(Left, Top, "DISPLACEMENT");
                        for (float Level : { 0.0f, 0.5f, 1.0f })
                        {
                            const float LY = 70.0f - Level * 40.0f;
                            C.DashedHLine(Left, Right, LY, ColorRgba{ 255u, 255u, 255u, 16u }, 2.0f, 4.0f);
                            char Lbl[16]{};
                            std::snprintf(Lbl, sizeof(Lbl), "%.1f", Level * 7.0f);
                            C.TextRight(Left - 6.0f, LY + 3.0f, Lbl);
                        }

                        std::array<Point2D, 81u> Curve {};
                        for (std::size_t I = 0u; I < 81u; ++I)
                        {
                            const float Metres = static_cast<float>(I) * 5.0f;
                            Curve[I] = { Px(Metres), 70.0f - Ramp(Metres) * 40.0f };
                        }
                        C.Polyline(Curve, ColorRgba{ 255u, 138u, 76u, 255u }, 1.6f);

                        Surface.FillRectangle(C.Rect(Left, Ground, Right - Left, 8.0f), C.Col(ColorRgba{ 42u, 33u, 28u, 255u }), 0.0f);

                        std::vector<Point2D> WavePts;
                        WavePts.reserve(140u);
                        for (float Height : { 8.0f, 18.0f, 30.0f, 44.0f })
                        {
                            const float Decay = std::exp(-Height * Falloff * 0.06f);
                            WavePts.clear();
                            for (float XPos = Px(Start); XPos <= Right + 0.01f; XPos += 2.0f)
                            {
                                const float Metres = ((XPos - Left) / (Right - Left)) * 400.0f;
                                const float Wy = Ground - Height -
                                    std::sin((XPos / (22.0f / Scale)) * Constants::TauFloat + Height) * Ramp(Metres) * 6.0f * Decay;
                                WavePts.push_back({ XPos, Wy });
                            }
                            const uint8_t Alpha = static_cast<uint8_t>(std::clamp(std::lround((0.15f + 0.75f * Decay) * 255.0f), 0l, 255l));
                            C.Polyline(WavePts, ColorRgba{ 255u, 179u, 106u, Alpha }, 1.1f);
                        }

                        C.DashedVLine(Px(Start), Top + 4.0f, Ground, ColorRgba{ 255u, 179u, 106u, 255u }, 3.0f, 3.0f);
                        char StartNote[32]{};
                        std::snprintf(StartNote, sizeof(StartNote), "starts %s m", PostEffectStudy::FixedNumber(Start, 0).c_str());
                        C.TextLeft(std::clamp(Px(Start) + 4.0f, Left, Right - 70.0f), Ground - 52.0f, StartNote, ColorRgba{ 214u, 214u, 214u, 255u });

                        // Camera silhouette on left
                        const ColorRgba CamCol = C.Col(ColorRgba{ 154u, 154u, 154u, 255u });
                        Surface.FillRectangle(C.Rect(Left - 22.0f, Ground - 10.0f, 12.0f, 8.0f), CamCol, 1.0f);
                        const std::array<Point2D, 4u> Cone {{
                            C.P(Left - 10.0f, Ground - 8.0f),
                            C.P(Left - 4.0f,  Ground - 11.0f),
                            C.P(Left - 4.0f,  Ground - 1.0f),
                            C.P(Left - 10.0f, Ground - 4.0f),
                        }};
                        Surface.FillPolygon(Cone, CamCol);

                        const std::array<std::pair<const char*, float>, 5u> Ticks = {{
                            { "0 m",   Px(0.0f)   },
                            { "100 m", Px(100.0f) },
                            { "200 m", Px(200.0f) },
                            { "300 m", Px(300.0f) },
                            { "400 m", Px(400.0f) },
                        }};
                        C.Axis(Left, Right, Ground + 8.0f, Ticks);
                    });

                const std::array<InspectorQuickSwitchSpec, 2u> Quick = {{
                    { "Enabled",   InspectorSwitchSymbol::Eye,   Active,            false },
                    { "Show mask", InspectorSwitchSymbol::Image, Instance.ShowMask, false },
                }};
                int32_t Clicked = -1;
                Y = InspectorPrimitives::ConstructQuickSwitchSection(Surface, PageLeftX, Y, InnerWidth, Quick, PageInput, Clicked);
                if (Clicked == 0)
                {
                    const bool Next         = !Active;
                    Entry.VisibilityEnabled = Next;
                    Instance.Enabled        = Next;
                    OutMutated              = true;
                }
                else if (Clicked == 1)
                {
                    Instance.ShowMask = !Instance.ShowMask;
                    OutMutated        = true;
                }

                Y = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, Y, InnerWidth, Instance.Tags, PageInput, OutMutated);
                Y = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, Y, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return Y;
            }

            // ── TAB 2: SETTINGS ──────────────────────────────────────────────────────────
            const Rectangle2D DistCard { PageLeftX, Y, InnerWidth, 307.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, DistCard, "Distortion");
            float DY = DistCard.Y + 68.0f;
            DY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, DY, BodyW, 8301u, "Strength", "", "%.2g", 0.0f, 1.0f, Instance.Strength, ActiveDragId, PageInput, OutMutated);
            DY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, DY, BodyW, 8302u, "Scale", "x", "%.2g", 0.25f, 4.0f, Instance.Scale, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, DY, BodyW, 8303u, "Speed", "x", "%.2g", 0.0f, 4.0f, Instance.Speed, ActiveDragId, PageInput, OutMutated);
            Y = DistCard.Bottom() + InspectorMetrics::SectionGap;

            const Rectangle2D RangeCard { PageLeftX, Y, InnerWidth, 235.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, RangeCard, "Range");
            float RY = RangeCard.Y + 68.0f;
            RY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, RY, BodyW, 8304u, "Start distance", "m", "%.0f", 0.0f, 400.0f, Instance.StartDistanceMeters, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, RY, BodyW, 8305u, "Height falloff", "", "%.2g", 0.0f, 1.0f, Instance.HeightFalloff, ActiveDragId, PageInput, OutMutated);
            return RangeCard.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
