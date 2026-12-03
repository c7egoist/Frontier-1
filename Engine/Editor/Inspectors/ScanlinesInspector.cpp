/*============================================================================================================================================
                                                       SCANLINESINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Scanlines Inspector matching ?inspect=scanlines (PostEffects.jsx Tube profile + Settings)

#include "Engine/Editor/Inspectors/ScanlinesInspector.h"
#include "Engine/Editor/Inspectors/PostEffectStudyFoundation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier
{

namespace
{

[[nodiscard]] Point2D EvalQuadBezier(Point2D P0, Point2D P1, Point2D P2, float T) noexcept
{
    const float U = 1.0f - T;
    return {
        U * U * P0.X + 2.0f * U * T * P1.X + T * T * P2.X,
        U * U * P0.Y + 2.0f * U * T * P1.Y + T * T * P2.Y,
    };
}

} // namespace

float ScanlinesInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, ScanlinesInstanceData& Instance,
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

            Instance.LineCount = std::clamp(Instance.LineCount, 32.0f, 144.0f);
            Instance.Intensity = std::clamp(Instance.Intensity, 0.0f, 1.0f);
            Instance.Curvature = std::clamp(Instance.Curvature, 0.0f, 0.4f);
            Instance.Flicker   = std::clamp(Instance.Flicker, 0.0f, 1.0f);

            if (PageIndex == 0u)
            {
                const int Count = static_cast<int>(std::lround(Instance.LineCount));
                char WholeBuf[16]{}, DarkVal[24]{}, FlkVal[24]{};
                std::snprintf(WholeBuf, sizeof(WholeBuf), "%d", Count);
                std::snprintf(DarkVal, sizeof(DarkVal), "%ld%%", std::lround(Instance.Intensity * 100.0f));
                std::snprintf(FlkVal, sizeof(FlkVal), "%ld%%", std::lround(Instance.Flicker * 100.0f));

                const std::array<PostEffectStudy::ReadoutTileSpec, 3u> Readouts = {{
                    { "LINES",     WholeBuf },
                    { "DARKENING", DarkVal  },
                    { "FLICKER",   FlkVal   },
                }};

                Y = PostEffectStudy::ConstructEffectStudyCard(
                    Surface, PageLeftX, Y, InnerWidth, Active,
                    "Tube profile", WholeBuf, "lines", Readouts,
                    "Screen shape and a magnified slice of the lines \xC2\xB7 drag to change the line count",
                    Instance.LineCount, 32.0f, 144.0f, DraggingDiag, PageInput, OutMutated,
                    [&](const PostEffectStudy::SvgChartCanvas& C)
                    {
                        constexpr float Sx = 16.0f, Sy = 18.0f, Sw = 170.0f, Sh = 128.0f;
                        const float Bulge = Instance.Curvature * 40.0f;
                        const float Intensity = Instance.Intensity;

                        // Curved CRT tube outline (4 quadratic Bezier edges, convex)
                        constexpr std::size_t EdgeSteps = 12u;
                        std::array<Point2D, EdgeSteps * 4u> TubeScreen {};
                        std::array<Point2D, EdgeSteps * 4u + 1u> TubeSvg {};
                        const std::array<std::array<Point2D, 3u>, 4u> Edges = {{
                            {{ { Sx, Sy },           { Sx + Sw * 0.5f, Sy - Bulge },      { Sx + Sw, Sy }      }},
                            {{ { Sx + Sw, Sy },      { Sx + Sw + Bulge, Sy + Sh * 0.5f }, { Sx + Sw, Sy + Sh } }},
                            {{ { Sx + Sw, Sy + Sh }, { Sx + Sw * 0.5f, Sy + Sh + Bulge }, { Sx, Sy + Sh }      }},
                            {{ { Sx, Sy + Sh },      { Sx - Bulge, Sy + Sh * 0.5f },      { Sx, Sy }           }},
                        }};
                        for (std::size_t E = 0u; E < 4u; ++E)
                        {
                            for (std::size_t S = 0u; S < EdgeSteps; ++S)
                            {
                                const float T = static_cast<float>(S) / static_cast<float>(EdgeSteps);
                                const Point2D Pt = EvalQuadBezier(Edges[E][0], Edges[E][1], Edges[E][2], T);
                                TubeSvg[E * EdgeSteps + S]    = Pt;
                                TubeScreen[E * EdgeSteps + S] = C.P(Pt.X, Pt.Y);
                            }
                        }
                        TubeSvg.back() = TubeSvg.front();
                        Surface.FillPolygon(TubeScreen, C.Col(ColorRgba{ 29u, 42u, 36u, 255u }));

                        // Radial phosphor glow (#6fe0a8 at 50%, 45%, r=65%)
                        const Point2D GlowCtr = C.P(Sx + Sw * 0.50f, Sy + Sh * 0.45f);
                        const float   MaxGlowR = C.W(Sw * 0.52f);
                        for (int Ring = 14; Ring >= 1; --Ring)
                        {
                            const float T = static_cast<float>(Ring) / 14.0f;
                            const uint8_t A = static_cast<uint8_t>(std::clamp(std::lround((1.0f - T) * 10.5f), 0l, 255l));
                            Surface.FillCircle(GlowCtr, MaxGlowR * T, C.Col(ColorRgba{ 111u, 224u, 168u, A }));
                        }

                        // Curved horizontal scanlines bounded accurately to left/right Bezier edges
                        const uint8_t LineAlpha = static_cast<uint8_t>(std::clamp(std::lround(Intensity * 255.0f), 0l, 255l));
                        const float   LineThick = std::max(0.45f, C.H((Sh / static_cast<float>(std::max(1, Count))) * 0.5f));
                        std::array<Point2D, 13u> LineSeg {};
                        for (int Li = 0; Li < Count; ++Li)
                        {
                            const float T    = (static_cast<float>(Li) + 0.5f) / static_cast<float>(Count);
                            const float LY   = Sy + T * Sh;
                            // Exact quadratic Bezier X span at parameter T along left/right curved borders (2*T*(1-T)*Bulge = 0.5*Bulge*(1 - (2T-1)^2))
                            const float Edge = 0.5f * Bulge * (1.0f - (2.0f * T - 1.0f) * (2.0f * T - 1.0f));
                            const Point2D P0 { Sx - Edge, LY };
                            const Point2D P1 { Sx + Sw * 0.5f, LY + (T - 0.5f) * Bulge * 0.6f };
                            const Point2D P2 { Sx + Sw + Edge, LY };
                            for (std::size_t S = 0u; S < LineSeg.size(); ++S)
                            {
                                LineSeg[S] = EvalQuadBezier(P0, P1, P2, static_cast<float>(S) / static_cast<float>(LineSeg.size() - 1u));
                            }
                            C.Polyline(LineSeg, ColorRgba{ 0u, 0u, 0u, LineAlpha }, LineThick);
                        }

                        C.Polyline(TubeSvg, ColorRgba{ 90u, 90u, 90u, 255u }, 1.1f);

                        // Dashed zoom callout box + connector line
                        const float CallX = Sx + Sw * 0.62f, CallY = Sy + Sh * 0.30f;
                        C.DashedHLine(CallX, CallX + 22.0f, CallY,         ColorRgba{ 242u, 242u, 242u, 255u }, 2.0f, 2.0f);
                        C.DashedHLine(CallX, CallX + 22.0f, CallY + 26.0f, ColorRgba{ 242u, 242u, 242u, 255u }, 2.0f, 2.0f);
                        C.DashedVLine(CallX,         CallY, CallY + 26.0f, ColorRgba{ 242u, 242u, 242u, 255u }, 2.0f, 2.0f);
                        C.DashedVLine(CallX + 22.0f, CallY, CallY + 26.0f, ColorRgba{ 242u, 242u, 242u, 255u }, 2.0f, 2.0f);

                        constexpr float Zx = 206.0f, Zy = 22.0f, Zw = 100.0f, Zh = 120.0f;
                        Surface.StrokeLine(C.P(CallX + 22.0f, CallY), C.P(Zx, Zy), C.Col(ColorRgba{ 255u, 255u, 255u, 48u }), 1.0f);

                        // Magnified 4-line brightness profile box + optional RGB phosphor triad bars
                        const Rectangle2D ZoomRect = C.Rect(Zx, Zy, Zw, Zh);
                        Surface.FillRectangle(ZoomRect, C.Col(ColorRgba{ 18u, 18u, 18u, 255u }), 7.0f);
                        if (Instance.PhosphorMask)
                        {
                            static constexpr std::array<ColorRgba, 3u> kPhosphor = {{
                                { 255u,  77u,  77u, 31u },
                                {  77u, 255u, 136u, 31u },
                                {  77u, 140u, 255u, 31u },
                            }};
                            for (int Pi = 0; Pi < 12; ++Pi)
                            {
                                Surface.FillRectangle(
                                    C.Rect(Zx + 6.0f + static_cast<float>(Pi) * 7.4f, Zy + 4.0f, 6.0f, Zh - 8.0f),
                                    C.Col(kPhosphor[static_cast<std::size_t>(Pi % 3)]), 1.5f);
                            }
                        }

                        std::array<Point2D, 61u> Profile {};
                        for (std::size_t I = 0u; I < 61u; ++I)
                        {
                            const float T = static_cast<float>(I) / 60.0f;
                            const float B = 1.0f - Intensity * (0.5f - 0.5f * std::cos(T * Constants::TauFloat * 4.0f));
                            Profile[I] = { Zx + 10.0f + B * (Zw - 20.0f), Zy + T * Zh };
                        }
                        C.Polyline(Profile, ColorRgba{ 111u, 224u, 168u, 255u }, 1.6f);
                        Surface.StrokeRectangle(ZoomRect, C.Col(ColorRgba{ 255u, 255u, 255u, 20u }), 7.0f, 1.0f);

                        C.TextCenter(Zx + Zw * 0.5f, Zy + Zh + 13.0f, "brightness across 4 lines");
                        char TubeFoot[48]{};
                        std::snprintf(TubeFoot, sizeof(TubeFoot), "%d lines \xC2\xB7 curvature %s",
                            Count, PostEffectStudy::FixedNumber(Instance.Curvature, 2).c_str());
                        C.TextCenter(Sx + Sw * 0.5f, Sy + Sh + 22.0f, TubeFoot);
                    });

                const std::array<InspectorQuickSwitchSpec, 2u> Quick = {{
                    { "Enabled",       InspectorSwitchSymbol::Eye,        Active,                false },
                    { "Phosphor mask", InspectorSwitchSymbol::SignalBars, Instance.PhosphorMask, false },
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
                    Instance.PhosphorMask = !Instance.PhosphorMask;
                    OutMutated            = true;
                }

                Y = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, Y, InnerWidth, Instance.Tags, PageInput, OutMutated);
                Y = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, Y, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return Y;
            }

            // ── TAB 2: SETTINGS ──────────────────────────────────────────────────────────
            const Rectangle2D LinesCard { PageLeftX, Y, InnerWidth, 235.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, LinesCard, "Lines");
            float LY = LinesCard.Y + 68.0f;
            LY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, LY, BodyW, 8801u, "Line count", "lines", "%.0f", 32.0f, 144.0f, Instance.LineCount, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, LY, BodyW, 8802u, "Intensity", "", "%.2g", 0.0f, 1.0f, Instance.Intensity, ActiveDragId, PageInput, OutMutated);
            Y = LinesCard.Bottom() + InspectorMetrics::SectionGap;

            const Rectangle2D TubeCard { PageLeftX, Y, InnerWidth, 235.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, TubeCard, "Tube");
            float TY = TubeCard.Y + 68.0f;
            TY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, TY, BodyW, 8803u, "Curvature", "", "%.2g", 0.0f, 0.4f, Instance.Curvature, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, TY, BodyW, 8804u, "Flicker", "", "%.2g", 0.0f, 1.0f, Instance.Flicker, ActiveDragId, PageInput, OutMutated);
            return TubeCard.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
