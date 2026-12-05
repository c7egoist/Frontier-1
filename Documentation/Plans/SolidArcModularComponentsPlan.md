# SolidArc Modular Components, Procedural Prop Library & Colour Channels Plan

**Date**: 2026-12-04  
**Branch**: `arena/65bd1caf-frontier` (imported from `eosclient0003-ctrl/Frontier` @ `arena/29fff9cb-frontier` `f7473fd`)  
**Workspace**: `FrontierSketcher` (`Engine/Workspaces/ParametricSketcher/`) — SolidArc

---

## 🧩 TL;DR

SolidArc previously stored 12 commercial production B-rep builders only inside C++ validation code (`SolidArcProductionEquipment.cpp`), unreachable from the workspace UI and fixed to hardcoded constants, while the remaining studio, garage, and architectural props lived outside SolidArc as raw triangle concatenations (`Projects/AutoSpace/Source/Geometry/StudioProceduralSurface.cpp`). This plan brings every prop into SolidArc as an **exact parametric B-rep modular component**, adds **schema-driven controls with conditional boolean/choice visibility**, adds **per-part RGB + metallic/roughness/emissive colour channels** rendered on GPU in `.slang`, and persists everything natively inside **`.solidarc`** (both reusable component presets and live-editable documents).

---

## 🔍 1. Current-State Audit

| Prop Group | Previous Location | Previous Representation | Reachable in SolidArc UI? |
| :--- | :--- | :--- | :---: |
| 12 Commercial Production Equipment | `Document/SolidArcProductionEquipment.cpp` | Exact B-rep `FeatureTree`, hardcoded constants | 🔴 No (validation binary only) |
| Garage & Workshop Props (`tool-chest`, `tool-cart`, `workbench`, `air-compressor`, `tire-rack`, `diag-cabinet`, `CarLift`, `WindFan`, `Workstation`, `FlightCases`, `CeilingTruss`) | `Projects/AutoSpace/.../StudioProceduralSurface.cpp` | CPU triangle soup (`AddBox` / `AddTube`) | 🔴 No |
| Architectural Props (`Stair` inside `GarageShell`, `WorldBSunsetDeck` pillars/arch/deck, `TrafficCone`, barriers) | `StudioProceduralSurface.cpp`, `Lobby4TrainingGroundLevel.cpp`, `Content/Geometry/Primitives/` | Triangle soup / static `.GeometrySpace` | 🔴 No |
| Colour Channels | `SketcherMatcap.h` / `SketcherSurface.slang` | Matcap name string only; no RGB / metallic / roughness channel | 🔴 No |
| Modular Component Save | `SolidArcContainerCodec.cpp` | `FeatureTree` + compiled pillars; no component schema or control readings | 🔴 Partial (static tree only) |

---

## 💡 2. Architecture Decisions

**Legend**: Fidelity / Reusability: 🔴 = highest/best, 🚩 = medium, ✔️ = low; Implementation Risk: ✔️ = lowest/best.

| # | Option | Exact B-Rep Fidelity | Live Conditional Controls | Reusable `.solidarc` Presets | Implementation Risk | Verdict |
| :---: | :--- | :---: | :---: | :---: | :---: | :--- |
| 🥇 | **A — Native `[ModularComponent]` schema inside `.solidarc` + deterministic B-rep re-authoring via shared `SolidArcCadAccumulator`** | 🔴 | 🔴 | 🔴 | ✔️ | **Selected** |
| 🥈 | B — Embed `ProceduralGeometryRegistry` triangle meshes as reference surfaces | ✔️ (polygon soup) | 🚩 | 🚩 | 🚩 | Rejected: violates SolidArc B-rep mandate |
| 🥉 | C — Static `.blend` / `.GeometrySpace` imports per prop variant | ✔️ | ✔️ (none) | ✔️ | ✔️ | Rejected: not procedural, combinatorial explosion |

### Why Option A Wins
1. Every control edit re-authors a genuine constrained `FeatureTree` (sketches, extrusions, revolutions, lofts, G1 pipe sweeps, General Fuse Booleans, rolling-ball fillets), so the result stays editable face-by-face in SolidArc and exports cleanly to STEP / STL / `.solidarc`.
2. Reusing the proven `EquipmentCadAccumulator` (extracted to `SolidArcCadAccumulator.h`) preserves all B-rep kernel mitigations from `SolidArcCommercialEquipmentReport.md` (G1 elbow rounding, analytical carrier intersections, non-coplanar cut margins).
3. `.solidarc` stays one unified container: Tier 1 TOML gains `[ModularComponent]` + `[Appearance.ColourChannels]`, while Tier 2 keeps `EmbeddedGeometrySpace`, `EmbeddedParametricCurves`, and optional `BSDF`/`VSDF`.

---

## 🧩 3. Schema: Conditional Controls & Colour Channels

### 3.1 Control Categories & Conditional Visibility

