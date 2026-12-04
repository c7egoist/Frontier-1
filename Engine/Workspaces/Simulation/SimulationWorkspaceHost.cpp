/*============================================================================================================================================
                                                     SIMULATIONWORKSPACEHOST.CPP
============================================================================================================================================*/
// 🧩 Gate 3 & Gate 6 — Complete 1:1 Project Zero Simulation Workspace Host mirroring Experimental/FluidEditor/Styles/FluidEditor.css
//    Built exclusively with Frontier PixelSpace, WorkspaceTabStrip (trapezoidal tabs), TypographyRepository (Inter OFL), and verified Panes.

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Workspaces/Simulation/SimulationWorkspaceHost.h"

#include "Engine/Components/Appearance/TypographyRepository.h"
#include "Engine/Components/Docking/WorkspaceTabStrip.h"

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

constexpr ColorRgba kRootBg          { 0x09u, 0x09u, 0x0Bu, 0xFFu }; // --bg-root: #09090b
constexpr ColorRgba kPanelBg         { 0x0Fu, 0x10u, 0x12u, 0xFFu }; // --bg-panel: #0f1012
constexpr ColorRgba kViewportBg      { 0x0Bu, 0x0Cu, 0x0Eu, 0xFFu }; // --bg-viewport: #0b0c0e
constexpr ColorRgba kNotchBg         { 0x15u, 0x16u, 0x19u, 0xFFu }; // .notch: #151619
constexpr ColorRgba kTabFill         { 0x12u, 0x13u, 0x16u, 0xFFu }; // active trapezoidal tab
constexpr ColorRgba kCardBg          { 0x17u, 0x18u, 0x1Bu, 0xFFu }; // --bg-card: #17181b
constexpr ColorRgba kPillBg          { 0x1Au, 0x1Bu, 0x1Fu, 0xFFu }; // #1a1b1f
constexpr ColorRgba kSegBg           { 0x16u, 0x17u, 0x1Au, 0xFFu }; // #16171a
constexpr ColorRgba kPrimaryCream    { 0xF0u, 0xF1u, 0xF4u, 0xFFu }; // #f0f1f4
constexpr ColorRgba kPrimaryInk      { 0x11u, 0x11u, 0x14u, 0xFFu }; // #111
constexpr ColorRgba kBorderSoft      { 0xFFu, 0xFFu, 0xFFu, 0x12u }; // rgba(255,255,255,0.07)
constexpr ColorRgba kBorderStrong    { 0xFFu, 0xFFu, 0xFFu, 0x24u }; // rgba(255,255,255,0.14)
constexpr ColorRgba kTextPrimary     { 0xF2u, 0xF3u, 0xF5u, 0xFFu }; // #f2f3f5
constexpr ColorRgba kTextSecondary   { 0xA6u, 0xAAu, 0xB3u, 0xFFu }; // #a6aab3
constexpr ColorRgba kTextMuted       { 0x6Eu, 0x72u, 0x7Bu, 0xFFu }; // #6e727b
constexpr ColorRgba kAccentGreen     { 0x34u, 0xC7u, 0x59u, 0xFFu }; // #34c759
constexpr ColorRgba kAccentAmber     { 0xF5u, 0xA5u, 0x24u, 0xFFu }; // #f5a524
constexpr ColorRgba kAccentBlue      { 0x38u, 0xBDu, 0xF8u, 0xFFu }; // #38bdf8

