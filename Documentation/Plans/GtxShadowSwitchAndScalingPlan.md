# Forensic Root-Cause Audit on `82be297` & Step-by-Step Implementation Plan

> **Scope**: Verified source-level root-cause diagnosis on `eosclient0004/Frontier@82be297` (strictly excluding `d5a2f15`, `f73fb32`, `ec824ef`, and `2d338eb`) and gated implementation plan covering:
> 1. **Resetting Engine/Shaders/Editor cleanly to `82be297`** (removing all post-`82be297` regressions while optionally retaining isolated `.solidarc` equipment assets),
> 2. **Fixing the "Many Shadows" & Flickering Bugs** across **MatCap** (+ true screen-space Cavity), **Low-End GTX (`SurfelGi`)**, and **High-End GTX (`RealTimeGiHighEnd`)** — verified via rendered PNG proofs,
> 3. **Fixing Both `VK_ERROR_DEVICE_LOST` / Crash Bugs**: **Low-End ↔ High-End GTX engine switch** on 4 GB VRAM and **Editor Project Browser level switching**,
> 4. **Re-implementing `SystemHardwareProfile`, Multithreaded Startup Baking + Persistent `.cwbvh8`/`.fslh`/`.FrontierBakePack` Caches, and Hardware RTX (`VK_KHR_acceleration_structure` + `VK_KHR_ray_query`)** cleanly on top of `82be297` with zero blind early-outs.

---

## 🧩 1. Baseline & Forbidden-Commit Guarantee

- **Exact Reset Target**: `82be297b266156e432bc073f0f4c30936fe209c6` (`Fix dithering, Lights Outliner parenting, Blank Level construct, MatCap shadows+cavity, 3D wheels & Level 4 portal transit`).
- **Strictly Excluded Commits**: `d5a2f15`, `f73fb32`, `ec824ef`, and `2d338eb` will **never** be merged, cherry-picked, or copied from. Note that our earlier baseline import pulled `f73fb32` (then `HEAD` of `arena/f4720d88-frontier`), which already carried `d5a2f15` + `f73fb32`; Phase 0 replaces all Engine/Shader/Host files with exact `82be297` contents on `arena/8c8b8135-frontier`.
- **Zero Blind Early-Outs**: Light-pod promote radii (`8.5 m`), dynamic luminaire updates, and existing signature gates (`SynchronizeStokesSurfelPortalBuffers`, `DispatchGpuSkyViewLut`) are **not** altered by guesswork. Every fix below corresponds to an exact line-verified defect in `82be297`.

---

## 🔬 2. Verified Forensic Root Causes in `82be297`

### 2.1 Why "Many Shadows" & Flickering Happen (3 Verified Shader Defects in `82be297`)

When `82be297` removed per-pixel noise (`(void)PixelXY;`), three multi-ray / multi-frame shadow paths kept large spatial or temporal ray offsets without per-pixel stratification, turning soft penumbra into **multiple discrete hard shadow silhouettes**:

| Mode | Exact Location in `82be297` | Verified Defect | Exact Fix |
| :--- | :--- | :--- | :--- |
| **MatCap Shadows (`Engine 0`)** | `WorldViewportRadiometricCompute.slang:3235-3249` (`SampleMatCapCheapShadow`) | `ShadowMode == 2u` (Soft) fires **4 fixed unjittered compass rays** (`ShadowDir + (±T ± B) * 0.022`), producing **4 stepped hard ghost shadows** (`10–15 cm` apart at `5 m`) per object. | Use a **1-ray clean contact/directional shadow** in `Contact` mode, and in `Soft` mode compute blocker-distance contact hardening + smooth screen-space bilateral/separable shadow filter (or tight distance-weighted penumbra) so each occluder casts **exactly 1 shadow silhouette** with zero ghost copies and zero dithering. |
| **MatCap Cavity (`Engine 0`)** | `WorldViewportRadiometricCompute.slang:3252-3271` (`EvaluateMatCapCavityFactor`) | Fires **4 binary `0.55 m` world rays at 45° (`±T`, `±B`) + 1 vertical `0.18 m` ray** with **zero distance falloff (`? 0.0 : 1.0`)**, painting **5 hard cross/ring ghost shadows** (`55 cm` wide!) around every car and stand on the floor. Meanwhile `Ridge = 1 - dot(GeomN, N)` is **`0.0` on all flat/hard-edged geometry**, so real panel seams and chamfers show no cavity! | Replace the `0.55 m` binary world rays with **true Blender/ZBrush Screen-Space Curvature + Depth-Valley Cavity** (sampling neighbor normals & linear depths from `PrimaryVisImage2D` / G-buffer: convex ridges brighten, concave seams/crevices darken crisply on **both** smooth and hard-edged meshes) + optional tight quadratic-falloff (`(1 - t / 0.08)^2`) micro-contact crease (`<= 8 cm`), completely eliminating floor ghost shadows. |
| **Low-End GTX (`SurfelGi`)** | `SurfelGiCommon.slang:149-155` + `SurfelDirectLighting.slang:100-108, 897, 929` | `82be297` changed `SurfelSampleBlueNoise2D` to ignore `Px` (`return SurfelSampleR2(SampleOrdinal, float2(0.5, 0.5));`), giving **every pixel on screen the exact same `Xi`**, while `ComputeDeterministicShadowXi` **still cycles `Phase = (FrameIdx & CycleMask) * 5u + ...` across 16 R2 points** on the `7.2 m × 4.0 m` softbox (`±3.6 m` jump!). SVGF temporal accumulation stacks **4 to 16 offset hard shadow clones ("many shadows")** and pulses when `MotionActive` toggles `CycleMask` (`15u` ↔ `3u`). | Lock `ComputeDeterministicShadowXi` to the deterministic emitter center `float2(0.5, 0.5)` when dithering is disabled (zero temporal phase jumping across frames!), and drive soft shadow edge falloff analytically from hit blocker distance (`FirstBlockerT * SourceRadius / RayDist`) inside SVGF's spatial filter — **1 crisp, rock-steady shadow per light, zero stacking, zero flicker**. |
| **High-End GTX (`RealTimeGiHighEnd`)** | `WorldViewportRadiometricCompute.slang:424-434` (`PixelR2`), `2609-2638` (`EvaluateAreaQuadLightSplit`), `2998` | `82be297` missed `PixelR2` (still per-pixel PCG white noise animated by `Tick = QueryTemporalFrameSeq() & 63u`) and `EvaluateAreaQuadLightSplit` (still advances `TempSeq` every frame across `±3.3 m` of the `7.2 m × 4.0 m` softbox when `TapCount == 1u`, causing **violent shadow flickering**, or traces 2 wide antipodal points `(±0.42, ±0.36)` when `TapCount == 2u`, causing **double shadows**). | Remove `TempSeq` / `Tick` temporal animation from `PixelR2` and `EvaluateAreaQuadLightSplit` in deterministic non-PT modes; evaluate analytic LTC `EvaluateAreaQuadBrdfSplit` lighting modulated by clean center/blocker-hardened visibility (no `±3.3 m` per-frame ray jumping, no double-shadow split). |