| Category | UI Control | Example (`Architectural.Stair`) |
| :--- | :--- | :--- |
| `Scalar` | Unit-tagged drag slider (`m`, `mm`, `deg`) | `StepGoing` (`0.28 m`), `StairWidth` (`1.20 m`), `TreadThickness` (`0.045 m`) |
| `Count` | Integer slider | `StepCount` (`1 … 40`), `PostSpacingSteps` (`1 … 6`) |
| `Toggle` | SolidArc switch | `RailingEnabled`, `RisersClosed`, `MidRailEnabled`, `BalustersEnabled` |
| `Choice` | Segmented selector / dropdown | `HeightMode` (`Riser Height` / `Total Rise`), `StringerStyle` (`Sawtooth` / `Closed Channel` / `Mono Spine` / `Floating`), `RailingSides` (`Left` / `Right` / `Both`) |

**Chained visibility rule**: each `ModularControlDescriptor` declares `VisibleWhenKey` + `VisibleWhenReading`. Visibility is evaluated recursively against current readings:
- `RailingEnabled = off` hides the entire Railing group (`RailingSides`, `RailingHeight`, `PostSpacingSteps`, `PostThickness`, `HandrailRadius`, `MidRailEnabled`, `BalustersEnabled`).
- `MidRailEnabled = on` (inside Railing) reveals `MidRailHeight` + `MidRailRadius`.
- `HeightMode = Total Rise` swaps `RiserHeight` → `TotalRise` (`Riser = TotalRise / StepCount`).
- `StringerStyle = Floating` hides `StringerThickness` / `StringerDepth`; `Mono Spine` centres one spine beam.

### 3.2 Colour Channels (`[Appearance.ColourChannels]`)

| Field | Meaning | GPU Transport |
| :--- | :--- | :--- |
| `Name` / `Caption` | Stable channel key (`Treads`, `Stringers`, `Railing`, `Hardware`, `Diffuser`) | Index `1 … 255` in face word bits `17 … 24` (`0` = neutral) |
| `LinearRgb` | Linear-sRGB albedo / MatCap tint (stored linear in TOML; packed via `ConvertLinearToSrgb` for UNORM display targets) | `StructuredBuffer<float4>` binding 3 (`RgbMetallic.rgb` display-sRGB) |
| `Metallic` · `Roughness` | Studio dielectric ↔ conductor response | `RoughnessEmissive` `.x` / `.y` (slot 0 reserved neutral) |
| `Emissive` | Self-lit diffuser / tally multiplier | `RoughnessEmissive` `.y` |

Body assignments persist in `Appearance.BodyColourChannels` (with optional per-face `FaceColourChannels`) and survive regeneration because body keys (`Extrude#N`) and persistent face names are re-resolved by channel name.

### 3.3 `.solidarc` Persistence Modes

| Mode | Action in SolidArc | Result |
| :--- | :--- | :--- |
| **Component Preset** | `Modular` tab → **Save Modular Preset** → **Save .solidarc** | Writes `Content/SolidArc/ModularComponents/User/<Title>.solidarc` via `SolidArcContainerEncoder` with `[ModularComponent]`, `[Appearance.ColourChannels]`, `FeatureTree`, `GeometrySpace`, `Curves` (no SDF/voxel bakes); immediately listed under **Component Library → Presets** and in Project Browser → **Modular Components** |
| **Live Document** | `Ctrl+S` / `Ctrl+Shift+S` | Any document with an active modular binding keeps `[ModularComponent]`; reopening restores sliders, toggles, and colour channels |
| **Capture Custom Component** | `Modular` tab → **Capture Variables** (+ **Save .solidarc**) | Wraps user `FeatureTree` variables (`History → Variables`) as `GeneratorId = "Custom.TreeVariables"` controls + document colour channels as a reusable `.solidarc` component |

---

## 🏷️ 4. Prop Library Coverage (27 Built-In Parametric B-Rep Templates)

| Category | Templates | Key Procedural Controls |
| :--- | :--- | :--- |
| **Architecture** (7) | `Stair`, `Guardrail`, `Pillar`, `ArchPortal`, `RaisedDeck`, `TrafficBarrier`, `TrafficCone` | Step count/going/width/thickness/riser, railing sub-controls, flutes, arch span/rise, deck height/skirt, barrier variant, cone reflective bands |
| **Workshop & Garage** (8) | `ToolChest`, `Workbench`, `TireRack`, `FlightCase`, `WindFan`, `CeilingTruss`, `AirCompressor`, `CarLift` | Drawer rows/banks/casters, pegboard/vise/shelf, tiers & tyres per tier, latches/wheels, blades/cage/tilt, truss bays/diagonals, tank/motor, post spacing/arms |
| **Production Equipment** (12) | `CinemaCamera`, `FluidHeadTripod`, `StraightDollyTrack`, `CurvedDollyTrack`, `TrackDollyCarriage`, `AssembledTrackCameraRig`, `BarnDoorFresnel`, `WheeledLightStand`, `OverheadSoftboxBank`, `OctabankStrobe`, `LedRimPanel`, `ParabolicUmbrella` | Lens/matte box/handle/monitor, spread/extension/spreader/pan bar, track length/gauge/tie count/feet, curve radius/arc angle, deck/push bar, barn door flare/yoke, stand height/casters/ballast, softbox width/depth/bays, panel size/louver cells, canopy diameter/facets |

