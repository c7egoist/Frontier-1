/*============================================================================================================================================
                                                    SIMULATIONWORKSPACEAPPEARANCE.H
============================================================================================================================================*/
// 🧩 1:1 C++20 visual token & layout metrics mirror of Experimental/FluidEditor/Styles/FluidEditor.css & Experimental/FluidEditor UI panels & ParticleInspector.js

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include <array>
#include <cstdint>
#include <string_view>

namespace Frontier::Workspaces::Simulation
{

//------------------------------------------------------------------------------------------------------------------------
//                                                   RGBA8 COLOUR TOKEN
//------------------------------------------------------------------------------------------------------------------------

struct WorkspaceRgba8
{
    uint8_t R = 0u;
    uint8_t G = 0u;
    uint8_t B = 0u;
    uint8_t A = 255u;
};

//------------------------------------------------------------------------------------------------------------------------
//                                              1:1 FLUIDEDITOR.CSS TOKENS
//------------------------------------------------------------------------------------------------------------------------

namespace Appearance
{
    // Exact CSS root palette (Experimental/FluidEditor/Styles/FluidEditor.css L10-L28)
    inline constexpr WorkspaceRgba8 kBackgroundRoot        { 0x09u, 0x09u, 0x0Bu, 0xFFu }; // --bg-root: #09090b
    inline constexpr WorkspaceRgba8 kBackgroundPanel       { 0x0Fu, 0x10u, 0x12u, 0xFFu }; // --bg-panel: #0f1012
    inline constexpr WorkspaceRgba8 kBackgroundOutliner    { 0x12u, 0x12u, 0x14u, 0xFFu }; // #pz-outliner: #121214
    inline constexpr WorkspaceRgba8 kBackgroundViewport    { 0x0Bu, 0x0Cu, 0x0Eu, 0xFFu }; // --bg-viewport: #0b0c0e
    inline constexpr WorkspaceRgba8 kBackgroundNotch       { 0x15u, 0x16u, 0x19u, 0xFFu }; // .notch: #151619
    inline constexpr WorkspaceRgba8 kBackgroundCard        { 0x17u, 0x18u, 0x1Bu, 0xFFu }; // --bg-card: #17181b
    inline constexpr WorkspaceRgba8 kBackgroundCardInset   { 0x12u, 0x13u, 0x16u, 0xFFu }; // --bg-card-inset: #121316
    inline constexpr WorkspaceRgba8 kBackgroundStatCard    { 0x19u, 0x1Au, 0x1Du, 0xFFu }; // .stats button: #191a1d
    inline constexpr WorkspaceRgba8 kBackgroundCardRaised  { 0x20u, 0x22u, 0x27u, 0xFFu }; // --bg-card-raised / --bg-pill: #202227
    inline constexpr WorkspaceRgba8 kBackgroundPillHover   { 0x2Bu, 0x2Eu, 0x35u, 0xFFu }; // --bg-pill-hover: #2b2e35
    inline constexpr WorkspaceRgba8 kBackgroundInput       { 0x0Du, 0x0Eu, 0x11u, 0xFFu }; // --bg-input: #0d0e11
    inline constexpr WorkspaceRgba8 kBorderSoft            { 0x22u, 0x24u, 0x2Au, 0xFFu }; // rgba(255,255,255,0.065) over #121316
    inline constexpr WorkspaceRgba8 kBorderStrong          { 0x35u, 0x38u, 0x41u, 0xFFu }; // rgba(255,255,255,0.13) over #17181b
    inline constexpr WorkspaceRgba8 kTextPrimary           { 0xF2u, 0xF3u, 0xF5u, 0xFFu }; // --text-primary: #f2f3f5
    inline constexpr WorkspaceRgba8 kTextSecondary         { 0xA6u, 0xAAu, 0xB3u, 0xFFu }; // --text-secondary: #a6aab3
    inline constexpr WorkspaceRgba8 kTextMuted             { 0x6Eu, 0x72u, 0x7Bu, 0xFFu }; // --text-muted: #6e727b
    inline constexpr WorkspaceRgba8 kAccentGreen           { 0x34u, 0xC7u, 0x59u, 0xFFu }; // --accent-green: #34c759
    inline constexpr WorkspaceRgba8 kAccentAmber           { 0xF5u, 0xA5u, 0x24u, 0xFFu }; // --accent-amber: #f5a524
    inline constexpr WorkspaceRgba8 kAccentBlue            { 0x38u, 0xBDu, 0xF8u, 0xFFu }; // --accent-blue: #38bdf8
    inline constexpr WorkspaceRgba8 kAccentRed             { 0xF0u, 0x53u, 0x5Au, 0xFFu }; // --accent-red: #f0535a
    inline constexpr WorkspaceRgba8 kAccentPink            { 0xF4u, 0x72u, 0xB6u, 0xFFu }; // Bokeh / Particle accent: #f472b6

    // Exact CSS dock & chrome dimensions (FluidEditor.css L29-L115)
    inline constexpr int32_t kOutlinerWidthPx     = 284; // --outliner-w: 284px
    inline constexpr int32_t kInspectorWidthPx    = 358; // --inspector-w: 358px
    inline constexpr int32_t kTabStripHeightPx    = 30;  // --tabstrip-h: 30px
    inline constexpr int32_t kStatusBarHeightPx   = 26;  // --statusbar-h: 26px
    inline constexpr int32_t kTimelineHeightPx    = 148; // .timeline-dock height
    inline constexpr int32_t kOutlinerHeaderPx    = 58;  // .outliner-heading height
    inline constexpr int32_t kStatCardHeightPx    = 60;  // .stats button height
    inline constexpr int32_t kSearchPillHeightPx  = 36;  // .outliner-search .search-pill height
    inline constexpr int32_t kNotchWidthPx        = 216; // .notch min-width + padding
    inline constexpr int32_t kCardRadiusPx        = 16;  // Inspector card radius
    inline constexpr int32_t kStatCardRadiusPx    = 20;  // Stat card radius
    inline constexpr int32_t kPillRadiusPx        = 14;  // Pill button radius
    inline constexpr int32_t kDrawerHeightPx      = 248; // Content Directory Drawer height

    // Exact Inspector Page Labels matching Experimental/FluidEditor UI panels & ParticleInspector.js
    inline constexpr std::array<std::string_view, 4> kFluidInspectorPages {
        "Stack", "Grid", "Shading", "Solver"
    };
    inline constexpr std::array<std::string_view, 3> kForceInspectorPages {
        "Field", "Transform", "Timing"
    };
    inline constexpr std::array<std::string_view, 4> kParticleInspectorPages {
        "Effect", "Wind & FX", "Presets", "Timing"
    };
    inline constexpr std::array<std::string_view, 5> kDrawerTabs {
        "Scenes (38)", "Particles (102)", "Forces (20)", "Sources", "Flipbook"
    };
}

} // namespace Frontier::Workspaces::Simulation
