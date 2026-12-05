/*============================================================================================================================================
                                                     SIMULATIONTIMELINEPANE.CPP
============================================================================================================================================*/
// 🧩 Gate 4 — 1:1 Project Zero Timeline Dock mirroring Experimental/FluidEditor/Styles/FluidEditor.css (.timeline-dock, .tl-bar, .tl-ruler, .tl-key, .tl-playhead)

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Workspaces/Simulation/SimulationTimelinePane.h"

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

constexpr ColorRgba kPanelBg         { 0x0Fu, 0x10u, 0x12u, 0xFFu }; // --bg-panel: #0f1012
constexpr ColorRgba kRulerBg         { 0x14u, 0x15u, 0x18u, 0xFFu }; // #141518
constexpr ColorRgba kGroupRowBg      { 0x15u, 0x16u, 0x1Au, 0xFFu }; // #15161a
constexpr ColorRgba kTransportBg     { 0x16u, 0x17u, 0x1Bu, 0xFFu }; // #16171b
constexpr ColorRgba kPillActiveBg    { 0x2Au, 0x2Cu, 0x33u, 0xFFu }; // #2a2c33
constexpr ColorRgba kPrimaryCream    { 0xF0u, 0xF1u, 0xF4u, 0xFFu }; // #f0f1f4
constexpr ColorRgba kPrimaryInk      { 0x11u, 0x11u, 0x14u, 0xFFu }; // #111
constexpr ColorRgba kBorderSoft      { 0xFFu, 0xFFu, 0xFFu, 0x11u }; // rgba(255,255,255,0.065)
constexpr ColorRgba kTextPrimary     { 0xF2u, 0xF3u, 0xF5u, 0xFFu }; // #f2f3f5
constexpr ColorRgba kTextSecondary   { 0xA6u, 0xAAu, 0xB3u, 0xFFu }; // #a6aab3
constexpr ColorRgba kTextMuted       { 0x6Eu, 0x72u, 0x7Bu, 0xFFu }; // #6e727b
constexpr ColorRgba kAccentAmber     { 0xF5u, 0xA5u, 0x24u, 0xFFu }; // #f5a524
constexpr ColorRgba kAccentBlue      { 0x38u, 0xBDu, 0xF8u, 0xFFu }; // #38bdf8
constexpr ColorRgba kAccentViolet    { 0xA7u, 0x8Bu, 0xFAu, 0xFFu }; // #a78bfa
constexpr ColorRgba kAccentRed       { 0xF0u, 0x53u, 0x5Au, 0xFFu }; // #f0535a