---

### 2.2 Why Low-End ↔ High-End GTX Switch & Project Browser Level Switch Crash

| Crash | Exact Location in `82be297` | Verified Root Cause | Exact Fix |
| :--- | :--- | :--- | :--- |
| **Low-End (`SurfelGi`) → High-End (`RealTimeGiHighEnd`) `VK_ERROR_DEVICE_LOST`** | `VulkanWorldRenderSequence.cpp:8480-8484` & `10030-10078` | 1. `SurfelGiPass->ReleaseTransientViewportTargets()` (`SurfelGiRenderPass.cpp:721`) has **zero callers**; 27 `SurfelGi` `DEVICE_LOCAL` images (~180–250 MB) remain allocated while High-End allocates 16 full-res `RGBA32F` buffers on a 4 GB GTX 1650 SUPER.<br>2. Strip 1 + `HalfResHighEndGi` + 5× `RGBA32F` `DenoiseComposite` (`59.02 ms` at `776×644`) + `VolumetricMedia` run in a single submit, risking WDDM TDR under VRAM paging. | 1. In `if (LastRenderedUsedSurfelGi)` (`8480`), after `FlushAllAsyncDispatches()`, call `SurfelGiPass->ReleaseTransientViewportTargets()` on `LowVramBudgetAdapter` (symmetric with `ReleaseScreenIntermediateBuffers()` at `10584`), logging live `DEVICE_LOCAL` VRAM before/after.<br>2. Split High-End post-trace passes (`HalfResHighEndGi`, `DenoiseComposite`, `VolumetricMedia`) into TDR-safe chunked submits on `LowVramBudgetAdapter` with explicit compute barriers, and pack SVGF/G-buffer irradiance/normal/moment intermediates to bandwidth-lean `RGBA16F` (`Den` `59 ms` → `< 12 ms`, `-50%` VRAM). |
| **Editor Project Browser Level Switch Crash** | `EditorLifecycle.cpp:383-405, 560-605` (`OpenProjectSpaceSession` → `PopulateWorldSceneSession`) | Replaces `ShowcaseBundle` (freeing old `ClusterPyramid` meshes) and calls `SynchronizeSceneResources` **without** draining in-flight GPU work or purging `const ClusterPyramid*` pointer-keyed BLAS / cluster / surfel caches, deferred upload queues, and temporal history. | Add `VulkanWorldRenderSequence::PurgeSceneResidencyForLevelSwitch()` (and matching `SurfelGiPass::PurgeSceneResidency()`), called at the top of `PopulateWorldSceneSession` before destroying/rebuilding `ShowcaseBundle`: `FlushAllAsyncDispatches()` + `vkDeviceWaitIdle`, clear pointer-keyed `ClusterPyramid*` maps & pending uploads, reset temporal history, while keeping content-hash-keyed acceleration data safe. |

---

## 🚀 3. Ordered Execution Phases (One Clean Verified Commit Per Phase)

