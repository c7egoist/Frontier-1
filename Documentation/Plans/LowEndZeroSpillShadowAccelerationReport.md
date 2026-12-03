# Low-End GPU Zero-Spill Shadow Acceleration Report

## Executive Summary

Profiling on `NVIDIA GeForce GTX 1650 SUPER` (`960x670`, revision `77322151`) isolated two defects:

1. **Direct Lighting Compute Bottleneck (`116.5 ms`, `86.1%` of `135.4 ms` GPU total)**: `SurfelDirectLighting.slang` incurred local-memory scratch spills (`12` `Function`-scope `OpTypeArray` allocations exceeding `800 B` per lane), dual ray-traversal call sites with `[noinline]` ABI frames, non-terminating CWBVH8 traversal on opaque hits beyond `0.50 m`, plus per-pixel evaluation of out-of-range luminaires.
2. **Fast-Init Engine Switch Crash (`F=697`)**: Booting with `PreferCwbvhFastInit` deferred legacy `BvhEntryBuffer`, `ShadedTriangleBuffer`, `MaterialEntryBuffer`, `SolarShadowDepthBuffer` creation while `TargetUsesCwbvhFastOnly` skipped legacy synchronization on live transition into `RealTimeGiHighEnd`, passing `VK_NULL_HANDLE` into `vkUpdateDescriptorSets`.

All fixes preserve full radiometric accuracy, contact-hardening PCSS penumbras, cylindrical tube emitters, tinted crown-glass shadow transmittance, plus temporal SVGF stability.

---

## Architectural Optimizations

### 1. Zero-Scratch On-Chip `groupshared` SRAM Shadow Traversal (`SurfelDirectLighting.slang`)

- Replaced private `TlasStack[24]`, `TlasNear[24]`, `Stack[24]` allocations with `groupshared uint sShadowTlasStack[64][14]` (`16`-bit conservative `1/1024 m` fixed-point entry distance packed alongside `16`-bit TLAS entry index) alongside `groupshared uint sShadowBlasStack[64][16]` (`7.54 KB` per `8x8` workgroup in fast shared SRAM).
- Unified Tier 0 Directional Sun (`RayOrd = 0`) with Tier 1 Top-4 Local Lights (`RayOrd = 1..4`) into one ray-march loop sharing a single inline CWBVH8 traversal site alongside a single `EvaluateScreenContactVisibility` site.
- Replaced dynamically indexed `TopIdx[4]`, `TopImp[4]`, `TopDiff[4]`, `TopSpec[4]` arrays with `RGB9E5`-packed 32-bit scalar SSA registers (`TopIdx0..3`, `TopImp0..3`, `TopD0..3`, `TopS0..3`).

### 2. Front-to-Back Opaque Early-Out (`TinyBvh8Traversal.slang`, `SurfelGiCommon.slang`)

- Octant-sorted CWBVH8 (`OctInv4`) visits child octants front-to-back along each ray; exiting immediately upon the first opaque triangle hit eliminates redundant subtree traversal beyond `0.50 m` while recording exact `FirstBlockerT` for PCSS penumbra estimation.
- `ThinGlass` instances (`kCwbvhInstanceThinGlassShadowBit`) skip traversal once any opaque caster blocks the ray; Fresnel transmittance now uses `rsqrt` with two squarings rather than `normalize`, `length`, `pow`.

### 3. Zero-Array Streaming Lambertian Polygon Integration (`SurfelGiCommon.slang`)

- Replaced `[noinline] EvaluateSurfelAreaQuadIrradianceFast` (`Poly[4]`, `Depth[4]`, `Clipped[8]` = `160 B` private array scratch) with a register-streaming Sutherland-Hodgman edge integrator (`SurfelStreamClipEdge`) plus a direct 4-corner unclipped fast path.
- Verified via SPIR-V binary inspection: `Function`-scope `OpTypeArray` count inside `SurfelDirectLighting.comp.spv` dropped from `12` down to **`0`**.

### 4. Cooperative `8x8` Tile World-AABB Luminaire Culling (`SurfelDirectLighting.slang`)

- Threads in each `8x8` workgroup reduce surface `WorldPos` bounds into `sTileBoundsU[0..5]` via ordered-uint atomics, exiting uniformly when an entire `8x8` tile hits sky.
- All `64` lanes test `Luminaires[0..127]` in parallel against the `8x8` world AABB (hemisphere support-corner rejection on one-sided `AreaQuad` emitters, exact sphere-AABB distance rejection on `IES`, `Tube`, `Point` emitters, plus Tier-2 pod promotion distance rejection), writing surviving indices into deterministic `128`-bit `sActiveLumMask[4]`.

### 5. Descriptor Safety Across Live Engine Transitions (`VulkanWorldRenderSequence.cpp`)

- Seeded valid 1-element device fallback buffers in `InitializeSequence` for `BvhEntryBuffer` (slot `1`), `ShadedTriangleBuffer` (slot `2`), `MaterialEntryBuffer` (slot `3`), `SolarShadowDepthBuffer` (slot `5`), alongside `EnsurePrimaryVisTargets(1u, 1u)` for `PrimaryVisImage2D` (slot `27`) plus `PrimaryVisDepthImage2D` (slot `36`).

---

## Verification Metrics

| Verification Gate | Measured Result | Status |
| :--- | :--- | :--- |
| `SurfelDirectLighting.comp.spv` `Function`-scope `OpTypeArray` count | `0` (`0 B` private array scratch) | PASS |
| `SurfelDirectLighting.comp.spv` compiled SPIR-V size (`-O3`) | `119,092 B` (`< 120 KB` cap) | PASS |
| `SurfelGiValidation` (`53` checks incl. Test 23 live `HighEnd` switch) | `53 PASSED, 0 FAILED` | PASS |
| `TieredWorldRenderValidation` (`MatCap` + `OpenPbrDirect` + `12` debug views) | `24 passed, 0 failed` | PASS |
| `SvgfAndSphericalShadowValidation` (`HighEnd` + `SurfelGI` + `OpenPbrDirect`) | `21 passed, 0 failed` | PASS |
| Cyclorama floor penumbra Laplacian smoothness (`Clay` mode) | `0.394` (`< 3.0` gate) | PASS |
| `ThinGlass` partial shadow luma (`Open` / `Glass` / `Opaque`) | `198.7` / `158.3` / `23.5` | PASS |
| Fast-init `SurfelGi` -> live `RealTimeGiHighEnd` / `OpenPbrDirect` / `MatCap` | `AllOk = 1`, `HighEndLuma = 133.15` | PASS |
