/*============================================================================================================================================
                                                         LOCALCLOUDINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Local Cloud Inspector (4 tabs: Overview, Coverage, Layer, Body)

#include "Engine/Editor/Inspectors/LocalCloudInspector.h"
#include "Engine/Editor/Inspectors/CloudInspector.h"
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

void ConstructResetArrowGlyph(PixelSpace& Surface, Point2D Center, ColorRgba Ink) noexcept
{
    constexpr int Segs = 12;
    const float R = 4.2f;
    for (int I = 0; I < Segs; ++I)
    {
        const float A0 = (-0.55f + static_cast<float>(I) / static_cast<float>(Segs) * 1.65f) * Frontier::Constants::PiFloat;
        const float A1 = (-0.55f + static_cast<float>(I + 1) / static_cast<float>(Segs) * 1.65f) * Frontier::Constants::PiFloat;
        Surface.StrokeLine(
            { Center.X + std::cos(A0) * R, Center.Y + std::sin(A0) * R },
            { Center.X + std::cos(A1) * R, Center.Y + std::sin(A1) * R },
            Ink, 1.35f);
    }
    const float TipA = -0.55f * Frontier::Constants::PiFloat;
    const Point2D Tip { Center.X + std::cos(TipA) * R, Center.Y + std::sin(TipA) * R };
    Surface.StrokeLine(Tip, { Tip.X + 2.8f, Tip.Y + 0.3f }, Ink, 1.35f);
    Surface.StrokeLine(Tip, { Tip.X + 0.5f, Tip.Y + 2.8f }, Ink, 1.35f);
}

void ConstructCompactNumberCell(
    PixelSpace& Surface, Rectangle2D Box, uint32_t DragId,
    float MinVal, float MaxVal, float StepPerPx,
    float& InOutVal, uint32_t& ActiveDragId, const PaneInputReading& Input, bool& OutMutated) noexcept
{
    const Point2D Cursor { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    const bool Hovered = Box.Contains(Cursor);
    if (Hovered && Input.PrimaryPointer.Pressed) ActiveDragId = DragId;
    if (ActiveDragId == DragId)
    {
        if (Input.PrimaryPointer.Down)
        {
            if (std::fabs(Input.PointerDeltaX) > 0.01f)
            {
                const float Next = std::clamp(std::round(InOutVal + Input.PointerDeltaX * StepPerPx), MinVal, MaxVal);
                if (std::fabs(Next - InOutVal) > 1.0e-4f)
                {
                    InOutVal   = Next;
                    OutMutated = true;
                }
            }
        }
        else
        {
            ActiveDragId = 0u;
        }
    }

    const bool Active = (ActiveDragId == DragId);
    Surface.FillRectangle(Box, ColorRgba{ 14u, 15u, 16u, 255u }, 9.0f);
    Surface.StrokeRectangle(Box, Active ? ColorRgba{ 144u, 182u, 218u, 180u } : ColorRgba{ 255u, 255u, 255u, 18u }, 9.0f, 1.0f);

    char ValBuf[24]{};
    std::snprintf(ValBuf, sizeof(ValBuf), "%.0f", std::round(InOutVal));
    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.4f, ValBuf);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { Box.Center().X - VW * 0.5f, Box.Y + 8.5f }, 11.4f,
        ColorRgba{ 234u, 236u, 238u, 255u }, ValBuf);
}

} // namespace

float LocalCloudInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, LocalCloudInstanceData& Instance,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 4u> Pages = {{ "Overview", "Coverage", "Layer", "Body" }};
    const float PageTopY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    auto& Vol = Instance.Volume;
    Vol.LocalEnabled = Entry.VisibilityEnabled;
    if (!ProbeInitialized)
    {
        DensityProbeAltitudeM = Vol.VolumeCenterMeters.Z;
        ProbeInitialized      = true;
    }

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, PageTopY, InnerWidth, 4u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIdx, float PageLeftX, const PaneInputReading& PageInput) -> float
        {
            float CursorY = PageTopY;
            const float PadX  = 25.0f;
            const float BodyX = PageLeftX + PadX;
            const float BodyW = InnerWidth - PadX * 2.0f;
            const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };

            float BaseMeters      = Vol.VolumeCenterMeters.Z - Vol.HalfExtentMeters.Z;
            const float Thickness = std::max(1.0f, Vol.HalfExtentMeters.Z * 2.0f);

            if (PageIdx == 0u)
            {
                CloudVisualPrimitives::UpdateSwathPreview(SwathPreview, Vol.CloudFraction, Vol.ExtinctionMultiplier, true);
                CloudVisualPrimitives::ConstructOverviewInstruments(
                    Surface, PageLeftX, CursorY, InnerWidth, SwathPreview,
                    Vol.CloudFraction, Vol.ExtinctionMultiplier, BaseMeters, 1.0f,
                    true, 6600u, ActiveDragId, PageInput, OutMutated);

                const std::array<InspectorQuickSwitchSpec, 1u> Quick = {{
                    { "Enabled", InspectorSwitchSymbol::Cloud, Entry.VisibilityEnabled, false },
                }};
                int32_t Clicked = -1;
                CursorY = InspectorPrimitives::ConstructWorldPresenceQuickControls(
                    Surface, PageLeftX, CursorY, InnerWidth, Quick, PageInput, Clicked);
                if (Clicked == 0)
                {
                    Entry.VisibilityEnabled = !Entry.VisibilityEnabled;
                    Vol.LocalEnabled        = Entry.VisibilityEnabled;
                    OutMutated              = true;
                }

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
                CloudVisualPrimitives::ConstructCoverageHistogramCard(
                    Surface, PageLeftX, CursorY, InnerWidth,
                    Vol.CloudFraction, 6605u, ActiveDragId, PageInput, OutMutated);

                const Rectangle2D SliderCard { PageLeftX, CursorY, InnerWidth, 70.0f };
                Surface.FillRectangle(SliderCard, ColorRgba{ 27u, 27u, 27u, 255u }, InspectorMetrics::SectionRadius);
                (void)InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, PageLeftX + 16.0f, SliderCard.Y + 10.0f, InnerWidth - 32.0f, 6601u,
                    "Coverage", "", "%.2g", 0.0f, 1.0f, Vol.CloudFraction, ActiveDragId, PageInput, OutMutated);
                return SliderCard.Bottom() + InspectorMetrics::SectionGap;
            }

            if (PageIdx == 2u)
            {
                const float BottomM = std::min(0.0f, std::floor((BaseMeters - Thickness * 0.25f) / 100.0f) * 100.0f);
                const float DomainM = std::max(400.0f, std::ceil(((BaseMeters - BottomM + Thickness) * 1.25f) / 500.0f) * 500.0f);
                CloudVisualPrimitives::UpdateDeckSectionPreview(
                    DeckPreview, BaseMeters, Thickness, BottomM, DomainM, Vol.ExtinctionMultiplier);

                // Card 1: Cloud base (h = 346)
                const Rectangle2D BaseCard { PageLeftX, CursorY, InnerWidth, 346.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, BaseCard, "Cloud base");

                char BaseKm[16]{};
                std::snprintf(BaseKm, sizeof(BaseKm), "%.2f", BaseMeters / 1000.0f);
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, BaseCard.Y + 65.0f, BaseKm, "km", nullptr, 36.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, BaseCard.Y + 118.0f }, 11.4f, InspectorMetrics::MutedInk, "Lower bound \xC2\xB7 centre Z - half height");

                const Rectangle2D DeckBox { BodyX, BaseCard.Y + 148.0f, BodyW, 176.0f };
                bool BaseDragged = false;
                CloudVisualPrimitives::ConstructDeckSectionOverlay(
                    Surface, DeckBox, DeckPreview, BaseMeters, Thickness,
                    true, -100000.0f, 100000.0f, 6606u, ActiveDragId, PageInput, BaseDragged);
                if (BaseDragged)
                {
                    Vol.VolumeCenterMeters.Z = std::clamp(BaseMeters + Vol.HalfExtentMeters.Z, -100000.0f, 100000.0f);
                    OutMutated               = true;
                }
                CursorY = BaseCard.Bottom() + InspectorMetrics::SectionGap;

                // Card 2: Layer thickness (h = 504)
                const Rectangle2D ThickCard { PageLeftX, CursorY, InnerWidth, 504.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, ThickCard, "Layer thickness");

                char ThickKm[16]{};
                std::snprintf(ThickKm, sizeof(ThickKm), "%.2f", Thickness / 1000.0f);
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, ThickCard.Y + 65.0f, ThickKm, "km", nullptr, 36.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, ThickCard.Y + 118.0f }, 11.4f, InspectorMetrics::MutedInk, "Bounded depth \xC2\xB7 twice half height");

                const float MarginM = std::max(20.0f, Thickness * 0.5f);
                const float DomMin  = BaseMeters - MarginM;
                const float DomMax  = BaseMeters + Thickness + MarginM;
                DensityProbeAltitudeM = std::clamp(DensityProbeAltitudeM, DomMin, DomMax);
                const float PeakDen = Vol.LocalEnabled ? (Vol.ExtinctionMultiplier * Vol.CloudFraction) : 0.0f;

                const std::array<InspectorPrimitives::InspectorLivePlotSeries, 1u> Series = {{
                    {
                        "Density study",
                        ColorRgba{ 176u, 195u, 206u, 255u },
                        [BaseMeters, Thickness, PeakDen](float AltM) noexcept -> float
                        {
                            if (AltM < BaseMeters || AltM > BaseMeters + Thickness) return 0.0f;
                            const float S = std::sin(Frontier::Constants::PiFloat * (AltM - BaseMeters) / Thickness);
                            return PeakDen * S * S;
                        },
                    },
                }};
                bool ProbeMoved = false;
                (void)InspectorPrimitives::ConstructLivePlot(
                    Surface, BodyX, ThickCard.Y + 150.0f, BodyW, 6602u,
                    DomMin, DomMax, 0.0f, 4.0f, Series, DensityProbeAltitudeM,
                    "m Z", "\xC3\x97",
                    "Drag to sample an illustrative unlit vertical envelope: density \xC3\x97 coverage \xC3\x97 sine\xC2\xB2. Uses actual base/centre and thickness; not native cloud-field sampling.",
                    ActiveDragId, PageInput, ProbeMoved);
                CursorY = ThickCard.Bottom() + InspectorMetrics::SectionGap;

                // Card 3: Local bounds (Transform WORLD SPACE + 3D CloudBounds wireframe + Min/Max/Size)
                const Rectangle2D BoundsCard { PageLeftX, CursorY, InnerWidth, 638.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, BoundsCard, "Local bounds");

                float TY = BoundsCard.Y + 68.0f;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY }, 12.2f, ColorRgba{ 234u, 236u, 238u, 255u }, "Transform");
                const float WSW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.6f, "WORLD SPACE");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - WSW, TY + 12.0f }, 8.6f, InspectorMetrics::DimInk, "WORLD SPACE");
                TY += 36.0f;

                const float LabelColW = 54.0f;
                const float CellGap   = 5.0f;
                const float CellW     = (BodyW - LabelColW - CellGap * 2.0f) / 3.0f;

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY }, 8.8f, InspectorMetrics::DimInk, "Component");
                const std::array<const char*, 3u> AxisNames = {{ "X", "Y", "Z" }};
                const std::array<ColorRgba, 3u>   AxisInks  = {{
                    ColorRgba{ 214u, 128u, 118u, 255u },
                    ColorRgba{ 148u, 192u, 146u, 255u },
                    ColorRgba{ 132u, 168u, 214u, 255u },
                }};
                for (uint32_t A = 0u; A < 3u; ++A)
                {
                    const float CX = BodyX + LabelColW + static_cast<float>(A) * (CellW + CellGap) + CellW * 0.5f - 3.5f;
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { CX, TY }, 9.5f, AxisInks[A], AxisNames[A]);
                }
                TY += 20.0f;

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY + 3.0f }, 10.6f, ColorRgba{ 226u, 228u, 230u, 255u }, "Centre");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY + 16.5f }, 8.6f, InspectorMetrics::DimInk, "m");
                ConstructCompactNumberCell(Surface, { BodyX + LabelColW + 0.0f * (CellW + CellGap), TY, CellW, 30.0f }, 6620u, -100000.0f, 100000.0f, 1.0f, Vol.VolumeCenterMeters.X, ActiveDragId, PageInput, OutMutated);
                ConstructCompactNumberCell(Surface, { BodyX + LabelColW + 1.0f * (CellW + CellGap), TY, CellW, 30.0f }, 6621u, -100000.0f, 100000.0f, 1.0f, Vol.VolumeCenterMeters.Y, ActiveDragId, PageInput, OutMutated);
                ConstructCompactNumberCell(Surface, { BodyX + LabelColW + 2.0f * (CellW + CellGap), TY, CellW, 30.0f }, 6622u, -100000.0f, 100000.0f, 1.0f, Vol.VolumeCenterMeters.Z, ActiveDragId, PageInput, OutMutated);
                TY += 38.0f;

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY + 3.0f }, 10.6f, ColorRgba{ 226u, 228u, 230u, 255u }, "Half Size");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY + 16.5f }, 8.6f, InspectorMetrics::DimInk, "m");
                ConstructCompactNumberCell(Surface, { BodyX + LabelColW + 0.0f * (CellW + CellGap), TY, CellW, 30.0f }, 6623u, 1.0f, 100000.0f, 1.0f, Vol.HalfExtentMeters.X, ActiveDragId, PageInput, OutMutated);
                ConstructCompactNumberCell(Surface, { BodyX + LabelColW + 1.0f * (CellW + CellGap), TY, CellW, 30.0f }, 6624u, 1.0f, 100000.0f, 1.0f, Vol.HalfExtentMeters.Y, ActiveDragId, PageInput, OutMutated);
                ConstructCompactNumberCell(Surface, { BodyX + LabelColW + 2.0f * (CellW + CellGap), TY, CellW, 30.0f }, 6625u, 1.0f, 100000.0f, 1.0f, Vol.HalfExtentMeters.Z, ActiveDragId, PageInput, OutMutated);
                TY += 40.0f;

                // Two side-by-side reset pills: "↺ Centre" and "↺ Half Size"
                const float BtnGap = 8.0f;
                const float BtnW   = (BodyW - BtnGap) * 0.5f;
                const Rectangle2D ResetCentreBtn { BodyX, TY, BtnW, 28.0f };
                const Rectangle2D ResetHalfBtn   { BodyX + BtnW + BtnGap, TY, BtnW, 28.0f };
                for (int B = 0; B < 2; ++B)
                {
                    const Rectangle2D& R = (B == 0) ? ResetCentreBtn : ResetHalfBtn;
                    const char* Lbl = (B == 0) ? "Centre" : "Half Size";
                    const bool Hov  = R.Contains(Cursor);
                    Surface.FillRectangle(R, Hov ? ColorRgba{ 36u, 38u, 40u, 255u } : ColorRgba{ 26u, 27u, 28u, 255u }, 14.0f);
                    Surface.StrokeRectangle(R, ColorRgba{ 255u, 255u, 255u, 20u }, 14.0f, 1.0f);
                    const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.6f, Lbl);
                    const float StartX = R.Center().X - (LW + 14.0f) * 0.5f;
                    ConstructResetArrowGlyph(Surface, { StartX + 4.0f, R.Center().Y }, ColorRgba{ 218u, 222u, 226u, 255u });
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { StartX + 14.0f, R.Y + 7.5f }, 10.6f, ColorRgba{ 226u, 228u, 230u, 255u }, Lbl);
                }
                if (ResetCentreBtn.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
                {
                    Vol.VolumeCenterMeters = { -100.0f, 260.0f, 130.0f };
                    OutMutated             = true;
                }
                if (ResetHalfBtn.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
                {
                    Vol.HalfExtentMeters = { 100.0f, 100.0f, 50.0f };
                    OutMutated           = true;
                }
                TY += 38.0f;

                TY = InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, BodyX, TY, BodyW, 9.5f, 13.5f, InspectorMetrics::DimInk,
                    "Type or drag values \xC2\xB7 Shift for precision. Browser transform draft; native scene unchanged.");
                TY += 6.0f;

                // Exact LiveGraph.jsx CloudBounds isometric 3D wireframe (viewBox 340 x 230)
                const Rectangle2D PlotBox { BodyX, TY, BodyW, 156.0f };
                const float SX = PlotBox.Width / 340.0f;
                const float SY = PlotBox.Height / 230.0f;
                static constexpr float Basis[3][2] = {
                    {  0.70710678f,  0.40824829f },
                    { -0.70710678f,  0.40824829f },
                    {  0.0f,        -0.81649658f },
                };
                const std::array<float, 3u> HalfArr = {{ Vol.HalfExtentMeters.X, Vol.HalfExtentMeters.Y, Vol.HalfExtentMeters.Z }};
                const float MaxHalf  = std::max({ 1.0f, HalfArr[0], HalfArr[1], HalfArr[2] });
                const float IsoScale = 85.0f / MaxHalf;
                auto ProjectIso = [&](float PX, float PY, float PZ) noexcept -> Point2D
                {
                    const float VX = 170.0f + (PX * Basis[0][0] + PY * Basis[1][0] + PZ * Basis[2][0]) * IsoScale;
                    const float VY = 105.0f + (PX * Basis[0][1] + PY * Basis[1][1] + PZ * Basis[2][1]) * IsoScale;
                    return { PlotBox.X + VX * SX, PlotBox.Y + VY * SY };
                };

                std::array<Point2D, 8u> Verts{};
                for (uint32_t I = 0u; I < 8u; ++I)
                {
                    Verts[I] = ProjectIso(
                        HalfArr[0] * ((I & 1u) ? 1.0f : -1.0f),
                        HalfArr[1] * ((I & 2u) ? 1.0f : -1.0f),
                        HalfArr[2] * ((I & 4u) ? 1.0f : -1.0f));
                }
                for (uint32_t I = 0u; I < 8u; ++I)
                {
                    for (uint32_t A = 0u; A < 3u; ++A)
                    {
                        if ((I & (1u << A)) == 0u)
                        {
                            Surface.StrokeLine(Verts[I], Verts[I | (1u << A)], ColorRgba{ 158u, 185u, 215u, 235u }, 1.25f);
                        }
                    }
                }

                // 3 colored interactive resize handles (+X coral, +Y sage, +Z sky)
                const std::array<ColorRgba, 3u> HandleFills = {{
                    ColorRgba{ 203u, 136u, 127u, 255u },
                    ColorRgba{ 153u, 187u, 150u, 255u },
                    ColorRgba{ 144u, 182u, 218u, 255u },
                }};
                for (uint32_t A = 0u; A < 3u; ++A)
                {
                    const Point2D HP = ProjectIso(
                        A == 0u ? HalfArr[0] : 0.0f,
                        A == 1u ? HalfArr[1] : 0.0f,
                        A == 2u ? HalfArr[2] : 0.0f);
                    const uint32_t Hid = 6630u + A;
                    const float Dist = std::hypot(Cursor.X - HP.X, Cursor.Y - HP.Y);
                    if (Dist <= 11.0f && PageInput.PrimaryPointer.Pressed)
                    {
                        ActiveDragId        = Hid;
                        BoundsDragStart     = Cursor;
                        BoundsDragOriginVal = HalfArr[A];
                        BoundsDragScale     = IsoScale * SX;
                    }
                    if (ActiveDragId == Hid)
                    {
                        if (PageInput.PrimaryPointer.Down)
                        {
                            const float DX = Cursor.X - BoundsDragStart.X;
                            const float DY = Cursor.Y - BoundsDragStart.Y;
                            const float B2 = Basis[A][0] * Basis[A][0] + Basis[A][1] * Basis[A][1];
                            const float Proj = (DX * Basis[A][0] + DY * Basis[A][1]) / std::max(0.01f, B2 * BoundsDragScale);
                            float& TargetH = (A == 0u) ? Vol.HalfExtentMeters.X : (A == 1u ? Vol.HalfExtentMeters.Y : Vol.HalfExtentMeters.Z);
                            const float NextH = std::clamp(std::round(BoundsDragOriginVal + Proj), 1.0f, 100000.0f);
                            if (std::fabs(NextH - TargetH) > 0.5f)
                            {
                                TargetH    = NextH;
                                OutMutated = true;
                            }
                        }
                        else
                        {
                            ActiveDragId = 0u;
                        }
                    }

                    Surface.FillCircle(HP, 6.8f, HandleFills[A]);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { HP.X + 9.5f, HP.Y - 4.5f }, 9.0f,
                        InspectorMetrics::MutedInk, AxisNames[A]);
                }
                TY = PlotBox.Bottom() + 4.0f;

                TY = InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, BodyX, TY, BodyW, 9.8f, 14.0f, InspectorMetrics::MutedInk,
                    "Drag the X / Y / Z handles to resize \xC2\xB7 arrow keys \xC2\xB1" "1 m \xC2\xB7 auto-fit, Z up.");
                TY += 8.0f;

                const float MinX = Vol.VolumeCenterMeters.X - Vol.HalfExtentMeters.X;
                const float MinY = Vol.VolumeCenterMeters.Y - Vol.HalfExtentMeters.Y;
                const float MinZ = Vol.VolumeCenterMeters.Z - Vol.HalfExtentMeters.Z;
                const float MaxX = Vol.VolumeCenterMeters.X + Vol.HalfExtentMeters.X;
                const float MaxY = Vol.VolumeCenterMeters.Y + Vol.HalfExtentMeters.Y;
                const float MaxZ = Vol.VolumeCenterMeters.Z + Vol.HalfExtentMeters.Z;

                const auto DrawBoundsRow = [&](const char* RowName, float VX, float VY, float VZ)
                {
                    Surface.StrokeLine({ BodyX, TY - 5.0f }, { BodyX + BodyW, TY - 5.0f }, ColorRgba{ 255u, 255u, 255u, 14u }, 1.0f);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY + 2.0f }, 10.2f, InspectorMetrics::MutedInk, RowName);
                    char ValBuf[64]{};
                    std::snprintf(ValBuf, sizeof(ValBuf), "%.0f / %.0f / %.0f", std::round(VX), std::round(VY), std::round(VZ));
                    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.6f, ValBuf);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - VW, TY + 2.0f }, 10.6f, ColorRgba{ 226u, 228u, 230u, 255u }, ValBuf);
                    TY += 26.0f;
                };
                DrawBoundsRow("Min \xC2\xB7 m",  MinX, MinY, MinZ);
                DrawBoundsRow("Max \xC2\xB7 m",  MaxX, MaxY, MaxZ);
                DrawBoundsRow("Size \xC2\xB7 m", Vol.HalfExtentMeters.X * 2.0f, Vol.HalfExtentMeters.Y * 2.0f, Vol.HalfExtentMeters.Z * 2.0f);

                CursorY = BoundsCard.Bottom() + InspectorMetrics::SectionGap;

                // Card 4: Shape (h = 381: Shape Box/Prism + Prism sides + Yaw + Edge softness)
                const Rectangle2D ShapeCard { PageLeftX, CursorY, InnerWidth, 381.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, ShapeCard, "Shape");

                float SY2 = ShapeCard.Y + 70.0f;
                static constexpr std::array<const char*, 2u> ShapeChoices = {{ "Box", "Prism" }};
                uint32_t ShapeIdx = std::min(1u, Instance.ShapeChoiceIndex);
                bool ShapeChanged = false;
                SY2 = InspectorPrimitives::ConstructSelectFieldRow(
                    Surface, BodyX, SY2, BodyW, "Shape", ShapeChoices, ShapeIdx, PageInput, ShapeChanged);
                if (ShapeChanged)
                {
                    Instance.ShapeChoiceIndex = ShapeIdx;
                    Vol.Shape = (ShapeIdx == 1u)
                        ? GeometricRaster::AtmosphericVolumeShape::Prism
                        : GeometricRaster::AtmosphericVolumeShape::Box;
                    OutMutated = true;
                }

                float SidesF = static_cast<float>(std::clamp(Vol.PrismSides, 3u, 12u));
                bool SidesChanged = false;
                SY2 = InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, SY2, BodyW, 6607u, "Prism sides", "", "%.0f", 3.0f, 12.0f,
                    SidesF, ActiveDragId, PageInput, SidesChanged, ShapeIdx != 1u);
                if (SidesChanged && ShapeIdx == 1u)
                {
                    Vol.PrismSides = static_cast<uint32_t>(std::clamp(std::lround(SidesF), 3l, 12l));
                    OutMutated     = true;
                }

                SY2 = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY2, BodyW, 6603u, "Yaw",           "deg", "%.0f", 0.0f, 360.0f, Vol.YawDegrees,   ActiveDragId, PageInput, OutMutated);
                (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY2, BodyW, 6604u, "Edge softness", "",    "%.2g", 0.0f,   1.0f, Vol.EdgeSoftness, ActiveDragId, PageInput, OutMutated);
                return ShapeCard.Bottom() + InspectorMetrics::SectionGap;
            }

            // PageIdx == 3u: BODY — Cloud body (h = 307)
            const Rectangle2D S { PageLeftX, CursorY, InnerWidth, 307.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, S, "Cloud body");

            float FY = S.Y + 70.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6610u, "Density",       "x", "%.2g",  0.0f,   4.0f, Vol.ExtinctionMultiplier,     ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6611u, "Feature Scale", "m", "%.0f",  5.0f, 300.0f, Vol.FeatureScaleMeters,       ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6612u, "Anisotropy",   "",  "%.2g", -0.8f,   0.9f, Vol.ForwardScatterAnisotropy, ActiveDragId, PageInput, OutMutated);
            return S.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