### Phase 0 — Hard Reset Engine/Shaders/Editor Baseline to `82be297`
1. Reset all Engine, Shader, Editor, Lifecycle, and Validation files on `arena/8c8b8135-frontier` to exact `82be297` state (wiping all traces of `d5a2f15` and `f73fb32`, and never touching `ec824ef` / `2d338eb`), optionally keeping our isolated SolidArc `.solidarc` assets in `Content/SolidArc/ProductionEquipment/` if desired.
2. Compile all `.spv` shaders + C++ validation targets and capture baseline diagnostic PNGs of **MatCap**, **Low-End Surfel GI**, and **High-End GTX** on `82be297` to visually document the exact before-state.

### Phase 1 — Fix Low-End ↔ High-End GTX Switch Crash + Project Browser Level-Switch Crash
1. Wire mutual VRAM pool release (`SurfelGiPass->ReleaseTransientViewportTargets()`) + live `DEVICE_LOCAL` VRAM telemetry + TDR-safe High-End multi-submit splitting + `RGBA16F` SVGF intermediates on `< 6 GiB` adapters.
2. Implement `PurgeSceneResidencyForLevelSwitch()` across `VulkanWorldRenderSequence`, `SurfelGiRenderPass`, and `EditorLifecycle::PopulateWorldSceneSession`.
3. Build & run a dedicated automated stress exhibit cycling **Surfel GI ↔ High-End GTX ↔ MatCap ↔ OpenPBR** (`20` switches) and **Lobby 1 → Lobby 2 → Lobby 3 → Lobby 4 → Blank Level** (`10` level switches) with zero validation errors and zero VRAM growth.

### Phase 2 — Fix Shadows & Cavity Across MatCap, Low-End Surfel GI, and High-End GTX (Verified via PNGs)
1. **MatCap**: Fix `SampleMatCapCheapShadow` (eliminate 4-ray compass ghosting) + replace `EvaluateMatCapCavityFactor`'s `0.55 m` binary world rays with **true Screen-Space Normal-Curvature + Depth-Valley Cavity** (+ tight `<= 8 cm` quadratic crease contact) across both GPU `.slang` and CPU `TieredWorldRenderSequence.cpp`.
2. **Low-End Surfel GI**: Lock `ComputeDeterministicShadowXi` to deterministic center `float2(0.5, 0.5)` (eliminating 16-frame R2 hard-shadow stacking and motion-cycle pulsing) with smooth blocker-distance contact hardening.
3. **High-End GTX**: Remove `TempSeq` / `Tick` jitter from `EvaluateAreaQuadLightSplit` and `PixelR2` in deterministic real-time modes so static scenes produce **100% static, single-silhouette shadows** (`RMSE == 0.0` across consecutive frames!).
4. Render before/after PNG visual proofs (`MatCap` Contact + Soft + Cavity ON/OFF, `SurfelGi` Frame `1` vs Frame `16` + camera orbit, `HighEnd` Frame `1` vs Frame `16`) and inspect every image via `read_file` to verify crisp single shadows and clean panel/edge cavities.

### Phase 3 — `SystemHardwareProfile` (Cross-Platform GPU/VRAM/RT + CPU Physical Cores + NVMe/SSD/HDD + RAM)
1. Implement `Engine/Configuration/SystemHardwareProfile.{h,cpp}` probing Vulkan adapter tier & true hardware RT cores (distinguishing true RTX/RDNA2+/Arc RT silicon from driver-emulated `VK_KHR_ray_query` on Pascal/GTX 1660), live `VK_EXT_memory_budget`, physical vs logical CPU cores, SSD/NVMe vs rotational HDD, and system RAM.
2. Log the hardware profile header cleanly to `FrontierTiming.log` and expose safe per-tier budgets without altering rendering look.

### Phase 4 — Multithreaded Startup Baking + Persistent `.cwbvh8` / `.fslh` / `.FrontierBakePack` Caches
1. Share `SharedSceneAccelerationCache` (keyed by immutable 64-bit mesh content hash, never raw pointers!) between `ProjectBrowser` and `EditorLifecycle` (`0 ms` re-sync on project open).
2. Parallelize `BuildCompressedBvh8Blas` and `GenerateLatticeSurfels + BuildSurfelLodForest` across `ExecutionChannels` (`PhysicalCores - 1` lanes, Largest-Processing-Time-First scheduling), add versioned checksummed `.cwbvh8` disk cache + sequential `.FrontierBakePack` bundle for HDDs, and skip unused legacy flat BVH4 builds only on verified `InstancedClusterVis` paths.

### Phase 5 — Hardware RTX (`VK_KHR_acceleration_structure` + `VK_KHR_ray_query`) Backend
1. Implement `WorldHardwareRtAccelerator` (compacted per-asset GPU BLAS + dynamic per-frame GPU TLAS) alongside untouched software CWBVH8 on GTX cards.
2. Specialize Slang `RayQuery` behind the shared `TraceScene*` / `TraceSurfel*` ray interface one pass at a time (`MatCap`/`OpenPBR` → `SurfelGi` → `HighEnd` → `PathTracer*`), gated by `SystemHardwareProfile::TrueHardwareRaytracing` and verified bit-for-bit on GTX software CWBVH8.
