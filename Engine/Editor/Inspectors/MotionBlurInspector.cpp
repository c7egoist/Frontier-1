/*============================================================================================================================================
                                                        MOTIONBLURINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Motion Blur Inspector matching ?inspect=motion-blur (PostEffects.jsx Shutter study + Settings)

#include "Engine/Editor/Inspectors/MotionBlurInspector.h"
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

void DrawDashedCircleMb(PixelSpace& Surface, Point2D Center, float Radius, ColorRgba Color, int DashCount = 36) noexcept
{
    for (int I = 0; I < DashCount; ++I)
    {
        const float A0 = (static_cast<float>(I) / static_cast<float>(DashCount)) * Constants::TauFloat;
        const float A1 = ((static_cast<float>(I) + 0.45f) / static_cast<float>(DashCount)) * Constants::TauFloat;
        Surface.StrokeLine(
            { Center.X + std::cos(A0) * Radius, Center.Y + std::sin(A0) * Radius },
            { Center.X + std::cos(A1) * Radius, Center.Y + std::sin(A1) * Radius },
            Color, 1.0f);
    }
}

void DrawShutterPieWedgeMb(PixelSpace& Surface, Point2D Center, float Radius, float AngleDegrees, ColorRgba Fill) noexcept
{
    if (AngleDegrees <= 0.5f) return;
    if (AngleDegrees >= 359.5f)
    {
        Surface.FillCircle(Center, Radius, Fill);
        return;
    }
    // Single polygon fan (zero internal alpha-seam lines)
    std::array<Point2D, 38u> Poly {};
    const int Steps = std::clamp(static_cast<int>(std::ceil(AngleDegrees / 10.0f)), 6, 36);
    const float TotalRad = AngleDegrees * Constants::DegToRadFloat;
    Poly[0] = Center;
    for (int S = 0; S <= Steps; ++S)
    {
        const float A = -Constants::HalfPiFloat + TotalRad * (static_cast<float>(S) / static_cast<float>(Steps));
        Poly[static_cast<std::size_t>(S + 1)] = { Center.X + std::cos(A) * Radius, Center.Y + std::sin(A) * Radius };
    }
    Surface.FillPolygon(std::span<const Point2D>(Poly.data(), static_cast<std::size_t>(Steps + 2)), Fill);
}

} // namespace

float MotionBlurInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, MotionBlurInstanceData& Instance,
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
            const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };

            static constexpr std::array<float, 4u>       FpsVals  = {{ 24.0f, 30.0f, 60.0f, 120.0f }};
            static constexpr std::array<const char*, 4u> FpsNames = {{ "24 fps", "30 fps", "60 fps", "120 fps" }};
            const uint32_t RateIdx  = std::min<uint32_t>(Instance.FrameRateIndex, 3u);
            const float    RateFps  = FpsVals[RateIdx];
            const float    AngleDeg = std::clamp(Instance.ShutterAngleDegrees, 0.0f, 360.0f);
            const float    Exposure = (AngleDeg / 360.0f) / RateFps;
            const float    Travel   = std::max(0.0f, Instance.VelocityScale) * Exposure * 400.0f;
            const float    LimitPct = std::clamp(Instance.MaxBlurPercentWidth, 0.0f, 15.0f);
            const float    StreakPct = std::min(Travel, LimitPct);
            const bool     Clamped  = (Travel > LimitPct + 0.01f);
            const uint32_t Samples  = std::clamp(Instance.SampleCount, 2u, 32u);

            if (PageIndex == 0u)
            {
                // ── TAB 1: OVERVIEW ──────────────────────────────────────────────────────────
                // 1. Shutter study (.effect-study, h = 392 matching tab-1-overview-metrics.json)
                const Rectangle2D StudyCard { PageLeftX, Y, InnerWidth, 392.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, StudyCard, "Shutter study", "Authored values", InspectorMetrics::MutedInk);

                char WholeBuf[24]{};
                if (Exposure > 1.0e-5f)
                {
                    std::snprintf(WholeBuf, sizeof(WholeBuf), "1/%ld", std::max(1l, std::lround(1.0f / Exposure)));
                }
                else
                {
                    std::snprintf(WholeBuf, sizeof(WholeBuf), "0");
                }
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, StudyCard.Y + 54.0f, WholeBuf, "s exposure", nullptr, 46.0f);

                // Interactive schematic well (horizontal drag updates Shutter angle 0..360°)
                const Rectangle2D Well { BodyX - 4.0f, StudyCard.Y + 114.0f, BodyW + 8.0f, 144.0f };
                InspectorPrimitives::RegisterInteractiveRect(Well);
                Surface.FillRectangle(Well, ColorRgba{ 23u, 23u, 25u, 255u }, 14.0f);
                Surface.StrokeRectangle(Well, ColorRgba{ 255u, 255u, 255u, 12u }, 14.0f, 1.0f);

                if (Well.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
                {
                    DraggingDiag = true;
                }
                if (DraggingDiag)
                {
                    if (PageInput.PrimaryPointer.Down)
                    {
                        const float T = std::clamp((Cursor.X - Well.X) / std::max(1.0f, Well.Width), 0.0f, 1.0f);
                        const float NextAng = std::round(T * 360.0f);
                        if (std::fabs(NextAng - Instance.ShutterAngleDegrees) > 1.0e-3f)
                        {
                            Instance.ShutterAngleDegrees = NextAng;
                            OutMutated                   = true;
                        }
                    }
                    else
                    {
                        DraggingDiag = false;
                    }
                }

                // Left: Rotary shutter disc + dashed outer ring + amber sector
                const Point2D DiscC { Well.X + 49.0f, Well.Y + 67.0f };
                const float   DiscR = 33.0f;
                DrawDashedCircleMb(Surface, DiscC, DiscR + 5.0f, ColorRgba{ 92u, 92u, 96u, 140u }, 36);
                Surface.FillCircle(DiscC, DiscR, ColorRgba{ 16u, 16u, 18u, 255u });
                DrawShutterPieWedgeMb(Surface, DiscC, DiscR - 0.5f, AngleDeg, ColorRgba{ 245u, 176u, 79u, 216u });
                Surface.StrokeCircle(DiscC, DiscR, ColorRgba{ 78u, 78u, 82u, 255u }, 1.0f);
                for (float DY = 0.0f; DY < DiscR + 5.0f; DY += 3.5f)
                {
                    Surface.StrokeLine({ DiscC.X, DiscC.Y - DY }, { DiscC.X, DiscC.Y - std::min(DiscR + 5.0f, DY + 1.8f) },
                        ColorRgba{ 242u, 242u, 244u, 215u }, 1.0f);
                }
                Surface.FillCircle(DiscC, 2.6f, ColorRgba{ 242u, 242u, 244u, 255u });

                char OpenLbl[24]{};
                std::snprintf(OpenLbl, sizeof(OpenLbl), "%.0f\xC2\xB0 open", AngleDeg);
                const float OpenW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.6f, OpenLbl);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { DiscC.X - OpenW * 0.5f, DiscC.Y + DiscR + 11.0f }, 8.6f,
                    ColorRgba{ 226u, 226u, 230u, 255u }, OpenLbl);

                // Right top: FRAMES · {Rate} FPS
                const float RX = Well.X + 104.0f;
                const float RW = std::max(80.0f, Well.Right() - 12.0f - RX);
                char FramesHdr[32]{};
                std::snprintf(FramesHdr, sizeof(FramesHdr), "FRAMES \xC2\xB7 %.0f FPS", RateFps);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RX, Well.Y + 12.0f }, 7.6f, InspectorMetrics::DimInk, FramesHdr);

                const float SlotW = (RW - 6.0f) / 3.0f;
                for (int Fi = 0; Fi < 3; ++Fi)
                {
                    const Rectangle2D Slot { RX + static_cast<float>(Fi) * (SlotW + 3.0f), Well.Y + 25.0f, SlotW, 18.0f };
                    Surface.FillRectangle(Slot, ColorRgba{ 19u, 19u, 21u, 255u }, 4.5f);
                    Surface.StrokeRectangle(Slot, ColorRgba{ 255u, 255u, 255u, 18u }, 4.5f, 1.0f);
                    const float InnerW = std::max(0.0f, (Slot.Width - 6.0f) * (AngleDeg / 360.0f));
                    if (InnerW > 0.8f)
                    {
                        Surface.FillRectangle({ Slot.X + 3.0f, Slot.Y + 4.0f, InnerW, 10.0f }, ColorRgba{ 245u, 176u, 79u, 208u }, 3.0f);
                    }
                }

                char SubLine1[64]{};
                if (Exposure > 1.0e-5f)
                {
                    std::snprintf(SubLine1, sizeof(SubLine1), "shutter open 1/%ld s of each 1/%.0f s frame",
                        std::max(1l, std::lround(1.0f / Exposure)), RateFps);
                }
                else
                {
                    std::snprintf(SubLine1, sizeof(SubLine1), "shutter open \xE2\x80\x94 of each 1/%.0f s frame", RateFps);
                }
                WorkspaceAppearance::ConstructTruncatedText(Surface, FontWeightClass::Regular, { RX, Well.Y + 48.0f }, RW + 6.0f, 7.6f, InspectorMetrics::MutedInk, SubLine1);

                // Right bottom: OBJECT CROSSING THE FRAME IN 0.25 s · 4x ZOOM
                char CrossHdr[64]{};
                std::snprintf(CrossHdr, sizeof(CrossHdr), "OBJECT CROSSING THE FRAME IN %.2g s \xC2\xB7 4\xC3\x97 ZOOM",
                    0.25f / std::max(0.05f, Instance.VelocityScale));
                WorkspaceAppearance::ConstructTruncatedText(Surface, FontWeightClass::Regular, { RX, Well.Y + 72.0f }, RW + 8.0f, 7.3f, InspectorMetrics::DimInk, CrossHdr);

                const Rectangle2D TrackBox { RX, Well.Y + 85.0f, RW, 38.0f };
                Surface.FillRectangle(TrackBox, ColorRgba{ 17u, 17u, 19u, 255u }, 7.0f);
                Surface.StrokeRectangle(TrackBox, ColorRgba{ 255u, 255u, 255u, 15u }, 7.0f, 1.0f);

                const float StreakPx = (StreakPct / 25.0f) * TrackBox.Width;
                if (Instance.CameraMotionEnabled)
                {
                    for (int Ti = 0; Ti < 8; ++Ti)
                    {
                        const float TX0 = TrackBox.X + 9.0f + static_cast<float>(Ti) * ((TrackBox.Width - 22.0f) / 7.5f);
                        const float TLen = std::clamp(StreakPx * 0.34f, 2.0f, 12.0f);
                        Surface.StrokeLine({ TX0, TrackBox.Bottom() - 6.0f }, { TX0 + TLen, TrackBox.Bottom() - 6.0f },
                            ColorRgba{ 92u, 92u, 96u, 210u }, 1.8f);
                    }
                }

                const float BallX = TrackBox.X + TrackBox.Width * 0.62f;
                const float BallY = TrackBox.Y + 18.0f;
                if (Instance.ObjectMotionEnabled)
                {
                    if (StreakPx > 1.0f)
                    {
                        constexpr int Segs = 12;
                        const float SegW   = StreakPx / static_cast<float>(Segs);
                        for (int Si = 0; Si < Segs; ++Si)
                        {
                            const float T = static_cast<float>(Si + 1) / static_cast<float>(Segs);
                            Surface.FillRectangle(
                                { BallX - StreakPx + static_cast<float>(Si) * SegW, BallY - 5.5f, SegW + 1.0f, 11.0f },
                                ColorRgba{ 245u, 176u, 79u, static_cast<uint8_t>(std::lround(T * 195.0f)) }, 4.5f);
                        }
                        for (uint32_t Si = 0u; Si < Samples; ++Si)
                        {
                            const float SX = BallX - StreakPx + StreakPx * (static_cast<float>(Si) / static_cast<float>(std::max(1u, Samples - 1u)));
                            Surface.FillCircle({ SX, BallY }, 1.15f, ColorRgba{ 255u, 255u, 255u, 185u });
                        }
                    }
                    Surface.FillCircle({ BallX, BallY }, 5.8f, ColorRgba{ 242u, 242u, 244u, 255u });
                }
                else
                {
                    Surface.FillCircle({ BallX, BallY }, 5.8f, ColorRgba{ 150u, 150u, 154u, 255u });
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TrackBox.X + 8.0f, BallY - 4.0f }, 8.0f, InspectorMetrics::MutedInk, "object motion off");
                }

                if (Clamped)
                {
                    const float ClampX = BallX - StreakPx;
                    for (float DY = TrackBox.Y + 3.0f; DY < TrackBox.Bottom() - 3.0f; DY += 4.0f)
                    {
                        Surface.StrokeLine({ ClampX, DY }, { ClampX, std::min(TrackBox.Bottom() - 3.0f, DY + 2.0f) },
                            ColorRgba{ 255u, 140u, 122u, 225u }, 1.1f);
                    }
                }

                char SamplesFoot[64]{};
                std::snprintf(SamplesFoot, sizeof(SamplesFoot), "%u samples along the streak%s",
                    Samples, Clamped ? " \xC2\xB7 capped by Max blur" : "");
                const float SfW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.5f, SamplesFoot);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { TrackBox.Right() - SfW, TrackBox.Bottom() + 4.5f }, 7.5f, InspectorMetrics::MutedInk, SamplesFoot);

                // 3 KPI tiles: EXPOSURE | STREAK · CAPPED / STREAK WIDTH | SAMPLES
                const float KpiY   = Well.Bottom() + 10.0f;
                const float KpiGap = 8.0f;
                const float KpiW   = std::floor((BodyW - KpiGap * 2.0f) / 3.0f);
                char ExpTile[24]{}, StrTile[24]{}, SmpTile[16]{};
                if (Exposure > 1.0e-5f) std::snprintf(ExpTile, sizeof(ExpTile), "1/%ld s", std::max(1l, std::lround(1.0f / Exposure)));
                else                    std::snprintf(ExpTile, sizeof(ExpTile), "Closed");
                std::snprintf(StrTile, sizeof(StrTile), "%.1f%%", StreakPct);
                std::snprintf(SmpTile, sizeof(SmpTile), "%u", Samples);

                const std::array<std::pair<const char*, const char*>, 3u> Kpis = {{
                    { "EXPOSURE", ExpTile },
                    { Clamped ? "STREAK \xC2\xB7 CAPPED" : "STREAK WIDTH", StrTile },
                    { "SAMPLES",  SmpTile },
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
                    "%.0f\xC2\xB0 shutter at %.0f fps \xC2\xB7 drag to change the shutter angle. Diagram of the authored values; not the native renderer.",
                    AngleDeg, RateFps);
                (void)InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, BodyX, KpiY + 59.0f, BodyW, 10.2f, 14.0f, InspectorMetrics::MutedInk, CapLine);
                Y = StudyCard.Bottom() + InspectorMetrics::SectionGap;

                // 2. Quick controls ("3 / 3 on": Enabled, Object motion, Camera motion)
                const std::array<InspectorQuickSwitchSpec, 3u> Quick = {{
                    { "Enabled",       InspectorSwitchSymbol::Eye,         Entry.VisibilityEnabled && Instance.Enabled, false },
                    { "Object motion", InspectorSwitchSymbol::MotionTrack, Instance.ObjectMotionEnabled,                false },
                    { "Camera motion", InspectorSwitchSymbol::Orbit,       Instance.CameraMotionEnabled,                false },
                }};
                int32_t Clicked = -1;
                Y = InspectorPrimitives::ConstructQuickSwitchSection(Surface, PageLeftX, Y, InnerWidth, Quick, PageInput, Clicked);
                if (Clicked == 0)
                {
                    const bool Next         = !(Entry.VisibilityEnabled && Instance.Enabled);
                    Entry.VisibilityEnabled = Next;
                    Instance.Enabled        = Next;
                    OutMutated              = true;
                }
                else if (Clicked == 1) { Instance.ObjectMotionEnabled = !Instance.ObjectMotionEnabled; OutMutated = true; }
                else if (Clicked == 2) { Instance.CameraMotionEnabled = !Instance.CameraMotionEnabled; OutMutated = true; }

                // 3. Interactive Tags ("camera", "effect") & Notes cards
                Y = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, Y, InnerWidth, Instance.Tags, PageInput, OutMutated);
                Y = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, Y, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return Y;
            }

            // ── TAB 2: SETTINGS ──────────────────────────────────────────────────────────
            // 1. Shutter card (h = 237 matching tab-2-settings-metrics.json)
            const Rectangle2D ShutCard { PageLeftX, Y, InnerWidth, 237.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, ShutCard, "Shutter");
            float SY = ShutCard.Y + 68.0f;
            SY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, SY, BodyW, 8201u, "Shutter angle", "\xC2\xB0", "%.0f", 0.0f, 360.0f, Instance.ShutterAngleDegrees, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructSelectFieldRow(
                Surface, BodyX, SY, BodyW, "Reference rate", FpsNames, Instance.FrameRateIndex, PageInput, OutMutated);
            Y = ShutCard.Bottom() + InspectorMetrics::SectionGap;

            // 2. Quality card (h = 235: Max blur % width, Samples)
            const Rectangle2D QualCard { PageLeftX, Y, InnerWidth, 235.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, QualCard, "Quality");
            float QY    = QualCard.Y + 68.0f;
            bool  MaxCh = false;
            QY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, QY, BodyW, 8202u, "Max blur", "% width", "%.2g", 0.0f, 15.0f, Instance.MaxBlurPercentWidth, ActiveDragId, PageInput, MaxCh);
            if (MaxCh)
            {
                Instance.MaxSampleRadiusPx = std::clamp(Instance.MaxBlurPercentWidth * 4.0f, 2.0f, 48.0f);
                OutMutated                 = true;
            }
            float SmpF  = static_cast<float>(Samples);
            bool  SmpCh = false;
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, QY, BodyW, 8203u, "Samples", "", "%.0f", 2.0f, 32.0f, SmpF, ActiveDragId, PageInput, SmpCh);
            if (SmpCh)
            {
                Instance.SampleCount = static_cast<uint32_t>(std::clamp(std::lround(SmpF), 2l, 32l));
                OutMutated           = true;
            }
            Y = QualCard.Bottom() + InspectorMetrics::SectionGap;

            // 3. Preview card (h = 163: Preview speed x)
            const Rectangle2D PrevCard { PageLeftX, Y, InnerWidth, 163.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, PrevCard, "Preview");
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, PrevCard.Y + 68.0f, BodyW, 8204u,
                "Preview speed", "\xC3\x97", "%.2g", 0.0f, 2.0f, Instance.VelocityScale, ActiveDragId, PageInput, OutMutated);
            return PrevCard.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