void HostText(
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

void HostTextCentered(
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

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                    INITIALIZATION
//------------------------------------------------------------------------------------------------------------------------

bool SimulationWorkspaceHost::Initialize(
    const std::string_view ParticlePresetsDirectory,
    std::string*           OutError)
{
    return Session.Initialize(ParticlePresetsDirectory, OutError);
}

//------------------------------------------------------------------------------------------------------------------------
//                                                TRAPEZOIDAL TABSTRIP & NOTCH
//------------------------------------------------------------------------------------------------------------------------

void SimulationWorkspaceHost::RenderDockTabBar(
    PixelSpace& Surface,
    Rectangle2D BarRect,
    const char* TabTitle,
    const bool  ShowCentreNotch,
    const char* NotchTitle) const noexcept
{
    Surface.FillRectangle(BarRect, kRootBg, 0.0f);

    // Real Frontier WorkspaceTabStrip trapezoidal tab (ConstructWorkspaceTabContour)
    const Components::WorkspaceTabMetrics Metrics = Components::ConstructWorkspaceTabMetrics(1.0f);
    const float TabW = std::max(108.0f, Surface.MeasureTextWidth(10.8f, TabTitle) + 54.0f);
    const float TabY = BarRect.Y + 4.0f;
    const float TabH = BarRect.Height - 4.0f;
    const Components::WorkspaceTabContour Contour = Components::ConstructWorkspaceTabContour(
        BarRect.X + 4.0f, TabY, TabW, TabH, Metrics, false);

    if (Contour.VertexCount == 4u)
    {
        const std::array<Point2D, 4> Pts {{
            { Contour.Vertices[0].X, Contour.Vertices[0].Y },
            { Contour.Vertices[1].X, Contour.Vertices[1].Y },
            { Contour.Vertices[2].X, Contour.Vertices[2].Y },
            { Contour.Vertices[3].X, Contour.Vertices[3].Y },
        }};
        Surface.FillPolygon(Pts, kTabFill);
        Surface.StrokeLine(Pts[0], Pts[1], ColorRgba { 44u, 46u, 52u, 255u }, 1.0f);
        Surface.StrokeLine(Pts[1], Pts[2], ColorRgba { 44u, 46u, 52u, 255u }, 1.0f);
        Surface.StrokeLine(Pts[3], Pts[0], ColorRgba { 44u, 46u, 52u, 255u }, 1.0f);
    }

    HostText(Surface, { BarRect.X + 20.0f, TabY + 7.0f }, 10.8f, kTextPrimary, TabTitle, FontWeightClass::Regular);

    if (ShowCentreNotch && NotchTitle != nullptr)
    {
        constexpr float NotchW = 204.0f;
        const float Nx = BarRect.X + (BarRect.Width - NotchW) * 0.5f;
        const float Ny = BarRect.Y;
        const float Nh = BarRect.Height - 2.0f;
        const std::array<Point2D, 4> NotchPoly {{
            { Nx,                Ny },
            { Nx + NotchW,       Ny },
            { Nx + NotchW - 14.0f, Ny + Nh },
            { Nx + 14.0f,        Ny + Nh },
        }};
        Surface.FillPolygon(NotchPoly, kNotchBg);
        Surface.StrokeLine(NotchPoly[0], NotchPoly[3], kBorderStrong, 1.0f);
        Surface.StrokeLine(NotchPoly[3], NotchPoly[2], kBorderStrong, 1.0f);
        Surface.StrokeLine(NotchPoly[2], NotchPoly[1], kBorderStrong, 1.0f);

        Surface.FillCircle({ Nx + 28.0f, Ny + Nh * 0.5f }, 3.8f, kAccentGreen);
        HostText(Surface, { Nx + 39.0f, Ny + 8.0f }, 10.8f, kTextPrimary, NotchTitle, FontWeightClass::Medium);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                              VIEWPORT OVERLAY CHROME
//------------------------------------------------------------------------------------------------------------------------

void SimulationWorkspaceHost::RenderViewportArea(
    PixelSpace&             Surface,
    Rectangle2D             ViewportBounds,
    const PaneInputReading& Input,
    double                  DeltaSeconds) noexcept
{
    const ControlPointer& Pointer = Input.PrimaryPointer;

    Surface.FillRectangle(ViewportBounds, kViewportBg, 0.0f);
    Surface.PushClip(ViewportBounds);

    // Subtle 3D viewport background reference grid (Viewport 3D rendering intentionally decoupled behind host interface)
    constexpr float GridStep = 44.0f;
    const ColorRgba GridInk { 0x16u, 0x18u, 0x1Du, 0xFFu };
    for (float X = ViewportBounds.X + GridStep; X < ViewportBounds.Right(); X += GridStep)
    {
        Surface.StrokeLine({ X, ViewportBounds.Y }, { X, ViewportBounds.Bottom() }, GridInk, 1.0f);
    }
    for (float Y = ViewportBounds.Y + GridStep; Y < ViewportBounds.Bottom(); Y += GridStep)
    {
        Surface.StrokeLine({ ViewportBounds.X, Y }, { ViewportBounds.Right(), Y }, GridInk, 1.0f);
    }

    // 1. Top Viewport Toolbar (.viewport-toolbar)
    const float TbX = ViewportBounds.X + 12.0f;
    const float TbY = ViewportBounds.Y + 10.0f;

    // Scene icon + title + subtitle
    const Rectangle2D IconBox { TbX, TbY, 30.0f, 30.0f };
    Surface.FillRectangle(IconBox, kPillBg, 9.0f);
    Surface.StrokeRectangle(IconBox, kBorderSoft, 9.0f, 1.0f);
    Surface.FillCircle(IconBox.Center(), 5.0f, kAccentAmber);

    HostText(Surface, { TbX + 38.0f, TbY + 2.0f }, 12.5f, kTextPrimary, Session.QueryActiveSceneName(), FontWeightClass::Regular);
    HostText(Surface, { TbX + 38.0f, TbY + 17.0f }, 9.5f, kTextMuted, "Unified Simulation Workspace  |  102 ParticleSpace Presets", FontWeightClass::Regular);

    // REALTIME chip
    const Rectangle2D ChipRect { TbX + 266.0f, TbY + 4.0f, 66.0f, 22.0f };
    Surface.StrokeRectangle(ChipRect, kBorderStrong, 6.0f, 1.0f);
    HostTextCentered(Surface, ChipRect, 8.8f, kTextSecondary, "REALTIME", FontWeightClass::Medium);

    // Right-side Segmented Shading Strip + 3D Gizmo toggle + Directory button
    const float RightEdge = ViewportBounds.Right() - 12.0f;
    const Rectangle2D DirBtn { RightEdge - 90.0f, TbY, 90.0f, 30.0f };
    Surface.FillRectangle(DirBtn, Session.QueryDrawerOpen() ? kPrimaryCream : kPillBg, 15.0f);
    Surface.StrokeRectangle(DirBtn, kBorderSoft, 15.0f, 1.0f);
    HostTextCentered(Surface, DirBtn, 11.0f, Session.QueryDrawerOpen() ? kPrimaryInk : kTextSecondary, "Directory", FontWeightClass::Regular);
    if (ControlAppearance::QueryPointerOver(DirBtn, Pointer) && Pointer.Pressed)
    {
        Session.SetDrawerOpen(!Session.QueryDrawerOpen());
    }

    const Rectangle2D GizmoBtn { DirBtn.X - 86.0f, TbY, 78.0f, 30.0f };
    Surface.FillRectangle(GizmoBtn, Session.QueryGizmoVisible() ? ColorRgba { 0x1Du, 0x2Du, 0x3Au, 0xFFu } : kPillBg, 15.0f);
    Surface.StrokeRectangle(GizmoBtn, Session.QueryGizmoVisible() ? kAccentBlue : kBorderSoft, 15.0f, 1.0f);
    HostTextCentered(Surface, GizmoBtn, 10.8f, Session.QueryGizmoVisible() ? kAccentBlue : kTextSecondary, "3D Gizmo", FontWeightClass::Medium);
    if (ControlAppearance::QueryPointerOver(GizmoBtn, Pointer) && Pointer.Pressed)
    {
        Session.SetGizmoVisible(!Session.QueryGizmoVisible());
    }

    const Rectangle2D SegBar { GizmoBtn.X - 200.0f, TbY, 192.0f, 30.0f };
    Surface.FillRectangle(SegBar, kSegBg, 15.0f);
    Surface.StrokeRectangle(SegBar, kBorderSoft, 15.0f, 1.0f);
    static constexpr std::array<const char*, 3> kModes { "Shaded", "Wire", "Forces" };
    const float ModeW = (SegBar.Width - 6.0f) / 3.0f;
    for (uint32_t I = 0u; I < 3u; ++I)
    {
        const Rectangle2D Mb { SegBar.X + 3.0f + static_cast<float>(I) * ModeW, SegBar.Y + 2.0f, ModeW, 26.0f };
        const bool Active = (ShadingViewIndex == I);
        if (Active) Surface.FillRectangle(Mb, kPrimaryCream, 13.0f);
        HostTextCentered(Surface, Mb, 10.5f, Active ? kPrimaryInk : kTextSecondary, kModes[I], FontWeightClass::Regular);
        if (ControlAppearance::QueryPointerOver(Mb, Pointer) && Pointer.Pressed) ShadingViewIndex = I;
    }

    // 2. Clean Decoupled Viewport Host Interface Card (centered in open area above drawer)
    const float OpenBottom = Session.QueryDrawerOpen() ? (ViewportBounds.Bottom() - 278.0f) : (ViewportBounds.Bottom() - 62.0f);
    const float CenterY    = (TbY + 42.0f + OpenBottom) * 0.5f;
    const float CenterX    = ViewportBounds.X + ViewportBounds.Width * 0.5f;

    if (OpenBottom - (TbY + 42.0f) > 130.0f)
    {
        const Rectangle2D HostCard { CenterX - 220.0f, CenterY - 68.0f, 440.0f, 136.0f };
        Surface.FillRectangle(HostCard, ColorRgba { 0x14u, 0x15u, 0x19u, 0xEAu }, 18.0f);
        Surface.StrokeRectangle(HostCard, kBorderStrong, 18.0f, 1.0f);

        HostText(Surface, { HostCard.X + 18.0f, HostCard.Y + 15.0f }, 9.0f, kAccentBlue, "VIEWPORT HOST INTERFACE  /  DECOUPLED", FontWeightClass::SemiBold);
        HostText(Surface, { HostCard.X + 18.0f, HostCard.Y + 32.0f }, 13.5f, kTextPrimary, "C++20 ParticleSpace + Fluid + ForceFields Active", FontWeightClass::Regular);

        // Live Gizmo Target Chips from QueryGizmoTargets() (active gizmos surfaced so every mode reflects live selection)
        std::vector<WorkspaceGizmoTarget> Gizmos = Session.QueryGizmoTargets();
        std::stable_partition(Gizmos.begin(), Gizmos.end(), [](const WorkspaceGizmoTarget& G) { return G.Active; });
        float Gx = HostCard.X + 18.0f;
        float Gy = HostCard.Y + 60.0f;
        for (size_t I = 0u; I < std::min<size_t>(Gizmos.size(), 8u); ++I)
        {
            const Rectangle2D Gc { Gx, Gy, 96.0f, 24.0f };
            Surface.FillRectangle(Gc, Gizmos[I].Active ? kAccentAmber : ColorRgba { 0x20u, 0x22u, 0x27u, 0xFFu }, 12.0f);
            Surface.StrokeRectangle(Gc, kBorderSoft, 12.0f, 1.0f);
            HostTextCentered(Surface, Gc, 9.8f, Gizmos[I].Active ? kPrimaryInk : kTextSecondary, Gizmos[I].Label, FontWeightClass::Medium);
            Gx += 102.0f;
            if (I == 3u) { Gx = HostCard.X + 18.0f; Gy += 30.0f; }
        }
        HostText(Surface, { HostCard.X + 18.0f, HostCard.Bottom() - 22.0f }, 9.8f, kTextMuted,
            "Viewport 3D wiring held decoupled pending Viewport update directive", FontWeightClass::Regular);
    }

    // 3. Bottom Viewport Footer (.viewport-footer: frosted transport pill + legend card)
    if (!Session.QueryDrawerOpen())
    {
        const float FootY = ViewportBounds.Bottom() - 48.0f;
        const Rectangle2D TransPill { ViewportBounds.X + 12.0f, FootY, 214.0f, 38.0f };
        Surface.FillRectangle(TransPill, ColorRgba { 0x12u, 0x13u, 0x16u, 0xEBu }, 19.0f);
        Surface.StrokeRectangle(TransPill, kBorderSoft, 19.0f, 1.0f);

        const Point2D PlayC { TransPill.X + 20.0f, TransPill.Y + 19.0f };
        Surface.FillCircle(PlayC, 14.0f, kPrimaryCream);
        if (Session.QueryPlaying())
        {
            Surface.FillRectangle({ PlayC.X - 4.0f, PlayC.Y - 5.0f, 3.0f, 10.0f }, kPrimaryInk, 1.0f);
            Surface.FillRectangle({ PlayC.X + 1.5f, PlayC.Y - 5.0f, 3.0f, 10.0f }, kPrimaryInk, 1.0f);
        }
        else
        {
            const std::array<Point2D, 3> Tri {{{ PlayC.X - 3.5f, PlayC.Y - 5.0f }, { PlayC.X + 5.5f, PlayC.Y }, { PlayC.X - 3.5f, PlayC.Y + 5.0f }}};
            Surface.FillPolygon(Tri, kPrimaryInk);
        }

        char ClkBuf[24] {};
        std::snprintf(ClkBuf, sizeof(ClkBuf), "%.2fs", static_cast<double>(Session.QueryElapsedSeconds()));
        HostText(Surface, { TransPill.X + 44.0f, TransPill.Y + 6.0f }, 12.0f, kTextPrimary, ClkBuf, FontWeightClass::Regular);
        HostText(Surface, { TransPill.X + 44.0f, TransPill.Y + 21.0f }, 9.5f, kTextMuted, Session.QueryPlaying() ? "Playing  1.0x" : "Paused  Live Eff", FontWeightClass::Regular);

        // Right-side Legend Card (.legend-card)
        const Rectangle2D LegCard { ViewportBounds.Right() - 168.0f, FootY - 8.0f, 156.0f, 46.0f };
        Surface.FillRectangle(LegCard, ColorRgba { 0x12u, 0x13u, 0x16u, 0xEBu }, 12.0f);
        Surface.StrokeRectangle(LegCard, kBorderSoft, 12.0f, 1.0f);
        HostText(Surface, { LegCard.X + 10.0f, LegCard.Y + 7.0f }, 9.8f, kTextSecondary, "Velocity / Energy", FontWeightClass::Regular);
        // Multi-segment gradient ramp bar
        const float RampW = LegCard.Width - 20.0f;
        for (int S = 0; S < 24; ++S)
        {
            const float T = static_cast<float>(S) / 23.0f;
            const ColorRgba C {
                static_cast<uint8_t>(56.0f + T * 199.0f),
                static_cast<uint8_t>(189.0f - T * 60.0f),
                static_cast<uint8_t>(248.0f - T * 212.0f), 255u };
            Surface.FillRectangle({ LegCard.X + 10.0f + (RampW * static_cast<float>(S)) / 24.0f, LegCard.Y + 22.0f, RampW / 24.0f + 0.6f, 6.0f }, C, 2.0f);
        }
        HostText(Surface, { LegCard.X + 10.0f, LegCard.Y + 32.0f }, 8.5f, kTextMuted, "0.0 m/s", FontWeightClass::Regular);
        HostText(Surface, { LegCard.Right() - 44.0f, LegCard.Y + 32.0f }, 8.5f, kTextMuted, "12.0 m/s", FontWeightClass::Regular);
    }

    // 4. Content Directory Drawer or Centered Pull Tab
    if (Session.QueryDrawerOpen())
    {
        const Rectangle2D DrawerRect { ViewportBounds.X + 10.0f, ViewportBounds.Bottom() - 274.0f, ViewportBounds.Width - 20.0f, 248.0f };
        Drawer.RenderDrawer(Surface, DrawerRect, Session, Input, DeltaSeconds);
    }
    Drawer.RenderPullTab(Surface, ViewportBounds, Session, Pointer);

    Surface.PopClip();
}

//------------------------------------------------------------------------------------------------------------------------
//                                                    BOTTOM STATUS BAR
//------------------------------------------------------------------------------------------------------------------------

void SimulationWorkspaceHost::RenderStatusBar(
    PixelSpace& Surface,
    Rectangle2D StatusBounds) const noexcept
{
    Surface.FillRectangle(StatusBounds, kPanelBg, 0.0f);
    Surface.StrokeLine({ StatusBounds.X, StatusBounds.Y }, { StatusBounds.Right(), StatusBounds.Y }, ColorRgba { 0u, 0u, 0u, 255u }, 1.0f);

    struct StatusCell { const char* Label; std::string Reading; };
    const auto& Fr = Session.QueryFluidRegion();
    char GridBuf[24] {};
    std::snprintf(GridBuf, sizeof(GridBuf), "%ux%ux%u", Fr.Resolution[0], Fr.Resolution[1], Fr.Resolution[2]);

    const std::array<StatusCell, 4> Cells {{
        { "REALTIME", "60 fps  C++20" },
        { "SOLVER",   "Unified ParticleSpace + FluidMAC" },
        { "GRID",     GridBuf },
        { "PRESETS",  std::to_string(Session.QueryPresetRegistry().QueryPresetCount()) + " loaded" },
    }};

    float X = StatusBounds.X + 14.0f;
    for (const auto& Cell : Cells)
    {
        HostText(Surface, { X, StatusBounds.Y + 3.0f }, 7.5f, kTextMuted, Cell.Label, FontWeightClass::Medium);
        HostText(Surface, { X, StatusBounds.Y + 13.0f }, 9.8f, kTextSecondary, Cell.Reading, FontWeightClass::Regular);
        X += std::max(90.0f, Surface.MeasureTextWidth(9.8f, Cell.Reading.c_str()) + 28.0f);
    }

    const char* RightText = "VIEWPORT INTERFACE READY";
    const float Rw = Surface.MeasureTextWidth(9.5f, RightText);
    Surface.FillCircle({ StatusBounds.Right() - Rw - 24.0f, StatusBounds.Y + 13.0f }, 3.2f, kAccentGreen);
    HostText(Surface, { StatusBounds.Right() - Rw - 14.0f, StatusBounds.Y + 8.0f }, 9.5f, kAccentGreen, RightText, FontWeightClass::Medium);
}

//------------------------------------------------------------------------------------------------------------------------
//                                                 FULL WORKSPACE RENDER
//------------------------------------------------------------------------------------------------------------------------

void SimulationWorkspaceHost::RenderWorkspace(
    PixelSpace&             Surface,
    Rectangle2D             WindowBounds,
    const PaneInputReading& Input,
    double                  DeltaSeconds) noexcept
{
    Session.Tick(static_cast<float>(DeltaSeconds));
    Surface.FillRectangle(WindowBounds, kRootBg, 0.0f);

    constexpr float OutlinerW  = 284.0f; // --outliner-w: 284px
    constexpr float InspectorW = 358.0f; // --inspector-w: 358px
    constexpr float TabStripH  = 30.0f;  // --tabstrip-h: 30px
    constexpr float StatusH    = 26.0f;  // --statusbar-h: 26px
    constexpr float TimelineH  = 168.0f; // .timeline-dock
    constexpr float DockGap    = 2.0f;

    const float MainH   = std::max(200.0f, WindowBounds.Height - StatusH);
    const float CentreX = WindowBounds.X + OutlinerW + DockGap;
    const float CentreW = std::max(360.0f, WindowBounds.Width - OutlinerW - InspectorW - DockGap * 2.0f);
    const float InspX   = CentreX + CentreW + DockGap;

    // 1. Left Outliner Dock (TabStrip + OutlinerPane)
    RenderDockTabBar(Surface, { WindowBounds.X, WindowBounds.Y, OutlinerW, TabStripH }, "Outliner", false, nullptr);
    Outliner.Render(Surface, { WindowBounds.X, WindowBounds.Y + TabStripH, OutlinerW, MainH - TabStripH }, Session, Input, DeltaSeconds);

    // 2. Centre Column (TabStrip with Notch + Viewport Area + Timeline Dock)
    RenderDockTabBar(Surface, { CentreX, WindowBounds.Y, CentreW, TabStripH }, "Simulation", true, "Frontier Simulation");
    const float VpH = std::max(140.0f, MainH - TabStripH - TimelineH);
    RenderViewportArea(Surface, { CentreX, WindowBounds.Y + TabStripH, CentreW, VpH }, Input, DeltaSeconds);
    Timeline.Render(Surface, { CentreX, WindowBounds.Y + TabStripH + VpH, CentreW, TimelineH }, Session, Input);

    // 3. Right Inspector Dock (TabStrip + InspectorPane)
    RenderDockTabBar(Surface, { InspX, WindowBounds.Y, InspectorW, TabStripH }, "Inspector", false, nullptr);
    Inspector.Render(Surface, { InspX, WindowBounds.Y + TabStripH, InspectorW, MainH - TabStripH }, Session, Input, DeltaSeconds);

    // 4. Bottom Status Bar (26px)
    RenderStatusBar(Surface, { WindowBounds.X, WindowBounds.Y + MainH, WindowBounds.Width, StatusH });
}

} // namespace Frontier::Workspaces::Simulation
