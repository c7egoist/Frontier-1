# 🧩 3D Surfel GI, 4-Tier Direct Lighting & Joint SVGF — Completion & Diagnostic Report (`2026-12-01`)

> **Status**: 🟢 **Complete (`c2d8721`)** — Linux (`Editor` · `Development` · `Shipping`) + Windows CI green (`46554890811`, `46554890862`) and verified across `27,979` live viewport ticks on **AMD Radeon RX 9060 XT** (`FrontierTiming.log`).
>
> **TL;DR**:
> 1. **Milestone Marked 🟢 Complete**: `3D Surfel GI` (`120–155 FPS`, `6.5–8.5 ms`), `HighEnd CWBVH8` (`115–138 FPS`), `OpenPBR Direct` (`100–103 FPS`), `MatCap` (`1,180–1,380 FPS`), and `PT Realtime` / `PT Final` are stable with zero GPU device-lost events.
> 2. **Why Moving the Emissive Orb Casts a Hard Shadow Then Softens**: Not a bug — `SurfelDirectLighting.slang:318` intentionally sets `LockLocalCenter = GeomMoved || ShadowSettle`, locking shadow sample coordinates to `Xi = (0.5, 0.5)` while dragging (`+6` settle ticks) so all pixels trace to one fixed point (zero variance -> SVGF edge-stopping preserves a sharp silhouette and saves `~1.4 ms` GPU shadow time); `6` ticks (`~50 ms`) after stopping, `64×64` STBN blue-noise + `4`-step R2 disk sampling resumes and the `3`-step Joint SVGF A-Trous (`17×17` footprint) + `12`-tick temporal accumulator softens the penumbra.
> 3. **Multi-Bounce Counts**: **Indirect Diffuse GI** runs **`8` warmup bounces** on load (`SurfelWarmupBounces = 8`, configurable `2..12`) + **`+1` recursive bounce per tick** via persistent `sSurfelIrrRead` (`N`-bounce radiosity equilibrium) + analytic `SurfelGtaoMultiBounce` crevice interreflection; **Glossy Reflections** trace **`1` `CWBVH8` specular bounce** shaded by that **`N`-bounce 3D Surfel GI repository** at the hit (`0` recursive mirror-in-mirror rays; multi-mirror chains run in `PT Realtime` / `PT Final` at `PathTraceMaxBounces = 3`, configurable `1..8`).

---

## 1. Live Hardware Stability & Telemetry Verification (`AMD Radeon RX 9060 XT` · `960×658` · `c2d8721`)

| Render Engine | Steady FPS (`1%` Low) | Total CPU/Wall (`ms`) | World GPU Total (`ms`) | Per-Unit GPU Breakdown (`ms`) | Status |
| :--- | :---: | :---: | :---: | :--- | :---: |
| **`3D Surfel GI / 4Tier-SVGF Q3`** *(Stationary)* | **`120–145 FPS`** (`110–127`) | `6.87–8.33` | `6.88–8.19` | `Vis 0.06` · `Rad 0.66–1.35` · `Shd 4.30–4.85` · `Flt 0.49–0.53` · `AO 0.20` · `Res 1.11–1.27` | 🟢 |
| **`3D Surfel GI / 4Tier-SVGF Q3`** *(Gizmo Drag `fx-emissive-orb`)* | **`134–162 FPS`** (`103–124`) | `6.16–7.46` | `6.52–7.01` | `Vis 0.28–0.52` · `Rad 1.00–1.42` · **`Shd 3.24–3.62`** · `Flt 0.49–0.54` · `AO 0.20` · `Res 1.12–1.21` | 🟢 |
| **`HighEnd CWBVH8 / CWBVH8-SVGF Q3`** | **`115–138 FPS`** (`104–117`) | `7.22–8.69` | `7.36–8.25` | `Sky 0.01` · `Trc 5.77–6.54` · `Den 1.57–1.67` | 🟢 |
| **`OpenPBR Direct / ContactPCSS Q3`** | **`100–103 FPS`** (`96–101`) | `9.69–10.04` | `9.57–9.73` | `Sky 0.01` · `Trc 8.05–8.18` · `Den 1.50–1.53` | 🟢 |
| **`PT Realtime / PathMIS Q3`** | **`30–37 FPS`** | `27.03–33.48` | `27.32–35.11` | `Trc 27.31–35.10` (`4 spp` × `3` bounces) | 🟢 |
| **`PT Final / PathMIS Q3`** | **`49–84 FPS`** | `11.84–20.59` | `14.07–17.65` | `Trc 14.06–17.64` (progressive accumulation) | 🟢 |
| **`MatCap / NoShadow Q3`** | **`1,180–1,380 FPS`** (`773–860`) | `0.72–0.85` | `0.67–0.68` | `Trc 0.41` · `Den 0.25` | 🟢 |

