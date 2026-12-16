# Frontier — Terrain Editor · Rock Studio 3.0

Continued from [`egoistinbox-hue/Frontier` branch `arena/f490d972-frontier`](https://github.com/egoistinbox-hue/Frontier/tree/arena%2Ff490d972-frontier)
(commit `40ba7d78`), cloned into this repository, and extended with
**Rock Studio 3.0**: realistic stratified canyons, drivable vehicle paths,
animal trails/switchbacks, and tunnel bores — in both the SDF Terrain Editor
and a playable 3D canyon scene.

> **Clone scope:** the source branch is 619 MB / 3,955 files, most of it binary
> StudioKit previews (GLB/PNG/.bin). This repo clones the working source for
> the terrain workspace verbatim — `Experimental/TerrainWorldEditor/` (the
> 3D Landscape + Rock Studio editor, its RockCliff SDF engine, simulation and
> proof sheets) and `Experimental/UtahCliffs/` (the earlier drivable-cliff
> level it builds on) — so the new work sits directly on the real tools
> instead of a rewrite. The remaining binary-heavy trees of the source repo
> were intentionally not copied; fetch them from the link above if needed.

## Open it

```bash
python3 -m http.server 8124 --bind 0.0.0.0   # from repo root
```

- `/` — landing page with links
- `/Experimental/TerrainWorldEditor/` — **Terrain Editor / Rock Studio 3.0**
  (3D Landscape workspace → *Canyon 3.0* stage bar → pick a preset →
  *Build Canyon + Roads + Trail + Tunnel*; inspector tab *Canyon 3.0* for
  live geology/path/tunnel sliders)
- `/Experimental/TerrainWorldEditor/CanyonStudio3D.html?preset=grand-canyon`
  — **playable canyon**: drive the graded roads (WASD), take the tunnel,
  watch animals walk the trails (`C` cycles vehicle → animal → orbit cameras;
  presets: `grand-canyon`, `slot-canyon`, `zion-canyon`, `box-mesa`)

## Verify

```bash
node Experimental/TerrainWorldEditor/CanyonStudio3Validation.mjs   # Studio 3.0 checks
node Experimental/TerrainWorldEditor/TerrainWorldValidation.mjs    # original 45 editor suites
```

Full design/data-contract notes: [`Experimental/TerrainWorldEditor/CANYON_STUDIO_3.md`](Experimental/TerrainWorldEditor/CANYON_STUDIO_3.md).