---

## 🚧 5. Execution Sequence & Verification Gates

| Step | Files | Verification |
| :---: | :--- | :--- |
| 1 | `SolidArcCadAccumulator.h`, `SketcherMatcap.{h,cpp}`, `SketcherScene.{h,cpp}`, `SketcherRasterization.{h,cpp}`, `SketcherSurface.slang`, `SketcherProjection.slang` | SPIR-V compiles; existing `SolidArcProductionEquipmentValidation` stays 12/12 |
| 2 | `SolidArcModularComponent.{h,cpp}`, `SolidArcArchitecturalProps.{h,cpp}`, `SolidArcWorkshopProps.{h,cpp}`, parameterized `SolidArcProductionEquipment.cpp` | Default + boundary parameter sweeps produce `SoundCondition == true` |
| 3 | `SketcherDocument.{h,cpp}`, `SketcherDocumentCodec.{h,cpp}`, `SolidArcContainerCodec.cpp` | Byte-exact TOML roundtrip; `.solidarc` preset save/load/rebuild parity |
| 4 | `SketcherInterface.{h,cpp}` (`Modular` Inspector tab + Construct drawer section + preset library) | `SketcherWorkspaceValidation` + live offscreen UI capture |
| 5 | `Exhibits/ParametricSketcher/SolidArcModularComponentValidation.cpp` | Emits `Content/SolidArc/ModularComponents/*.solidarc` + GPU colour-channel `.png` capture sheet under `Exhibits/Images/SolidArcModularComponents/` |

---

## ✅ 6. Implementation Status (2026-12-04)

| Step | Deliverable | Status | Evidence |
| :---: | :--- | :---: | :--- |
| 1 | GPU colour channels: `SketcherColourChannel` (≤255 slots, face word bits `17..24`), `PackSketcherColourChannelBlock` (display-sRGB pack), `SketcherSurface.slang` / `SketcherProjection.slang` metallic/roughness/emissive + MatCap tint | ✅ Done | `SolidArcProductionEquipmentValidation` 12/12 rigs; all 17 PNGs bit-identical (slot 0 neutral path untouched) |
| 2 | `[ModularComponent]` + `[Appearance.ColourChannels]` TOML in `SketcherDocumentCodec` + `SolidArcContainerCodec` legacy replay; 27-descriptor registry (7 Architecture + 8 Workshop + 12 Production); `ReauthorModularComponent` (`PushUndo` coalescing); `Custom.TreeVariables` capture | ✅ Done | `SolidArcModularComponentValidation` ALL SUITES PASSED (15 parametric generators × 2 variants, stair dual-gate matrix, 25→104 body re-author + undo/redo, `.solidarc` roundtrip, `AdjustablePlinth` capture roundtrip, 18 presets enumerated with `GeneratorId` + `Title`) |
| 3 | `Modular` 5th Inspector tab + `Modular` intro tile + Project Browser `Modular Components` place; throttled live slider preview (`0.18 s` staging) + single undo on release; dual-gated scalar/count/toggle/choice controls; colour-channel swatch + M/R/E editors (appearance-only undo, zero B-rep rebuild), apply-to-selection / select-bodies / clear; preset save & variable capture | ✅ Done | `SketcherWorkspaceValidation` Suite 9 (tab click, `Workshop.ToolChest` instantiate, `DoubleBank` gate + body count change + Ctrl+Z, preview routing) + software UI captures `ModularInspector_{ToolChest,Stair}_UI.png` |
| 4 | Generated preset library & GPU exhibit contact sheets | ✅ Done | 18 `.solidarc` presets under `Content/SolidArc/ModularComponents/{Architecture,Workshop}/`; 3 stair hero PNGs + `ModularArchitectureSheet.png` + `ModularWorkshopSheet.png` under `Exhibits/Images/SolidArcModularComponents/`; GPU colour channel delta `2.85/255` |

**Scope note on `Production.*` (12 commercial rigs)**: all 12 `SolidArcProductionEquipment` B-rep rigs are registered and constructible from **Component Library → Production** and saveable/capturable as `.solidarc` presets. Their internal subassembly dimensions remain locked to the audited commercial hero specifications (so `SolidArcProductionEquipmentValidation` exhibits stay bit-identical); per-rig dimensional sliders are exposed for the 15 new Architecture & Workshop generators, while custom production variants can bind FeatureTree user variables via **Capture Variables**.
