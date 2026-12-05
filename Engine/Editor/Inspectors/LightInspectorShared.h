/*============================================================================================================================================
                                                        LIGHTINSPECTORSHARED.H
============================================================================================================================================*/
// 🧩 Shared 1:1 Project Zero visual building blocks for the 7 Direct Light Inspectors (x=14, w=312 dark luminaire cards)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace Frontier::LightUi
{

inline constexpr ColorRgba CardFill     { 24u, 24u, 25u, 255u };
inline constexpr ColorRgba CardBorder   { 255u, 255u, 255u, 22u };
inline constexpr ColorRgba TileFill     { 29u, 29u, 31u, 255u };
inline constexpr ColorRgba TileBorder   { 255u, 255u, 255u, 18u };
inline constexpr ColorRgba DividerInk   { 255u, 255u, 255u, 18u };

inline void ConstructDarkLuminaireCard(PixelSpace& Surface, const Rectangle2D& Card) noexcept
{
    Surface.FillRectangle(Card, CardFill, InspectorMetrics::SectionRadius);
    Surface.StrokeRectangle(Card, CardBorder, InspectorMetrics::SectionRadius, 1.0f);
}

inline void FormatWithCommas(double Value, char* OutBuf, std::size_t BufSize) noexcept
{
    const long long Whole = static_cast<long long>(std::llround(std::floor(Value + 1e-6)));
    if (Whole >= 1000)
    {
        std::snprintf(OutBuf, BufSize, "%lld,%03lld", Whole / 1000, Whole % 1000);
    }
    else
    {
        std::snprintf(OutBuf, BufSize, "%lld", Whole);
    }
}

// 1:1 HTML two-tone giant luminaire figure: white whole digits + muted ".0" + small unit
inline float ConstructGiantMetric(
    PixelSpace& Surface, float X, float Y,
    double Value, const char* Unit, const char* Caption) noexcept
{
    char WholeBuf[32]{};
    FormatWithCommas(Value, WholeBuf, sizeof(WholeBuf));
    const int DecDigit = static_cast<int>(std::llround((Value - std::floor(Value + 1e-6)) * 10.0)) % 10;
    char DecBuf[8]{};
    std::snprintf(DecBuf, sizeof(DecBuf), ".%d", std::max(0, DecDigit));

    constexpr float BigPx  = 44.0f;
    constexpr float UnitPx = 15.0f;
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { X, Y }, BigPx, ColorRgba{ 244u, 244u, 244u, 255u }, WholeBuf);
    const float W1 = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, BigPx, WholeBuf);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { X + W1 + 1.0f, Y }, BigPx, ColorRgba{ 126u, 126u, 130u, 255u }, DecBuf);
    const float W2 = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, BigPx, DecBuf);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { X + W1 + W2 + 8.0f, Y + 23.0f }, UnitPx, InspectorMetrics::MutedInk, Unit);

    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { X, Y + 56.0f }, 11.4f, InspectorMetrics::MutedInk, Caption);
    return Y + 82.0f;
}

inline float ComputeOverviewPreviewHeight(float BodyW) noexcept
{
    return std::clamp(std::round(BodyW * (320.0f / 444.0f)), 176.0f, 218.0f);
}

inline float ComputeOverviewCardHeight(float ImgHeight, uint32_t InlineScalarCount) noexcept
{
    // 196 header/metric/summary + ImgHeight + 24 gap + 132 study tiles/divider + 28 group title + N*64 scalars + 46 tint row + 18 bottom pad
    return 196.0f + ImgHeight + 24.0f + 132.0f + 28.0f + static_cast<float>(InlineScalarCount) * 64.0f + 64.0f;
}

