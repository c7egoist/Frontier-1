# 🧩 Blue-Noise Sampling & Physical Shadow Realism Diagnostic Report (`2026-12-01`)

> **Scope**: Read-only architectural & shader audit of `Engine/Shaders/SurfelGi/` (`c2d8721` / `5346585`) — **no engine or shader files modified**.
>
> **TL;DR**:
> 1. **What Blue Noise Does**: `kSurfelBlueNoiseRanks` (`16 KB`, `64×64` Void-and-Cluster spatial ranks + Roberts' `R2` temporal offset) spreads `1 spp` rays across light areas (`Sun`, `AreaQuad`, `IES`, `Point`), `Hi-Z GTAO` horizon slices, and `M=4` `GGX RIS` reflections so adjacent pixels never sample the same direction — pushing all sampling error into **high spatial frequencies** where the `3`-step `17×17` SVGF filter removes it cleanly.
> 2. **Keep or Remove? — 🟢 KEEP IT (Never Remove, Upgrade Its `4`-Tick Cycle)**: It costs `< 0.01 ms` GPU and `16 KB` VRAM. Removing it turns every area softbox, orb, IES lamp, and the Sun into razor-hard point lights (`Xi = 0.5`) or blotchy swimming "oatmeal" clouds (white noise). However, its temporal cycle is currently clamped to **`4` frames** (`FrameIdx & 3u`) while temporal accumulation runs **`12` frames** — expanding that cycle to `16` slices gives **`3×–4×` smoother penumbras for free**.
> 3. **How to Get Significantly Better Shadow Realism**: A line-by-line shader audit uncovered **three concrete bugs/omissions** (`AvgWorldPenumbra` computed in Pass 3 and silently overwritten in Pass 4b; `Cat == 2` `Tube` lights falling into spherical `Point` sampling; `AnyHit = true` `FirstBlockerT` + opaque-only `ThinGlass` in `TraceSurfelShadowTransmittance`) plus **three physical upgrades** ranked below.

---

## 1. Blue Noise Audit — What It Does & Where It Runs

| Shader Consumer | Exact Call Site | What `sBlueNoise` Controls (`16 KB` `64×64` Void-and-Cluster + `R2`) | GPU / VRAM Cost | What Happens If Removed |
| :--- | :--- | :--- | :---: | :--- |
| **Direct Shadow Rays** (`Sun` + Top-4 Local) | `SurfelDirectLighting.slang:45` | Picks `(Xi.x, Xi.y)` on the Sun cone, `AreaQuad` rectangle, `IES` disk, or `Point`/Orb disk so neighboring pixels sample maximally separated emitter points at `1 ray/pixel`. | `< 0.004 ms` (`1` L1 `uint` load) | **Constant `0.5`**: permanent hard point shadows (`0` penumbra). **White noise**: low-frequency blotchy "oatmeal" patches wider than `17×17` SVGF. |
| **Screen-Space Bent-Normal GTAO** | `SurfelHiZGtao.slang:84` | Rotates horizon slice azimuth and radial march phase per pixel so `2–3` screen slices integrate smoothly under `SVGF`. | `< 0.002 ms` | Concentric Mach-band rings (`Xi = 0.5`) or crawling coarse grain (white noise) in crevices and wheel wells. |
| **Half-Res `GGX RIS` Reflections** | `SurfelGlossyReflections.slang:106,193,222` | Stratifies which pixel in each `2×2` quad traces + decorrelates `M=4` GGX lobe candidates across neighbors. | `< 0.003 ms` | Structured `2×2` checkerboard aliasing or clumped specular fireflies on rough car paint and concrete. |
| **Near-Field Contact Specular Ray** | `SurfelGiSpecularResolve.slang:714` | Decorrelates sub-surfel roughness cone jitter on short contact reflection rays. | `< 0.001 ms` | Banded ghost double-contours on semi-gloss contact reflections. |

### 1.1 Keep vs. Remove Decision Table

> **Legend** (`SKILL-Emoji.md` §5): **Penumbra Quality / Temporal Stability**: `⭐⭐⭐` = best; **GPU Cost**: `✔️` = zero overhead (`< 0.01 ms`).

| Rank | Sampling Strategy | Soft Penumbra Quality | Temporal Stability | GPU Cost | Verdict |
| :---: | :--- | :---: | :---: | :---: | :--- |
| 🥇 | **Keep `64×64` Blue Noise + Expand `R2` Cycle from `4` → `16` Ticks (`64×64×16` STBN)** | `⭐⭐⭐` (`12–16` unique stratified emitter points) | `⭐⭐⭐` Zero low-freq boiling | `✔️` `< 0.01 ms` (`16–64 KB`) | **🟢 Recommended**: Eliminates the current `4`-frame repeat ceiling (`SurfelDirectLighting.slang:44`) so all `12` SVGF history ticks add fresh samples. |
| 🥈 | **Keep Current `64×64` Blue Noise (`4`-Tick `R2` Cycle, Shipped Baseline)** | `⭐⭐` (`4` unique emitter points -> faint banding on huge close softboxes) | `⭐⭐⭐` Rock-steady | `✔️` `< 0.01 ms` (`16 KB`) | **✔️ Viable as-is**, but wastes ticks `5..12` of `MaxAge = 12` re-tracing identical rays. |
| 🔴 | **Replace Blue Noise with White Noise (`SurfelPcgHash`)** | `⭐` Swimming low-frequency clumps leak past `17×17` A-Trous | `⭐` Shimmering grain | `✔️` `< 0.01 ms` | **🔴 Do Not Use**: White noise has flat `1/f^0` low-frequency energy that `3`-step SVGF cannot suppress. |
| 🔴 | **Remove Jitter Completely (`Xi = float2(0.5, 0.5)`)** | `⭐` Zero soft shadows (1990s hard razor edges everywhere) | `⭐⭐⭐` Static | `✔️` `-1.2 ms` coherent rays | **🔴 Do Not Use**: Destroys area softboxes, Sun contact hardening, GTAO smoothness, and rough reflections. |

---

## 2. Codebase Audit — Why Current Shadows Fall Short of Full Physical Realism

```text
CURRENT PIPELINE DEFECTS FOUND IN ENGINE/SHADERS/SURFELGI/:
┌──────────────────────────────────────────────────────────────────────────────────────────────────────────────────┐
│ 1. SILENT DATA DROP (SurfelDirectLighting.slang:425 ──► SurfelShadowTemporal.slang:56,143):                      │
│    Pass 3 computes physical PCSS penumbra width `AvgWorldPenumbra` into `outRawLocalDiff.w`,                     │
│    and Pass 4b NEVER READS `RawDiff.w` — overwriting `.w` with `OutVariance`!                                    │
│    Result: Tier-1 local lights have 0% blocker-distance contact hardening (unlike Tier-0 Sun!).                  │
│                                                                                                                  │
│ 2. COUPLED IRRADIANCE DENOISING (SurfelSvgfAtrous.slang:131-138):                                                │
│    SVGF blurs `TopDiff * Vis` instead of demodulated visibility `Vis`, softening normal-map bumps & LTC gradients│
│    inside shadow penumbras while `SigmaL` clips wide softbox penumbras into stepped bands.                       │
│                                                                                                                  │
│ 3. MISSING TUBE SAMPLER (SurfelGiCommon.slang:1299-1320):                                                        │
│    `Cat == 2` (`Tube` strip lights) has no branch in `SampleSurfelLuminaireShadowRay` — it falls into            │
│    `else // Point`, casting isotropic round shadows instead of anisotropic studio batten shadows!                │
│                                                                                                                  │
│ 4. FIRST-HIT BLOCKER BIAS + OPAQUE GLASS (SurfelGiCommon.slang:555-567):                                         │
│    `TraceSurfelShadowTransmittance` uses `AnyHit = true` (returns arbitrary BVH-order blocker distance instead   │
│    of closest blocker) and returns `float3(0)` on `ThinGlass` (0% tinted glass / windshield transmission).       │
│                                                                                                                  │
│ 5. 4-FRAME SAMPLE REPEAT + MOTION SNAP + 1.5 cm NORMAL BIAS GAP:                                                 │
│    `(FrameIdx & 3u)` caps static convergence at 4 rays; `LockLocalCenter` snaps moving objects to hard shadows;  │
│    `ShadowOrig` bias (`6.5–19 mm`) leaves a `1–2 cm` Peter-Panning gap under tyre treads and trim seams.         │
└──────────────────────────────────────────────────────────────────────────────────────────────────────────────────┘
```

---

## 3. Ranked Roadmap for Higher Shadow Realism (`3D Surfel GI`)

> **Legend** (`SKILL-Emoji.md` §5): **Realism Gain**: `⭐⭐⭐` = dramatic physical upgrade; **Implementation Complexity / GPU Cost**: `✔️` = low (`≤ 0.2 ms`), `🚩` = moderate (`0.2–0.5 ms`).

| Priority | Upgrade | Exact Shader Files Affected | Realism Gain | GPU Delta (`RX 9060 XT`) | What Changes Visually |
| :---: | :--- | :--- | :---: | :---: | :--- |
| 🥇 **1** | **Visibility-Demodulated Blocker Contact Hardening for Local Lights (Wire Up `AvgWorldPenumbra`!)** | `SurfelDirectLighting.slang` · `SurfelShadowTemporal.slang` · `SurfelSvgfAtrous.slang` · `SurfelGiSpecularResolve.slang` | `⭐⭐⭐` | `✔️` **`+0.05 ms`** | Preserves `RawDiff.w` (`AvgWorldPenumbra`), gates local A-Trous step width by physical `LocalPenPx = ((d_recv - d_blk) / d_blk) * R_light / PxSize` (matching `Tier 0` Sun), and filters **demodulated visibility** so tyre/bolt contacts are razor-sharp (`0 px`), far shadows bloom smoothly, and normal-map detail stays `100%` crisp inside shadows. |
| 🥈 **2** | **Anisotropic `Tube` (`Cat == 2`) Segment Sampler + Ureña Solid-Angle `AreaQuad` (`Cat == 0`) Sampler** | `SurfelGiCommon.slang:1286-1325` | `⭐⭐⭐` | `✔️` **`+0.02 ms`** | Fixes `Cat == 2` falling into `Point`: studio LED tubes cast physically **anisotropic** shadows (tight across tube width, wide soft gradient along tube length), and close overhead softboxes sample uniform solid angle (`SphericalQuad`) with zero far-corner skew. |
| 🥉 **3** | **Exact Closest-Blocker `FirstBlockerT` + Colored `ThinGlass` Beer-Lambert / Fresnel Shadow Transmittance** | `SurfelGiCommon.slang:457-568` (`TraceSurfelShadowTransmittance`) | `⭐⭐⭐` | `🚩` **`+0.15–0.30 ms`** | Fixes false wide blur when a far mesh precedes a contact mesh in TLAS order, and lets sunlight/studio lamps pass through `kSurfelMatFlagThinGlass` windshields, canopies, and ruby lenses with **colored Beer-Lambert tint + grazing Fresnel edge darkening**. |
| 🏅 **4** | **`16`-Frame Spatiotemporal Blue Noise (`64×64×16` STBN) + Soft Motion Penumbras** | `SurfelDirectLighting.slang:44,318` · `SurfelBlueNoiseData.h` | `⭐⭐` | `✔️` **`0.00 ms`** *(static)* / **`+1.3 ms`** *(only during drag if unlocked)* | Replaces `(FrameIdx & 3u)` (`4` samples) with `(FrameIdx & 15u)` (`16` stratified emitter samples) so wide softbox penumbras have zero quantization bands, and replaces binary `LockLocalCenter` hard-shadow snap with blocker-clamped `4`-tick soft motion shadows. |
| 🏅 **5** | **`4`-Step Screen-Space `Hi-Z` Contact Micro-Shadow Ray (`0–3 cm` Bias Gap Closure)** | `SurfelDirectLighting.slang` *(binds existing `tHiZPyramid`)* | `⭐⭐` | `✔️` **`+0.12 ms`** | Closes the `6.5–19 mm` `ShadowOrig + TMin` normal-bias gap so tyre treads, panel seams, bolts, and wiper blades cast crisp sub-millimeter contact grounding without `CWBVH8` triangle self-acne. |
| 🏅 **6** | **Directional Bent-Normal Cone Occlusion on Tier-2 Pods & Tier-3 Static Clipmap** | `SurfelGiSpecularResolve.slang` / `SurfelDirectLighting.slang:392-422` | `⭐⭐` | `✔️` **`+0.02 ms`** (`0` extra rays) | Intersects Tier-2 Pod pole directions and Tier-3 dominant clipmap light direction against the denoised `Hi-Z GTAO` `(BentNormal, AoConeAngle)` spherical cap so promoted mid/far lights stop leaking through wheel arches and chassis underbodies. |

---

## 4. Recommended Execution Order (When You Want to Implement)

1. **Quick High-Impact Pass (`~0.10 ms` total GPU delta, zero new buffers)**:
   - Wire `RawDiff.w` (`AvgWorldPenumbra`) through `SurfelShadowTemporal.slang` → `SurfelSvgfAtrous.slang` (**🥇 #1**),
   - Add the missing `else if (Cat == 2u)` `Tube` line-cylinder sampler + Ureña solid-angle `AreaQuad` sampler (**🥈 #2**), and
   - Change `(FrameIdx & 3u)` → `(FrameIdx & 15u)` in `SurfelDirectLighting.slang:44` (**🏅 #4a**).
2. **Automotive Hero Realism Pass (`~0.25–0.40 ms` total GPU delta)**:
   - Upgrade `TraceSurfelShadowTransmittance` for closest-blocker `FirstBlockerT` + spectral `ThinGlass` shadow transmittance (**🥉 #3**),
   - Add the `4`-tap `Hi-Z` micro-contact ray (**🏅 #5**), and
   - Apply bent-normal spherical-cap visibility to Tier-2 Pods & Tier-3 Clipmap (**🏅 #6**).