void TimelineText(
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

void DrawDiamondKey(PixelSpace& Surface, Point2D Center, float Half, ColorRgba Fill, bool Selected) noexcept
{
    const std::array<Point2D, 4> Pts {{
        { Center.X, Center.Y - Half },
        { Center.X + Half, Center.Y },
        { Center.X, Center.Y + Half },
        { Center.X - Half, Center.Y },
    }};
    Surface.FillPolygon(Pts, Fill);
    const ColorRgba Stroke = Selected ? kTextPrimary : ColorRgba { 0u, 0u, 0u, 220u };
    for (size_t I = 0u; I < 4u; ++I)
    {
        Surface.StrokeLine(Pts[I], Pts[(I + 1u) % 4u], Stroke, Selected ? 1.4f : 1.0f);
    }
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                    TIMELINE RENDER
//------------------------------------------------------------------------------------------------------------------------

void SimulationTimelinePane::Render(
    PixelSpace&                 Surface,
    Rectangle2D                 Bounds,
    SimulationWorkspaceSession& Session,
    const PaneInputReading&     Input) noexcept
{
    const ControlPointer& Pointer = Input.PrimaryPointer;

    Surface.FillRectangle(Bounds, kPanelBg, 0.0f);
    Surface.StrokeLine({ Bounds.X, Bounds.Y }, { Bounds.Right(), Bounds.Y }, ColorRgba { 0u, 0u, 0u, 255u }, 1.0f);
    Surface.PushClip(Bounds);

    // 1. Top Toolbar (.tl-bar: 34px)
    constexpr float BarH   = 34.0f;
    constexpr float LabelW = 168.0f;
    const Rectangle2D BarRect { Bounds.X, Bounds.Y, Bounds.Width, BarH };
    Surface.StrokeLine({ BarRect.X, BarRect.Bottom() }, { BarRect.Right(), BarRect.Bottom() }, kBorderSoft, 1.0f);

    // Transport pill (.tl-transport: |<  Play/Pause  >|)
    const Rectangle2D TransRect { Bounds.X + 10.0f, Bounds.Y + 4.0f, 92.0f, 26.0f };
    Surface.FillRectangle(TransRect, kTransportBg, 13.0f);
    Surface.StrokeRectangle(TransRect, kBorderSoft, 13.0f, 1.0f);

    // Rewind |<
    const Rectangle2D RwBtn { TransRect.X + 3.0f, TransRect.Y + 2.0f, 26.0f, 22.0f };
    Surface.StrokeLine({ RwBtn.X + 9.0f, RwBtn.Y + 7.0f }, { RwBtn.X + 9.0f, RwBtn.Y + 15.0f }, kTextSecondary, 1.4f);
    const std::array<Point2D, 3> RwTri {{{ RwBtn.X + 17.0f, RwBtn.Y + 7.0f }, { RwBtn.X + 10.5f, RwBtn.Y + 11.0f }, { RwBtn.X + 17.0f, RwBtn.Y + 15.0f }}};
    Surface.FillPolygon(RwTri, kTextSecondary);
    if (ControlAppearance::QueryPointerOver(RwBtn, Pointer) && Pointer.Pressed) Session.ResetSimulation();

    // Play/Pause primary cream pill
    const Rectangle2D PlayBtn { TransRect.X + 32.0f, TransRect.Y + 2.0f, 28.0f, 22.0f };
    Surface.FillRectangle(PlayBtn, kPrimaryCream, 11.0f);
    if (Session.QueryPlaying())
    {
        Surface.FillRectangle({ PlayBtn.X + 10.0f, PlayBtn.Y + 6.5f, 3.0f, 9.0f }, kPrimaryInk, 1.0f);
        Surface.FillRectangle({ PlayBtn.X + 15.0f, PlayBtn.Y + 6.5f, 3.0f, 9.0f }, kPrimaryInk, 1.0f);
    }
    else
    {
        const std::array<Point2D, 3> PlayTri {{{ PlayBtn.X + 11.0f, PlayBtn.Y + 6.0f }, { PlayBtn.X + 19.0f, PlayBtn.Y + 11.0f }, { PlayBtn.X + 11.0f, PlayBtn.Y + 16.0f }}};
        Surface.FillPolygon(PlayTri, kPrimaryInk);
    }
    if (ControlAppearance::QueryPointerOver(PlayBtn, Pointer) && Pointer.Pressed) Session.SetPlaying(!Session.QueryPlaying());

    // Step >|
    const Rectangle2D StepBtn { TransRect.X + 63.0f, TransRect.Y + 2.0f, 26.0f, 22.0f };
    const std::array<Point2D, 3> StepTri {{{ StepBtn.X + 9.0f, StepBtn.Y + 7.0f }, { StepBtn.X + 15.5f, StepBtn.Y + 11.0f }, { StepBtn.X + 9.0f, StepBtn.Y + 15.0f }}};
    Surface.FillPolygon(StepTri, kTextSecondary);
    Surface.StrokeLine({ StepBtn.X + 17.0f, StepBtn.Y + 7.0f }, { StepBtn.X + 17.0f, StepBtn.Y + 15.0f }, kTextSecondary, 1.4f);
    if (ControlAppearance::QueryPointerOver(StepBtn, Pointer) && Pointer.Pressed) Session.StepSimulation(1.0f / 60.0f);

    // Tabular time readout
    char TimeBuf[48] {};
    std::snprintf(TimeBuf, sizeof(TimeBuf), "%.2fs", static_cast<double>(Session.QueryElapsedSeconds()));
    TimelineText(Surface, { TransRect.Right() + 12.0f, Bounds.Y + 9.5f }, 13.0f, kTextPrimary, TimeBuf, FontWeightClass::Regular);
    char DurBuf[32] {};
    std::snprintf(DurBuf, sizeof(DurBuf), "/ %.1fs  |  %.1fx", static_cast<double>(Session.QueryTimelineDurationSeconds()), static_cast<double>(Session.QueryTimeScale()));
    TimelineText(Surface, { TransRect.Right() + 56.0f, Bounds.Y + 11.5f }, 10.5f, kTextMuted, DurBuf, FontWeightClass::Regular);

    // Auto-key button (.tl-bar button.autokey)
    const Rectangle2D AutoKeyBtn { TransRect.Right() + 148.0f, Bounds.Y + 6.0f, 78.0f, 22.0f };
    Surface.FillRectangle(AutoKeyBtn, AutoKeyEnabled ? ColorRgba { 0xF0u, 0x53u, 0x5Au, 0x38u } : kTransportBg, 11.0f);
    Surface.StrokeRectangle(AutoKeyBtn, AutoKeyEnabled ? kAccentRed : kBorderSoft, 11.0f, 1.0f);
    Surface.FillCircle({ AutoKeyBtn.X + 12.0f, AutoKeyBtn.Y + 11.0f }, 3.8f, AutoKeyEnabled ? kAccentRed : kTextMuted);
    TimelineText(Surface, { AutoKeyBtn.X + 21.0f, AutoKeyBtn.Y + 5.5f }, 10.0f, AutoKeyEnabled ? kTextPrimary : kTextSecondary, "Auto-Key", FontWeightClass::Regular);
    if (ControlAppearance::QueryPointerOver(AutoKeyBtn, Pointer) && Pointer.Pressed) AutoKeyEnabled = !AutoKeyEnabled;

    // Right view switcher (.tl-views: Dope Sheet | Curves)
    const Rectangle2D DopeBtn   { Bounds.Right() - 144.0f, Bounds.Y + 7.0f, 74.0f, 20.0f };
    const Rectangle2D CurvesBtn { Bounds.Right() - 66.0f,  Bounds.Y + 7.0f, 56.0f, 20.0f };
    Surface.FillRectangle(DopeBtn, !CurvesMode ? kPillActiveBg : ColorRgba { 0u, 0u, 0u, 0u }, 10.0f);
    Surface.FillRectangle(CurvesBtn, CurvesMode ? kPillActiveBg : ColorRgba { 0u, 0u, 0u, 0u }, 10.0f);
    TimelineText(Surface, { DopeBtn.X + 10.0f, DopeBtn.Y + 4.5f }, 10.0f, !CurvesMode ? kTextPrimary : kTextMuted, "Dope Sheet", FontWeightClass::Regular);
    TimelineText(Surface, { CurvesBtn.X + 11.0f, CurvesBtn.Y + 4.5f }, 10.0f, CurvesMode ? kTextPrimary : kTextMuted, "Curves", FontWeightClass::Regular);
    if (ControlAppearance::QueryPointerOver(DopeBtn, Pointer) && Pointer.Pressed) CurvesMode = false;
    if (ControlAppearance::QueryPointerOver(CurvesBtn, Pointer) && Pointer.Pressed) CurvesMode = true;

    // 2. Time Ruler Row (.tl-ruler-row: 24px, #141518)
    constexpr float RulerH = 24.0f;
    const float RulerY = Bounds.Y + BarH;
    const Rectangle2D RulerRow { Bounds.X, RulerY, Bounds.Width, RulerH };
    Surface.FillRectangle(RulerRow, kRulerBg, 0.0f);
    Surface.StrokeLine({ RulerRow.X, RulerRow.Bottom() }, { RulerRow.Right(), RulerRow.Bottom() }, kBorderSoft, 1.0f);
    Surface.StrokeLine({ Bounds.X + LabelW, RulerY }, { Bounds.X + LabelW, Bounds.Bottom() }, kBorderSoft, 1.0f);
    TimelineText(Surface, { Bounds.X + 12.0f, RulerY + 6.5f }, 9.5f, kTextMuted, "TRACKS", FontWeightClass::Medium);

    const float LaneX = Bounds.X + LabelW + 14.0f;
    const float LaneW = std::max(80.0f, Bounds.Width - LabelW - 28.0f);
    const float Dur   = std::max(1.0f, Session.QueryTimelineDurationSeconds());

    for (int Sec = 0; Sec <= 12; Sec += 2)
    {
        const float Frac = static_cast<float>(Sec) / 12.0f;
        const float Tx   = LaneX + Frac * LaneW;
        Surface.StrokeLine({ Tx, RulerY + 16.0f }, { Tx, RulerY + 23.0f }, ColorRgba { 0x44u, 0x46u, 0x50u, 0xFFu }, 1.0f);
        char TickBuf[12] {};
        std::snprintf(TickBuf, sizeof(TickBuf), "%ds", Sec);
        const float LabelX = (Sec == 12) ? (Tx - 18.0f) : ((Sec == 0) ? (Tx - 2.0f) : (Tx - 6.0f));
        TimelineText(Surface, { LabelX, RulerY + 4.0f }, 9.0f, kTextMuted, TickBuf, FontWeightClass::Regular);
    }
    // Amber Loop End Marker (.tl-loop-end)
    Surface.FillRectangle({ LaneX + LaneW - 1.0f, RulerY, 2.0f, Bounds.Bottom() - RulerY }, kAccentAmber, 0.0f);

    // 3. Dope Sheet Rows (.tl-rows with amber/blue/violet keyframe diamonds & easing spans)
    struct TrackRow { const char* Name; const char* Channel; ColorRgba Tint; float K0; float K1; float K2; bool Focused; };
    static constexpr std::array<TrackRow, 4> kTracks {{
        { "Gas Region",           "Buoyancy",   kAccentAmber,  0.04f, 0.42f, 0.85f, true  },
        { "Directional Wind",     "Strength",   kAccentBlue,   0.08f, 0.54f, 0.90f, false },
        { "Bokeh Stream Ribbons", "Head Scale", kAccentViolet, 0.02f, 0.35f, 0.78f, false },
        { "Effector Cube Matrix", "Effector A", kAccentAmber,  0.15f, 0.62f, 0.94f, false },
    }};

    float RowY = RulerY + RulerH + 4.0f;
    for (const auto& Tr : kTracks)
    {
        if (RowY + 24.0f > Bounds.Bottom()) break;
        if (Tr.Focused)
        {
            Surface.FillRectangle({ Bounds.X, RowY, LabelW, 24.0f }, kGroupRowBg, 0.0f);
            Surface.FillRectangle({ Bounds.X, RowY, 2.5f, 24.0f }, kAccentAmber, 0.0f);
        }
        TimelineText(Surface, { Bounds.X + 12.0f, RowY + 6.0f }, 10.5f, Tr.Focused ? kTextPrimary : kTextSecondary, Tr.Name, FontWeightClass::Regular);
        TimelineText(Surface, { Bounds.X + LabelW - 56.0f, RowY + 7.0f }, 9.0f, kTextMuted, Tr.Channel, FontWeightClass::Regular);

        const float MidY = RowY + 12.0f;
        Surface.StrokeLine({ LaneX, MidY }, { LaneX + LaneW, MidY }, ColorRgba { 255u, 255u, 255u, 11u }, 1.0f);

        const float X0 = LaneX + Tr.K0 * LaneW;
        const float X1 = LaneX + Tr.K1 * LaneW;
        const float X2 = LaneX + Tr.K2 * LaneW;
        const ColorRgba SpanCol { Tr.Tint.Red, Tr.Tint.Green, Tr.Tint.Blue, 110u };
        Surface.FillRectangle({ X0, MidY - 1.5f, X2 - X0, 3.0f }, SpanCol, 1.5f);

        DrawDiamondKey(Surface, { X0, MidY }, 4.8f, Tr.Tint, false);
        DrawDiamondKey(Surface, { X1, MidY }, 4.8f, Tr.Tint, Tr.Focused);
        DrawDiamondKey(Surface, { X2, MidY }, 4.8f, Tr.Tint, false);

        RowY += 26.0f;
    }

    // 4. Red Vertical Playhead with Top Triangle Cap (.tl-playhead)
    const float PlayFrac = std::clamp(Session.QueryElapsedSeconds() / Dur, 0.0f, 1.0f);
    const float PlayX    = LaneX + PlayFrac * LaneW;
    Surface.FillRectangle({ PlayX - 0.5f, RulerY, 1.5f, Bounds.Bottom() - RulerY }, kAccentRed, 0.0f);
    const std::array<Point2D, 3> HeadTri {{
        { PlayX - 5.5f, RulerY },
        { PlayX + 5.5f, RulerY },
        { PlayX,        RulerY + 7.0f }
    }};
    Surface.FillPolygon(HeadTri, kAccentRed);

    Surface.PopClip();
}

} // namespace Frontier::Workspaces::Simulation