// Source study 2-tile KPI row + divider + group subheading inside the Overview hero card
inline float ConstructStudyTilesAndGroupHeading(
    PixelSpace& Surface, float BodyX, float Y, float BodyW,
    const char* StudyCaption,
    const char* LeftLabel,  const char* LeftValue,
    const char* RightLabel, const char* RightValue,
    const char* GroupHeading) noexcept
{
    WorkspaceAppearance::ConstructTruncatedText(
        Surface, FontWeightClass::Regular, { BodyX, Y }, BodyW, 10.2f, InspectorMetrics::DimInk, StudyCaption);
    const float TileY = Y + 18.0f;
    const float Gap   = 8.0f;
    const float TileW = std::floor((BodyW - Gap) * 0.5f);
    const float TileH = 82.0f;
    const float ValPx = (TileW < 128.0f) ? 18.0f : 20.5f;

    const auto DrawTile = [&](float TX, const char* Lbl, const char* Val)
    {
        const Rectangle2D T { TX, TileY, TileW, TileH };
        Surface.FillRectangle(T, TileFill, InspectorMetrics::QuickTileRadius);
        Surface.StrokeRectangle(T, TileBorder, InspectorMetrics::QuickTileRadius, 1.0f);
        WorkspaceAppearance::ConstructTruncatedText(
            Surface, FontWeightClass::Regular, { T.X + 12.0f, T.Y + 11.0f }, T.Width - 22.0f, 10.2f, InspectorMetrics::DimInk, Lbl);
        WorkspaceAppearance::ConstructTruncatedText(
            Surface, FontWeightClass::Regular, { T.X + 12.0f, T.Y + 42.0f }, T.Width - 22.0f, ValPx, ColorRgba{ 244u, 244u, 244u, 255u }, Val);
    };
    DrawTile(BodyX, LeftLabel, LeftValue);
    DrawTile(BodyX + TileW + Gap, RightLabel, RightValue);

    const float DivY = TileY + TileH + 16.0f;
    Surface.StrokeLine({ BodyX, DivY }, { BodyX + BodyW, DivY }, DividerInk, 1.0f);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { BodyX, DivY + 14.0f }, 11.6f, InspectorMetrics::MutedInk, GroupHeading);
    return DivY + 42.0f;
}

// Tab 1 bottom 4 Project Zero cards: Scene participation (FLAGS) + Quick controls (Visible) + Tags + Notes
inline float ConstructOverviewBottomCards(
    PixelSpace& Surface, float WideX, float CursorY, float WideW,
    OutlinerRecordEntry& Entry,
    bool* OptionalCastShadows,
    bool& InOutHelperFlag, const char* HelperLabel,
    std::vector<std::string>& Tags,
    std::vector<InspectorNoteCardItem>& NoteCards,
    const PaneInputReading& Input, bool& OutMutated) noexcept
{
    const float PadX  = std::clamp(WideW * 0.065f, 14.0f, 22.0f);
    const float BodyX = WideX + PadX;
    const float BodyW = std::max(100.0f, WideW - PadX * 2.0f);

    const float PartH = (OptionalCastShadows != nullptr) ? 132.0f : 94.0f;
    const Rectangle2D PartCard { WideX, CursorY, WideW, PartH };
    ConstructDarkLuminaireCard(Surface, PartCard);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, PartCard.Y + 22.0f }, 14.8f, InspectorMetrics::HeadingInk, "Scene participation");
    const float FW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.2f, "FLAGS");
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - FW, PartCard.Y + 26.0f }, 9.2f, InspectorMetrics::DimInk, "FLAGS");

    float PY = PartCard.Y + 56.0f;
    if (OptionalCastShadows != nullptr)
    {
        PY = InspectorPrimitives::ConstructToggleFieldRow(Surface, BodyX, PY, BodyW, "Cast shadows", *OptionalCastShadows, Input, OutMutated);
    }
    (void)InspectorPrimitives::ConstructToggleFieldRow(Surface, BodyX, PY, BodyW, HelperLabel, InOutHelperFlag, Input, OutMutated);
    CursorY = PartCard.Bottom() + InspectorMetrics::SectionGap;

    const std::array<InspectorQuickSwitchSpec, 1u> Quick = {{
        { "Visible", InspectorSwitchSymbol::Eye, Entry.VisibilityEnabled, false },
    }};
    int32_t Clicked = -1;
    CursorY = InspectorPrimitives::ConstructQuickSwitchSection(Surface, WideX, CursorY, WideW, Quick, Input, Clicked);
    if (Clicked == 0)
    {
        Entry.VisibilityEnabled = !Entry.VisibilityEnabled;
        OutMutated              = true;
    }

    CursorY = InspectorPrimitives::ConstructInteractiveTagsCard(
        Surface, WideX, CursorY, WideW, Tags, Input, OutMutated);
    CursorY = InspectorPrimitives::ConstructInteractiveNotesCard(
        Surface, WideX, CursorY, WideW, NoteCards, Entry.AuthorNotes, Input, OutMutated);
    return CursorY;
}