---

## 2. Diagnostic #1 — Why Moving the Emissive Orb Shows a Hard Point-Like Shadow Then Softens

### 2.1 Exact Execution Chain (`SurfelDirectLighting.slang` → `SurfelShadowTemporal.slang` → `SurfelSvgfAtrous.slang`)

```text
[Gizmo Drag on Dynamic Emissive Orb (fx-emissive-orb, Radius = 0.24 m)]
   │
   ├──► WHILE MOVING (+ 6 Settle Ticks ≈ 50 ms after release):
   │      SurfelGiRenderPass.cpp:2199  ──► GeomMoved = true, ShadowSettleFramesRemaining = 6
   │      SurfelDirectLighting.slang:318 ► LockLocalCenter = (GeomMoved || ShadowSettle) == TRUE
   │      ComputeDeterministicShadowXi() ► Returns constant Xi = float2(0.5, 0.5) for EVERY pixel!
   │         • AreaQuad (Cat 0): TargetPos = Center + 0*U + 0*V  (100% exact point light)
   │         • Sphere/Point (Cat 2, Orb): Fixed single disk point (R = 0.707*Rad, Phi = pi) for all pixels
   │      SurfelShadowTemporal.slang     ► Binary 0/1 shadow step -> SpatialLumaVar = 0, MaxAge = 3, Alpha >= 0.42..0.48
   │      SurfelSvgfAtrous.slang:78      ► SigmaL = 3.2*sqrt(FiltVar) + 0.015 ≈ 0.015 -> Edge-stopper preserves HARD shadow!
   │      (Confirmed in FrontierTiming.log: coherent point-locked rays drop GPU Shd from 4.85 ms down to 3.25 ms!)
   │
   └──► WHEN STATIONARY (After 6 Settle Ticks):
          LockLocalCenter == FALSE
          ComputeDeterministicShadowXi() ► 64×64 STBN Blue-Noise + 4-phase R2 disk jitter across full 0.24 m orb radius
          SurfelShadowTemporal.slang     ► Penumbra stipple raises FiltVar + accumulates up to MaxAge = 12 ticks
          SurfelSvgfAtrous.slang         ► 3-step A-Trous (StepSize = 1, 2, 4 -> 17×17 receptive field) resolves SOFT penumbra!
```

### 2.2 Motion Shadow Policy Decision Table (If You Want Soft Penumbras During Drag)

> **Legend** (`SKILL-Emoji.md` §5): **Softness During Motion / Zero Lag**: `⭐⭐⭐` = best; **GPU Cost**: `✔️` = fastest (`3.25 ms`), `🚩` = moderate (`4.85 ms`).

| Rank | Local/Emissive Shadow Policy During Gizmo Drag | Penumbra While Dragging | Temporal Ghosting / Boiling | GPU `Shd` Cost (`RX 9060 XT`) | Mechanism & Tradeoff |
| :---: | :--- | :---: | :---: | :---: | :--- |
| 🥇 | **Option A (Current Shipped Baseline): Lock `Xi = (0.5, 0.5)` While Moving (`LockLocalCenter = GeomMoved \|\| ShadowSettle`)** | `⭐` Hard point-like silhouette during drag; softens in `~50 ms` on stop | `⭐⭐⭐` **Zero** boiling, zero lag trail | `✔️` **`3.24–3.62 ms`** (`-1.4 ms` warp-coherent) | Deliberately trades drag-time penumbra softness for instant crisp silhouette tracking and higher gizmo FPS. |
| 🥈 | **Option B (Optional 1-Line Change): Keep STBN Area Disk Jitter Active During Drag (`LockLocalCenter = false`; keep `LockSunCenter` for Sun only)** | `⭐⭐⭐` **Continuously soft** area/orb shadow even while moving | `⭐⭐` Minor `3`-tick (`MaxAge = 3`, `Alpha = 0.48`) blue-noise grain on fast sweeps | `🚩` **`~4.75–5.05 ms`** (same as stationary) | Change `SurfelDirectLighting.slang:318` to `bool LockLocalCenter = false;` (or feed `RawDiff.w` `AvgWorldPenumbra` into `SigmaL`). |

