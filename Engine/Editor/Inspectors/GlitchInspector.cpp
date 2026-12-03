/*============================================================================================================================================
                                                         GLITCHINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Glitch Inspector matching ?inspect=glitch (PostEffects.jsx Signal break-up + Settings)

#include "Engine/Editor/Inspectors/GlitchInspector.h"
#include "Engine/Editor/Inspectors/PostEffectStudyFoundation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace Frontier
{

namespace
{

// SMPTE 75% test bars + lower calibration strip matching PostEffects.jsx TestBars / TestStrip
constexpr std::array<ColorRgba, 7u> kSmpteBars = {{
    { 191u, 191u, 191u, 255u }, // #bfbfbf
    { 191u, 191u,   0u, 255u }, // #bfbf00
    {   0u, 191u, 191u, 255u }, // #00bfbf
    {   0u, 191u,   0u, 255u }, // #00bf00
    { 191u,   0u, 191u, 255u }, // #bf00bf
    { 191u,   0u,   0u, 255u }, // #bf0000
    {   0u,   0u, 191u, 255u }, // #0000bf
}};

constexpr std::array<ColorRgba, 7u> kSmpteStrip = {{
    {   0u,   0u, 191u, 255u }, // #0000bf
    {  19u,  19u,  19u, 255u }, // #131313
    { 191u,   0u, 191u, 255u }, // #bf00bf
    {  19u,  19u,  19u, 255u }, // #131313
    {   0u, 191u, 191u, 255u }, // #00bfbf
    {  19u,  19u,  19u, 255u }, // #131313
    { 191u, 191u, 191u, 255u }, // #bfbfbf
}};

[[nodiscard]] ColorRgba SampleSmptePalette(const std::array<ColorRgba, 7u>& Bars, float SvgX, float Left, float Width) noexcept
{
    if (SvgX < Left || SvgX >= Left + Width) return ColorRgba{ 7u, 7u, 7u, 255u };
    const int Idx = std::clamp(static_cast<int>(((SvgX - Left) / Width) * 7.0f), 0, 6);
    return Bars[static_cast<std::size_t>(Idx)];
}

} // namespace

float GlitchInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, GlitchInstanceData& Instance,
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

            Instance.Intensity      = std::clamp(Instance.Intensity, 0.0f, 1.0f);
            Instance.FrequencyHz    = std::clamp(Instance.FrequencyHz, 0.0f, 10.0f);
            Instance.BlockSizePx    = std::clamp(Instance.BlockSizePx, 2.0f, 64.0f);
            Instance.RgbSplitPx     = std::clamp(Instance.RgbSplitPx, 0.0f, 24.0f);
            Instance.ScanlineJitter = std::clamp(Instance.ScanlineJitter, 0.0f, 1.0f);

            if (PageIndex == 0u)
            {
                char WholeBuf[16]{}, BurstsVal[24]{}, BlockVal[24]{}, SplitVal[24]{};
                std::snprintf(WholeBuf, sizeof(WholeBuf), "%ld", std::lround(Instance.Intensity * 100.0f));
                std::snprintf(BurstsVal, sizeof(BurstsVal), "%s / s", PostEffectStudy::FixedNumber(Instance.FrequencyHz, 1).c_str());
                std::snprintf(BlockVal, sizeof(BlockVal), "%s px", PostEffectStudy::FixedNumber(Instance.BlockSizePx, 0).c_str());
                std::snprintf(SplitVal, sizeof(SplitVal), "%s px", PostEffectStudy::FixedNumber(Instance.RgbSplitPx, 0).c_str());

                const std::array<PostEffectStudy::ReadoutTileSpec, 3u> Readouts = {{
                    { "BURSTS",    BurstsVal },
                    { "BLOCK",     BlockVal  },
                    { "RGB SPLIT", SplitVal  },
                }};

                Y = PostEffectStudy::ConstructEffectStudyCard(
                    Surface, PageLeftX, Y, InnerWidth, Active,
                    "Signal break-up", WholeBuf, "% intensity", Readouts,
                    "The signal trace and a test frame during a burst \xC2\xB7 drag to change the intensity",
                    Instance.Intensity, 0.0f, 1.0f, DraggingDiag, PageInput, OutMutated,
                    [&](const PostEffectStudy::SvgChartCanvas& C)
                    {
                        constexpr float Left = 14.0f, Right = 306.0f, Width = Right - Left;
                        const float Intensity = Instance.Intensity;
                        const float Block     = Instance.BlockSizePx;
                        const float Split     = Instance.RgbSplitPx * 0.8f;
                        const float Jitter    = Instance.ScanlineJitter;
                        const bool  Drift     = Instance.ColourDrift;
                        const int   Count     = static_cast<int>(std::lround(Instance.FrequencyHz));

                        struct BurstWindow { float At; float Span; };
                        std::vector<BurstWindow> Bursts;
                        Bursts.reserve(static_cast<std::size_t>(std::max(0, Count)));
                        for (int I = 0; I < Count; ++I)
                        {
                            Bursts.push_back({
                                (static_cast<float>(I) + 0.25f + PostEffectStudy::Random01(I, 7) * 0.5f) / static_cast<float>(std::max(1, Count)),
                                0.025f + 0.05f * Intensity * (0.6f + 0.8f * PostEffectStudy::Random01(I, 3)),
                            });
                        }

                        char SigHead[48]{};
                        std::snprintf(SigHead, sizeof(SigHead), "1 SECOND OF SIGNAL \xC2\xB7 %d BURST%s", Count, (Count == 1) ? "" : "S");
                        C.TextLeft(Left, 10.0f, SigHead);

                        for (const auto& B : Bursts)
                        {
                            Surface.FillRectangle(
                                C.Rect(Left + (B.At - B.Span * 0.5f) * Width, 14.0f, B.Span * Width, 32.0f),
                                C.Col(ColorRgba{ 176u, 107u, 255u, 36u }), 3.0f);
                        }

                        std::array<Point2D, 293u> TracePts {};
                        for (std::size_t Step = 0u; Step < 293u; ++Step)
                        {
                            const float T = static_cast<float>(Step) / 292.0f;
                            bool Hit = false;
                            for (const auto& B : Bursts)
                            {
                                if (std::fabs(T - B.At) < B.Span * 0.5f) { Hit = true; break; }
                            }
                            const float Noise = (PostEffectStudy::Random01(static_cast<int32_t>(Step), 17) - 0.5f) * 1.4f;
                            const float Spike = Hit ? (PostEffectStudy::Random01(static_cast<int32_t>(Step), 29) - 0.5f) * 34.0f * Intensity : 0.0f;
                            TracePts[Step] = { Left + T * Width, 30.0f + Noise + Spike };
                        }
                        C.Polyline(TracePts, ColorRgba{ 185u, 162u, 255u, 255u }, 1.1f);

                        // Clipped SMPTE test frame with displaced rows & exact additive RGB split
                        constexpr float Top = 58.0f, Height = 92.0f;
                        const float Band    = std::clamp(Block * 0.6f, 3.0f, 34.0f);
                        const int   Rows    = static_cast<int>(std::ceil(Height / Band));
                        const float Split70 = Top + Height * 0.72f;
                        const Rectangle2D FrameClip = C.Rect(Left, Top, Width, Height);
                        Surface.FillRectangle(FrameClip, C.Col(ColorRgba{ 7u, 7u, 7u, 255u }), 5.0f);
                        Surface.PushClip(FrameClip, true);

                        int Displaced = 0;
                        for (int Row = 0; Row < Rows; ++Row)
                        {
                            const float RowTop = Top + static_cast<float>(Row) * Band;
                            const float RowBot = std::min(Top + Height, RowTop + Band + 0.4f);
                            if (RowBot <= RowTop) continue;

                            const bool  Hit   = PostEffectStudy::Random01(Row, 5) < Intensity * 0.75f;
                            if (Hit) ++Displaced;
                            const float Shift = Hit
                                ? (PostEffectStudy::Random01(Row, 9) - 0.5f) * 2.0f * 46.0f * Intensity
                                : (PostEffectStudy::Random01(Row, 13) - 0.5f) * 5.0f * Jitter;

                            // Sub-band above/below Split70 so SMPTE 75% bars and lower calibration strip both render crisply
                            for (int Sub = 0; Sub < 2; ++Sub)
                            {
                                const float SubTop = (Sub == 0) ? RowTop : std::max(RowTop, Split70);
                                const float SubBot = (Sub == 0) ? std::min(RowBot, Split70) : RowBot;
                                if (SubBot <= SubTop + 0.05f) continue;
                                const auto& Palette = (Sub == 0) ? kSmpteBars : kSmpteStrip;

                                if (!Hit)
                                {
                                    const float BarW = Width / 7.0f;
                                    for (int Bi = 0; Bi < 7; ++Bi)
                                    {
                                        Surface.FillRectangle(
                                            C.Rect(Left + Shift + static_cast<float>(Bi) * BarW, SubTop, BarW + 0.5f, SubBot - SubTop),
                                            C.Col(Palette[static_cast<std::size_t>(Bi)]), 0.0f);
                                    }
                                }
                                else
                                {
                                    // Exact additive screen-blend across shifted R (-Split), G (0), B (+Split) channels
                                    constexpr int Slices = 146;
                                    const float SliceW = Width / static_cast<float>(Slices);
                                    for (int Si = 0; Si < Slices; ++Si)
                                    {
                                        const float SampleX = Left + (static_cast<float>(Si) + 0.5f) * SliceW;
                                        const ColorRgba Cr = SampleSmptePalette(Palette, SampleX - (Shift - Split), Left, Width);
                                        const ColorRgba Cg = SampleSmptePalette(Palette, SampleX - Shift,           Left, Width);
                                        const ColorRgba Cb = SampleSmptePalette(Palette, SampleX - (Shift + Split), Left, Width);
                                        uint8_t ROut = Cr.Red, GOut = Cg.Green, BOut = Cb.Blue;
                                        if (Drift)
                                        {
                                            ROut = static_cast<uint8_t>(std::clamp(static_cast<int>(ROut * 0.80f + 139.0f * 0.20f), 0, 255));
                                            GOut = static_cast<uint8_t>(std::clamp(static_cast<int>(GOut * 0.80f + 108.0f * 0.20f), 0, 255));
                                            BOut = static_cast<uint8_t>(std::clamp(static_cast<int>(BOut * 0.80f + 255.0f * 0.20f), 0, 255));
                                        }
                                        Surface.FillRectangle(
                                            C.Rect(Left + static_cast<float>(Si) * SliceW, SubTop, SliceW + 0.45f, SubBot - SubTop),
                                            C.Col(ColorRgba{ ROut, GOut, BOut, 255u }), 0.0f);
                                    }
                                }
                            }
                        }

                        Surface.PopClip();
                        Surface.StrokeRectangle(FrameClip, C.Col(ColorRgba{ 255u, 255u, 255u, 20u }), 5.0f, 1.0f);

                        // Left single-block caliper bracket
                        const ColorRgba CalCol = C.Col(ColorRgba{ 214u, 214u, 214u, 255u });
                        Surface.StrokeLine(C.P(Left - 6.0f, Top),        C.P(Left - 6.0f, Top + Band), CalCol, 1.0f);
                        Surface.StrokeLine(C.P(Left - 9.0f, Top),        C.P(Left - 3.0f, Top),        CalCol, 1.0f);
                        Surface.StrokeLine(C.P(Left - 9.0f, Top + Band), C.P(Left - 3.0f, Top + Band), CalCol, 1.0f);

                        char LeftFoot[64]{}, RightFoot[32]{};
                        std::snprintf(LeftFoot, sizeof(LeftFoot), "one block = %s px \xC2\xB7 channels %s px apart",
                            PostEffectStudy::FixedNumber(Block, 0).c_str(),
                            PostEffectStudy::FixedNumber(Instance.RgbSplitPx, 0).c_str());
                        std::snprintf(RightFoot, sizeof(RightFoot), "%d of %d rows hit", Displaced, Rows);
                        C.TextLeft(Left, 166.0f, LeftFoot);
                        C.TextRight(Right, 166.0f, RightFoot, ColorRgba{ 214u, 214u, 214u, 255u });
                    });

                const std::array<InspectorQuickSwitchSpec, 2u> Quick = {{
                    { "Enabled",      InspectorSwitchSymbol::Eye,          Active,               false },
                    { "Colour drift", InspectorSwitchSymbol::SplitColumns, Instance.ColourDrift, false },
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
                    Instance.ColourDrift = !Instance.ColourDrift;
                    OutMutated           = true;
                }

                Y = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, Y, InnerWidth, Instance.Tags, PageInput, OutMutated);
                Y = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, Y, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return Y;
            }

            // ── TAB 2: SETTINGS ──────────────────────────────────────────────────────────
            const Rectangle2D GlitchCard { PageLeftX, Y, InnerWidth, 307.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, GlitchCard, "Glitch");
            float GY = GlitchCard.Y + 68.0f;
            GY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, GY, BodyW, 8401u, "Intensity", "", "%.2g", 0.0f, 1.0f, Instance.Intensity, ActiveDragId, PageInput, OutMutated);
            GY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, GY, BodyW, 8402u, "Frequency", "Hz", "%.2g", 0.0f, 10.0f, Instance.FrequencyHz, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, GY, BodyW, 8403u, "Block size", "px", "%.0f", 2.0f, 64.0f, Instance.BlockSizePx, ActiveDragId, PageInput, OutMutated);
            Y = GlitchCard.Bottom() + InspectorMetrics::SectionGap;

            const Rectangle2D SigCard { PageLeftX, Y, InnerWidth, 235.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, SigCard, "Signal");
            float SY = SigCard.Y + 68.0f;
            SY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, SY, BodyW, 8404u, "RGB split", "px", "%.0f", 0.0f, 24.0f, Instance.RgbSplitPx, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, SY, BodyW, 8405u, "Scanline jitter", "", "%.2g", 0.0f, 1.0f, Instance.ScanlineJitter, ActiveDragId, PageInput, OutMutated);
            return SigCard.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
