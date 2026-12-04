# MEGA PLANT // NordexStahl — Interactive 3D

A real-time, high-poly 3D reconstruction of the Destiny concept-art bay: three
crimson **titan-class heavy-lift vessels** held at dramatic angles by overhead
gantry cranes inside a cavernous industrial mega-plant.

Built with **Three.js (r170) + Vite**. Every surface is procedurally textured
at runtime (panel lines, rivets, grime, decals) — the repo ships with **zero
binary assets**.

## Run

```bash
npm install
npm run dev        # http://localhost:5173
```

`npm run build` produces a static bundle in `dist/`.

## What's in the scene

- **3 lift vessels** — 96-segment hulls, lathe-profiled ogive noses, four
  swept extrude-bevel fins, lathe engine bells (center + 3), stiffener rings,
  external conduits, hull greebles, and wrap-around `NordexStahl` / `124.12`
  decals on bump-mapped crimson plating.
- **Rigging** — wall crane rails, lattice bridge girders, trolleys with hoist
  drums, paired cable falls and sagging tag lines down to each vessel's
  cradle ring and hanger plates.
- **Mega-plant shell** — 300 m hall: ribbed walls, I-beam columns, girders,
  12 roof trusses, purlins, glowing skylights, cargo gate with pulsing beacon
  and sector signage, machinery bases, giant pipe risers.
- **Catwalk network** — grated walkways with stanchion railings, crossing
  bridges, five stair flights connecting every level.
- **Atmosphere** — fake-volumetric light shafts (custom shader), 1 600 drifting
  dust motes, exponential fog, the floating orb, ACES tone mapping + MSAA +
  Unreal bloom.

~217 k triangles, ~3 300 GPU instances, ~200 draw calls.

## Controls

| Input | Action |
| --- | --- |
| Drag / scroll / right-drag | orbit / zoom / pan |
| `C` or **Cinematic** | automated fly-through (any drag returns control) |
| `E` or **Export GLB** | bakes instancing and downloads `nordexstahl-mega-plant.glb` |
| Quality dropdown | High / Medium / Low (pixel ratio, shadows, bloom) |

## Scripts

- `npm run dev` — Vite dev server
- `npm run build` — production build
- `node scripts/smoke.mjs` — headless build validation (geometry, NaN check,
  GLB instancing-bake path) without a GPU