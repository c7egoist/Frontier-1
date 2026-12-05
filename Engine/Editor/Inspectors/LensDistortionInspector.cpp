/*============================================================================================================================================
                                                     LENSDISTORTIONINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Lens Distortion Inspector matching ?inspect=lens-distortion (PostEffects.jsx Grid warp + Settings)

#include "Engine/Editor/Inspectors/LensDistortionInspector.h"
#include "Engine/Editor/Inspectors/PostEffectStudyFoundation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier
{

namespace
{

[[nodiscard]] Point2D EvaluateLensBend(float K, float Scale, float Cx, float Cy, float U, float V) noexcept
{
    const float SafeScale = std::max(0.1f, Scale);
    const float Dx = U - Cx;
    const float Dy = (V - Cy) * 0.5625f;
    const float R2 = Dx * Dx + Dy * Dy;
    const float F  = (1.0f + K * R2 * 0.6f) / SafeScale;
    return { Cx + Dx * F, Cy + (Dy * F) / 0.5625f };
}

void DrawCornerArrow(PixelSpace& Surface, Point2D From, Point2D To, ColorRgba Color) noexcept
{
    Surface.StrokeLine(From, To, Color, 1.15f);
    const float Dx = To.X - From.X, Dy = To.Y - From.Y;
    const float Len = std::hypot(Dx, Dy);
    if (Len < 1.5f) return;
    const float Ux = Dx / Len, Uy = Dy / Len;
    const float Nx = -Uy, Ny = Ux;
    const std::array<Point2D, 3u> Head {{
        To,
        { To.X - Ux * 4.5f + Nx * 2.2f, To.Y - Uy * 4.5f + Ny * 2.2f },
        { To.X - Ux * 4.5f - Nx * 2.2f, To.Y - Uy * 4.5f - Ny * 2.2f },
    }};
    Surface.FillPolygon(Head, Color);
}

} // namespace

float LensDistortionInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, LensDistortionInstanceData& Instance,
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

            Instance.Distortion = std::clamp(Instance.Distortion, -1.0f, 1.0f);
            Instance.Scale      = std::clamp(Instance.Scale, 0.5f, 1.5f);
            Instance.CentreX    = std::clamp(Instance.CentreX, -0.5f, 0.5f);
            Instance.CentreY    = std::clamp(Instance.CentreY, -0.5f, 0.5f);

            if (PageIndex == 0u)
            {
                const float K = Instance.Distortion;
                const std::string WholeStr = PostEffectStudy::FixedNumber(std::fabs(K), 2);
                const char* UnitText = (std::fabs(K) < 0.005f) ? "no distortion" : (K < 0.0f ? "barrel" : "pincushion");
                const char* TypeVal  = (std::fabs(K) < 0.005f) ? "None"          : (K < 0.0f ? "Barrel" : "Pincushion");
                const Point2D Corner = EvaluateLensBend(K, Instance.Scale, 0.0f, 0.0f, 1.0f, 1.0f);
                const long CornerPct = std::lround((Corner.X - 1.0f) * 100.0f);

                char CornerBuf[24]{}, ScaleBuf[24]{};
                if (CornerPct < 0l)
                {
                    std::snprintf(CornerBuf, sizeof(CornerBuf), "\xE2\x88\x92" "%ld%%", -CornerPct);
                }
                else
                {
                    std::snprintf(CornerBuf, sizeof(CornerBuf), "%ld%%", CornerPct);
                }
                std::snprintf(ScaleBuf, sizeof(ScaleBuf), "%s\xC3\x97", PostEffectStudy::FixedNumber(Instance.Scale, 2).c_str());

                const std::array<PostEffectStudy::ReadoutTileSpec, 3u> Readouts = {{
                    { "TYPE",         TypeVal   },
                    { "CORNER SHIFT", CornerBuf },
                    { "SCALE",        ScaleBuf  },
                }};

                Y = PostEffectStudy::ConstructEffectStudyCard(
                    Surface, PageLeftX, Y, InnerWidth, Active,
                    "Grid warp", WholeStr.c_str(), UnitText, Readouts,
                    "Dashed: straight grid \xC2\xB7 solid: where it lands \xC2\xB7 drag left for barrel, right for pincushion",
                    Instance.Distortion, -1.0f, 1.0f, DraggingDiag, PageInput, OutMutated,
                    [&](const PostEffectStudy::SvgChartCanvas& C)
                    {
                        constexpr float Fx = 40.0f, Fy = 14.0f, Fw = 240.0f, Fh = 135.0f;
                        const float Cx = Instance.CentreX * 2.0f;
                        const float Cy = Instance.CentreY * 2.0f;
                        const auto At = [&](Point2D UV) noexcept -> Point2D
                        {
                            return { Fx + ((UV.X + 1.0f) * 0.5f) * Fw, Fy + ((UV.Y + 1.0f) * 0.5f) * Fh };
                        };

                        const Rectangle2D FrameRect = C.Rect(Fx, Fy, Fw, Fh);
                        Surface.FillRectangle(FrameRect, C.Col(ColorRgba{ 18u, 18u, 18u, 255u }), 7.0f);
                        Surface.PushClip(FrameRect, true);

                        // Straight reference grid (dashed)
                        for (int I = 0; I <= 8; ++I)
                        {
                            const float U = -1.0f + static_cast<float>(I) / 4.0f;
                            const Point2D A = At({ U, -1.0f }), B = At({ U, +1.0f });
                            C.DashedVLine(A.X, A.Y, B.Y, ColorRgba{ 255u, 255u, 255u, 22u }, 2.0f, 3.0f);
                        }
                        for (int I = 0; I <= 6; ++I)
                        {
                            const float V = -1.0f + static_cast<float>(I) / 3.0f;
                            const Point2D A = At({ -1.0f, V }), B = At({ +1.0f, V });
                            C.DashedHLine(A.X, B.X, A.Y, ColorRgba{ 255u, 255u, 255u, 22u }, 2.0f, 3.0f);
                        }

                        // Warped cyan grid lines
                        std::array<Point2D, 25u> VertPts {};
                        for (int I = 0; I <= 8; ++I)
                        {
                            const float U = -1.0f + static_cast<float>(I) / 4.0f;
                            for (std::size_t S = 0u; S < 25u; ++S)
                            {
                                const float V = -1.0f + static_cast<float>(S) / 12.0f;
                                VertPts[S] = At(EvaluateLensBend(K, Instance.Scale, Cx, Cy, U, V));
                            }
                            C.Polyline(VertPts, ColorRgba{ 95u, 200u, 255u, 217u }, 1.1f);
                        }
                        std::array<Point2D, 33u> HorzPts {};
                        for (int I = 0; I <= 6; ++I)
                        {
                            const float V = -1.0f + static_cast<float>(I) / 3.0f;
                            for (std::size_t S = 0u; S < 33u; ++S)
                            {
                                const float U = -1.0f + static_cast<float>(S) / 16.0f;
                                HorzPts[S] = At(EvaluateLensBend(K, Instance.Scale, Cx, Cy, U, V));
                            }
                            C.Polyline(HorzPts, ColorRgba{ 95u, 200u, 255u, 217u }, 1.1f);
                        }

                        Surface.PopClip();
                        Surface.StrokeRectangle(FrameRect, C.Col(ColorRgba{ 255u, 255u, 255u, 20u }), 7.0f, 1.0f);

                        // 4 corner displacement arrows + amber distortion centre dot
                        constexpr std::array<Point2D, 4u> Corners = {{
                            { -1.0f, -1.0f },
                            { +1.0f, -1.0f },
                            { +1.0f, +1.0f },
                            { -1.0f, +1.0f },
                        }};
                        const ColorRgba ArrowCol = C.Col(ColorRgba{ 242u, 242u, 242u, 255u });
                        for (const Point2D& Crn : Corners)
                        {
                            const Point2D P0 = At(Crn);
                            const Point2D P1 = At(EvaluateLensBend(K, Instance.Scale, Cx, Cy, Crn.X, Crn.Y));
                            DrawCornerArrow(Surface, C.P(P0.X, P0.Y), C.P(P1.X, P1.Y), ArrowCol);
                        }

                        const Point2D CtrSvg = At({ Cx, Cy });
                        Surface.FillCircle(C.P(CtrSvg.X, CtrSvg.Y), C.W(3.0f), C.Col(ColorRgba{ 255u, 201u, 61u, 255u }));
                        C.TextCenter(160.0f, 164.0f, "arrows: where each corner moves \xC2\xB7 amber: distortion centre");
                    });

                const std::array<InspectorQuickSwitchSpec, 1u> Quick = {{
                    { "Enabled", InspectorSwitchSymbol::Eye, Active, false },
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

                Y = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, Y, InnerWidth, Instance.Tags, PageInput, OutMutated);
                Y = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, Y, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return Y;
            }

            // ── TAB 2: SETTINGS ──────────────────────────────────────────────────────────
            const Rectangle2D LensCard { PageLeftX, Y, InnerWidth, 235.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, LensCard, "Lens");
            float LY = LensCard.Y + 68.0f;
            LY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, LY, BodyW, 8701u, "Distortion", "", "%.2g", -1.0f, 1.0f, Instance.Distortion, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, LY, BodyW, 8702u, "Scale", "x", "%.2g", 0.5f, 1.5f, Instance.Scale, ActiveDragId, PageInput, OutMutated);
            Y = LensCard.Bottom() + InspectorMetrics::SectionGap;

            const Rectangle2D CtrCard { PageLeftX, Y, InnerWidth, 235.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, CtrCard, "Centre");
            float CY = CtrCard.Y + 68.0f;
            CY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, CY, BodyW, 8703u, "Centre X", "", "%.2g", -0.5f, 0.5f, Instance.CentreX, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, CY, BodyW, 8704u, "Centre Y", "", "%.2g", -0.5f, 0.5f, Instance.CentreY, ActiveDragId, PageInput, OutMutated);
            return CtrCard.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
