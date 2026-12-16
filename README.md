# Frontier-1

Experimental SDF terrain tooling cloned from
`egoistinbox-hue/Frontier` (branch `arena/f490d972-frontier`), extended with
**Rock Studio 3.0 — workspace-native canyons**.

## Terrain World Editor + Rock Studio 3.0

`Experimental/TerrainWorldEditor/` — the full SDF terrain workspace:
2D mask painting, 3D spline sculpting, landform primitives, Pure-SDF rock
formations, erosion/weathering sims, OBJ/STL export.

Rock Studio 3.0 builds realistic stratified canyons **with the workspace's
own tools** (no separate terrain generator):

- **Terrain 04 · Grand Canyon** (`grand-canyon` / `zion-canyon` / `box-mesa`
  recipes): `canyons` landform cliff-bench strata system, rim mesas, slot
  tributary, traced river, canyon-floor road, riverbank animal trail,
  switchback climb, rim roads, and a volumetric **tunnel bore** through the
  south rim mesa.
- **Terrain 05 · Slot Canyon**: plateau + volumetric slot canyon with 3D
  overhangs, wash river, floor trail, natural-bridge arch.
- Paths are **grade-clamped** (roads ≤ 12 %, trails ≤ 30 %) and exported as
  `Region.runtime.traversablePaths` / `tunnels` for player vehicles and
  animal agents.

Open `Experimental/TerrainWorldEditor/index.html` (or serve the repo root
with any static server), pick a recipe in the **Rock Studio 3.0** stage bar
and press **Rebuild Canyon Terrain**. See
`Experimental/TerrainWorldEditor/CANYON_STUDIO_3.md` for the full write-up.

The **`frontier-world`** recipe (default on load) builds a 7.2 km × 7.2 km
continuous landscape from nine seam-stitched tiles — alpine headwaters,
highland passes, mesa country, river grasslands, the Grand Canyon tile,
red desert, savanna lake shore, slot country and a dune erg — with
bounds-tapered borders flowing into ocean horizons, rivers chained through
border passes, and a procedural network of ~73 connected routes (vehicle
roads, two-tracks, climbing trails, switchbacks, slot/tunnel connectors)
whose density, width, roughness, elevation limits and branching are
controllable from the Canyon 3.0 tab.

## UtahCliffs reference demo

`Experimental/UtahCliffs/` — three.js cliff-drive demo (vehicle physics +
terrain) kept as a reference for driving the exported canyon paths.

## Validation

```sh
node Experimental/TerrainWorldEditor/CanyonWorkspaceValidation.mjs
node Experimental/TerrainWorldEditor/TerrainWorldValidation.mjs
```
