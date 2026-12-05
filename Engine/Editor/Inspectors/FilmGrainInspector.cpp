/*============================================================================================================================================
                                                        FILMGRAININSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Film Grain Inspector matching ?inspect=film-grain (PostEffects.jsx Grain response + Settings)

#include "Engine/Editor/Inspectors/FilmGrainInspector.h"
#include "Engine/Editor/Inspectors/PostEffectStudyFoundation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier
{

namespace
{

[[nodiscard]] float EvaluateGrainWeight(float Response, float Luma) noexcept
{
    return 1.0f - Response + Response * 4.0f * Luma * (1.0f - Luma) * 1.15f;
}

} // namespace

float FilmGrainInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, FilmGrainInstanceData& Instance,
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

            Instance.Amount            = std::clamp(Instance.Amount, 0.0f, 1.0f);
            Instance.SizePx            = std::clamp(Instance.SizePx, 1.0f, 4.0f);
            Instance.LuminanceResponse = std::clamp(Instance.LuminanceResponse, 0.0f, 1.0f);

            if (PageIndex == 0u)
            {
                const float Resp = Instance.LuminanceResponse;
                const float ShadowRatio = EvaluateGrainWeight(Resp, 0.08f) / std::max(1.0e-4f, EvaluateGrainWeight(Resp, 0.50f));
                char WholeBuf[16]{}, AmtVal[24]{}, SizeVal[24]{}, ShdVal[24]{};
                std::snprintf(WholeBuf, sizeof(WholeBuf), "%ld", std::lround(Instance.Amount * 100.0f));
                std::snprintf(AmtVal, sizeof(AmtVal), "%ld%%", std::lround(Instance.Amount * 100.0f));
                std::snprintf(SizeVal, sizeof(SizeVal), "%s px", PostEffectStudy::FixedNumber(Instance.SizePx, 1).c_str());
                std::snprintf(ShdVal, sizeof(ShdVal), "%ld%%", std::lround(ShadowRatio * 100.0f));

                const std::array<PostEffectStudy::ReadoutTileSpec, 3u> Readouts = {{
                    { "AMOUNT",          AmtVal  },
                    { "GRAIN SIZE",      SizeVal },
                    { "SHADOWS VS MIDS", ShdVal  },
                }};

                Y = PostEffectStudy::ConstructEffectStudyCard(
                    Surface, PageLeftX, Y, InnerWidth, Active,
                    "Grain response", WholeBuf, "% grain", Readouts,
                    "Grain strength across the brightness range \xC2\xB7 drag to change the amount",
                    Instance.Amount, 0.0f, 1.0f, DraggingDiag, PageInput, OutMutated,
                    [&](const PostEffectStudy::SvgChartCanvas& C)
                    {
                        constexpr float Left = 30.0f, Right = 306.0f, Top = 22.0f, Bottom = 92.0f;
                        const float Amount = Instance.Amount;
                        const float Size   = Instance.SizePx;
                        const auto Px = [&](float L) noexcept { return Left + L * (Right - Left); };
                        const auto Py = [&](float W) noexcept { return Bottom - (W / 1.2f) * (Bottom - Top); };

                        C.TextLeft(Left, 14.0f, "GRAIN STRENGTH");
                        for (float Level : { 0.0f, 0.4f, 0.8f, 1.2f })
                        {
                            C.DashedHLine(Left, Right, Py(Level), ColorRgba{ 255u, 255u, 255u, 16u }, 2.0f, 4.0f);
                        }

                        // Area under curve (convex trapezoidal quads -> zero concave polygon artifacts)
                        std::array<Point2D, 51u> Curve {};
                        const ColorRgba FillGold = C.Col(ColorRgba{ 230u, 207u, 114u, 34u });
                        for (std::size_t I = 0u; I < 51u; ++I)
                        {
                            const float L = static_cast<float>(I) / 50.0f;
                            const float W = EvaluateGrainWeight(Resp, L) * Amount * 1.6f;
                            Curve[I] = { Px(L), std::clamp(Py(W), Top - 8.0f, Bottom) };
                            if (I > 0u)
                            {
                                const std::array<Point2D, 4u> Quad {{
                                    C.P(Curve[I - 1u].X, Curve[I - 1u].Y),
                                    C.P(Curve[I].X,      Curve[I].Y),
                                    C.P(Curve[I].X,      Bottom),
                                    C.P(Curve[I - 1u].X, Bottom),
                                }};
                                Surface.FillPolygon(Quad, FillGold);
                            }
                        }
                        C.Polyline(Curve, ColorRgba{ 230u, 207u, 114u, 255u }, 1.6f);

                        // Luminance ramp strip (#050505 -> #f0f0f0) + 900 deterministic grain dots
                        constexpr float Strip = 104.0f, StripH = 40.0f;
                        const Rectangle2D StripRect = C.Rect(Left, Strip, Right - Left, StripH);
                        Surface.PushClip(StripRect, true);
                        constexpr int RampSteps = 96;
                        const float StepSvgW = (Right - Left) / static_cast<float>(RampSteps);
                        for (int Ri = 0; Ri < RampSteps; ++Ri)
                        {
                            const float T = static_cast<float>(Ri) / static_cast<float>(RampSteps - 1);
                            const uint8_t V = static_cast<uint8_t>(std::clamp(std::lround(5.0f + T * 235.0f), 0l, 255l));
                            Surface.FillRectangle(
                                C.Rect(Left + static_cast<float>(Ri) * StepSvgW, Strip, StepSvgW + 0.5f, StripH),
                                C.Col(ColorRgba{ V, V, V, 255u }), 0.0f);
                        }

                        static constexpr std::array<ColorRgba, 3u> kDyeTints = {{
                            { 255u, 154u, 154u, 255u },
                            { 154u, 255u, 154u, 255u },
                            { 154u, 184u, 255u, 255u },
                        }};
                        const float DotR = std::max(0.55f, C.W(0.35f + Size * 0.35f));
                        for (int32_t Idx = 0; Idx < 900; ++Idx)
                        {
                            const float L = PostEffectStudy::Random01(Idx, 1);
                            const float V = PostEffectStudy::Random01(Idx, 2);
                            const float S = EvaluateGrainWeight(Resp, L) * Amount;
                            if (PostEffectStudy::Random01(Idx, 3) > S * 1.4f) continue;

                            ColorRgba Base = Instance.Coloured
                                ? kDyeTints[static_cast<std::size_t>(Idx % 3)]
                                : (L > 0.5f ? ColorRgba{ 0u, 0u, 0u, 255u } : ColorRgba{ 255u, 255u, 255u, 255u });
                            Base.Alpha = static_cast<uint8_t>(std::clamp(std::lround((0.25f + 0.50f * PostEffectStudy::Random01(Idx, 4)) * 255.0f), 0l, 255l));
                            Surface.FillCircle(C.P(Px(L), Strip + 2.0f + V * (StripH - 4.0f)), DotR, C.Col(Base));
                        }
                        Surface.PopClip();
                        Surface.StrokeRectangle(StripRect, C.Col(ColorRgba{ 255u, 255u, 255u, 16u }), 5.0f, 1.0f);

                        const std::array<std::pair<const char*, float>, 3u> Ticks = {{
                            { "shadows",    Px(0.08f) },
                            { "mid-tones",  Px(0.50f) },
                            { "highlights", Px(0.92f) },
                        }};
                        C.Axis(Left, Right, Strip + StripH + 4.0f, Ticks);
                    });

                const std::array<InspectorQuickSwitchSpec, 3u> Quick = {{
                    { "Enabled",  InspectorSwitchSymbol::Eye,          Active,            false },
                    { "Coloured", InspectorSwitchSymbol::RainbowArc,   Instance.Coloured, false },
                    { "Animated", InspectorSwitchSymbol::PlayTriangle, Instance.Animated, false },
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
                else if (Clicked == 1) { Instance.Coloured = !Instance.Coloured; OutMutated = true; }
                else if (Clicked == 2) { Instance.Animated = !Instance.Animated; OutMutated = true; }

                Y = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, Y, InnerWidth, Instance.Tags, PageInput, OutMutated);
                Y = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, Y, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return Y;
            }

            // ── TAB 2: SETTINGS ──────────────────────────────────────────────────────────
            const Rectangle2D GrainCard { PageLeftX, Y, InnerWidth, 307.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, GrainCard, "Grain");
            float GY = GrainCard.Y + 68.0f;
            GY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, GY, BodyW, 8601u, "Amount", "", "%.2g", 0.0f, 1.0f, Instance.Amount, ActiveDragId, PageInput, OutMutated);
            GY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, GY, BodyW, 8602u, "Size", "px", "%.2g", 1.0f, 4.0f, Instance.SizePx, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, GY, BodyW, 8603u, "Luminance response", "", "%.2g", 0.0f, 1.0f, Instance.LuminanceResponse, ActiveDragId, PageInput, OutMutated);
            return GrainCard.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
