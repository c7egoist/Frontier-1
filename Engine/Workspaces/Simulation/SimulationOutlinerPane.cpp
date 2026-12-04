/*============================================================================================================================================
                                                     SIMULATIONOUTLINERPANE.CPP
============================================================================================================================================*/
// 🧩 Gate 2 — 1:1 Project Zero Simulation Outliner Pane mirroring Experimental/FluidEditor/UI/Experimental/FluidEditor UI panels & FluidEditor.css

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Workspaces/Simulation/SimulationOutlinerPane.h"

#include "Engine/Components/Appearance/TypographyRepository.h"
#include "Engine/Components/Controls/CapsuleButton.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>

namespace Frontier::Workspaces::Simulation
{
namespace
{

constexpr ColorRgba kOutlinerBg       { 0x12u, 0x12u, 0x14u, 0xFFu }; // #121214
constexpr ColorRgba kStatCardBg       { 0x19u, 0x1Au, 0x1Du, 0xFFu }; // #191a1d
constexpr ColorRgba kStatCardBorder   { 0x2Au, 0x2Bu, 0x31u, 0xFFu }; // #2a2b31
constexpr ColorRgba kRowHoverBg       { 0x1Bu, 0x1Cu, 0x20u, 0xFFu }; // #1b1c20
constexpr ColorRgba kRowSelectedBg    { 0x26u, 0x27u, 0x2Du, 0xFFu }; // #26272d
constexpr ColorRgba kRowSelectedBdr   { 0x43u, 0x46u, 0x50u, 0xFFu }; // #434650
constexpr ColorRgba kFooterBg         { 0x15u, 0x15u, 0x18u, 0xFFu }; // #151518
constexpr ColorRgba kBorderSoft       { 0xFFu, 0xFFu, 0xFFu, 0x10u }; // rgba(255,255,255,0.06)
constexpr ColorRgba kTextPrimary      { 0xF4u, 0xF5u, 0xF7u, 0xFFu }; // #f4f5f7
constexpr ColorRgba kTextSecondary    { 0xC2u, 0xC5u, 0xCEu, 0xFFu }; // #c2c5ce
constexpr ColorRgba kTextMuted        { 0x75u, 0x79u, 0x83u, 0xFFu }; // #757983
constexpr ColorRgba kTextFaint        { 0x5Fu, 0x63u, 0x6Du, 0xFFu }; // #5f636d
constexpr ColorRgba kAccentGreen      { 0x34u, 0xC7u, 0x59u, 0xFFu }; // #34c759
constexpr ColorRgba kAccentGreenCheck { 0x0Du, 0x3Cu, 0x16u, 0xFFu }; // #0d3c16
constexpr ColorRgba kSelectionAmber   { 0xFFu, 0xB4u, 0x54u, 0xFFu }; // #ffb454
constexpr ColorRgba kAccentAmber      { 0xF5u, 0xA5u, 0x24u, 0xFFu }; // #f5a524
constexpr ColorRgba kAccentBlue       { 0x38u, 0xBDu, 0xF8u, 0xFFu }; // #38bdf8
constexpr ColorRgba kAccentPink       { 0xF4u, 0x72u, 0xB6u, 0xFFu }; // #f472b6
constexpr ColorRgba kFolderSage       { 0xA2u, 0xB8u, 0x7Cu, 0xFFu }; // #a2b87c

void OutlinerText(
    PixelSpace&      Surface,
    Point2D          Pos,
    float            SizePx,
    ColorRgba        Ink,
    std::string_view Text,
    FontWeightClass  Weight = FontWeightClass::Regular) noexcept
{
    ImFont* Face = nullptr;
    if (TypographyRepository* Repo = TypographyRepository::QueryCurrent())
    {
        Face = Repo->QueryFont(0u, Weight);
    }
    if (Face != nullptr) ImGui::PushFont(Face);
    std::string Clean;
    Clean.reserve(Text.size());
    for (size_t I = 0u; I < Text.size(); ++I)
    {
        if (I + 1u < Text.size() && static_cast<unsigned char>(Text[I]) == 0xC2u && static_cast<unsigned char>(Text[I + 1u]) == 0xB7u)
        {
            Clean.push_back('-');
            ++I;
        }
        else
        {
            Clean.push_back(Text[I]);
        }
    }
    Surface.Text(Pos, SizePx, Ink, Clean.data(), Clean.data() + Clean.size());
    if (Face != nullptr) ImGui::PopFont();
}

void DrawCheckMark(PixelSpace& Surface, Point2D Center, float Scale, ColorRgba Ink, float Stroke) noexcept
{
    Surface.StrokeLine(
        { Center.X - 3.0f * Scale, Center.Y + 0.2f * Scale },
        { Center.X - 0.6f * Scale, Center.Y + 2.6f * Scale }, Ink, Stroke);
    Surface.StrokeLine(
        { Center.X - 0.6f * Scale, Center.Y + 2.6f * Scale },
        { Center.X + 3.4f * Scale, Center.Y - 2.4f * Scale }, Ink, Stroke);
}

void DrawCategoryGlyph(
    PixelSpace&              Surface,
    Point2D                  Center,
    SelectionCategoryOrdinal Category,
    bool                     GlobalScope) noexcept
{
    if (Category == SelectionCategoryOrdinal::Folder)
    {
        const ColorRgba Tint = GlobalScope ? kAccentBlue : kFolderSage;
        Surface.FillRectangle({ Center.X - 7.5f, Center.Y - 4.0f, 15.0f, 10.0f }, Tint, 2.5f);
        Surface.FillRectangle({ Center.X - 7.5f, Center.Y - 6.0f, 6.5f, 3.0f }, Tint, 1.5f);
    }
    else if (Category == SelectionCategoryOrdinal::FluidRegion)
    {
        Surface.StrokeRectangle({ Center.X - 6.0f, Center.Y - 6.0f, 12.0f, 12.0f }, kAccentAmber, 2.0f, 1.4f);
        Surface.StrokeLine({ Center.X - 6.0f, Center.Y - 1.5f }, { Center.X + 6.0f, Center.Y - 1.5f }, kAccentAmber, 1.0f);
    }
    else if (Category == SelectionCategoryOrdinal::FluidSource)
    {
        Surface.FillCircle(Center, 5.0f, ColorRgba { 0xF5u, 0xA5u, 0x24u, 0x45u });
        Surface.StrokeCircle(Center, 5.0f, kAccentAmber, 1.4f);
    }
    else if (Category == SelectionCategoryOrdinal::FluidForce)
    {
        Surface.StrokeCircle(Center, 5.5f, kAccentBlue, 1.4f);
        Surface.StrokeLine({ Center.X - 3.0f, Center.Y }, { Center.X + 3.5f, Center.Y }, kAccentBlue, 1.3f);
        Surface.StrokeLine({ Center.X + 1.0f, Center.Y - 2.5f }, { Center.X + 3.5f, Center.Y }, kAccentBlue, 1.3f);
        Surface.StrokeLine({ Center.X + 1.0f, Center.Y + 2.5f }, { Center.X + 3.5f, Center.Y }, kAccentBlue, 1.3f);
    }
    else
    {
        // Particle Cloud constellation dots
        Surface.FillCircle({ Center.X - 3.5f, Center.Y + 2.0f }, 2.1f, kAccentPink);
        Surface.FillCircle({ Center.X + 3.2f, Center.Y - 2.5f }, 2.4f, kAccentPink);
        Surface.FillCircle({ Center.X + 2.0f, Center.Y + 3.5f }, 1.6f, kAccentBlue);
        Surface.FillCircle({ Center.X - 1.5f, Center.Y - 3.5f }, 1.5f, kAccentAmber);
    }
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                   OUTLINER RENDER
//------------------------------------------------------------------------------------------------------------------------

void SimulationOutlinerPane::Render(
    PixelSpace&                 Surface,
    Rectangle2D                 Bounds,
    SimulationWorkspaceSession& Session,
    const PaneInputReading&     Input,
    double                      DeltaSeconds) noexcept
{
    const ControlPointer& Pointer = Input.PrimaryPointer;

    Surface.FillRectangle(Bounds, kOutlinerBg, 0.0f);
    Surface.StrokeLine({ Bounds.Right() - 1.0f, Bounds.Y }, { Bounds.Right() - 1.0f, Bounds.Bottom() }, kBorderSoft, 1.0f);
    Surface.PushClip(Bounds);

    const float PadX   = 14.0f;
    const float InnerX = Bounds.X + PadX;
    const float InnerW = Bounds.Width - PadX * 2.0f;

    // 1. Outliner Heading (58px: Title + Subtitle + "+ Add" CapsuleButton)
    OutlinerText(Surface, { InnerX, Bounds.Y + 13.0f }, 20.0f, kTextPrimary, "Outliner", FontWeightClass::Regular);
    const uint32_t ActiveCount   = Session.QueryActiveEntryCount();
    const uint32_t InactiveCount = Session.QueryInactiveEntryCount();
    char SubBuf[64] {};
    std::snprintf(SubBuf, sizeof(SubBuf), "%s  |  %u entries", Session.QueryActiveSceneName().c_str(), ActiveCount + InactiveCount);
    OutlinerText(Surface, { InnerX, Bounds.Y + 38.0f }, 9.8f, kTextMuted, SubBuf, FontWeightClass::Regular);

    ButtonDescriptor AddBtn {};
    AddBtn.Label    = "+ Add";
    AddBtn.Tone     = ButtonTone::Primary;
    AddBtn.FontSize = 11.5f;
    AddBtn.PaddingX = 12.0f;
    const Rectangle2D AddRect { Bounds.Right() - PadX - 66.0f, Bounds.Y + 15.0f, 66.0f, 28.0f };
    if (CapsuleButton::Construct(Surface, AddRect, AddBtn, Pointer).Pressed)
    {
        const std::string NewId = Session.AddParticleCloud("fireworks-finale");
        if (!NewId.empty())
        {
            Session.Select(SelectionCategoryOrdinal::ParticleCloud, NewId);
        }
    }

    // 2. Visible / Hidden Stat Cards (.stats: 60px tall, 20px radius, #191a1d)
    const float StatY   = Bounds.Y + 60.0f;
    const float StatGap = 8.0f;
    const float StatW   = (InnerW - StatGap) * 0.5f;
    const float StatH   = 60.0f;

    // Visible Card
    const Rectangle2D VisCard { InnerX, StatY, StatW, StatH };
    Surface.FillRectangle(VisCard, kStatCardBg, 20.0f);
    Surface.StrokeRectangle(VisCard, kStatCardBorder, 20.0f, 1.0f);
    const Point2D VisDisc { VisCard.X + 22.0f, VisCard.Y + 21.0f };
    Surface.FillCircle(VisDisc, 9.5f, kAccentGreen);
    DrawCheckMark(Surface, VisDisc, 1.0f, kAccentGreenCheck, 1.8f);
    OutlinerText(Surface, { VisCard.X + 38.0f, VisCard.Y + 15.0f }, 10.5f, kTextMuted, "Visible", FontWeightClass::Regular);
    OutlinerText(Surface, { VisCard.X + 16.0f, VisCard.Y + 33.0f }, 22.0f, kTextPrimary, std::to_string(ActiveCount), FontWeightClass::Light);

    // Hidden Card
    const Rectangle2D HidCard { InnerX + StatW + StatGap, StatY, StatW, StatH };
    Surface.FillRectangle(HidCard, kStatCardBg, 20.0f);
    Surface.StrokeRectangle(HidCard, kStatCardBorder, 20.0f, 1.0f);
    const Point2D HidDisc { HidCard.X + 22.0f, HidCard.Y + 21.0f };
    Surface.FillCircle(HidDisc, 9.5f, ColorRgba { 0x2Au, 0x2Cu, 0x33u, 0xFFu });
    Surface.StrokeCircle(HidDisc, 4.0f, kTextMuted, 1.3f);
    OutlinerText(Surface, { HidCard.X + 38.0f, HidCard.Y + 15.0f }, 10.5f, kTextMuted, "Hidden", FontWeightClass::Regular);
    OutlinerText(Surface, { HidCard.X + 16.0f, HidCard.Y + 33.0f }, 22.0f, kTextSecondary, std::to_string(InactiveCount), FontWeightClass::Light);

    // 3. Search Pill + Filter Button (.outliner-search: 36px tall)
    const float SearchY = StatY + StatH + 10.0f;
    const float FilterW = 66.0f;
    const float SearchW = InnerW - FilterW - 6.0f;
    const Rectangle2D SearchRect { InnerX, SearchY, SearchW, 36.0f };
    Surface.FillRectangle(SearchRect, kStatCardBg, 18.0f);
    Surface.StrokeRectangle(SearchRect, kStatCardBorder, 18.0f, 1.0f);
    // Magnifying glass vector icon
    const Point2D GlassC { SearchRect.X + 18.0f, SearchRect.Y + 17.0f };
    Surface.StrokeCircle(GlassC, 4.5f, kTextMuted, 1.3f);
    Surface.StrokeLine({ GlassC.X + 3.2f, GlassC.Y + 3.2f }, { GlassC.X + 6.5f, GlassC.Y + 6.5f }, kTextMuted, 1.4f);
    OutlinerText(Surface, { SearchRect.X + 31.0f, SearchRect.Y + 11.5f }, 11.0f, kTextFaint, "Search", FontWeightClass::Regular);
    OutlinerText(Surface, { SearchRect.Right() - 44.0f, SearchRect.Y + 12.0f }, 9.5f, kTextFaint, "Ctrl+F", FontWeightClass::Regular);

    const Rectangle2D FilterRect { SearchRect.Right() + 6.0f, SearchY, FilterW, 36.0f };
    Surface.FillRectangle(FilterRect, kStatCardBg, 18.0f);
    Surface.StrokeRectangle(FilterRect, kStatCardBorder, 18.0f, 1.0f);
    OutlinerText(Surface, { FilterRect.X + 14.0f, FilterRect.Y + 11.5f }, 10.5f, kTextSecondary, "Filter", FontWeightClass::Regular);
    Surface.StrokeLine({ FilterRect.Right() - 16.0f, FilterRect.Y + 16.0f }, { FilterRect.Right() - 12.5f, FilterRect.Y + 19.5f }, kTextMuted, 1.3f);
    Surface.StrokeLine({ FilterRect.Right() - 12.5f, FilterRect.Y + 19.5f }, { FilterRect.Right() - 9.0f, FilterRect.Y + 16.0f }, kTextMuted, 1.3f);

    // 4. Hierarchical Folder & Entity Rows (.outliner-rows, 39px rows with 3px #ffb454 selection bar)
    constexpr float FooterH = 45.0f;
    const float RowsTop = SearchY + 44.0f;
    const Rectangle2D RowsViewport { Bounds.X, RowsTop, Bounds.Width, std::max(40.0f, Bounds.Bottom() - FooterH - RowsTop) };
    const SmoothScrollUpdateResult ScrollRes = ScrollView.Advance(RowsViewport, -1.0f, Pointer, Input.WheelDeltaY, 39.0f, DeltaSeconds);

    Surface.PushClip(RowsViewport);
    const std::vector<WorkspaceOutlinerRow> Rows = Session.BuildOutlinerRows();
    const float RowStartY = RowsViewport.Y + 2.0f - ScrollRes.DisplayOffsetY;
    float RowY = RowStartY;

    for (const auto& Row : Rows)
    {
        const Rectangle2D RowRect { Bounds.X + 10.0f, RowY, Bounds.Width - 20.0f, 39.0f };
        const bool Hovered = ControlAppearance::QueryPointerOver(RowRect, Pointer);
        if (Row.Selected)
        {
            Surface.FillRectangle(RowRect, kRowSelectedBg, 8.0f);
            Surface.StrokeRectangle(RowRect, kRowSelectedBdr, 8.0f, 1.0f);
            // Exact 3px amber leading bar (.outliner-row.selected::before)
            Surface.FillRectangle({ RowRect.X, RowRect.Y + 4.0f, 3.0f, RowRect.Height - 8.0f }, kSelectionAmber, 1.5f);
        }
        else if (Hovered)
        {
            Surface.FillRectangle(RowRect, kRowHoverBg, 8.0f);
        }

        const float DepthOffset = static_cast<float>(Row.Depth) * 14.0f;
        float PenX = RowRect.X + 8.0f + DepthOffset;

        // Disclosure chevron for folders & FluidRegion
        if (Row.Category == SelectionCategoryOrdinal::Folder || Row.Category == SelectionCategoryOrdinal::FluidRegion)
        {
            const Point2D Cv { PenX + 5.0f, RowRect.Y + 19.5f };
            Surface.StrokeLine({ Cv.X - 3.0f, Cv.Y - 1.5f }, { Cv.X, Cv.Y + 2.0f }, kTextMuted, 1.3f);
            Surface.StrokeLine({ Cv.X, Cv.Y + 2.0f }, { Cv.X + 3.0f, Cv.Y - 1.5f }, kTextMuted, 1.3f);
        }
        PenX += 14.0f;

        // Category icon
        DrawCategoryGlyph(Surface, { PenX + 9.0f, RowRect.Y + 19.5f }, Row.Category, Row.GlobalScope);
        PenX += 24.0f;

        // Right circular green status disc (16px diameter)
        const Point2D StatusC { RowRect.Right() - 16.0f, RowRect.Y + 19.5f };
        Surface.FillCircle(StatusC, 7.5f, Row.Enabled ? kAccentGreen : ColorRgba { 0x2Au, 0x2Cu, 0x33u, 0xFFu });
        if (Row.Enabled)
        {
            DrawCheckMark(Surface, StatusC, 0.8f, kAccentGreenCheck, 1.6f);
        }

        // Clipped 2-line identity (12px title + 8.5px subtitle)
        const float TextRight = RowRect.Right() - 38.0f;
        const Rectangle2D TextClip { PenX, RowRect.Y, std::max(10.0f, TextRight - PenX), RowRect.Height };
        Surface.PushClip(TextClip);
        OutlinerText(Surface, { PenX, RowRect.Y + 7.0f }, 12.0f, Row.Selected ? kTextPrimary : kTextSecondary, Row.Label, FontWeightClass::Regular);
        OutlinerText(Surface, { PenX, RowRect.Y + 23.0f }, 8.8f, kTextMuted, Row.Subtitle, FontWeightClass::Regular);
        Surface.PopClip();

        if (Hovered && Pointer.Pressed)
        {
            Session.Select(Row.Category, Row.Id);
        }

        RowY += 40.0f;
    }

    Surface.PopClip();
    const float RowsContentH = std::max(0.0f, (RowY - RowStartY) + 12.0f);
    ScrollView.FinalizeContentHeight(RowsViewport.Height, RowsContentH);
    ScrollView.RenderIndicator(Surface, RowsViewport, RowsContentH, { Pointer.X, Pointer.Y }, 1.0f);

    // 5. Project-Zero 5-Column Telemetry Footer (.outliner-footer: 45px, #151518)
    const Rectangle2D FooterRect { Bounds.X, Bounds.Bottom() - FooterH, Bounds.Width, FooterH };
    Surface.FillRectangle(FooterRect, kFooterBg, 0.0f);
    Surface.StrokeLine({ FooterRect.X, FooterRect.Y }, { FooterRect.Right(), FooterRect.Y }, kBorderSoft, 1.0f);

    const auto& Fr = Session.QueryFluidRegion();
    char GridBuf[24] {};
    std::snprintf(GridBuf, sizeof(GridBuf), "%ux%ux%u", Fr.Resolution[0], Fr.Resolution[1], Fr.Resolution[2]);

    struct FooterCol { const char* Caption; std::string Reading; ColorRgba Ink; };
    const std::array<FooterCol, 5> Cols {{
        { "REALTIME", "60 fps", kAccentGreen },
        { "GRID",     GridBuf, kTextSecondary },
        { "SIMS",     "1", kTextSecondary },
        { "CLOUDS",   std::to_string(Session.QueryParticleClouds().size()), kTextSecondary },
        { "FORCES",   std::to_string(Session.QueryFluidForces().size()), kTextSecondary },
    }};

    const float ColW = (Bounds.Width - 24.0f) / 5.0f;
    for (size_t I = 0u; I < Cols.size(); ++I)
    {
        const float Cx = Bounds.X + 12.0f + static_cast<float>(I) * ColW;
        OutlinerText(Surface, { Cx, FooterRect.Y + 9.0f }, 7.5f, kTextFaint, Cols[I].Caption, FontWeightClass::Medium);
        OutlinerText(Surface, { Cx, FooterRect.Y + 22.0f }, 10.0f, Cols[I].Ink, Cols[I].Reading, FontWeightClass::Regular);
    }

    Surface.PopClip();
}

} // namespace Frontier::Workspaces::Simulation