inline void ConstructLightResetGlyph(PixelSpace& Surface, Point2D Center, ColorRgba Ink) noexcept
{
    constexpr int Segs = 12;
    const float R = 3.8f;
    for (int I = 0; I < Segs; ++I)
    {
        const float A0 = (-0.55f + static_cast<float>(I) / static_cast<float>(Segs) * 1.65f) * Frontier::Constants::PiFloat;
        const float A1 = (-0.55f + static_cast<float>(I + 1) / static_cast<float>(Segs) * 1.65f) * Frontier::Constants::PiFloat;
        Surface.StrokeLine(
            { Center.X + std::cos(A0) * R, Center.Y + std::sin(A0) * R },
            { Center.X + std::cos(A1) * R, Center.Y + std::sin(A1) * R },
            Ink, 1.25f);
    }
    const float TipA = -0.55f * Frontier::Constants::PiFloat;
    const Point2D Tip { Center.X + std::cos(TipA) * R, Center.Y + std::sin(TipA) * R };
    Surface.StrokeLine(Tip, { Tip.X + 2.5f, Tip.Y + 0.3f }, Ink, 1.25f);
    Surface.StrokeLine(Tip, { Tip.X + 0.4f, Tip.Y + 2.5f }, Ink, 1.25f);
}

// 1:1 Project Zero Tab 2 interactive "Transform / WORLD SPACE" card with reset buttons + footer
inline float ConstructTransformCard(
    PixelSpace& Surface, float WideX, float CursorY, float WideW,
    OutlinerRecordEntry& Entry, uint32_t& ActiveDragId,
    const PaneInputReading& Input, bool& OutMutated) noexcept
{
    const Rectangle2D Card { WideX, CursorY, WideW, 294.0f };
    ConstructDarkLuminaireCard(Surface, Card);
    const float PadX  = std::clamp(WideW * 0.065f, 14.0f, 22.0f);
    const float BodyX = WideX + PadX;
    const float BodyW = std::max(100.0f, WideW - PadX * 2.0f);
    const Point2D Cursor { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };

    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, Card.Y + 24.0f }, 16.0f, InspectorMetrics::HeadingInk, "Transform");
    const char* Tag = "WORLD SPACE";
    const float TagW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.2f, Tag);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - TagW, Card.Y + 28.0f }, 9.2f, InspectorMetrics::DimInk, Tag);

    const float HeaderY = Card.Y + 62.0f;
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, HeaderY }, 10.0f, InspectorMetrics::DimInk, "Component");
    const float Col0X = BodyX + 72.0f;
    const float ColGap = 6.0f;
    const float ColW = std::floor((BodyW - 72.0f - ColGap * 2.0f) / 3.0f);
    const std::array<std::pair<const char*, ColorRgba>, 3u> Axes = {{
        { "X", ColorRgba{ 216u, 118u, 114u, 255u } },
        { "Y", ColorRgba{ 126u, 186u, 132u, 255u } },
        { "Z", ColorRgba{ 124u, 152u, 212u, 255u } },
    }};
    for (uint32_t I = 0u; I < 3u; ++I)
    {
        const float CX = Col0X + static_cast<float>(I) * (ColW + ColGap) + ColW * 0.5f - 3.0f;
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { CX, HeaderY }, 10.2f, Axes[I].second, Axes[I].first);
    }

    float* const RowPtrs[3][3] = {
        { &Entry.PositionX, &Entry.PositionY, &Entry.PositionZ },
        { &Entry.RotationX, &Entry.RotationY, &Entry.RotationZ },
        { &Entry.ScaleX,    &Entry.ScaleY,    &Entry.ScaleZ    },
    };
    static constexpr std::array<std::pair<const char*, const char*>, 3u> RowMeta = {{
        { "Position", "m"   },
        { "Rotation", "deg" },
        { "Scale",    "x"   },
    }};
    static constexpr std::array<float, 3u> RowSteps = {{ 0.1f, 1.0f, 0.05f }};

    for (uint32_t R = 0u; R < 3u; ++R)
    {
        const float RY = HeaderY + 22.0f + static_cast<float>(R) * 38.0f;
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, RY + 2.0f }, 11.2f, InspectorMetrics::HeadingInk, RowMeta[R].first);
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, RY + 16.0f }, 9.0f, InspectorMetrics::DimInk, RowMeta[R].second);
        for (uint32_t C = 0u; C < 3u; ++C)
        {
            const uint32_t DragId = 8690u + R * 3u + C;
            const Rectangle2D Box { Col0X + static_cast<float>(C) * (ColW + ColGap), RY, ColW, 30.0f };
            if (Box.Contains(Cursor) && Input.PrimaryPointer.Pressed) ActiveDragId = DragId;
            if (ActiveDragId == DragId)
            {
                if (Input.PrimaryPointer.Down)
                {
                    if (std::fabs(Input.PointerDeltaX) > 0.01f)
                    {
                        *RowPtrs[R][C] = std::round((*RowPtrs[R][C] + Input.PointerDeltaX * RowSteps[R]) * 100.0f) * 0.01f;
                        OutMutated     = true;
                    }
                }
                else
                {
                    ActiveDragId = 0u;
                }
            }
            Surface.FillRectangle(Box, ColorRgba{ 14u, 14u, 15u, 255u }, 8.0f);
            Surface.StrokeRectangle(Box, (ActiveDragId == DragId) ? ColorRgba{ 144u, 182u, 218u, 180u } : ColorRgba{ 255u, 255u, 255u, 14u }, 8.0f, 1.0f);
            char Num[24]{};
            std::snprintf(Num, sizeof(Num), "%.4g", *RowPtrs[R][C]);
            const float NW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.8f, Num);
            WorkspaceAppearance::ConstructTruncatedText(Surface, FontWeightClass::Regular, { Box.X + std::max(4.0f, (Box.Width - NW) * 0.5f), Box.Y + 8.0f }, Box.Width - 8.0f, 11.8f, InspectorMetrics::HeadingInk, Num);
        }
    }

    // 3 reset buttons: [↺ Position] [↺ Rotation] [↺ Scale]
    const float BtnY   = HeaderY + 144.0f;
    const float BtnGap = 6.0f;
    const float BtnW   = std::floor((BodyW - BtnGap * 2.0f) / 3.0f);
    static constexpr std::array<const char*, 3u> ResetLabels = {{ "Position", "Rotation", "Scale" }};
    for (uint32_t B = 0u; B < 3u; ++B)
    {
        const Rectangle2D RB { BodyX + static_cast<float>(B) * (BtnW + BtnGap), BtnY, BtnW, 26.0f };
        const bool Hov = RB.Contains(Cursor);
        Surface.FillRectangle(RB, Hov ? ColorRgba{ 36u, 37u, 40u, 255u } : ColorRgba{ 27u, 27u, 29u, 255u }, 13.0f);
        Surface.StrokeRectangle(RB, ColorRgba{ 255u, 255u, 255u, 16u }, 13.0f, 1.0f);
        const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.6f, ResetLabels[B]);
        const float SX = RB.Center().X - (LW + 12.0f) * 0.5f;
        ConstructLightResetGlyph(Surface, { SX + 4.0f, RB.Center().Y }, InspectorMetrics::MutedInk);
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { SX + 12.0f, RB.Y + 7.5f }, 9.6f, InspectorMetrics::MutedInk, ResetLabels[B]);
        if (Hov && Input.PrimaryPointer.Pressed)
        {
            if (B == 0u)      { Entry.PositionX = 0.0f; Entry.PositionY = 2.0f; Entry.PositionZ = 0.0f; }
            else if (B == 1u) { Entry.RotationX = 0.0f; Entry.RotationY = 0.0f; Entry.RotationZ = 0.0f; }
            else              { Entry.ScaleX    = 1.0f; Entry.ScaleY    = 1.0f; Entry.ScaleZ    = 1.0f; }
            OutMutated = true;
        }
    }

    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, BtnY + 34.0f }, 9.4f, InspectorMetrics::DimInk, "Type or drag values \xC2\xB7 Shift for precision.");
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, BtnY + 48.0f }, 9.4f, InspectorMetrics::DimInk, "Browser transform draft; native scene unchanged.");
    return Card.Bottom() + InspectorMetrics::SectionGap;
}

