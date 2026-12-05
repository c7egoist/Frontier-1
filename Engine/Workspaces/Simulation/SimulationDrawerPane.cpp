/*============================================================================================================================================
                                                      SIMULATIONDRAWERPANE.CPP
============================================================================================================================================*/
// 🧩 Gate 5 — 1:1 Project Zero Content Directory Drawer mirroring Experimental/FluidEditor/Styles/FluidEditor.css (.drawer-tab, .drawer, preset card grid)

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Workspaces/Simulation/SimulationDrawerPane.h"

#include "Engine/Components/Appearance/TypographyRepository.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

namespace Frontier::Workspaces::Simulation
{
namespace
{

constexpr ColorRgba kDrawerBg         { 0x12u, 0x13u, 0x16u, 0xFFu }; // #121316
constexpr ColorRgba kDrawerHeadBg     { 0x14u, 0x15u, 0x19u, 0xFFu }; // #141519
constexpr ColorRgba kPullTabBg        { 0x15u, 0x16u, 0x19u, 0xFFu }; // #151619
constexpr ColorRgba kSegBg            { 0x0Du, 0x0Eu, 0x11u, 0xFFu }; // #0d0e11
constexpr ColorRgba kSegActiveBg      { 0x2Bu, 0x2Eu, 0x35u, 0xFFu }; // #2b2e35
constexpr ColorRgba kCardBg           { 0x19u, 0x1Au, 0x1Fu, 0xFFu }; // #191a1f
constexpr ColorRgba kThumbBg          { 0x0Fu, 0x10u, 0x13u, 0xFFu }; // #0f1013
constexpr ColorRgba kPrimaryCream     { 0xF0u, 0xF1u, 0xF4u, 0xFFu }; // #f0f1f4
constexpr ColorRgba kPrimaryInk       { 0x11u, 0x11u, 0x14u, 0xFFu }; // #111
constexpr ColorRgba kBorderSoft       { 0xFFu, 0xFFu, 0xFFu, 0x12u }; // rgba(255,255,255,0.07)
constexpr ColorRgba kBorderStrong     { 0xFFu, 0xFFu, 0xFFu, 0x24u }; // rgba(255,255,255,0.14)
constexpr ColorRgba kTextPrimary      { 0xF0u, 0xF2u, 0xF6u, 0xFFu }; // #f0f2f6
constexpr ColorRgba kTextSecondary    { 0xA6u, 0xAAu, 0xB3u, 0xFFu }; // #a6aab3
constexpr ColorRgba kTextMuted        { 0x6Eu, 0x72u, 0x7Bu, 0xFFu }; // #6e727b
constexpr ColorRgba kAccentAmber      { 0xF5u, 0xA5u, 0x24u, 0xFFu }; // #f5a524

void DrawerText(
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
    Surface.Text(Pos, SizePx, Ink, Text.data(), Text.data() + Text.size());
    if (Face != nullptr) ImGui::PopFont();
}

void DrawerTextCentered(
    PixelSpace&      Surface,
    Rectangle2D      Bounds,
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
    const std::string Owned(Text);
    Surface.TextCentered(Bounds, SizePx, Ink, Owned.c_str());
    if (Face != nullptr) ImGui::PopFont();
}

void DrawPresetThumbnail(
    PixelSpace&                              Surface,
    Rectangle2D                              ThumbRect,
    const ParticleSpace::ParticleUnifiedParameters& P) noexcept
{
    Surface.FillRectangle(ThumbRect, kThumbBg, 10.0f);
    Surface.StrokeRectangle(ThumbRect, kBorderSoft, 10.0f, 1.0f);

    const ColorRgba ColA {
        static_cast<uint8_t>(std::clamp(P.ColourA[0] * 255.0f, 0.0f, 255.0f)),
        static_cast<uint8_t>(std::clamp(P.ColourA[1] * 255.0f, 0.0f, 255.0f)),
        static_cast<uint8_t>(std::clamp(P.ColourA[2] * 255.0f, 0.0f, 255.0f)), 255u };
    const ColorRgba ColB {
        static_cast<uint8_t>(std::clamp(P.ColourB[0] * 255.0f, 0.0f, 255.0f)),
        static_cast<uint8_t>(std::clamp(P.ColourB[1] * 255.0f, 0.0f, 255.0f)),
        static_cast<uint8_t>(std::clamp(P.ColourB[2] * 255.0f, 0.0f, 255.0f)), 255u };

    const Point2D C = ThumbRect.Center();
    Surface.FillCircle(C, 26.0f, ColorRgba { ColA.Red, ColA.Green, ColA.Blue, 36u });
    Surface.FillCircle(C, 15.0f, ColorRgba { ColA.Red, ColA.Green, ColA.Blue, 85u });
    // Mini particle constellation preview
    for (int I = 0; I < 9; ++I)
    {
        const float Ang = static_cast<float>(I) * 0.72f + 0.3f;
        const float Rad = 7.0f + static_cast<float>((I * 7) % 19);
        const Point2D Pt { C.X + std::cos(Ang) * Rad * 1.4f, C.Y + std::sin(Ang) * Rad * 0.72f };
        const ColorRgba Dot = (I % 2 == 0) ? ColA : ColB;
        Surface.FillCircle(Pt, (I % 3 == 0) ? 3.2f : 2.1f, Dot);
    }
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                           CENTERED TRAPEZOIDAL PULL TAB
//------------------------------------------------------------------------------------------------------------------------

void SimulationDrawerPane::RenderPullTab(
    PixelSpace&                 Surface,
    Rectangle2D                 ViewportBounds,
    SimulationWorkspaceSession& Session,
    const ControlPointer&       Pointer) noexcept
{
    constexpr float TabW = 216.0f;
    constexpr float TabH = 26.0f;
    const float X = ViewportBounds.X + (ViewportBounds.Width - TabW) * 0.5f;
    const float Y = ViewportBounds.Bottom() - TabH;

    const std::array<Point2D, 4> Trap {{
        { X + 16.0f,        Y },
        { X + TabW - 16.0f, Y },
        { X + TabW,         Y + TabH },
        { X,                Y + TabH },
    }};
    Surface.FillPolygon(Trap, kPullTabBg);
    Surface.StrokeLine(Trap[0], Trap[1], kBorderStrong, 1.0f);
    Surface.StrokeLine(Trap[0], Trap[3], kBorderStrong, 1.0f);
    Surface.StrokeLine(Trap[1], Trap[2], kBorderStrong, 1.0f);

    const Rectangle2D HitRect { X, Y, TabW, TabH };
    DrawerTextCentered(Surface, HitRect, 11.0f, kTextSecondary,
        Session.QueryDrawerOpen() ? "v  Content Directory" : "^  Content Directory", FontWeightClass::Regular);

    if (ControlAppearance::QueryPointerOver(HitRect, Pointer) && Pointer.Pressed)
    {
        Session.SetDrawerOpen(!Session.QueryDrawerOpen());
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                               CONTENT DIRECTORY DRAWER
//------------------------------------------------------------------------------------------------------------------------

void SimulationDrawerPane::RenderDrawer(
    PixelSpace&                 Surface,
    Rectangle2D                 Bounds,
    SimulationWorkspaceSession& Session,
    const PaneInputReading&     Input,
    double                      DeltaSeconds) noexcept
{
    const ControlPointer& Pointer = Input.PrimaryPointer;

    Surface.FillRectangle(Bounds, kDrawerBg, 18.0f);
    Surface.StrokeRectangle(Bounds, kBorderStrong, 18.0f, 1.0f);
    Surface.PushClip(Bounds);

    // 1. Drawer Header (.drawer-head: Brand + 5-tab segmented bar + category filter chips)
    constexpr float HeadH = 82.0f;
    const Rectangle2D HeadRect { Bounds.X, Bounds.Y, Bounds.Width, HeadH };
    Surface.FillRectangle(HeadRect, kDrawerHeadBg, 0.0f);
    Surface.StrokeLine({ HeadRect.X, HeadRect.Bottom() }, { HeadRect.Right(), HeadRect.Bottom() }, kBorderSoft, 1.0f);

    DrawerText(Surface, { Bounds.X + 16.0f, Bounds.Y + 10.0f }, 8.5f, kTextMuted, "PRESET LIBRARY", FontWeightClass::Medium);
    DrawerText(Surface, { Bounds.X + 16.0f, Bounds.Y + 22.0f }, 15.0f, kTextPrimary, "Content Directory", FontWeightClass::Regular);

    // Segmented 5-tab strip (.drawer-head .seg)
    struct DrawerTabItem { const char* Label; const char* Count; };
    static constexpr std::array<DrawerTabItem, 5> kTabs {{
        { "Scenes",    "38"  },
        { "Particles", "102" },
        { "Forces",    "20"  },
        { "Sources",   "6"   },
        { "Flipbook",  ""    },
    }};

    const float SegX = Bounds.X + 164.0f;
    const float SegY = Bounds.Y + 11.0f;
    const float SegW = std::min(430.0f, Bounds.Width - 180.0f);
    Surface.FillRectangle({ SegX, SegY, SegW, 32.0f }, kSegBg, 16.0f);
    Surface.StrokeRectangle({ SegX, SegY, SegW, 32.0f }, kBorderSoft, 16.0f, 1.0f);

    const float TabW = (SegW - 6.0f) / 5.0f;
    for (uint32_t I = 0u; I < 5u; ++I)
    {
        const Rectangle2D Tr { SegX + 3.0f + static_cast<float>(I) * TabW, SegY + 3.0f, TabW, 26.0f };
        const bool Active = (Session.QueryDrawerTab() == I);
        if (Active) Surface.FillRectangle(Tr, kSegActiveBg, 13.0f);
        std::string Full = kTabs[I].Label;
        if (kTabs[I].Count[0] != '\0') { Full += " "; Full += kTabs[I].Count; }
        DrawerTextCentered(Surface, Tr, 10.2f, Active ? kTextPrimary : kTextSecondary, Full, Active ? FontWeightClass::Medium : FontWeightClass::Regular);
        if (ControlAppearance::QueryPointerOver(Tr, Pointer) && Pointer.Pressed)
        {
            Session.SetDrawerTab(I);
        }
    }

    // Sub-filter category chips (.drawer-subfilters)
    static constexpr std::array<const char*, 6> kCats {
        "All (102)", "Pyro & Water", "Silk & Curl", "Motion & Grids", "Storms & Weather", "Sci-Fi & Plasma"
    };
    float ChipX = Bounds.X + 16.0f;
    const float ChipY = Bounds.Y + 51.0f;
    for (uint32_t I = 0u; I < kCats.size(); ++I)
    {
        const float Cw = Surface.MeasureTextWidth(10.2f, kCats[I]) + 20.0f;
        if (ChipX + Cw > Bounds.Right() - 16.0f) break;
        const Rectangle2D Cr { ChipX, ChipY, Cw, 22.0f };
        const bool Active = (CategoryFilterIndex == I);
        Surface.FillRectangle(Cr, Active ? kPrimaryCream : kCardBg, 11.0f);
        DrawerTextCentered(Surface, Cr, 10.2f, Active ? kPrimaryInk : kTextSecondary, kCats[I], Active ? FontWeightClass::Medium : FontWeightClass::Regular);
        if (ControlAppearance::QueryPointerOver(Cr, Pointer) && Pointer.Pressed) CategoryFilterIndex = I;
        ChipX += Cw + 6.0f;
    }

    // 2. Preset Cards Grid (.drawer-body)
    const Rectangle2D BodyRect { Bounds.X, Bounds.Y + HeadH, Bounds.Width, std::max(40.0f, Bounds.Height - HeadH) };
    const SmoothScrollUpdateResult ScrollRes = ScrollView.Advance(BodyRect, -1.0f, Pointer, Input.WheelDeltaY, 48.0f, DeltaSeconds);
    Surface.PushClip(BodyRect);

    const auto Presets = Session.QueryPresetRegistry().QueryPresets();
    const float Pad  = 14.0f;
    const float Gap  = 10.0f;
    const int32_t Cols = std::max(3, static_cast<int32_t>((Bounds.Width - Pad * 2.0f) / 148.0f));
    const float CardW = (Bounds.Width - Pad * 2.0f - Gap * static_cast<float>(Cols - 1)) / static_cast<float>(Cols);
    const float CardH = 148.0f;

    const float StartY = BodyRect.Y + 12.0f - ScrollRes.DisplayOffsetY;
    const WorkspaceParticleCloudEntry* SelectedCloud = Session.QuerySelectedParticleCloud();
    const int32_t RenderCount = std::min<int32_t>(static_cast<int32_t>(Presets.size()), Cols * 2);

    for (int32_t I = 0; I < RenderCount; ++I)
    {
        const int32_t Col = I % Cols;
        const int32_t Row = I / Cols;
        const float Cx = Bounds.X + Pad + static_cast<float>(Col) * (CardW + Gap);
        const float Cy = StartY + static_cast<float>(Row) * (CardH + Gap);
        const Rectangle2D Card { Cx, Cy, CardW, CardH };

        const auto& Preset = Presets[static_cast<size_t>(I)];
        const bool Loaded  = (SelectedCloud != nullptr && SelectedCloud->PresetId == Preset.Id);

        Surface.FillRectangle(Card, kCardBg, 14.0f);
        Surface.StrokeRectangle(Card, Loaded ? kAccentAmber : kBorderSoft, 14.0f, Loaded ? 1.4f : 1.0f);

        // Thumbnail preview
        const Rectangle2D Thumb { Cx + 8.0f, Cy + 8.0f, CardW - 16.0f, 76.0f };
        DrawPresetThumbnail(Surface, Thumb, Preset.Parameters);

        // Top-right badge pill
        const Rectangle2D Badge { Thumb.Right() - 56.0f, Thumb.Y + 6.0f, 50.0f, 16.0f };
        Surface.FillRectangle(Badge, Loaded ? kAccentAmber : ColorRgba { 0x0Cu, 0x0Du, 0x10u, 0xD0u }, 8.0f);
        DrawerTextCentered(Surface, Badge, 8.2f, Loaded ? kPrimaryInk : kTextSecondary, Loaded ? "LOADED" : "PRESET", FontWeightClass::SemiBold);

        // Title & Category pill
        const Rectangle2D TitleClip { Cx + 9.0f, Cy + 90.0f, CardW - 18.0f, 32.0f };
        Surface.PushClip(TitleClip);
        DrawerText(Surface, { Cx + 9.0f, Cy + 91.0f }, 11.5f, kTextPrimary, Preset.Name, FontWeightClass::Medium);
        DrawerText(Surface, { Cx + 9.0f, Cy + 108.0f }, 9.5f, kTextMuted, Preset.Category, FontWeightClass::Regular);
        Surface.PopClip();

        // Bottom "+ Add" chip
        const Rectangle2D AddChip { Cx + 9.0f, Cy + CardH - 25.0f, 64.0f, 18.0f };
        Surface.FillRectangle(AddChip, ColorRgba { 0x11u, 0x12u, 0x16u, 0xFFu }, 9.0f);
        Surface.StrokeRectangle(AddChip, kBorderSoft, 9.0f, 1.0f);
        DrawerTextCentered(Surface, AddChip, 8.8f, kTextSecondary, "+ Spawn", FontWeightClass::Regular);

        if (ControlAppearance::QueryPointerOver(Card, Pointer) && Pointer.Pressed)
        {
            const std::string NewId = Session.AddParticleCloud(Preset.Id);
            if (!NewId.empty()) Session.Select(SelectionCategoryOrdinal::ParticleCloud, NewId);
        }
    }

    Surface.PopClip();
    const int32_t TotalRows = (RenderCount + Cols - 1) / Cols;
    const float ContentH = static_cast<float>(TotalRows) * (CardH + Gap) + 20.0f;
    ScrollView.FinalizeContentHeight(BodyRect.Height, ContentH);
    ScrollView.RenderIndicator(Surface, BodyRect, ContentH, { Pointer.X, Pointer.Y }, 1.0f);

    Surface.PopClip();
}

} // namespace Frontier::Workspaces::Simulation
