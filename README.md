# Frontier Fish Library

An ultra-realistic, real-time **3D fish library** that runs in the browser: five species, procedurally-modelled anatomy, photo-derived skin textures, continuous swimming animation, and a live behaviour simulation — no video, no pre-baked clips, everything is simulated at 60 fps.

![Frontier Fish Library](docs/hero.jpg)

---

## Quick start

```bash
npm install
npm run dev        # http://localhost:5173
npm run build      # production bundle in dist/
npm run preview    # serve the production build
```

Requires WebGL2. A `?lite` URL flag renders a cheaper configuration (no bloom, 1024² shadows, fewer bubbles) for low-end GPUs and headless screenshots.

---

## The five species

| Species | Latin | Role in scene | Individuals | Modelling focus |
|---|---|---|---|---|
| Ocellar Clownfish | *Amphiprion ocellaris* | Homebody | 5 | Torpedo body, three white bands, orange-black fin margins, hosting the anemone |
| Blue Tang | *Paracanthurus hepatus* | Schooler | 6 | Laterally-flattened disc, blue/black palette, yellow caudal peduncle, scalpel spine |
| Siamese Fighting Fish | *Betta splendens* | Solitary | 1 | Deep crimson body, voluminous halfmoon dorsal/caudal/anal veil, flaring display |
| Koi Carp | *Cyprinus rubrofuscus* | School | 5 | Thick cylindrical carp profile, pearlescent scales, beni/sumi patches, barbels |
| Freshwater Angelfish | *Pterophyllum scalare* | Pair | 4 | Tall compressed disc, bold vertical bars, sail-like dorsal, thread-thin ventral filaments |

21 individuals total, each with its own size, phase offset, speed and behaviour state.

---

## What makes the fish look real

**Anatomy first.** Bodies are lathe-style profiles swept along per-species spine curves — barbs, humps, peduncles and snout angles are all species-specific, not a stretched sphere. Fins are generated as curved, drooping sheet geometry with their own UV flow and translucent edges; eyes are separate spheres with clearcoat iris and a pupil aligned to the local forward axis, set into the head at 0.16 × radius.

**Textures from real photographs.** Each species began as reference photographs pulled from the web (Reef Life Survey, iStock, Fishi-pedia and similar species archives). Those photographs were converted into seamless fish-skin maps — head-left/tail-right, back-top/belly-bottom — with a matching fin map per species. The final survivor maps were then contrast/saturation corrected numerically (the angelfish bars were pushed from mean saturation 0.18 → 0.34 so they read at distance).

**Light that behaves like water.** The renderer runs ACES tone mapping through an `OutputPass` (so tone mapping is applied exactly once, after the effect chain), with:

- a PMREM environment captured from a custom water-dome gradient,
- `FogExp2` water haze plus a dark-mirror surface with a bright overhead Snell window,
- six additive god-ray shafts that flicker slowly,
- animated caustics injected into both the sand and the fish bodies,
- a physical body material with sheen/clearcoat, iridescent rim term, and per-species tint handles.

Bloom is deliberately restrained (`strength 0.22`, `threshold 1.08`) — a brighter pass bleaches the far field and drains the palette.

| Angelfish focus view | Betta focus view |
|---|---|
| ![Angelfish](docs/focus-angel.jpg) | ![Betta](docs/focus-betta.jpg) |

---

## Animation

Swimming is a travelling wave, driven per fish by real speed rather than a fixed clip:

```glsl
wave position.x += sin(uPhase - uTime * uWaveLen) * uAmp * envelope(t)
```

- Tail-beat frequency `= freq × (2 + speed01 × 5)` Hz,
- amplitude `= L × ampFrac × (0.5 + speed01 × 1.05)`,
- the envelope keeps the head rigid and concentrates motion in the caudal third,
- pectoral fins scull, dorsal/anal fins ripple with a phase-lagged wave,
- a `uFinLift` term lifts fins away from the body so they never read as flat grey cut-outs under side light.

## Behaviour simulation

Three composable steering behaviours run on every individual each frame, plus zone anchoring:

- **Separation** — per-fish radii `sepR² = max(1.7, L × 1.2)²` so koi don't interpenetrate while small fish still school tightly,
- **Cohesion / alignment** — `nbhR² = max(5.5, L × 2.6)²`, so neighbourhood size scales with body length,
- **Wander + zone pull** — each species has its own water column zone (clownfish low near the anemone, tangs mid-water, koi near the surface, angelfish drifting mid-tank),
- **Cursor flee** — fish bank away from the pointer ray, clownfish darting home hardest,
- **Species personality** — the betta patrols slowly and flares; the angelfish pair holds station; koi graze in lazy loops.

## Interface

- Species library cards → click to **focus** a live individual: the camera glides to a species-scaled vantage (`dist ≈ L × 2.9 + 1.2`) and then follows that fish rigidly while you orbit.
- Focus panel shows a reference photograph of the real animal, origin, size, temperament, a behavioural caption and which individual you're following.
- **Labels** overlays species tags on the fish in screen space, **Overview** returns to the hero shot, plus pause and a 0.25×–3× speed slider.

---

## Project layout

```
src/
  main.js          renderer, post-processing, camera focus/follow, main loop
  species.js       the five species definitions (geometry params, materials, zones, copy)
  fishGeometry.js  body profile sweep, fin sheet generation, eye construction
  fish.js          per-fish assembly, material setup, swim uniforms
  shaders.js       swim deformation, caustics, atmosphere injection, shared GLSL
  behavior.js      steering, schooling, wander, zone anchoring, cursor flee
  environment.js   seabed, rocks, anemone, coral, bubbles, god rays, surface, fog
  ui.js            library cards, focus panel, labels, controls
public/
  textures/        ten photo-derived skin maps (body + fin per species)
  references/      the five source photographs shown in the focus panel
tools/             headless QA scripts (screenshots, interaction asserts, A/B probes)
docs/              README imagery
```

## QA

The repo ships its own headless verification scripts (Playwright + SwiftShader):

```bash
node tools/shot.mjs shots/check.png 8000   # deterministic screenshot
node tools/qa2.mjs                         # asserts focus + labels + overview states
node tools/full.mjs                        # full-quality (bloom) capture
```

`tools/qa2.mjs` opens a card, asserts the panel gains `glass show` and the "Camera target" line names a live individual, toggles labels, then asserts release back to the overview.

## Notes

- Textures and references are bundled locally; the app makes no network requests at runtime.
- `?lite` exists purely for performance and for reproducible CI screenshots.
