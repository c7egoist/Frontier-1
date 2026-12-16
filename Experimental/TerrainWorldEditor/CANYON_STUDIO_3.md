# Rock Studio 3.0 — Workspace-Native Canyons, Paths & Tunnels

Realistic stratified canyons, drivable paths (player vehicles **and** animal
agents) and tunnel bores — built **entirely with the TerrainWorldEditor
workspace's own tools**. There is no separate terrain generator: every canyon
is a normal `TerrainRegion` whose layer stack is authored from workspace
layer types and evaluated/meshed by the workspace engine
(`CreateTerrainLayer` → `EvaluateTerrainRegion` → `ExtractRegionTriangleMesh`).

## Where it lives

On editor load the workspace seeds two dedicated canyon terrains (after the
three stock demos):

| Terrain | Recipe select | Contents |
| --- | --- | --- |
| **Terrain 04 · Grand Canyon** | `grand-canyon` / `zion-canyon` / `box-mesa` | `canyons` landform (cliff-bench strata wall, inner gorge, tributary amphitheatres), north `flat_mesa` rim, slot tributary (`slot_canyon`, smax_sub), tunnel `flat_mesa`, traced river, canyon-floor vehicle road, riverbank animal trail, switchback climb, two rim roads, volumetric tunnel bore, 2 Pure-SDF `rock_formation` layers, stratigraphic + erosion-sim layers |
| **Terrain 05 · Slot Canyon** | `slot-canyon` | full-terrain `flat_mesa` plateau, volumetric `slot_canyon` (smax_sub carve with 3D overhangs), wash river + floor animal trail, `arch3d` natural-bridge spline, 2 rock formations, sim layers |

Open the editor (`Experimental/TerrainWorldEditor/index.html`), use the
**Rock Studio 3.0** stage bar (or the **Canyon 3.0** inspector tab) to pick a
recipe and press **Rebuild Canyon Terrain**. Morphology sliders (depth,
strata beds, floor width, meander, fluting, overhang) drive the built
landform layer live; path/trail/tunnel sliders drive the built splines.

## How the terrain is authored (workspace tools only)

- **Canyon landform**: the workspace `canyons` archetype
  (`Engine/TerrainLandformPrimitives.js`) — `EvalStratifiedTerrace` cliff-bench
  steps, inner gorge, 5 side amphitheatres, fluted walls. The recipe aligns
  the instance azimuth to the grid (0°) so the iso-line canyon runs east–west
  edge-to-edge (~250 m deep), then **traces the actual valley centreline**
  from the evaluated heights (`TraceWorkspaceCanyonValley`) so every spline
  follows the real floor.
- **River / path / trail / tunnel splines**: native `spline` layers
  (`river`, `path`, `trail`, `tunnel`, `arch3d`) whose knots are sampled from
  the evaluated terrain (rim points, valley trace, tunnel-mesa centre).
  Path/trail profiles are **grade-clamped** during evaluation (roads ≤ 12 %,
  trails ≤ 30 %) and carved into the heightfield as `pathChannel/pathKind`.
- **Tunnel**: a native `tunnel` spline through a `flat_mesa` rim mesa.
  `BuildVolumetric3DBricks` turns it into a real volumetric bore (arched
  SDF, flat floor at knotY − 0.38 × amount, crown at knotY + amount);
  `Region.runtime.tunnels` records length, width, **clearance** and portal
  floor heights. Rim roads split at the portals and meet the bore.
- **Rock formations**: `rock_formation` layers using Pure-SDF fracture
  presets (e.g. `thermal-90-fin`, `al-naslaa-split`, `karst-tafoni-tower`,
  `cracked-monolith`) placed on the gorge floor / rim / slot entries.
- **Stratigraphy + sims**: `stratigraphic-beds` (Grand-Canyon column),
  `sim-hydraulic`, `sim-thermal-fracture`, `sim-chemical`, `sim-wind`,
  `rock-placement` layers — the workspace erosion/weathering stack.
- **Biomes**: mesa/slot landforms use `biomeOverride: 'grand_canyon'` so
  the red strata terracing colours the walls (the `flat_mesa` archetype has
  no biome of its own).

Builder code: `CANON_WORKSPACE_RECIPES`, `ApplyWorkspaceCanyonRecipe`,
`BuildWorkspaceCanyonRegion`, `SeedCanyonTerrains` in
`Engine/TerrainLayerStack.js`. Slim path/tunnel runtime (grading, tunnel
records, surface catalogue) lives in `Engine/TraversablePathTunnelRuntime.js`.

## Runtime export (vehicle / animal agents)

After evaluation, `Region.runtime` carries:

- `traversablePaths[]` — `{ id, name, surfaceType, widthM, travelBy,
  lengthM, maxAbsGrade, points[] }` for every `path`/`trail` spline
  (6 m resampled, grade-clamped). Roads: `vehicle+animal`; trails:
  `animal+foot`. Surface catalogue: `PATH_SURFACE_TYPES`
  (highway…switchback) in `TraversablePathTunnelRuntime.js`.
- `tunnels[]` — `{ id, name, widthM, clearanceM, lengthM, floorY[], portals[] }`.

Both are serialised into project JSON and feed vehicle/animal runtimes.

## Validate

```sh
node Experimental/TerrainWorldEditor/CanyonWorkspaceValidation.mjs   # canyon stack checks
node Experimental/TerrainWorldEditor/TerrainWorldValidation.mjs      # workspace regression suite
node Experimental/TerrainWorldEditor/RenderLandformProofs.mjs        # landform proof renders
```

`CanyonWorkspaceValidation.mjs` asserts stack composition (workspace layer
types only), relief/no-slab-pit, road/trail grades + `travelBy`, tunnel
clearance/portals, volumetric brick counts, and that all four recipes build.
