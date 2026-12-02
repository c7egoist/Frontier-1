/*============================================================================================================================================
                                                         EXPOSUREINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Exposure Inspector (PostEffects.jsx .effect-study ACES Filmic curve + Settings + DisplaySettings sync)

#include "Engine/Editor/Inspectors/ExposureInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier
{

namespace
{

[[nodiscard]] float AcesFilmicNormEx(float LinearX, float Contrast) noexcept
{
    const float X = std::max(0.0f, LinearX);
    const float Y = (X * (2.51f * X + 0.03f)) / std::max(1.0e-4f, X * (2.43f * X + 0.59f) + 0.14f);
    return std::clamp(0.5f + (std::clamp(Y, 0.0f, 1.0f) - 0.5f) * Contrast, 0.0f, 1.0f);
}

void DrawRightArrowEx(PixelSpace& Surface, Point2D MidLeft, float Length, ColorRgba Color) noexcept
{
    const Point2D Tip { MidLeft.X + Length, MidLeft.Y };
    Surface.StrokeLine(MidLeft, Tip, Color, 1.15f);
    Surface.StrokeLine({ Tip.X - 2.6f, Tip.Y - 2.2f }, Tip, Color, 1.15f);
    Surface.StrokeLine({ Tip.X - 2.6f, Tip.Y + 2.2f }, Tip, Color, 1.15f);
}

} // namespace

float ExposureInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, ExposureInstanceData& Instance,
    ViewportDisplaySettings* DisplaySettings,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 2u> Pages = {{ "Overview", "Settings" }};
    const float CursorY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    const float EndY = InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, CursorY, InnerWidth, 2u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIndex, float PageLeftX, const PaneInputReading& PageInput) -> float
        {
            float Y           = CursorY;
            const float PadX  = InspectorMetrics::SectionPadX;
            const float BodyX = PageLeftX + PadX;
            const float BodyW = std::max(100.0f, InnerWidth - PadX * 2.0f);
            const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };
            const bool    Active  = Entry.VisibilityEnabled && Instance.Enabled;
            const float   GainLin = Active ? (std::exp2(Instance.ExposureEv) * Instance.BiasMultiplier) : 1.0f;

            if (PageIndex == 0u)
            {
                // ── TAB 1: OVERVIEW ──────────────────────────────────────────────────────────
                const Rectangle2D StudyCard { PageLeftX, Y, InnerWidth, 392.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, StudyCard, "Exposure study", "ACES Filmic", InspectorMetrics::MutedInk);

                char EvBuf[24]{};
                std::snprintf(EvBuf, sizeof(EvBuf), "%+.2f", Instance.ExposureEv);
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, StudyCard.Y + 54.0f, EvBuf, "EV", nullptr, 46.0f);

                // Interactive schematic well (horizontal drag updates EV Compensation -4..+4 EV)
                const Rectangle2D Well { BodyX - 4.0f, StudyCard.Y + 114.0f, BodyW + 8.0f, 144.0f };
                InspectorPrimitives::RegisterInteractiveRect(Well);
                Surface.FillRectangle(Well, ColorRgba{ 23u, 23u, 25u, 255u }, 14.0f);
                Surface.StrokeRectangle(Well, ColorRgba{ 255u, 255u, 255u, 12u }, 14.0f, 1.0f);

                if (Well.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
                {
                    DraggingEv = true;
                }
                if (DraggingEv)
                {
                    if (PageInput.PrimaryPointer.Down)
                    {
                        const float T      = std::clamp((Cursor.X - Well.X) / std::max(1.0f, Well.Width), 0.0f, 1.0f);
                        const float NextEv = std::round((-4.0f + T * 8.0f) * 20.0f) / 20.0f;
                        if (std::fabs(NextEv - Instance.ExposureEv) > 1.0e-3f)
                        {
                            Instance.ExposureEv = NextEv;
                            OutMutated          = true;
                        }
                    }
                    else
                    {
                        DraggingEv = false;
                    }
                }

                // Left: ACES Filmic S-curve response plot
                const Rectangle2D Plot { Well.X + 12.0f, Well.Y + 14.0f, 92.0f, 96.0f };
                Surface.FillRectangle(Plot, ColorRgba{ 16u, 16u, 18u, 255u }, 8.0f);
                Surface.StrokeRectangle(Plot, ColorRgba{ 76u, 76u, 80u, 220u }, 8.0f, 1.0f);
                const float MidX = Plot.X + Plot.Width * 0.5f;
                const float MidY = Plot.Bottom() - AcesFilmicNormEx(0.18f, 1.0f) * (Plot.Height - 10.0f) - 5.0f;
                for (float DX = Plot.X + 4.0f; DX < Plot.Right() - 4.0f; DX += 4.5f)
                {
                    Surface.StrokeLine({ DX, MidY }, { std::min(Plot.Right() - 4.0f, DX + 2.0f), MidY }, ColorRgba{ 92u, 92u, 98u, 110u }, 1.0f);
                }
                for (float DY = Plot.Y + 4.0f; DY < Plot.Bottom() - 4.0f; DY += 4.5f)
                {
                    Surface.StrokeLine({ MidX, DY }, { MidX, std::min(Plot.Bottom() - 4.0f, DY + 2.0f) }, ColorRgba{ 92u, 92u, 98u, 110u }, 1.0f);
                }

                constexpr int Segs = 28;
                Point2D PrevRef {}, PrevLive {};
                for (int Si = 0; Si <= Segs; ++Si)
                {
                    const float T     = static_cast<float>(Si) / static_cast<float>(Segs);
                    const float Stops = -4.0f + T * 8.0f;
                    const float LinIn = 0.18f * std::exp2(Stops);
                    const float PX    = Plot.X + 5.0f + T * (Plot.Width - 10.0f);
                    const float RefY  = Plot.Bottom() - 5.0f - AcesFilmicNormEx(LinIn, 1.0f) * (Plot.Height - 10.0f);
                    const float LiveY = Plot.Bottom() - 5.0f - AcesFilmicNormEx(LinIn * GainLin, Active ? Instance.ContrastGain : 1.0f) * (Plot.Height - 10.0f);
                    if (Si > 0)
                    {
                        if (Si % 2 == 0)
                        {
                            Surface.StrokeLine(PrevRef, { PX, RefY }, ColorRgba{ 126u, 126u, 132u, 135u }, 1.0f);
                        }
                        Surface.StrokeLine(PrevLive, { PX, LiveY }, ColorRgba{ 245u, 176u, 79u, 235u }, 1.8f);
                    }
                    PrevRef  = { PX, RefY };
                    PrevLive = { PX, LiveY };
                }
                const float DotY = Plot.Bottom() - 5.0f - AcesFilmicNormEx(0.18f * GainLin, Active ? Instance.ContrastGain : 1.0f) * (Plot.Height - 10.0f);
                Surface.FillCircle({ MidX, DotY }, 3.0f, ColorRgba{ 248u, 248u, 250u, 255u });

                char GainLbl[24]{};
                std::snprintf(GainLbl, sizeof(GainLbl), "%.2f\xC3\x97 gain", GainLin);
                const float GlW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.4f, GainLbl);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { Plot.Center().X - GlW * 0.5f, Plot.Bottom() + 9.0f }, 8.4f,
                    ColorRgba{ 226u, 226u, 230u, 255u }, GainLbl);

                // Right top: EXPOSURE STOPS · -4 TO +4 EV
                const float RX = Plot.Right() + 12.0f;
                const float RW = std::max(80.0f, Well.Right() - 12.0f - RX);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { RX, Well.Y + 12.0f }, 7.5f, InspectorMetrics::DimInk, "EXPOSURE STOPS \xC2\xB7 -4 TO +4 EV");

                const Rectangle2D Meter { RX, Well.Y + 25.0f, RW, 20.0f };
                Surface.FillRectangle(Meter, ColorRgba{ 17u, 17u, 19u, 255u }, 5.0f);
                Surface.StrokeRectangle(Meter, ColorRgba{ 255u, 255u, 255u, 16u }, 5.0f, 1.0f);
                const float ZeroX = Meter.Center().X;
                const float CurX  = Meter.X + 6.0f + ((std::clamp(Instance.ExposureEv, -4.0f, 4.0f) + 4.0f) / 8.0f) * (Meter.Width - 12.0f);
                const float BarL  = std::min(ZeroX, CurX);
                const float BarW  = std::max(2.0f, std::fabs(CurX - ZeroX));
                Surface.FillRectangle({ BarL, Meter.Y + 4.0f, BarW, Meter.Height - 8.0f }, ColorRgba{ 245u, 176u, 79u, 212u }, 3.0f);
                for (int St = -4; St <= 4; ++St)
                {
                    const float TX = Meter.X + 6.0f + (static_cast<float>(St + 4) / 8.0f) * (Meter.Width - 12.0f);
                    Surface.StrokeLine({ TX, Meter.Bottom() - (St == 0 ? 15.0f : 5.0f) }, { TX, Meter.Bottom() - 2.0f },
                        St == 0 ? ColorRgba{ 236u, 236u, 240u, 220u } : ColorRgba{ 126u, 126u, 132u, 165u }, 1.0f);
                }

                char BiasLeft[48]{}, BiasRight[24]{};
                std::snprintf(BiasLeft,  sizeof(BiasLeft),  "bias %.2f\xC3\x97 \xC2\xB7 mid grey 18%%", Instance.BiasMultiplier);
                std::snprintf(BiasRight, sizeof(BiasRight), "%.0f%%", AcesFilmicNormEx(0.18f * GainLin, Active ? Instance.ContrastGain : 1.0f) * 100.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RX, Meter.Bottom() + 5.0f }, 7.6f, InspectorMetrics::MutedInk, BiasLeft);
                const float BlW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.6f, BiasLeft);
                DrawRightArrowEx(Surface, { RX + BlW + 4.0f, Meter.Bottom() + 9.5f }, 7.0f, InspectorMetrics::MutedInk);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RX + BlW + 14.5f, Meter.Bottom() + 5.0f }, 7.6f, InspectorMetrics::MutedInk, BiasRight);

                // Right bottom: 7-zone tonal strip with crisp vector arrow
                const char* ZonePre = "TONAL ZONES \xC2\xB7 SHADOWS";
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RX, Well.Y + 72.0f }, 7.3f, InspectorMetrics::DimInk, ZonePre);
                const float ZpW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.3f, ZonePre);
                DrawRightArrowEx(Surface, { RX + ZpW + 4.0f, Well.Y + 76.2f }, 6.5f, InspectorMetrics::DimInk);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RX + ZpW + 14.0f, Well.Y + 72.0f }, 7.3f, InspectorMetrics::DimInk, "HIGHLIGHTS");
                const Rectangle2D ZoneBox { RX, Well.Y + 85.0f, RW, 34.0f };
                Surface.FillRectangle(ZoneBox, ColorRgba{ 17u, 17u, 19u, 255u }, 7.0f);
                Surface.StrokeRectangle(ZoneBox, ColorRgba{ 255u, 255u, 255u, 15u }, 7.0f, 1.0f);

                constexpr int Zones = 7;
                const float ZW = (ZoneBox.Width - 10.0f - (Zones - 1) * 2.0f) / static_cast<float>(Zones);
                for (int Zi = 0; Zi < Zones; ++Zi)
                {
                    const float ZoneEv = static_cast<float>(Zi - 3);
                    const float Mapped = AcesFilmicNormEx(0.18f * std::exp2(ZoneEv) * GainLin, Active ? Instance.ContrastGain : 1.0f);
                    const uint8_t Lum   = static_cast<uint8_t>(std::clamp(std::lround(std::pow(Mapped, 1.0f / 2.2f) * 242.0f), 8l, 246l));
                    const uint8_t WarmR = static_cast<uint8_t>(std::clamp(std::lround(Lum * (0.94f + 0.08f * Instance.SaturationGain)), 8l, 255l));
                    const uint8_t CoolB = static_cast<uint8_t>(std::clamp(std::lround(Lum * (1.04f - 0.06f * Instance.SaturationGain)), 8l, 255l));
                    Surface.FillRectangle(
                        { ZoneBox.X + 5.0f + static_cast<float>(Zi) * (ZW + 2.0f), ZoneBox.Y + 5.0f, ZW, ZoneBox.Height - 10.0f },
                        ColorRgba{ WarmR, Lum, CoolB, 255u }, 3.5f);
                }

                char VigFoot[64]{};
                std::snprintf(VigFoot, sizeof(VigFoot), "7 zones \xC2\xB7 vignette %.2f", Instance.VignetteStrength);
                const float VfW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.5f, VigFoot);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { ZoneBox.Right() - VfW, ZoneBox.Bottom() + 5.0f }, 7.5f, InspectorMetrics::MutedInk, VigFoot);

                // 3 KPI tiles: LINEAR GAIN | CONTRAST | SATURATION
                const float KpiY   = Well.Bottom() + 10.0f;
                const float KpiGap = 8.0f;
                const float KpiW   = std::floor((BodyW - KpiGap * 2.0f) / 3.0f);
                char GainTile[20]{}, ConTile[20]{}, SatTile[20]{};
                std::snprintf(GainTile, sizeof(GainTile), "%.2f\xC3\x97", GainLin);
                std::snprintf(ConTile,  sizeof(ConTile),  "%.2f\xC3\x97", Instance.ContrastGain);
                std::snprintf(SatTile,  sizeof(SatTile),  "%.2f\xC3\x97", Instance.SaturationGain);

                const std::array<std::pair<const char*, const char*>, 3u> Kpis = {{
                    { "LINEAR GAIN", GainTile },
                    { "CONTRAST",    ConTile  },
                    { "SATURATION",  SatTile  },
                }};
                for (uint32_t Ki = 0u; Ki < 3u; ++Ki)
                {
                    const Rectangle2D Tile { BodyX + static_cast<float>(Ki) * (KpiW + KpiGap), KpiY, KpiW, 50.0f };
                    Surface.FillRectangle(Tile, ColorRgba{ 25u, 25u, 27u, 255u }, 11.0f);
                    Surface.StrokeRectangle(Tile, ColorRgba{ 255u, 255u, 255u, 10u }, 11.0f, 1.0f);
                    WorkspaceAppearance::ConstructTruncatedText(
                        Surface, FontWeightClass::Regular, { Tile.X + 9.0f, Tile.Y + 9.0f }, Tile.Width - 14.0f, 8.2f, InspectorMetrics::DimInk, Kpis[Ki].first);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Light, { Tile.X + 9.0f, Tile.Y + 25.0f }, 15.0f, ColorRgba{ 236u, 236u, 239u, 255u }, Kpis[Ki].second);
                }

                char CapLine[160]{};
                std::snprintf(CapLine, sizeof(CapLine),
                    "%+.2f EV compensation \xC2\xB7 drag horizontally to shift stops. Syncs live to viewport DisplaySettings.",
                    Instance.ExposureEv);
                (void)InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, BodyX, KpiY + 59.0f, BodyW, 10.2f, 14.0f, InspectorMetrics::MutedInk, CapLine);
                Y = StudyCard.Bottom() + InspectorMetrics::SectionGap;

                // 2. Quick controls (Enabled, Reset 0 EV)
                const bool AtZero = (std::fabs(Instance.ExposureEv) < 0.01f && std::fabs(Instance.BiasMultiplier - 1.0f) < 0.01f);
                const std::array<InspectorQuickSwitchSpec, 2u> Quick = {{
                    { "Enabled",    InspectorSwitchSymbol::Eye,       Active, false },
                    { "Reset 0 EV", InspectorSwitchSymbol::Starburst, AtZero, false },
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
                    Instance.ExposureEv     = 0.0f;
                    Instance.BiasMultiplier = 1.0f;
                    OutMutated              = true;
                }

                // 3. Interactive Tags ("post process", "exposure") & Notes cards
                Y = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, Y, InnerWidth, Instance.Tags, PageInput, OutMutated);
                Y = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, Y, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return Y;
            }

            // ── TAB 2: SETTINGS ──────────────────────────────────────────────────────────
            // 1. Exposure card (h = 237: EV Compensation, Exposure Bias)
            const Rectangle2D ExpCard { PageLeftX, Y, InnerWidth, 237.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, ExpCard, "Exposure");
            float EY = ExpCard.Y + 68.0f;
            EY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, EY, BodyW, 8501u, "EV Compensation", "EV", "%+.2f", -4.0f, 4.0f, Instance.ExposureEv, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, EY, BodyW, 8502u, "Exposure Bias", "\xC3\x97", "%.2f", 0.25f, 4.0f, Instance.BiasMultiplier, ActiveDragId, PageInput, OutMutated);
            Y = ExpCard.Bottom() + InspectorMetrics::SectionGap;

            // 2. Tone & Lens card (h = 309: Saturation, Contrast, Vignette)
            const Rectangle2D ToneCard { PageLeftX, Y, InnerWidth, 309.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, ToneCard, "Tone & Lens");
            float TY = ToneCard.Y + 68.0f;
            TY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, TY, BodyW, 8503u, "Saturation", "\xC3\x97", "%.2f", 0.0f, 2.0f, Instance.SaturationGain, ActiveDragId, PageInput, OutMutated);
            TY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, TY, BodyW, 8504u, "Contrast", "\xC3\x97", "%.2f", 0.5f, 2.0f, Instance.ContrastGain, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, TY, BodyW, 8505u, "Vignette", "\xC3\x97", "%.2f", 0.0f, 1.0f, Instance.VignetteStrength, ActiveDragId, PageInput, OutMutated);
            return ToneCard.Bottom() + InspectorMetrics::SectionGap;
        });

    if (OutMutated && DisplaySettings != nullptr && Entry.VisibilityEnabled && Instance.Enabled)
    {
        DisplaySettings->ExposureGain          = std::clamp(std::exp2(Instance.ExposureEv) * Instance.BiasMultiplier, 0.0625f, 16.0f);
        DisplaySettings->PostProcessSaturation = Instance.SaturationGain;
        DisplaySettings->PostProcessContrast   = Instance.ContrastGain;
        DisplaySettings->PostProcessVignette   = Instance.VignetteStrength;
    }

    return EndY;
}

} // namespace Frontier
