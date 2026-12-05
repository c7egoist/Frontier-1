/*============================================================================================================================================
                                                     SIMULATIONINSPECTORPANE.CPP
============================================================================================================================================*/
// 🧩 Gate 1 — 1:1 Project Zero Simulation Inspector Pane mirroring Experimental/FluidEditor/UI/UI panels & FluidEditor.css
//    Built exclusively with Frontier's reusable Engine/Components/Controls: ScalarSlider, CapsuleButton, ExclusiveSelector, DropdownSelector,
//    ColourRampEditor, Vector3CapsuleInput, PolarDirectionDial, SmoothScrollView, and PixelSpace with real OFL Inter typography.

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Workspaces/Simulation/SimulationInspectorPane.h"

#include "Engine/Components/Appearance/TypographyRepository.h"
#include "Engine/Components/Controls/CapsuleButton.h"
#include "Engine/Components/Controls/DropdownSelector.h"
#include "Engine/Components/Controls/ExclusiveSelector.h"
#include "Engine/Components/Controls/PolarDirectionDial.h"
#include "Engine/Components/Controls/ScalarSlider.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

namespace Frontier::Workspaces::Simulation
{
namespace
{

// Exact Experimental/FluidEditor/Styles/FluidEditor.css palette tokens
constexpr ColorRgba kInspectorBg       { 0x0Eu, 0x0Fu, 0x12u, 0xFFu }; // #0e0f12
constexpr ColorRgba kCardFill          { 0x17u, 0x18u, 0x1Bu, 0xFFu }; // --bg-card: #17181b
constexpr ColorRgba kCardInset         { 0x12u, 0x13u, 0x16u, 0xFFu }; // --bg-card-inset: #121316
constexpr ColorRgba kScopeFill         { 0x15u, 0x16u, 0x1Bu, 0xFFu }; // .pz-scope-bar: #15161b
constexpr ColorRgba kScopeSegBg        { 0x0Eu, 0x0Fu, 0x13u, 0xFFu }; // .pz-scope-seg: #0e0f13
constexpr ColorRgba kScopeLocalActive  { 0x29u, 0x2Cu, 0x35u, 0xFFu }; // #292c35
constexpr ColorRgba kScopeGlobalBg     { 0x22u, 0x3Au, 0x41u, 0xFFu }; // rgba(119,180,191,0.22)
constexpr ColorRgba kScopeGlobalText   { 0xBEu, 0xE8u, 0xF0u, 0xFFu }; // #bee8f0
constexpr ColorRgba kTabTrackBg        { 0x14u, 0x15u, 0x19u, 0xFFu }; // #141519
constexpr ColorRgba kTabActiveBg       { 0x2Au, 0x2Du, 0x35u, 0xFFu }; // #2a2d35
constexpr ColorRgba kTabBadgeIdleBg    { 0x22u, 0x24u, 0x2Bu, 0xFFu }; // #22242b
constexpr ColorRgba kTabBadgeActiveBg  { 0xF2u, 0xF3u, 0xF6u, 0xFFu }; // #f2f3f6
constexpr ColorRgba kTabBadgeActiveInk { 0x11u, 0x12u, 0x16u, 0xFFu }; // #111216
constexpr ColorRgba kBorderSoft        { 0xFFu, 0xFFu, 0xFFu, 0x12u }; // rgba(255,255,255,0.07)
constexpr ColorRgba kBorderMid         { 0xFFu, 0xFFu, 0xFFu, 0x20u }; // rgba(255,255,255,0.125)
constexpr ColorRgba kTextPrimary       { 0xF4u, 0xF5u, 0xF7u, 0xFFu }; // #f4f5f7
constexpr ColorRgba kTextSecondary     { 0xA4u, 0xA8u, 0xB3u, 0xFFu }; // #a4a8b3
constexpr ColorRgba kTextMuted         { 0x7Eu, 0x82u, 0x8Cu, 0xFFu }; // #7e828c
constexpr ColorRgba kTextEyebrow       { 0x72u, 0x76u, 0x80u, 0xFFu }; // #727680
constexpr ColorRgba kAccentGreen       { 0x34u, 0xC7u, 0x59u, 0xFFu }; // #34c759
constexpr ColorRgba kAccentGreenWell   { 0x18u, 0x35u, 0x22u, 0xFFu }; // rgba(52,199,89,0.16)
constexpr ColorRgba kAccentAmber       { 0xF5u, 0xA5u, 0x24u, 0xFFu }; // #f5a524
constexpr ColorRgba kAccentBlue        { 0x38u, 0xBDu, 0xF8u, 0xFFu }; // #38bdf8
constexpr ColorRgba kTileIconWellIdle  { 0x1Eu, 0x20u, 0x27u, 0xFFu }; // #1e2027
constexpr ColorRgba kSchematicBg       { 0x10u, 0x11u, 0x15u, 0xFFu }; // #101115

void TextWithWeight(
    PixelSpace&          Surface,
    Point2D              Origin,
    float                SizePx,
    ColorRgba            Ink,
    std::string_view     Text,
    FontWeightClass      Weight) noexcept
{
    ImFont* Face = nullptr;
    if (TypographyRepository* Repo = TypographyRepository::QueryCurrent())
    {
        Face = Repo->QueryFont(0u, Weight);
    }
    if (Face != nullptr)
    {
        ImGui::PushFont(Face);
    }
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
    Surface.Text(Origin, SizePx, Ink, Clean.data(), Clean.data() + Clean.size());
    if (Face != nullptr)
    {
        ImGui::PopFont();
    }
}

void TextRightWithWeight(
    PixelSpace&          Surface,
    Rectangle2D          Bounds,
    float                SizePx,
    ColorRgba            Ink,
    std::string_view     Text,
    FontWeightClass      Weight) noexcept
{
    ImFont* Face = nullptr;
    if (TypographyRepository* Repo = TypographyRepository::QueryCurrent())
    {
        Face = Repo->QueryFont(0u, Weight);
    }
    if (Face != nullptr)
    {
        ImGui::PushFont(Face);
    }
    const std::string Owned(Text);
    Surface.TextRightAligned(Bounds, SizePx, Ink, Owned.c_str());
    if (Face != nullptr)
    {
        ImGui::PopFont();
    }
}

void TextCenteredWithWeight(
    PixelSpace&          Surface,
    Rectangle2D          Bounds,
    float                SizePx,
    ColorRgba            Ink,
    std::string_view     Text,
    FontWeightClass      Weight) noexcept
{
    ImFont* Face = nullptr;
    if (TypographyRepository* Repo = TypographyRepository::QueryCurrent())
    {
        Face = Repo->QueryFont(0u, Weight);
    }
    if (Face != nullptr)
    {
        ImGui::PushFont(Face);
    }
    const std::string Owned(Text);
    Surface.TextCentered(Bounds, SizePx, Ink, Owned.c_str());
    if (Face != nullptr)
    {
        ImGui::PopFont();
    }
}

[[nodiscard]] ControlPointer ConvertToControlPointer(const PaneInputReading& Input) noexcept
{
    return Input.PrimaryPointer;
}

void DrawCardSurface(PixelSpace& Surface, Rectangle2D Card) noexcept
{
    Surface.FillRectangle(Card, kCardFill, 20.0f);
    Surface.StrokeRectangle(Card, kBorderSoft, 20.0f, 1.0f);
}

float DrawCardHeading(
    PixelSpace&      Surface,
    float            CardX,
    float            CardY,
    float            CardW,
    std::string_view Eyebrow,
    std::string_view Title,
    std::string_view RightBadge) noexcept
{
    float Y = CardY + 15.0f;
    if (!Eyebrow.empty())
    {
        TextWithWeight(Surface, { CardX + 16.0f, Y }, 8.5f, kTextEyebrow, Eyebrow, FontWeightClass::Medium);
        Y += 13.0f;
    }
    TextWithWeight(Surface, { CardX + 16.0f, Y }, 14.5f, kTextPrimary, Title, FontWeightClass::Regular);
    if (!RightBadge.empty())
    {
        TextRightWithWeight(Surface, { CardX + 16.0f, Y + 3.0f, CardW - 32.0f, 14.0f }, 10.0f, kTextMuted, RightBadge, FontWeightClass::Regular);
    }
    return Y + 24.0f;
}

// 1:1 .pz-stat-pair (2 inset matte cards with status dot + 26px Light number)
float DrawStatPair(
    PixelSpace&      Surface,
    float            LeftX,
    float            TopY,
    float            InnerWidth,
    std::string_view LeftLabel,
    std::string_view LeftReading,
    ColorRgba        LeftDot,
    std::string_view RightLabel,
    std::string_view RightReading,
    ColorRgba        RightDot) noexcept
{
    constexpr float Gap = 8.0f;
    constexpr float BoxH = 66.0f;
    const float BoxW = (InnerWidth - Gap) * 0.5f;

    const auto drawBox = [&](float X, std::string_view Label, std::string_view Reading, ColorRgba Dot)
    {
        const Rectangle2D Box { X, TopY, BoxW, BoxH };
        Surface.FillRectangle(Box, kCardInset, 16.0f);
        Surface.StrokeRectangle(Box, kBorderSoft, 16.0f, 1.0f);
        Surface.FillCircle({ X + 17.0f, TopY + 17.0f }, 3.2f, Dot);
        TextWithWeight(Surface, { X + 26.0f, TopY + 11.0f }, 10.5f, kTextSecondary, Label, FontWeightClass::Regular);
        TextWithWeight(Surface, { X + 14.0f, TopY + 30.0f }, 24.0f, kTextPrimary, Reading, FontWeightClass::Light);
    };

    drawBox(LeftX, LeftLabel, LeftReading, LeftDot);
    drawBox(LeftX + BoxW + Gap, RightLabel, RightReading, RightDot);
    return TopY + BoxH + 12.0f;
}

// 1:1 .status-tile (circular icon well + label + uppercase state)
bool DrawStatusTile(
    PixelSpace&           Surface,
    Rectangle2D           Tile,
    std::string_view      Label,
    std::string_view      StatusCaption,
    bool                  Active,
    const ControlPointer& Pointer) noexcept
{
    const bool Hovered = ControlAppearance::QueryPointerOver(Tile, Pointer);
    Surface.FillRectangle(Tile, Hovered ? ColorRgba { 0x1Bu, 0x1Du, 0x23u, 0xFFu } : kCardInset, 16.0f);
    Surface.StrokeRectangle(Tile, Active ? ColorRgba { 0x34u, 0xC7u, 0x59u, 0x4Cu } : kBorderSoft, 16.0f, 1.0f);

    const Point2D IconCenter { Tile.X + 27.0f, Tile.Y + Tile.Height * 0.5f };
    Surface.FillCircle(IconCenter, 14.5f, Active ? kAccentGreenWell : kTileIconWellIdle);
    const ColorRgba GlyphInk = Active ? kAccentGreen : kTextSecondary;
    // Minimal crisp power/bolt circle mark inside icon well
    Surface.StrokeCircle(IconCenter, 5.2f, GlyphInk, 1.5f);
    Surface.StrokeLine({ IconCenter.X, IconCenter.Y - 7.5f }, { IconCenter.X, IconCenter.Y - 2.0f }, GlyphInk, 1.6f);

    TextWithWeight(Surface, { Tile.X + 50.0f, Tile.Y + 12.0f }, 11.5f, kTextPrimary, Label, FontWeightClass::Regular);
    TextWithWeight(Surface, { Tile.X + 50.0f, Tile.Y + 28.0f }, 9.0f, Active ? kAccentGreen : kTextMuted, StatusCaption, FontWeightClass::Medium);
    return Hovered && Pointer.Pressed;
}

// Exact dynamic row height for Frontier's ScalarSlider::ConstructWithReadout
constexpr float kSliderRowHeightPx = 17.0f + ControlMetrics::ControlHeight + 11.0f; // 66px
constexpr float kCardHeaderEyebrowH = 52.0f;
constexpr float kCardBottomPadPx    = 12.0f;

// 1:1 .control + Frontier's REAL ScalarSlider::ConstructWithReadout!
float DrawReusableSliderControl(
    PixelSpace&           Surface,
    float                 X,
    float                 Y,
    float                 W,
    uint32_t              ControlId,
    const char*           Label,
    const char*           UnitText,
    const char*           FormatSpec,
    float                 Minimum,
    float                 Maximum,
    float&                InOutReading,
    uint32_t&             InOutActiveSliderId,
    const ControlPointer& Pointer,
    bool&                 OutChanged) noexcept
{
    OutChanged = false;
    TextWithWeight(Surface, { X, Y }, 11.0f, kTextSecondary, Label, FontWeightClass::Regular);

    char NumBuf[32] {};
    std::snprintf(NumBuf, sizeof(NumBuf), FormatSpec, static_cast<double>(InOutReading));

    const Rectangle2D RowRect { X, Y + 17.0f, W, ControlMetrics::ControlHeight };
    float Updated = InOutReading;
    const ControlContact Contact = ScalarSlider::ConstructWithReadout(
        Surface, RowRect, NumBuf, UnitText, Minimum, Maximum, InOutReading,
        InOutActiveSliderId == ControlId, Pointer, Updated);

    if (Contact.Pressed)
    {
        InOutActiveSliderId = ControlId;
    }
    if (InOutActiveSliderId == ControlId && Pointer.Down && std::abs(Updated - InOutReading) > 1.0e-5f)
    {
        InOutReading = Updated;
        OutChanged   = true;
    }
    if (Pointer.Released && InOutActiveSliderId == ControlId)
    {
        InOutActiveSliderId = 0u;
    }

    return Y + kSliderRowHeightPx;
}

// 1:1 Isometric Gas Region Wireframe Schematic (matches Experimental/FluidEditor wireframe box)
void DrawFluidSchematic(
    PixelSpace&                                     Surface,
    Rectangle2D                                     Box,
    const SimulationSpace::Fluid::FluidRegionParameters& Region) noexcept
{
    Surface.FillRectangle(Box, kSchematicBg, 12.0f);
    Surface.StrokeRectangle(Box, kBorderSoft, 12.0f, 1.0f);

    const float Sx = Region.SizeMeters[0];
    const float Sy = Region.SizeMeters[1];
    const float Sz = Region.SizeMeters[2];
    const float MaxDim = std::max({ Sx, Sy, Sz, 0.1f });
    const float Bw = (Sx / MaxDim) * 76.0f;
    const float Bh = (Sy / MaxDim) * 62.0f;
    const float Dx = (Sz / MaxDim) * 26.0f;
    const float Dy = (Sz / MaxDim) * 14.0f;
    const float X0 = Box.X + (Box.Width - (Bw + Dx)) * 0.5f;
    const float Y0 = Box.Y + 26.0f + Dy;

    // Ground line
    Surface.StrokeLine({ Box.X + 18.0f, Box.Bottom() - 22.0f }, { Box.Right() - 18.0f, Box.Bottom() - 22.0f }, ColorRgba { 255u, 255u, 255u, 18u }, 1.0f);

    // Back face
    Surface.StrokeRectangle({ X0 + Dx, Y0 - Dy, Bw, Bh }, ColorRgba { 255u, 255u, 255u, 36u }, 0.0f, 1.0f);

    // Open top cyan face
    const std::array<Point2D, 4> TopFace {{
        { X0, Y0 },
        { X0 + Dx, Y0 - Dy },
        { X0 + Dx + Bw, Y0 - Dy },
        { X0 + Bw, Y0 }
    }};
    Surface.FillPolygon(TopFace, ColorRgba { 0x38u, 0xBDu, 0xF8u, 0x22u });
    Surface.StrokeLine(TopFace[0], TopFace[1], kAccentBlue, 1.2f);
    Surface.StrokeLine(TopFace[1], TopFace[2], kAccentBlue, 1.2f);
    Surface.StrokeLine(TopFace[2], TopFace[3], kAccentBlue, 1.2f);
    Surface.StrokeLine(TopFace[3], TopFace[0], kAccentBlue, 1.2f);

    // Front face & bottom depth connectors
    Surface.FillRectangle({ X0, Y0, Bw, Bh }, ColorRgba { 255u, 255u, 255u, 8u }, 0.0f);
    Surface.StrokeRectangle({ X0, Y0, Bw, Bh }, ColorRgba { 0xB8u, 0xBEu, 0xC9u, 0xFFu }, 0.0f, 1.1f);
    Surface.StrokeLine({ X0, Y0 + Bh }, { X0 + Dx, Y0 + Bh - Dy }, ColorRgba { 255u, 255u, 255u, 52u }, 1.0f);
    Surface.StrokeLine({ X0 + Bw, Y0 + Bh }, { X0 + Dx + Bw, Y0 + Bh - Dy }, ColorRgba { 255u, 255u, 255u, 52u }, 1.0f);

    // Labels
    char ResBuf[48] {};
    std::snprintf(ResBuf, sizeof(ResBuf), "%u x %u x %u voxels", Region.Resolution[0], Region.Resolution[1], Region.Resolution[2]);
    TextWithWeight(Surface, { Box.X + 12.0f, Box.Y + 9.0f }, 9.5f, kTextMuted, ResBuf, FontWeightClass::Regular);
    TextRightWithWeight(Surface, { Box.X + 12.0f, Box.Y + 9.0f, Box.Width - 24.0f, 12.0f }, 9.5f, kAccentBlue, "Open top", FontWeightClass::Medium);

    char SizeBuf[48] {};
    std::snprintf(SizeBuf, sizeof(SizeBuf), "%.1f x %.1f x %.1f m", static_cast<double>(Sx), static_cast<double>(Sy), static_cast<double>(Sz));
    TextCenteredWithWeight(Surface, { Box.X, Box.Bottom() - 18.0f, Box.Width, 14.0f }, 9.5f, kTextMuted, SizeBuf, FontWeightClass::Regular);
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                    CONSTRUCTION
//------------------------------------------------------------------------------------------------------------------------

SimulationInspectorPane::SimulationInspectorPane() noexcept
{
    ColourSpace::MultiStopGradientSource Grad {};
    Grad.Stops = {
        { 0.0f, { 1.00f, 0.85f, 0.45f, 1.0f } },
        { 0.5f, { 0.96f, 0.44f, 0.71f, 1.0f } },
        { 1.0f, { 0.22f, 0.74f, 0.97f, 1.0f } },
    };
    ActiveRampProfile.Source = std::move(Grad);
}

//------------------------------------------------------------------------------------------------------------------------
//                                                    TOP-LEVEL RENDER
//------------------------------------------------------------------------------------------------------------------------

void SimulationInspectorPane::Render(
    PixelSpace&                 Surface,
    Rectangle2D                 Bounds,
    SimulationWorkspaceSession& Session,
    const PaneInputReading&     Input,
    double                      DeltaSeconds) noexcept
{
    Surface.FillRectangle(Bounds, kInspectorBg, 0.0f);
    Surface.StrokeLine({ Bounds.X, Bounds.Y }, { Bounds.X, Bounds.Bottom() }, kBorderSoft, 1.0f);

    const ControlPointer Pointer = ConvertToControlPointer(Input);
    const float InnerX = Bounds.X + 14.0f;
    const float InnerW = Bounds.Width - 28.0f;

    Surface.PushClip(Bounds);

    // 1. Pinned Entity Header + Scope Bar (.pz-entity-header)
    float CursorY = RenderEntityHeader(Surface, InnerX, Bounds.Y + 14.0f, InnerW, Session, Pointer);

    // 2. Pinned Lettered Pill Tab Strip (.pz-tab-bar)
    const auto SelCat = Session.QuerySelectionCategory();
    if (SelCat == SelectionCategoryOrdinal::ParticleCloud)
    {
        static constexpr std::array<const char*, 4> kParticleTabs { "Effect", "Wind & FX", "Presets", "Timing" };
        uint32_t Page = Session.QueryParticleInspectorPage();
        CursorY = RenderLetteredTabBar(Surface, InnerX, CursorY, InnerW, kParticleTabs, Page, Pointer);
        Session.SetParticleInspectorPage(Page);
    }
    else if (SelCat == SelectionCategoryOrdinal::FluidForce || SelCat == SelectionCategoryOrdinal::BoundedForce)
    {
        static constexpr std::array<const char*, 3> kForceTabs { "Field", "Transform", "Timing" };
        uint32_t Page = Session.QueryForceInspectorPage();
        CursorY = RenderLetteredTabBar(Surface, InnerX, CursorY, InnerW, kForceTabs, Page, Pointer);
        Session.SetForceInspectorPage(Page);
    }
    else
    {
        static constexpr std::array<const char*, 4> kFluidTabs { "Stack", "Grid", "Shading", "Solver" };
        uint32_t Page = Session.QueryFluidInspectorPage();
        CursorY = RenderLetteredTabBar(Surface, InnerX, CursorY, InnerW, kFluidTabs, Page, Pointer);
        Session.SetFluidInspectorPage(Page);
    }

    // 3. Scrollable Page Cards Body (SmoothScrollView)
    const Rectangle2D BodyViewport { Bounds.X, CursorY, Bounds.Width, std::max(60.0f, Bounds.Bottom() - CursorY) };
    const SmoothScrollUpdateResult ScrollResult = ScrollView.Advance(BodyViewport, -1.0f, Pointer, Input.WheelDeltaY, 42.0f, DeltaSeconds);
    Surface.PushClip(BodyViewport);
    const float StartY = BodyViewport.Y - ScrollResult.DisplayOffsetY;
    float EndY = StartY;

    if (SelCat == SelectionCategoryOrdinal::ParticleCloud)
    {
        EndY = RenderParticleCloudPages(Surface, InnerX, StartY, InnerW, Session, Input, Pointer, DeltaSeconds);
    }
    else if (SelCat == SelectionCategoryOrdinal::FluidForce || SelCat == SelectionCategoryOrdinal::BoundedForce)
    {
        EndY = RenderForceFieldPages(Surface, InnerX, StartY, InnerW, Session, Input, Pointer, DeltaSeconds);
    }
    else
    {
        EndY = RenderFluidRegionPages(Surface, InnerX, StartY, InnerW, Session, Input, Pointer, DeltaSeconds);
    }

    Surface.PopClip();
    const float ContentH = std::max(0.0f, (EndY - StartY) + 18.0f);
    ScrollView.FinalizeContentHeight(BodyViewport.Height, ContentH);
    ScrollView.RenderIndicator(Surface, BodyViewport, ContentH, { Pointer.X, Pointer.Y }, 1.0f);
    Surface.PopClip();
}

//------------------------------------------------------------------------------------------------------------------------
//                                              ENTITY HEADER & SCOPE BAR
//------------------------------------------------------------------------------------------------------------------------

float SimulationInspectorPane::RenderEntityHeader(
    PixelSpace&                 Surface,
    float                       LeftX,
    float                       TopY,
    float                       InnerWidth,
    SimulationWorkspaceSession& Session,
    const ControlPointer&       Pointer) noexcept
{
    std::string Title {};
    std::string Subtitle {};
    bool GlobalScope = false;

    const auto SelCat = Session.QuerySelectionCategory();
    if (SelCat == SelectionCategoryOrdinal::ParticleCloud)
    {
        if (const WorkspaceParticleCloudEntry* Cloud = Session.QuerySelectedParticleCloud())
        {
            Title       = Cloud->Name;
            Subtitle    = Cloud->Category + "  |  Preset: " + Cloud->PresetId;
            GlobalScope = Cloud->GlobalScope;
        }
    }
    else if (SelCat == SelectionCategoryOrdinal::FluidForce)
    {
        if (!Session.QueryFluidForces().empty())
        {
            const auto& F = Session.QueryFluidForces()[0];
            Title    = F.Name;
            Subtitle = "Analytical 3D Force Field  |  Smooth reach";
        }
    }
    else
    {
        const auto& Fr = Session.QueryFluidRegion();
        Title = Session.QueryActiveSceneName() + " - Gas Region";
        char SubBuf[96] {};
        std::snprintf(SubBuf, sizeof(SubBuf), "%u x %u x %u voxels  |  %.1f x %.1f x %.1f m  |  Open top",
            Fr.Resolution[0], Fr.Resolution[1], Fr.Resolution[2],
            static_cast<double>(Fr.SizeMeters[0]), static_cast<double>(Fr.SizeMeters[1]), static_cast<double>(Fr.SizeMeters[2]));
        Subtitle = SubBuf;
    }

    TextWithWeight(Surface, { LeftX + 2.0f, TopY }, 20.0f, kTextPrimary, Title, FontWeightClass::Regular);
    TextWithWeight(Surface, { LeftX + 2.0f, TopY + 26.0f }, 10.5f, kTextMuted, Subtitle, FontWeightClass::Regular);

    // .pz-scope-bar pill (SCOPE | Local / Global)
    const Rectangle2D ScopeBar { LeftX, TopY + 46.0f, InnerWidth, 30.0f };
    Surface.FillRectangle(ScopeBar, kScopeFill, 15.0f);
    Surface.StrokeRectangle(ScopeBar, kBorderSoft, 15.0f, 1.0f);
    TextWithWeight(Surface, { ScopeBar.X + 12.0f, ScopeBar.Y + 9.0f }, 9.0f, kTextEyebrow, "SCOPE / FOLDER", FontWeightClass::Medium);

    const Rectangle2D Seg { ScopeBar.Right() - 122.0f, ScopeBar.Y + 3.0f, 118.0f, 24.0f };
    Surface.FillRectangle(Seg, kScopeSegBg, 12.0f);
    Surface.StrokeRectangle(Seg, kBorderSoft, 12.0f, 1.0f);

    const Rectangle2D LocalBtn  { Seg.X + 2.0f, Seg.Y + 2.0f, 56.0f, 20.0f };
    const Rectangle2D GlobalBtn { Seg.X + 60.0f, Seg.Y + 2.0f, 56.0f, 20.0f };

    if (!GlobalScope)
    {
        Surface.FillRectangle(LocalBtn, kScopeLocalActive, 10.0f);
    }
    else
    {
        Surface.FillRectangle(GlobalBtn, kScopeGlobalBg, 10.0f);
        Surface.StrokeRectangle(GlobalBtn, ColorRgba { 0x77u, 0xB4u, 0xBFu, 0x5Au }, 10.0f, 1.0f);
    }
    TextCenteredWithWeight(Surface, LocalBtn, 10.0f, !GlobalScope ? kTextPrimary : kTextMuted, "Local", !GlobalScope ? FontWeightClass::Medium : FontWeightClass::Regular);
    TextCenteredWithWeight(Surface, GlobalBtn, 10.0f, GlobalScope ? kScopeGlobalText : kTextMuted, "Global", GlobalScope ? FontWeightClass::Medium : FontWeightClass::Regular);

    if (ControlAppearance::QueryPointerOver(LocalBtn, Pointer) && Pointer.Pressed)
    {
        Session.PromoteSelectionToGlobal(false);
    }
    if (ControlAppearance::QueryPointerOver(GlobalBtn, Pointer) && Pointer.Pressed)
    {
        Session.PromoteSelectionToGlobal(true);
    }

    return TopY + 88.0f;
}

//------------------------------------------------------------------------------------------------------------------------
//                                            LETTERED PILL TAB STRIP
//------------------------------------------------------------------------------------------------------------------------

float SimulationInspectorPane::RenderLetteredTabBar(
    PixelSpace&                  Surface,
    float                        LeftX,
    float                        TopY,
    float                        InnerWidth,
    std::span<const char* const> Labels,
    uint32_t&                    InOutPage,
    const ControlPointer&        Pointer) noexcept
{
    const uint32_t Count = static_cast<uint32_t>(Labels.size());
    if (Count == 0u) return TopY;
    InOutPage %= Count;

    constexpr float StepD    = 26.0f;
    constexpr float CounterW = 28.0f;
    constexpr float Gap      = 6.0f;
    const float TrackX = LeftX + StepD + Gap;
    const float TrackW = InnerWidth - (StepD * 2.0f + CounterW + Gap * 3.0f);
    const float NextX  = TrackX + TrackW + Gap;
    const float CountX = NextX + StepD + Gap;

    // Prev '<' circle button
    const Rectangle2D PrevRect { LeftX, TopY + 3.0f, StepD, StepD };
    Surface.FillCircle(PrevRect.Center(), StepD * 0.5f, kScopeFill);
    Surface.StrokeCircle(PrevRect.Center(), StepD * 0.5f, kBorderSoft, 1.0f);
    TextCenteredWithWeight(Surface, PrevRect, 12.0f, kTextSecondary, "<", FontWeightClass::Regular);
    if (ControlAppearance::QueryPointerOver(PrevRect, Pointer) && Pointer.Pressed)
    {
        InOutPage = (InOutPage + Count - 1u) % Count;
    }

    // Center Pill Track (#141519) with proportional flex widths matching CSS (.pz-tab-pill flex: 1 0 auto)
    const Rectangle2D TrackRect { TrackX, TopY, TrackW, 33.0f };
    Surface.FillRectangle(TrackRect, kTabTrackBg, 16.5f);
    Surface.StrokeRectangle(TrackRect, kBorderSoft, 16.5f, 1.0f);

    const float PillGap = 2.0f;
    const float UsableW = TrackW - 6.0f - PillGap * static_cast<float>(Count - 1u);
    std::array<float, 6> DesiredW {};
    float TotalDesired = 0.0f;
    for (uint32_t I = 0u; I < Count && I < 6u; ++I)
    {
        DesiredW[I] = 24.0f + Surface.MeasureTextWidth(9.8f, Labels[I]) + 8.0f;
        TotalDesired += DesiredW[I];
    }
    const float ScaleW = (TotalDesired > 1.0f) ? (UsableW / TotalDesired) : 1.0f;

    float PillX = TrackX + 3.0f;
    for (uint32_t I = 0u; I < Count && I < 6u; ++I)
    {
        const float PillW = DesiredW[I] * ScaleW;
        const Rectangle2D Pill { PillX, TopY + 3.0f, PillW, 27.0f };
        const bool Active = (I == InOutPage);
        if (Active)
        {
            Surface.FillRectangle(Pill, kTabActiveBg, 13.5f);
            Surface.StrokeRectangle(Pill, kBorderMid, 13.5f, 1.0f);
        }
        // Lettered circle badge (A, B, C, D)
        const Point2D BadgeC { Pill.X + 11.0f, Pill.Y + 13.5f };
        Surface.FillCircle(BadgeC, 8.0f, Active ? kTabBadgeActiveBg : kTabBadgeIdleBg);
        char Letter[2] { static_cast<char>('A' + I), '\0' };
        TextCenteredWithWeight(Surface, { BadgeC.X - 8.0f, BadgeC.Y - 8.0f, 16.0f, 16.0f }, 9.0f,
            Active ? kTabBadgeActiveInk : kTextSecondary, Letter, FontWeightClass::SemiBold);

        // Clipped Tab label so it never bleeds into neighbor badge
        const Rectangle2D LabelClip { Pill.X + 21.0f, Pill.Y, std::max(4.0f, Pill.Width - 24.0f), Pill.Height };
        Surface.PushClip(LabelClip);
        TextWithWeight(Surface, { LabelClip.X, Pill.Y + 8.0f }, 9.8f,
            Active ? kTextPrimary : kTextMuted, Labels[I], Active ? FontWeightClass::Medium : FontWeightClass::Regular);
        Surface.PopClip();

        if (ControlAppearance::QueryPointerOver(Pill, Pointer) && Pointer.Pressed)
        {
            InOutPage = I;
        }
        PillX += PillW + PillGap;
    }

    // Next '>' circle button
    const Rectangle2D NextRect { NextX, TopY + 3.0f, StepD, StepD };
    Surface.FillCircle(NextRect.Center(), StepD * 0.5f, kScopeFill);
    Surface.StrokeCircle(NextRect.Center(), StepD * 0.5f, kBorderSoft, 1.0f);
    TextCenteredWithWeight(Surface, NextRect, 12.0f, kTextSecondary, ">", FontWeightClass::Regular);
    if (ControlAppearance::QueryPointerOver(NextRect, Pointer) && Pointer.Pressed)
    {
        InOutPage = (InOutPage + 1u) % Count;
    }

    // Counter "1 / 4"
    char CntBuf[16] {};
    std::snprintf(CntBuf, sizeof(CntBuf), "%u / %u", InOutPage + 1u, Count);
    TextRightWithWeight(Surface, { CountX, TopY + 9.0f, CounterW, 14.0f }, 10.5f, kTextMuted, CntBuf, FontWeightClass::Regular);

    return TopY + 45.0f;
}

//------------------------------------------------------------------------------------------------------------------------
//                                          FLUID REGION INSPECTOR (4 PAGES)
//------------------------------------------------------------------------------------------------------------------------

float SimulationInspectorPane::RenderFluidRegionPages(
    PixelSpace&                 Surface,
    float                       LeftX,
    float                       TopY,
    float                       InnerWidth,
    SimulationWorkspaceSession& Session,
    const PaneInputReading&     Input,
    const ControlPointer&       Pointer,
    double                      DeltaSeconds) noexcept
{
    float Y = TopY;
    const auto& Fr = Session.QueryFluidRegion();
    const uint32_t Page = Session.QueryFluidInspectorPage();

    if (Page == 0u) // (A) Stack
    {
        Y = DrawStatPair(Surface, LeftX, Y, InnerWidth,
            "Active layers", "4", kAccentGreen,
            "Keyed tracks", "2", kAccentAmber);

        // Gas Layer Stack Card (.property-card .layer-stack)
        const float CardH = 264.0f;
        DrawCardSurface(Surface, { LeftX, Y, InnerWidth, CardH });
        float Cy = DrawCardHeading(Surface, LeftX, Y, InnerWidth, "GAS LAYER STACK", "Simulation Stack", "4 layers");

        struct StackRowDesc { const char* Title; const char* Sub; const char* Badge; ColorRgba BadgeBg; ColorRgba BadgeInk; bool Selected; };
        static constexpr std::array<StackRowDesc, 4> kRows {{
            { "Disc Release Source", "Density 1.35  |  Temp 2.8 K", "SOURCE", ColorRgba{0x1Eu,0x29u,0x3Bu,0xFFu}, ColorRgba{0x93u,0xC5u,0xFDu,0xFFu}, true },
            { "Thermal Buoyancy",    "Lift 1.45  |  Cooling 0.35",  "SOLVER", ColorRgba{0x1Eu,0x20u,0x28u,0xFFu}, ColorRgba{0x9Cu,0xA3u,0xAFu,0xFFu}, false },
            { "Vorticity Confinement","Curl 0.42  |  Multi-scale",  "ACTIVE", ColorRgba{0x18u,0x35u,0x22u,0xFFu}, kAccentGreen, false },
            { "Combustion Plume",    "Fuel 1.20  |  Burn 1.15",     "FIRE",   ColorRgba{0x45u,0x1Au,0x03u,0xFFu}, ColorRgba{0xFDu,0xBAu,0x74u,0xFFu}, false },
        }};

        for (const auto& Row : kRows)
        {
            const Rectangle2D R { LeftX + 14.0f, Cy, InnerWidth - 28.0f, 44.0f };
            Surface.FillRectangle(R, Row.Selected ? ColorRgba { 0x1Du, 0x20u, 0x28u, 0xFFu } : kCardInset, 13.0f);
            Surface.StrokeRectangle(R, Row.Selected ? ColorRgba { 255u, 255u, 255u, 70u } : kBorderSoft, 13.0f, 1.0f);
            // Green circular power indicator
            Surface.FillCircle({ R.X + 20.0f, R.Y + 22.0f }, 9.0f, kAccentGreenWell);
            Surface.FillCircle({ R.X + 20.0f, R.Y + 22.0f }, 3.2f, kAccentGreen);
            TextWithWeight(Surface, { R.X + 38.0f, R.Y + 8.0f }, 12.0f, kTextPrimary, Row.Title, FontWeightClass::Regular);
            TextWithWeight(Surface, { R.X + 38.0f, R.Y + 25.0f }, 10.0f, kTextMuted, Row.Sub, FontWeightClass::Regular);
            // Right status badge
            const Rectangle2D B { R.Right() - 62.0f, R.Y + 13.0f, 52.0f, 18.0f };
            Surface.FillRectangle(B, Row.BadgeBg, 9.0f);
            TextCenteredWithWeight(Surface, B, 8.5f, Row.BadgeInk, Row.Badge, FontWeightClass::Medium);
            Cy += 50.0f;
        }
        Y += CardH + 12.0f;

        // Selected Layer Parameters Card (exact computed height for 3 ScalarSlider rows!)
        const float ParamCardH = kCardHeaderEyebrowH + 3.0f * kSliderRowHeightPx + kCardBottomPadPx;
        DrawCardSurface(Surface, { LeftX, Y, InnerWidth, ParamCardH });
        float Py = DrawCardHeading(Surface, LeftX, Y, InnerWidth, "SELECTED LAYER / SOLVER", "Fluid Dynamics", "Live MAC");
        float Buoy = Fr.Buoyancy;
        float Vort = Fr.Vorticity;
        float Comb = Fr.Combustion;
        bool Changed = false;
        Py = DrawReusableSliderControl(Surface, LeftX + 16.0f, Py, InnerWidth - 32.0f, 101u, "Buoyancy Lift", "m/s2", "%.2f", 0.0f, 4.0f, Buoy, ActiveSliderId, Pointer, Changed);
        Py = DrawReusableSliderControl(Surface, LeftX + 16.0f, Py, InnerWidth - 32.0f, 102u, "Vorticity Curl", "x", "%.2f", 0.0f, 2.0f, Vort, ActiveSliderId, Pointer, Changed);
        Py = DrawReusableSliderControl(Surface, LeftX + 16.0f, Py, InnerWidth - 32.0f, 103u, "Combustion Rate", "x", "%.2f", 0.0f, 3.0f, Comb, ActiveSliderId, Pointer, Changed);
        Y += ParamCardH + 12.0f;

        // Action Row (Reset fields | Frame region) using Frontier's CapsuleButton
        const float BtnW = (InnerWidth - 8.0f) * 0.5f;
        ButtonDescriptor ResetDesc {}; ResetDesc.Label = "Reset fields"; ResetDesc.Tone = ButtonTone::Secondary; ResetDesc.FontSize = 11.5f;
        ButtonDescriptor FrameDesc {}; FrameDesc.Label = "Frame region"; FrameDesc.Tone = ButtonTone::Secondary; FrameDesc.FontSize = 11.5f;
        if (CapsuleButton::Construct(Surface, { LeftX, Y, BtnW, 32.0f }, ResetDesc, Pointer).Pressed)
        {
            Session.ResetSimulation();
        }
        (void)CapsuleButton::Construct(Surface, { LeftX + BtnW + 8.0f, Y, BtnW, 32.0f }, FrameDesc, Pointer);
        Y += 44.0f;
    }
    else // (B) Grid / (C) Shading / (D) Solver
    {
        // Voxel Region Card with Big Light Figure + Isometric Schematic + ScalarSlider
        const float CardH = kCardHeaderEyebrowH + 36.0f + 136.0f + kSliderRowHeightPx + kCardBottomPadPx;
        DrawCardSurface(Surface, { LeftX, Y, InnerWidth, CardH });
        char ResBadge[32] {};
        std::snprintf(ResBadge, sizeof(ResBadge), "%u x %u x %u", Fr.Resolution[0], Fr.Resolution[1], Fr.Resolution[2]);
        float Cy = DrawCardHeading(Surface, LeftX, Y, InnerWidth, "GAS VOLUME / REGION", "Voxel Region", ResBadge);

        // Big Light optical figure (6.3 cm voxel)
        const float VoxelCm = (Fr.SizeMeters[1] / static_cast<float>(std::max(1u, Fr.Resolution[1]))) * 100.0f;
        char VoxBuf[16] {};
        std::snprintf(VoxBuf, sizeof(VoxBuf), "%.1f", static_cast<double>(VoxelCm));
        TextWithWeight(Surface, { LeftX + 16.0f, Cy - 4.0f }, 28.0f, kTextPrimary, VoxBuf, FontWeightClass::Light);
        TextWithWeight(Surface, { LeftX + 64.0f, Cy + 10.0f }, 12.5f, kTextMuted, "cm voxel", FontWeightClass::Regular);
        Cy += 36.0f;

        DrawFluidSchematic(Surface, { LeftX + 16.0f, Cy, InnerWidth - 32.0f, 124.0f }, Fr);
        Cy += 136.0f;

        float MaxCells = static_cast<float>(Fr.MaxCells);
        bool Changed = false;
        Cy = DrawReusableSliderControl(Surface, LeftX + 16.0f, Cy, InnerWidth - 32.0f, 110u, "Longest-axis cells", "cells", "%.0f", 16.0f, 160.0f, MaxCells, ActiveSliderId, Pointer, Changed);
        Y += CardH + 12.0f;

        // Region Bounds Card using Frontier's REAL Vector3CapsuleInput!
        const float BoundsCardH = 114.0f;
        DrawCardSurface(Surface, { LeftX, Y, InnerWidth, BoundsCardH });
        float By = DrawCardHeading(Surface, LeftX, Y, InnerWidth, "REGION EXTENTS", "Transform & Size", "meters");
        float Sx = Fr.SizeMeters[0], Sy = Fr.SizeMeters[1], Sz = Fr.SizeMeters[2];
        (void)Vector3CapsuleInput::Construct(Surface, { LeftX + 16.0f, By, InnerWidth - 32.0f, Vector3CapsuleInput::RecommendedHeightPx },
            "Bounds", "m", Sx, Sy, Sz, SizeVectorEdit, Input, false, 0.05f, DeltaSeconds);
        Y += BoundsCardH + 12.0f;
    }

    return Y;
}

//------------------------------------------------------------------------------------------------------------------------
//                                           FORCE FIELD INSPECTOR (3 PAGES)
//------------------------------------------------------------------------------------------------------------------------

float SimulationInspectorPane::RenderForceFieldPages(
    PixelSpace&                 Surface,
    float                       LeftX,
    float                       TopY,
    float                       InnerWidth,
    SimulationWorkspaceSession& Session,
    const PaneInputReading&     Input,
    const ControlPointer&       Pointer,
    double                      DeltaSeconds) noexcept
{
    float Y = TopY;
    if (Session.QueryFluidForces().empty()) return Y;
    const auto& Force = Session.QueryFluidForces()[0];

    // Card 1: Force Generator + Strength/Radius using Frontier's DropdownSelector & ScalarSlider
    const float Card1H = kCardHeaderEyebrowH + 56.0f + 2.0f * kSliderRowHeightPx + kCardBottomPadPx;
    DrawCardSurface(Surface, { LeftX, Y, InnerWidth, Card1H });
    float Cy = DrawCardHeading(Surface, LeftX, Y, InnerWidth, "FORCE FIELD", Force.Name, "Smooth reach");

    TextWithWeight(Surface, { LeftX + 16.0f, Cy }, 11.0f, kTextSecondary, "Generator model", FontWeightClass::Regular);
    (void)DropdownSelector::ConstructButton(Surface, { LeftX + 16.0f, Cy + 16.0f, InnerWidth - 32.0f, ControlMetrics::ControlHeight },
        Force.Name.c_str(), false, Pointer);
    Cy += 56.0f;

    float Str = Force.Strength;
    float Rad = Force.RadiusMeters;
    bool Changed = false;
    Cy = DrawReusableSliderControl(Surface, LeftX + 16.0f, Cy, InnerWidth - 32.0f, 201u, "Field Strength", "m/s2", "%.2f", -20.0f, 25.0f, Str, ActiveSliderId, Pointer, Changed);
    Cy = DrawReusableSliderControl(Surface, LeftX + 16.0f, Cy, InnerWidth - 32.0f, 202u, "Influence Radius", "m", "%.2f", 0.5f, 12.0f, Rad, ActiveSliderId, Pointer, Changed);
    Y += Card1H + 12.0f;

    // Card 2: Project Zero XYZ Transform using Frontier's REAL Vector3CapsuleInput!
    const float Card2H = 164.0f;
    DrawCardSurface(Surface, { LeftX, Y, InnerWidth, Card2H });
    float Ty = DrawCardHeading(Surface, LeftX, Y, InnerWidth, "TRANSFORM", "World Placement", "Project Zero");

    float Px = Force.PositionMeters[0], Py = Force.PositionMeters[1], Pz = Force.PositionMeters[2];
    (void)Vector3CapsuleInput::Construct(Surface, { LeftX + 16.0f, Ty, InnerWidth - 32.0f, Vector3CapsuleInput::RecommendedHeightPx },
        "Position", "m", Px, Py, Pz, PositionVectorEdit, Input, false, 0.02f, DeltaSeconds);
    Ty += Vector3CapsuleInput::RecommendedHeightPx + 10.0f;

    // Enabled toggle row using Frontier's REAL ExclusiveSelector!
    TextWithWeight(Surface, { LeftX + 16.0f, Ty + 4.0f }, 11.5f, kTextSecondary, "Force Field Active", FontWeightClass::Regular);
    (void)ExclusiveSelector::ConstructCompact(Surface, { LeftX + InnerWidth - 62.0f, Ty, 46.0f, 24.0f }, Force.Enabled, Pointer);
    Y += Card2H + 12.0f;

    return Y;
}

//------------------------------------------------------------------------------------------------------------------------
//                                        PARTICLE CLOUD INSPECTOR (4 PAGES)
//------------------------------------------------------------------------------------------------------------------------

float SimulationInspectorPane::RenderParticleCloudPages(
    PixelSpace&                 Surface,
    float                       LeftX,
    float                       TopY,
    float                       InnerWidth,
    SimulationWorkspaceSession& Session,
    const PaneInputReading&     Input,
    const ControlPointer&       Pointer,
    double                      DeltaSeconds) noexcept
{
    (void)DeltaSeconds;
    float Y = TopY;
    const WorkspaceParticleCloudEntry* Cloud = Session.QuerySelectedParticleCloud();
    if (Cloud == nullptr) return Y;

    const auto& Cp = Cloud->Simulator.QueryParameters();
    const auto Summary = Cloud->Simulator.QuerySummary();
    const uint32_t Page = Session.QueryParticleInspectorPage();

    if (Page == 0u) // (A) Effect
    {
        char AliveBuf[32] {};
        std::snprintf(AliveBuf, sizeof(AliveBuf), "%u / %u", Summary.ActiveCount, Cp.Capacity);
        Y = DrawStatPair(Surface, LeftX, Y, InnerWidth,
            "Alive / Cap", AliveBuf, kAccentBlue,
            "Engine", "C++20", kAccentGreen);

        // 2x2 Status Action Tiles (.status-grid)
        const float TileW = (InnerWidth - 8.0f) * 0.5f;
        const float TileH = 52.0f;
        (void)DrawStatusTile(Surface, { LeftX, Y, TileW, TileH }, "Enabled", Cloud->Enabled ? "ON" : "OFF", Cloud->Enabled, Pointer);
        (void)DrawStatusTile(Surface, { LeftX + TileW + 8.0f, Y, TileW, TileH }, "Burst", "FIRE", false, Pointer);
        Y += TileH + 8.0f;
        if (DrawStatusTile(Surface, { LeftX, Y, TileW, TileH }, "Reset", "CLEAR", false, Pointer))
        {
            Session.ResetSimulation();
        }
        if (DrawStatusTile(Surface, { LeftX + TileW + 8.0f, Y, TileW, TileH }, "Throw Ball", "KEY T", Cloud->Simulator.QueryBall().Active, Pointer))
        {
            Session.LaunchBallAtSelectedParticle({ 0.0f, 1.8f, 6.0f });
        }
        Y += TileH + 12.0f;

        // Card 1: Particle Appearance & Bokeh/Ribbon Controls (exact computed height for 4 ScalarSlider rows!)
        const float Card1H = kCardHeaderEyebrowH + 4.0f * kSliderRowHeightPx + kCardBottomPadPx;
        DrawCardSurface(Surface, { LeftX, Y, InnerWidth, Card1H });
        float Cy = DrawCardHeading(Surface, LeftX, Y, InnerWidth, "PARTICLE SYSTEM", Cloud->Name, Cloud->Category);

        float Rate  = Cp.RatePerSecond;
        float Speed = Cp.SpeedMaxMps;
        float Head  = Cp.HeadScale;
        float Life  = Cp.LifeMaxSec;
        bool Changed = false;
        Cy = DrawReusableSliderControl(Surface, LeftX + 16.0f, Cy, InnerWidth - 32.0f, 301u, "Release Rate", "/s", "%.0f", 10.0f, 1500.0f, Rate, ActiveSliderId, Pointer, Changed);
        Cy = DrawReusableSliderControl(Surface, LeftX + 16.0f, Cy, InnerWidth - 32.0f, 302u, "Velocity Max", "m/s", "%.2f", 0.1f, 15.0f, Speed, ActiveSliderId, Pointer, Changed);
        Cy = DrawReusableSliderControl(Surface, LeftX + 16.0f, Cy, InnerWidth - 32.0f, 303u, "Bokeh Head Scale", "x", "%.2f", 0.2f, 3.0f, Head, ActiveSliderId, Pointer, Changed);
        Cy = DrawReusableSliderControl(Surface, LeftX + 16.0f, Cy, InnerWidth - 32.0f, 304u, "Lifetime Max", "s", "%.2f", 0.2f, 10.0f, Life, ActiveSliderId, Pointer, Changed);
        Y += Card1H + 12.0f;

        // Card 2: Mograph / 3D Effectors A & B (exact computed height: 2 toggles + 2 ScalarSliders!)
        const float Card2H = kCardHeaderEyebrowH + 2.0f * 34.0f + 2.0f * kSliderRowHeightPx + kCardBottomPadPx;
        DrawCardSurface(Surface, { LeftX, Y, InnerWidth, Card2H });
        float Ey = DrawCardHeading(Surface, LeftX, Y, InnerWidth, "3D EFFECTORS", "Effectors A & B",
            Cp.EffectorA.Enabled ? "LIVE 3D" : "IDLE");

        TextWithWeight(Surface, { LeftX + 16.0f, Ey + 4.0f }, 11.5f, kTextSecondary, "Effector A (Live Grid & Gizmo)", FontWeightClass::Regular);
        if (ExclusiveSelector::ConstructCompact(Surface, { LeftX + InnerWidth - 62.0f, Ey, 46.0f, 24.0f }, Cp.EffectorA.Enabled, Pointer).Pressed)
        {
            Session.ToggleParticleEffectorA(Cloud->Id, !Cp.EffectorA.Enabled, 1.35f);
        }
        Ey += 34.0f;

        float EffSize = Cp.EffectorA.SizeMeters;
        Ey = DrawReusableSliderControl(Surface, LeftX + 16.0f, Ey, InnerWidth - 32.0f, 305u, "Effector A Radius", "m", "%.2f", 0.2f, 4.0f, EffSize, ActiveSliderId, Pointer, Changed);

        TextWithWeight(Surface, { LeftX + 16.0f, Ey + 4.0f }, 11.5f, kTextSecondary, "Effector B", FontWeightClass::Regular);
        if (ExclusiveSelector::ConstructCompact(Surface, { LeftX + InnerWidth - 62.0f, Ey, 46.0f, 24.0f }, Cp.EffectorB.Enabled, Pointer).Pressed)
        {
            Session.ToggleParticleEffectorB(Cloud->Id, !Cp.EffectorB.Enabled, 1.0f);
        }
        Ey += 34.0f;

        float Blend = Cp.EffectorBlend;
        Ey = DrawReusableSliderControl(Surface, LeftX + 16.0f, Ey, InnerWidth - 32.0f, 306u, "Effector Blend", "", "%.2f", 0.0f, 1.0f, Blend, ActiveSliderId, Pointer, Changed);
        Y += Card2H + 12.0f;

        // Card 3: Colour Ramp Editor using Frontier's REAL ColourRampEditor!
        if (auto* Grad = std::get_if<ColourSpace::MultiStopGradientSource>(&ActiveRampProfile.Source))
        {
            if (Grad->Stops.size() >= 3u)
            {
                Grad->Stops[0].LinearTint = { Cp.ColourA[0], Cp.ColourA[1], Cp.ColourA[2], 1.0f };
                Grad->Stops[1].LinearTint = {
                    (Cp.ColourA[0] + Cp.ColourB[0]) * 0.5f,
                    (Cp.ColourA[1] + Cp.ColourB[1]) * 0.5f,
                    (Cp.ColourA[2] + Cp.ColourB[2]) * 0.5f, 1.0f
                };
                Grad->Stops[2].LinearTint = { Cp.ColourB[0], Cp.ColourB[1], Cp.ColourB[2], 1.0f };
            }
        }

        const float RampCardH = 216.0f;
        DrawCardSurface(Surface, { LeftX, Y, InnerWidth, RampCardH });
        float Ry = DrawCardHeading(Surface, LeftX, Y, InnerWidth, "COLOUR RAMP", "15-Driver Colour Ramp", "Linear");
        (void)ColourRampEditor::Construct(Surface, { LeftX + 16.0f, Ry, InnerWidth - 32.0f, 152.0f },
            "Particle Ramp", ActiveRampProfile, RampEditorSession, Pointer);
        Y += RampCardH + 12.0f;
    }
    else if (Page == 1u) // (B) Wind & FX — PolarDirectionDial + ScalarSlider + 17 Bounded Force Models!
    {
        const auto& Aw = Session.QueryAmbientWind();
        const float WindCardH = kCardHeaderEyebrowH + 120.0f + 2.0f * kSliderRowHeightPx + kCardBottomPadPx;
        DrawCardSurface(Surface, { LeftX, Y, InnerWidth, WindCardH });
        float Wy = DrawCardHeading(Surface, LeftX, Y, InnerWidth, "ENVIRONMENT", "Particle Wind Field", "Shared GPU");

        // Frontier's REAL PolarDirectionDial compass!
        float OutAz = Aw.BearingDegrees;
        float OutEl = 0.0f;
        bool DialChanged = false;
        PolarDirectionDial::Construct(Surface, { LeftX + InnerWidth * 0.5f, Wy + 56.0f }, 48.0f,
            Aw.BearingDegrees, 0.0f, false, Input, OutAz, OutEl, DialChanged, true);
        Wy += 120.0f;

        float WindSpd = Aw.SpeedMps;
        float Turb    = Aw.Turbulence;
        bool Changed  = false;
        Wy = DrawReusableSliderControl(Surface, LeftX + 16.0f, Wy, InnerWidth - 32.0f, 320u, "Wind Speed", "m/s", "%.2f", 0.0f, 15.0f, WindSpd, ActiveSliderId, Pointer, Changed);
        Wy = DrawReusableSliderControl(Surface, LeftX + 16.0f, Wy, InnerWidth - 32.0f, 321u, "Turbulence", "", "%.2f", 0.0f, 4.0f, Turb, ActiveSliderId, Pointer, Changed);
        Y += WindCardH + 12.0f;

        // 17 Bounded Force Field Models Card
        const float ForcesH = 216.0f;
        DrawCardSurface(Surface, { LeftX, Y, InnerWidth, ForcesH });
        float Fy = DrawCardHeading(Surface, LeftX, Y, InnerWidth, "FORCE FIELDS", "Bounded Force Models", "17 models");
        (void)DropdownSelector::ConstructButton(Surface, { LeftX + 16.0f, Fy, InnerWidth - 32.0f, ControlMetrics::ControlHeight },
            "+ Add Bounded Force Field...", false, Pointer);
        Fy += 40.0f;

        for (const auto& Bf : Session.QueryBoundedForces())
        {
            const Rectangle2D Row { LeftX + 16.0f, Fy, InnerWidth - 32.0f, 46.0f };
            (void)DrawStatusTile(Surface, Row, Bf.Token, Bf.Enabled ? "ACTIVE" : "OFF", Bf.Enabled, Pointer);
            Fy += 54.0f;
        }
        Y += ForcesH + 12.0f;
    }
    else // (C) Presets / (D) Timing
    {
        const float PresetsH = 380.0f;
        DrawCardSurface(Surface, { LeftX, Y, InnerWidth, PresetsH });
        float Py = DrawCardHeading(Surface, LeftX, Y, InnerWidth, "PARTICLE LIBRARY", "102 Unified Presets", "15 categories");
        const auto Presets = Session.QueryPresetRegistry().QueryPresets();
        const int32_t ShowCount = std::min<int32_t>(8, static_cast<int32_t>(Presets.size()));
        for (int32_t I = 0; I < ShowCount; ++I)
        {
            const Rectangle2D R { LeftX + 16.0f, Py, InnerWidth - 32.0f, 34.0f };
            const bool Current = (Presets[static_cast<size_t>(I)].Id == Cloud->PresetId);
            Surface.FillRectangle(R, Current ? kTabActiveBg : kCardInset, 11.0f);
            Surface.StrokeRectangle(R, Current ? kBorderMid : kBorderSoft, 11.0f, 1.0f);
            const auto& Ca = Presets[static_cast<size_t>(I)].Parameters.ColourA;
            Surface.FillCircle({ R.X + 16.0f, R.Y + 17.0f }, 5.5f, ColorRgba {
                static_cast<uint8_t>(std::clamp(Ca[0] * 255.0f, 0.0f, 255.0f)),
                static_cast<uint8_t>(std::clamp(Ca[1] * 255.0f, 0.0f, 255.0f)),
                static_cast<uint8_t>(std::clamp(Ca[2] * 255.0f, 0.0f, 255.0f)), 255u });
            TextWithWeight(Surface, { R.X + 30.0f, R.Y + 10.0f }, 11.5f, kTextPrimary, Presets[static_cast<size_t>(I)].Name, FontWeightClass::Regular);
            TextRightWithWeight(Surface, { R.X + 30.0f, R.Y + 11.0f, R.Width - 42.0f, 14.0f }, 9.5f, kTextMuted, Presets[static_cast<size_t>(I)].Category, FontWeightClass::Regular);
            Py += 40.0f;
        }
        Y += PresetsH + 12.0f;
    }

    return Y;
}

} // namespace Frontier::Workspaces::Simulation
