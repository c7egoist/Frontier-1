# Procedural Spider-Web Generator (HTML / Three.js)

A fully procedural, real-time spider-web generation system: **every strand, sheet,
funnel, anchor, texture and spider is generated in code at runtime — no image
assets, no modelling packages, no Blender.** Run it, drag the sliders, and the
whole ecosystem regenerates from the seed.

## Run

```bash
npm install          # three + lil-gui
node scripts/serve.mjs   # http://localhost:4173
```

Then open the URL in a browser (WebGL2 required).

## What is generated

| Structure | How |
|---|---|
| **Thousands of fine silk strands** | Instanced open-cylinder segments along Catmull-Rom polylines: structural graph edges, auxiliary cross-links, sheet-rim stitching, funnel radials & hoops, ground-to-rock guys, cottony fuzz tufts. Per-strand radius / alpha / taper variation, joint overlap to avoid gaps, spatial-hash indexed. |
| **Triangulated 3D sheets** | Polar-grid membranes (56×26 verts) driven by fbm noise: wrinkles, sag catenaries, boundary jitter, procedural tear sampling (holes + slits), 1–6 overlapping layers with per-layer jitter, two-ring tear-edge alpha fade, instanced `aAlpha/aTint/aEdge/aShade` attributes. |
| **Funnel retreats** | Lathe-like skirt + tapered tube with noisy radius profile, AO-dark throat, mouth collar, radial + hoop silk reinforcement; placed in a ground crater and in a wall crevice. |
| **Catenary drapes** | Boundary-sampled multi-anchor sheets (branch ↔ boulders ↔ wall) with sag & tension controls, plus hanging guy strands between distant anchors. |
| **Environment** | Procedural rock wall (displaced grid + procedural rock texture), boulders, ground, dead branch, grass tufts; anchors sampled from crevices, ledge tops, branch curves, boulder/ground contact zones — the web only ever attaches to real surface points. |
| **Spiders** | Procedural body (cephalothorax, patterned abdomen, 8 jointed legs, pedipalps). **Feet walk on actual web geometry**: every step queries a `SpatialHash` built from sheet triangles + strand capsules; if there is no silk under a candidate foot the step is refused — spiders never walk on air. 2-bone IK keeps feet planted during body sway; gait alternates leg pairs; funnel dwellers patrol the lit throat. |

## Controls (lil-gui panel)

- **Generation** — seed, web density, strand count, strand thickness, thickness variation, web scale
- **Sheets & tears** — sheet density, overlapping layers, coverage/solidity, holes & tears, sagging, tension, matting fuzz, caught debris
- **Anchors & funnels** — anchor spread, irregularity, funnel count, funnel depth, funnel opening
- **Material** — translucency, silk opacity (live, no regen)
- **Spiders** — count, speed (live)
- **Camera** — presets: overview, funnel, top, drape, cavity, under (under frames a live under-sheet spider), 🎲 randomize seed

Every generation slider re-runs the full pipeline (~150–400 ms) and rebuilds the
spatial hash so spider footing stays valid.

## Architecture

```
src/core/       seeded RNG (mulberry32), math helpers, SpatialHash
src/env/        procedural textures (rock/ground/bark/fibre), environment build
src/web/        silkMaterial (shared strand + SHEET shader variants),
                strands builder, sheets builder, funnel builder, WebSystem
src/spider/     spider (morphs + IK gait), spiderManager (spawn on web zones)
src/ui/         lil-gui bindings
```

Key implementation notes:

- **Silk material** — Kajiya-Kay anisotropic highlight along the fibre tangent,
  fresnel sheen, backscatter/transmission glow, hemisphere + sun lighting with a
  shade floor so backlit membranes glow; alpha-to-coverage soft edges; per-strand
  instanced alpha/taper. Sheets add procedural fibre-matting texture (two-scale
  streaky noise) modulating opacity and tone.
- **No baked images** — all textures are generated on `<canvas>` at boot
  (fbm value noise, speckles, fibre strokes) and fed to `CanvasTexture`.
- **Shadows** — sun shadow map for rocks/branch/spiders; silk does not cast the
  opaque blanket shadows that thick geometry would produce.
- **Instancing** — one `InstancedMesh` per strand radial class (6/4/3 radial
  segments by class); sheets and funnels are single indexed meshes with instanced
  attribute buffers per layer.
- **Determinism** — one mulberry32 seed drives environment, anchors, graph,
  sheets, funnels and spiders; the same seed always rebuilds the same web.

## QA tooling

`scripts/shot.mjs` (headless SwiftShader screenshots), `debug-dump.mjs`
(positions/feet), `debug-motion.mjs` (walking + foot-contact verification),
`debug-ndc.mjs` / `debug-mark.mjs` (projection checks), `debug-pixel2.mjs`
(readPixels probes).