**Recommendation**: Keep **🥇 Option A** if you prefer maximum gizmo responsiveness and zero blue-noise grain while dragging; switch to **🥈 Option B** (`1`-line edit in `SurfelDirectLighting.slang:318`) if you want emissive/area shadows to remain physically soft continuously while moving lights.

---

## 3. Diagnostic #2 — Multi-Bounce Architecture & Exact Bounce Counts (GI vs. Reflections)

| Lighting Transport Path | Multi-Bounce Enabled? | Exact Bounce Count | How It Executes in `.slang` / C++20 |
| :--- | :---: | :---: | :--- |
| **`3D Surfel GI` — Indirect Diffuse GI** (`SurfelRadiosityIntegrate.slang`) | 🟢 **YES (Unbounded Feedback Multi-Bounce)** | **`8` warmup bounces** on load (`SurfelWarmupBounces = 8`, UI range **`2..12`**) + **`+1` bounce / tick** live (`2` instant reseed sweeps on light step changes) → **`N`-bounce radiosity equilibrium** | Each active surfel traces `1..8` variance-guided `CWBVH8` hemisphere rays (`2–3` avg), evaluates shadowed Top-2 NEE **plus `PrevB.TotalRadiosity`** from persistent `sSurfelIrrRead` (`L255–259`), and writes `(Albedo / pi) * (DirectNEE + IndL0)` back via MSME. |
| **`3D Surfel GI` — Sub-Surfel Crevice AO** (`SurfelGiSpecularResolve.slang`) | 🟢 **YES (Analytic Colored Multi-Bounce)** | **Closed-form infinite series** (`SurfelGtaoMultiBounce`) | Applies Jimenez analytic albedo-tinted interreflection curve (`L836`) to `Hi-Z GTAO` so occluded folds preserve warm/colored bounce instead of turning grey-black. |
| **`3D Surfel GI` — Glossy / Clearcoat Reflections** (`SurfelGlossyReflections.slang`) | 🚩 **Hybrid (`1` Specular Ray + `N`-Bounce Diffuse GI at Hit)** | **`1` traced specular ray bounce** + **`8+`-bounce Surfel GI** evaluated on the reflected surface (`0` recursive mirror-in-mirror rays) | Traces `1` `CWBVH8` reflection ray (Half-Res `2×2` `M=4` GGX RIS + full-res BRDF denoiser, or Full-Res `1`-ray) and shades the hit via `EvaluateReflHitRadiance` = `max(HMat.Emission, Gi.TotalRadiosity)` (`L52–63`). Reflected walls/cars show full multi-bounce GI + emissives, without secondary mirror-to-mirror recursion. |
| **`3D Surfel GI` — Thin-Glass Refraction** (`SurfelGiSpecularResolve.slang`) | 🚩 **Hybrid (`1` Transmission Ray + `1` Reflection Ray + `N`-Bounce GI)** | **`1` refraction ray** + **`1` Fresnel reflection ray**, both shaded by **`8+`-bounce Surfel GI** | Traces straight-through cabin ray (`L714–740`) and blends `GlassTransmitted` (`EvaluateSecondaryLitRadiance` from `3D Surfel GI`) with `ResolvedRefl` via Schlick Fresnel. |
| **`HighEnd CWBVH8`** (`VulkanWorldRenderSequence`) | 🟢 **YES (`2`-Bounce Lattice GI + `1` Specular Bounce)** | **`2` diffuse GI bounces** (`StokesContour` / `SurfelRadiosityLattice`) + **`1` `CWBVH8` reflection ray** (`2` dual-interface rays on refractive glass) | Deterministic `0 B`-SDF `CWBVH8` direct shadows + `2`-bounce world GI + VNDF glossy / Cauchy glass raytracing. |
| **`PT Realtime` / `PT Final`** (`DeterministicPathTraceSequence`) | 🟢 **YES (Full Recursive Path Tracing — Diffuse + Specular + Glass)** | **`3` full path bounces** by default (`PathTraceMaxBounces = 3`, configurable **`1..8`**) | Unified Sobol' `(0, 2)` MIS integrator (`DeterministicRadianceIntegration.slang`) tracing true multi-bounce mirror-in-mirror, glossy, diffuse, and dielectric paths. |
