# Simulation Workspace 1:1 UI Port Directive

## 1. Purpose
This directive governs the C++20 native port of `Experimental/FluidEditor/` into `Engine/Workspaces/Simulation/`.
Toy or simplified re-implementations (custom bitmap fonts, hand-rolled sliders, or approximated layouts) are **strictly forbidden**.

## 2. Mandatory Reuse of Existing Frontier UI Components
Before writing any custom drawing call inside `Engine/Workspaces/Simulation/`, the implementation MUST reuse Frontier's existing production UI controls under `Engine/Components/`:

| UI Concern | Mandatory Frontier Component |
|---|---|
| Rendering surface & typography | `Frontier::PixelSpace`, `Frontier::TypographyRepository` (`EngineContent/FontsArchives`), `Frontier::ThemeRepository`, `Frontier::ControlAppearance` |
| Inspector chrome & page carousel | `Frontier::InspectorPrimitives` (`ConstructInspectorHeader`, `ConstructPageStrip`, `ConstructSectionSurface`, `ConstructScalarFieldRow`, `ConstructToggleFieldRow`, `ConstructChoiceRow`, `ConstructQuickSwitchSection`, `ConstructKpiMetricGrid`, `ConstructCurvePlot`) |
| Sliders & split numeric readouts | `Frontier::ScalarSlider` (`Construct`, `ConstructReadoutCapsule`, `ConstructWithReadout`) |
| Toggle switches | `Frontier::ExclusiveSelector` (`Construct`, `ConstructCompact`) |
| Buttons & chips | `Frontier::CapsuleButton` (`Construct`, `ConstructChip`, `ConstructRoundIcon`) |
| Dropdown menus | `Frontier::DropdownSelector` (`ConstructButton`, `ConstructOptionSheet`) |
| Colour ramps & swatches | `Frontier::ColourRampEditor`, `Frontier::ColourSwatchPicker` |
| 1D curves | `Frontier::ScalarCurveEditor` |
| 3-axis XYZ vectors & transforms | `Frontier::Vector3CapsuleInput` |
| Wind / directional compass | `Frontier::PolarDirectionDial` |
| Text & search inputs | `Frontier::TextInputField` |
| Scrolling containers | `Frontier::SmoothScrollView` |
| Outliner | `Frontier::OutlinerPanel` (Project Zero folder hierarchy, Active/Inactive census cards, search/filter bar) |
| Timeline & playback | `Frontier::SimulationTimelineFooter`, `Frontier::SimulationPlaybackControls`, `Frontier::SimulationTimeRuler` |
| Dock tab strip & notch | `Frontier::Components::WorkspaceTabStrip` (`ConstructWorkspaceTabContour`, patched ImGui trapezoidal tabs) |
| Offscreen PNG visual proof capture | `Frontier::Exhibits::SoftwareRasterCanvas` (`Exhibits/SoftwareCanvasRasterizer.h`) rasterizing real `ImGui::GetDrawData()` |

## 3. Mandatory Component-by-Component Visual Parity Gate Protocol
The UI port MUST execute sequentially, **one UI component at a time**, under strict visual verification against the HTML reference (`Experimental/FluidEditor/`):

1. **Inspect the HTML component** (`Experimental/FluidEditor/index.html`, `Styles/FluidEditor.css`, `UI/FluidEditor UI panels`, `UI/ParticleInspector.js`, `UI/TimelinePanel.js`) for exact DOM structure, section ordering, control types, typography sizes/weights, colours, borders, radii, and readouts.
2. **Implement the C++20 component** using the mandatory reusable `Engine/Components/` primitives above (wiring directly into `SimulationWorkspaceSession`, `ParticleUnifiedSimulator`, `BoundedForceModel`, and `FluidRegionParameters`).
3. **Render the C++20 component** with `ImGui` + `TypographyRepository` (real OFL Inter / JetBrainsMono typefaces) + `PixelSpace` + `SoftwareRasterCanvas` into a lossless PNG.
4. **Visually inspect & diff against the HTML component**:
   - Check panel width, card padding, corner radii, background tones, divider hairlines, typography hierarchy, pill tabs, slider fill/thumb/readout capsules, toggles, vector XYZ capsules, polar compass dial, colour ramp stops, and section ordering.
   - **IF ANY VISUAL DIVERGENCE EXISTS**: Stop. Do NOT proceed to the next UI component. Diagnose the divergence, fix the C++20 component, re-render, and re-inspect until it matches 1:1.
   - **ONLY WHEN IT MATCHES 1:1**: Mark the gate PASSED and proceed to the next UI component.

## 4. Ordered Component Gates

1. **Gate 1 — Inspector Pane (`SimulationInspectorPane`)**:
   - Fluid Region Inspector (4 pages: `Stack`, `Grid`, `Shading`, `Solver`)
   - Force Field Inspector (3 pages: `Field`, `Transform` with `Vector3CapsuleInput`, `Timing`)
   - Particle Cloud Inspector (4 pages: `Effect` with Bokeh/Ribbon, Effectors A/B, 3D Ball, `ColourRampEditor`; `Wind & FX` with `PolarDirectionDial` + 17 Bounded Force Models + Fluid force link; `Presets` 102-preset browser; `Timing`)
2. **Gate 2 — Outliner Pane (`SimulationOutlinerPane`)**:
   - Project Zero Outliner using Frontier `OutlinerPanel` conventions (`OUTLINER` header + `+`, Active/Inactive 60px stat cards, Search pill + Filter, `Global` & Simulation Folders, Gas Region / Sources / Force Fields / Particle Clouds hierarchy, inline toggles & badges).
3. **Gate 3 — Top Chrome, Trapezoidal TabStrip, Notch, Viewport Overlay & Status Bar (`SimulationWorkspaceHost`)**:
   - Trapezoidal `WorkspaceTabStrip`, centre Notch pill, Viewport toolbar (`3D Gizmo`, Camera, Directory), transport capsule, and 26px Status Bar (Viewport 3D rendering stays decoupled behind host interface until user directs Viewport wiring).
4. **Gate 4 — Timeline & Dope Sheet / Curves Pane (`SimulationTimelinePane`)**:
   - `SimulationTimelineFooter` + `SimulationPlaybackControls` + `SimulationTimeRuler` + Dope Sheet bars & keyframe curve readout.
5. **Gate 5 — Content Directory Drawer (`SimulationDrawerPane`)**:
   - 5-tab Content Directory (`Scenes (38)`, `Particles (102)`, `Forces (20)`, `Sources`, `Flipbook`) with category chips & visual preset tiles.
6. **Gate 6 — Full Assembled 1440×900 Workspace Visual Parity Report**:
   - All 5 verified components assembled in `SimulationWorkspaceHost`, verified side-by-side in `Exhibits/SimulationWorkspaceUiReport.html` alongside live `Experimental/FluidEditor/`.
