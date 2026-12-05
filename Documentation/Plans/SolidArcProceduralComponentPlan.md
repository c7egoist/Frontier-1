# SolidArc Procedural Component Plan

> **TL;DR**: Extend the existing unified `.solidarc` container with reusable procedural-component metadata while retaining its editable B-rep history, compiled `.GeometrySpace`, curves, distance fields, and preview. Ship the first component as a straight stair whose dimensional controls, conditional railing controls, and colour channels round-trip through one `.solidarc` file.

---

## 1. Requirement Map

| Requirement | Native SolidArc implementation | Verification gate |
| :--- | :--- | :--- |
| Props authored in SolidArc | Procedural prop constructors return ordinary `SketcherDocument` B-rep histories | Generated bodies pass the existing manifold audit |
| Reusable modular components | `SolidArcComponentDefinition` is embedded in the authoring TOML tier of `.solidarc` | Save, reload, and re-encode preserve every control |
| Typed controls | Length, whole-number, and toggle control categories with ranges and increments | Invalid ranges, duplicate identifiers, and invalid conditions are refused |
| Conditional controls | A control or colour channel may reference a toggle and required polarity | Railing controls disappear when `RailingEnabled` is false |
| Editable colours | Named RGBA, roughness, and metallic colour channels map to persistent body keys | Viewport matcap layers visibly follow channel edits |
| Stair example | Step run, width, thickness, rise, count, railing availability, side toggles, rail height, rail radius, and post spacing | Changing count reconstructs the correct body count and bounds |
| `.solidarc` persistence | Existing `SolidArcContainerEncoder` remains the only save path | Runtime and authoring decoders expose component metadata |
| Existing prop access | Current production-equipment `.solidarc` documents plus the stair appear in the SolidArc examples list | Every listed document opens or constructs natively |

---

## 2. Embedded Component Schema

```text
.solidarc
├── Tier 1 TOML authoring history
│   ├── Component
│   │   ├── Identifier
│   │   ├── GeneratorIdentifier
│   │   ├── GeneratorVersion
│   │   ├── Category
│   │   ├── Controls[]
│   │   └── ColourChannels[]
│   ├── Parameters[]
│   ├── Steps[]
│   └── Appearance
└── Tier 2 compiled sections
    ├── EmbeddedGeometrySpace
    ├── EmbeddedParametricCurves
    ├── CompiledSurfaceDistanceField
    └── BakedVoxelDistanceVolume
```

| Schema entry | Fields | Purpose |
| :--- | :--- | :--- |
| Component header | Stable identifier, generator identifier/version, category | Routes deterministic reconstruction without weakening forward compatibility |
| Control | Identifier, caption, category, scalar, minimum, maximum, increment, unit, group, optional visibility toggle | Drives Inspector controls and generator input |
| Colour channel | Identifier, caption, display RGBA, roughness, metallic fraction, persistent body keys, optional visibility toggle | Provides editable appearance groups rather than per-body hard-coded colours |
| Appearance colour matcap | Name, caption, RGBA, roughness, metallic fraction | Generates the actual viewport layer used by mapped bodies |

---

## 3. Straight Stair Controls

| Group | Control | Category | Default | Range | Visibility |
| :--- | :--- | :--- | ---: | :--- | :--- |
| Steps | Step run | Length | `0.28 m` | `0.15–0.60 m` | Always |
| Steps | Step width | Length | `1.20 m` | `0.50–4.00 m` | Always |
| Steps | Step thickness | Length | `0.055 m` | `0.02–0.20 m` | Always |
| Steps | Step rise | Length | `0.18 m` | `0.10–0.25 m` | Always |
| Steps | Step count | Whole number | `12` | `2–40` | Always |
| Railing | Railing available | Toggle | Enabled | Boolean | Always |
| Railing | Left railing | Toggle | Enabled | Boolean | Railing available |
| Railing | Right railing | Toggle | Enabled | Boolean | Railing available |
| Railing | Rail height | Length | `0.95 m` | `0.70–1.40 m` | Railing available |
| Railing | Rail radius | Length | `0.025 m` | `0.01–0.08 m` | Railing available |
| Railing | Post spacing | Length | `0.84 m` | `0.30–2.00 m` | Railing available |

| Colour channel | Default role | Visibility |
| :--- | :--- | :--- |
| Treads | Every step body | Always |
| Railing | Posts plus sloped handrails | Railing available |

---

## 4. Editing Behaviour

1. Opening a component restores geometry, controls, conditional visibility, body-channel links, and generated colour matcaps.
2. Releasing a dimensional or whole-number control deterministically reconstructs the component and records one undo entry.
3. Toggle changes reconstruct immediately because they may add or remove bodies and Inspector controls.
4. Colour edits update generated matcap layers without rebuilding B-rep geometry and record one appearance-only undo entry.
5. Save and Save As continue through `SaveSketcherDocument`; `.solidarc` remains the canonical component file.
6. Older `.solidarc` files without a component section remain valid and decode to an empty component definition.

---

## 5. Verification Matrix

| Gate | Test |
| :--- | :--- |
| Schema validation | Duplicate identifiers, non-finite numbers, bad ranges, and missing/non-toggle visibility sources refuse decoding |
| Conditional controls | Railing dimensions and railing colour channel report hidden when railing is disabled |
| Geometry reconstruction | Step count changes produce matching step bodies; railing toggle changes rail body count |
| Appearance | Every generated body key referenced by a colour channel exists after regeneration |
| Authoring round trip | Encode → decode → restore preserves the component definition exactly |
| Unified container | Save `.solidarc` → reload authoring header and runtime document exposes component metadata |
| Visual output | Deterministic rendered stair image is written beneath `Exhibits/Images/SolidArcProceduralComponents/` |
| Regression | Existing SolidArc container and production-equipment validations continue passing |