// Minimal crisp dotted-grid optic curve plot used across Spot/Area/Tube/LED/Strip Tab 2
inline void ConstructMinimalOpticGrid(
    PixelSpace& Surface, const Rectangle2D& Plot,
    const char* LeftAxis, const char* RightAxis) noexcept
{
    for (int R = 0; R < 3; ++R)
    {
        const float Y = Plot.Y + (Plot.Height - 16.0f) * (static_cast<float>(R) / 2.0f);
        InspectorPrimitives::ConstructDashedSegment(Surface, { Plot.X, Y }, { Plot.Right(), Y }, ColorRgba{ 255u, 255u, 255u, 28u }, 1.0f, 2.0f, 4.0f);
    }
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Plot.X, Plot.Bottom() - 12.0f }, 9.6f, InspectorMetrics::DimInk, LeftAxis);
    const float RW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.6f, RightAxis);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Plot.Right() - RW, Plot.Bottom() - 12.0f }, 9.6f, InspectorMetrics::DimInk, RightAxis);
}

// Shared Project Zero Mobility Toggle Card (Static -> Auto-Baked Toroidal Clipmap | Dynamic -> Cube-Grid Pod + Nanite BVH)
inline float ConstructMobilityToggleCard(
    PixelSpace& Surface,
    float       X,
    float       Y,
    float       Width,
    bool        IsStatic,
    Rectangle2D* OutStaticButtonRect  = nullptr,
    Rectangle2D* OutDynamicButtonRect = nullptr) noexcept
{
    const Rectangle2D Card { X, Y, Width, 86.0f };
    ConstructDarkLuminaireCard(Surface, Card);

    const float PadX = 14.0f;
    const float BodyX = X + PadX;
    const float BodyW = Width - 2.0f * PadX;
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { BodyX, Y + 11.0f }, 10.6f, InspectorMetrics::DimInk, "LIGHTING PIPELINE MOBILITY");

    const float Gap = 8.0f;
    const float BtnW = std::floor((BodyW - Gap) * 0.5f);
    const Rectangle2D StaticRect  { BodyX, Y + 30.0f, BtnW, 44.0f };
    const Rectangle2D DynamicRect { BodyX + BtnW + Gap, Y + 30.0f, BtnW, 44.0f };
    if (OutStaticButtonRect)  *OutStaticButtonRect  = StaticRect;
    if (OutDynamicButtonRect) *OutDynamicButtonRect = DynamicRect;

    const ColorRgba StaticFill    = IsStatic  ? ColorRgba{ 22u, 48u, 56u, 255u }  : TileFill;
    const ColorRgba StaticBorder  = IsStatic  ? ColorRgba{ 56u, 217u, 245u, 180u } : TileBorder;
    const ColorRgba DynamicFill   = !IsStatic ? ColorRgba{ 56u, 42u, 22u, 255u }  : TileFill;
    const ColorRgba DynamicBorder = !IsStatic ? ColorRgba{ 255u, 180u, 84u, 180u } : TileBorder;

    Surface.FillRectangle(StaticRect, StaticFill, 11.0f);
    Surface.StrokeRectangle(StaticRect, StaticBorder, 11.0f, 1.0f);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { StaticRect.X + 10.0f, StaticRect.Y + 8.0f }, 11.2f, IsStatic ? ColorRgba{ 143u, 240u, 255u, 255u } : InspectorMetrics::HeadingInk, "Static");
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { StaticRect.X + 10.0f, StaticRect.Y + 24.0f }, 9.2f, InspectorMetrics::MutedInk, "Toroidal Clipmap");

    Surface.FillRectangle(DynamicRect, DynamicFill, 11.0f);
    Surface.StrokeRectangle(DynamicRect, DynamicBorder, 11.0f, 1.0f);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { DynamicRect.X + 10.0f, DynamicRect.Y + 8.0f }, 11.2f, !IsStatic ? ColorRgba{ 255u, 211u, 150u, 255u } : InspectorMetrics::HeadingInk, "Dynamic");
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { DynamicRect.X + 10.0f, DynamicRect.Y + 24.0f }, 9.2f, InspectorMetrics::MutedInk, "Pod + Nanite BVH");

    return Card.Bottom() + InspectorMetrics::SectionGap;
}

} // namespace Frontier::LightUi
