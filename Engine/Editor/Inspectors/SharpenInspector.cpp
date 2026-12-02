/*============================================================================================================================================
                                                        SHARPENINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Sharpen Inspector matching ?inspect=sharpen (PostEffects.jsx Edge profile + Settings)

#include "Engine/Editor/Inspectors/SharpenInspector.h"
#include "Engine/Editor/Inspectors/PostEffectStudyFoundation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier
{

namespace
{

struct SharpenSample
{
    float X        = 0.0f;
    float Original = 0.0f;
    float Sharp    = 0.0f;
};

[[nodiscard]] std::array<SharpenSample, 121u> ComputeSharpenProfile(float Amount, float Radius, float Threshold) noexcept
{
    const float SafeRadius = std::max(0.25f, Radius);
    const auto Edge = [](float X) noexcept -> float
    {
        return 0.2f + 0.6f / (1.0f + std::exp(-X * 2.6f));
    };
    const auto Blur = [&](float X) noexcept -> float
    {
        float Sum = 0.0f, Weight = 0.0f;
        for (float Off = -3.0f * SafeRadius; Off <= 3.0f * SafeRadius + 1.0e-4f; Off += 0.25f)
        {
            const float W = std::exp(-(Off * Off) / (2.0f * SafeRadius * SafeRadius));
            Sum    += Edge(X + Off) * W;
            Weight += W;
        }
        return Sum / std::max(1.0e-6f, Weight);
    };

    std::array<SharpenSample, 121u> Out {};
    for (std::size_t I = 0u; I < 121u; ++I)
    {
        const float X        = -6.0f + static_cast<float>(I) * 0.1f;
        const float Original = Edge(X);
        const float Detail   = Original - Blur(X);
        const float Sign     = (Detail > 0.0f) ? 1.0f : ((Detail < 0.0f) ? -1.0f : 0.0f);
        const float Kept     = Sign * std::max(0.0f, std::fabs(Detail) - Threshold);
        Out[I]               = { X, Original, Original + Amount * Kept };
    }
    return Out;
}

} // namespace

float SharpenInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, SharpenInstanceData& Instance,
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

            Instance.Amount    = std::clamp(Instance.Amount, 0.0f, 3.0f);
            Instance.RadiusPx  = std::clamp(std::round(Instance.RadiusPx), 1.0f, 3.0f);
            Instance.Threshold = std::clamp(Instance.Threshold, 0.0f, 0.2f);

            const auto Profile = ComputeSharpenProfile(Instance.Amount, Instance.RadiusPx, Instance.Threshold);

            if (PageIndex == 0u)
            {
                float PeakOvershoot = 0.0f;
                for (const auto& S : Profile)
                {
                    PeakOvershoot = std::max(PeakOvershoot, S.Sharp - S.Original);
                }
                const std::string WholeStr = PostEffectStudy::FixedNumber(Instance.Amount, 2);
                char AmtVal[24]{}, OverVal[24]{}, ThrVal[24]{};
                std::snprintf(AmtVal, sizeof(AmtVal), "%s\xC3\x97", WholeStr.c_str());
                std::snprintf(OverVal, sizeof(OverVal), "+%ld / 255", std::lround(PeakOvershoot * 255.0f));
                std::snprintf(ThrVal, sizeof(ThrVal), "%ld / 255", std::lround(Instance.Threshold * 255.0f));

                const std::array<PostEffectStudy::ReadoutTileSpec, 3u> Readouts = {{
                    { "AMOUNT",    AmtVal  },
                    { "OVERSHOOT", OverVal },
                    { "THRESHOLD", ThrVal  },
                }};

                Y = PostEffectStudy::ConstructEffectStudyCard(
                    Surface, PageLeftX, Y, InnerWidth, Active,
                    "Edge profile", WholeStr.c_str(), "\xC3\x97 edge contrast", Readouts,
                    "Brightness across one soft edge, before and after \xC2\xB7 drag to change the amount",
                    Instance.Amount, 0.0f, 3.0f, DraggingDiag, PageInput, OutMutated,
                    [&](const PostEffectStudy::SvgChartCanvas& C)
                    {
                        constexpr float Left = 30.0f, Right = 306.0f, Top = 20.0f, Bottom = 116.0f;
                        const auto Px = [&](float X) noexcept { return Left + ((X + 6.0f) / 12.0f) * (Right - Left); };
                        const auto Py = [&](float L) noexcept { return Bottom - L * (Bottom - Top); };

                        C.TextLeft(Left, 14.0f, "BRIGHTNESS");
                        for (float Level : { 0.0f, 0.5f, 1.0f })
                        {
                            C.DashedHLine(Left, Right, Py(Level), ColorRgba{ 255u, 255u, 255u, 16u }, 2.0f, 4.0f);
                        }

                        std::array<Point2D, 121u> BeforePts {}, AfterPts {};
                        const ColorRgba DeltaFill = C.Col(ColorRgba{ 95u, 224u, 255u, 34u });
                        for (std::size_t I = 0u; I < 121u; ++I)
                        {
                            BeforePts[I] = { Px(Profile[I].X), Py(Profile[I].Original) };
                            AfterPts[I]  = { Px(Profile[I].X), Py(std::clamp(Profile[I].Sharp, -0.1f, 1.1f)) };
                            if (I > 0u)
                            {
                                const float X0 = BeforePts[I - 1u].X, X1 = BeforePts[I].X;
                                const float A0 = std::min(BeforePts[I - 1u].Y, AfterPts[I - 1u].Y);
                                const float B0 = std::max(BeforePts[I - 1u].Y, AfterPts[I - 1u].Y);
                                const float A1 = std::min(BeforePts[I].Y, AfterPts[I].Y);
                                const float B1 = std::max(BeforePts[I].Y, AfterPts[I].Y);
                                const std::array<Point2D, 4u> Quad {{
                                    C.P(X0, A0), C.P(X1, A1), C.P(X1, B1), C.P(X0, B0),
                                }};
                                Surface.FillPolygon(Quad, DeltaFill);
                            }
                        }
                        C.Polyline(BeforePts, ColorRgba{ 138u, 138u, 138u, 255u }, 1.2f, true);
                        C.Polyline(AfterPts,  ColorRgba{  95u, 224u, 255u, 255u }, 1.7f);

                        C.TextLeft(Px(-4.5f), Py(0.2f) + 12.0f, "dark edge");
                        C.TextRight(Px(+4.5f), Py(0.8f) - 6.0f, "bright edge", ColorRgba{ 214u, 214u, 214u, 255u });

                        // Before & After luminance edge strips (y=126 & y=142, h=12)
                        const float SliceSvgW = (Right - Left) / 120.0f;
                        const Rectangle2D BeforeBar = C.Rect(Left, 126.0f, Right - Left, 12.0f);
                        const Rectangle2D AfterBar  = C.Rect(Left, 142.0f, Right - Left, 12.0f);
                        Surface.PushClip(BeforeBar, true);
                        for (std::size_t I = 0u; I < 120u; ++I)
                        {
                            const uint8_t V = static_cast<uint8_t>(std::clamp(std::lround(std::clamp(Profile[I].Original, 0.0f, 1.0f) * 255.0f), 0l, 255l));
                            Surface.FillRectangle(C.Rect(Left + static_cast<float>(I) * SliceSvgW, 126.0f, SliceSvgW + 0.45f, 12.0f), C.Col(ColorRgba{ V, V, V, 255u }), 0.0f);
                        }
                        Surface.PopClip();

                        Surface.PushClip(AfterBar, true);
                        for (std::size_t I = 0u; I < 120u; ++I)
                        {
                            const uint8_t V = static_cast<uint8_t>(std::clamp(std::lround(std::clamp(Profile[I].Sharp, 0.0f, 1.0f) * 255.0f), 0l, 255l));
                            Surface.FillRectangle(C.Rect(Left + static_cast<float>(I) * SliceSvgW, 142.0f, SliceSvgW + 0.45f, 12.0f), C.Col(ColorRgba{ V, V, V, 255u }), 0.0f);
                        }
                        Surface.PopClip();

                        C.TextRight(Left - 4.0f, 135.0f, "before");
                        C.TextRight(Left - 4.0f, 151.0f, "after");
                        char FootBuf[64]{};
                        std::snprintf(FootBuf, sizeof(FootBuf), "details under %ld / 255 are left alone", std::lround(Instance.Threshold * 255.0f));
                        C.TextRight(Right, 166.0f, FootBuf);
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
            const Rectangle2D SharpCard { PageLeftX, Y, InnerWidth, 307.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, SharpCard, "Sharpen");
            float SY = SharpCard.Y + 68.0f;
            SY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, SY, BodyW, 8901u, "Amount", "x", "%.2g", 0.0f, 3.0f, Instance.Amount, ActiveDragId, PageInput, OutMutated);
            bool RadCh = false;
            SY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, SY, BodyW, 8902u, "Radius", "px", "%.0f", 1.0f, 3.0f, Instance.RadiusPx, ActiveDragId, PageInput, RadCh);
            if (RadCh)
            {
                Instance.RadiusPx = std::clamp(std::round(Instance.RadiusPx), 1.0f, 3.0f);
                OutMutated        = true;
            }
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, SY, BodyW, 8903u, "Threshold", "", "%.3g", 0.0f, 0.2f, Instance.Threshold, ActiveDragId, PageInput, OutMutated);
            return SharpCard.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
