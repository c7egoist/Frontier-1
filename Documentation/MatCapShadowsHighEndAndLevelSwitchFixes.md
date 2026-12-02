# MatCap Shadow Ghosting, Cavity, High-End and Level-Switch Stability

Base: `f73fb32` — *"Fix Surfel GI camera-orbit shadow stacking, HighEnd/PT WDDM TDR & 2nd-launch HDD/ASLR stall"* (17:40).
`ec824ef` (20:37) is **not** used as a base and none of its changes are carried over.

Reference points from the report: `a4a7485` (10:32) and `82be297` (13:43) were the last builds where the
low-end GTX path behaved; everything below was introduced afterwards and is fixed here rather than reverted.

---

## 1. MatCap "many shadows" (image-1 / image-5)

**Symptom.** MatCap (Engine 0) prints several offset copies of one silhouette on the body panels, and the
count of copies changes as the camera orbits.

**Root cause.** `SampleMatCapCheapShadow` traced four taps on a **fixed 0.022 rad** cone
(`( ±T ±B ) * 0.022`) with a **250 m** ray length. The angular spread is roughly five times the solar
disc, and — far more importantly — the taps are not constrained to the blocker that actually shades the
pixel. On a vehicle, the four taps reach *different* blockers (fender, floor, hangar wall, distant tree),
so a single silhouette resolves into up to four displacement copies of itself. The pattern is also
literally four-lobed, which is why the artefact reads as "many shadows" rather than "soft shadow".

**Fix (`WorldViewportRadiometricCompute.slang`).** Occluder-consistent penumbra:

1. One cheap `TraceSceneClosest` probe along the key/sun direction.
   * no hit → fully lit, immediate return (this is the common case and is now *cheaper* than before);
   * hit → that is the blocker distance `OccDist`.
2. Cone half-angle comes from the real light (`SunDirConeTan.w`, the solar angular radius) instead of a
   hard-coded constant, clamped to `[0.0018, 0.035]` rad.
3. Six stratified Vogel taps, each traced with `TMax = OccDist * 1.04` so **every tap samples the same
   occluder depth**. That is what removes the copies: the penumbra can no longer be assembled from
   mutually inconsistent blockers.
4. Tap rotation is a hash of the world position (`EvaluateMatCapStablePhase`), not of the pixel, so the
   pattern is stable while the camera moves (no crawling/showering noise on orbit).

Net result: one physically-scaled penumbra whose width tracks the sun angle and the occluder distance
(≈ 1.4 cm for a 3 m blocker with the 0.014 rad default), instead of four hard-disc copies.

## 2. MatCap cavity

**Symptom.** Cavity does not read as cavity: either nothing visible on shutlines/creases, or broad dark
blobs that look like more shadows.

**Root cause.** `EvaluateMatCapCavityFactor` traced four 45° rays out to **550 mm** plus one 180 mm
axis ray, then multiplied the *entire* studio shading. 550 mm is longer than vehicle underbody clearance,
so an elevated chassis occluded the floor and the neighbouring panels, producing large AO patches; and
`CreviceVis = (Unoccluded * 0.25) * TightContact` collapses to a near-binary value, so tight shutlines
(2–8 mm) barely register.

**Fix.** Two concentric rings with physically-scaled ranges:

| ring | radius | weight | purpose |
|------|--------|--------|---------|
| 0 | 16 mm | 0.62 | panel shutlines, vents, tyre contact patch |
| 1 | 55 mm | 0.38 | medium creases, wheel-arch lips |

* 4 taps per ring at 55° elevation, phase-rotated per world position (deterministic, temporally stable).
* Per-ring ray origin lift (1.6 mm / 3.0 mm) so the surface never occludes itself.
* Both rings stay far below underbody clearance ⇒ an elevated chassis cannot project a ghost onto the
  studio floor.
* Response is continuous: `CreviceVis = saturate(1 - Occlusion * 1.15)`, blended by cavity strength, with
  the convex-bevel `Ridge` lift retained so chamfered CAD edges keep their highlight. Output is clamped
  to `[0.34, 1.24]`, so cavity can never annihilate or over-brighten a surface.

## 3. Crash when switching to High-End (`VK_ERROR_DEVICE_LOST` at ImGui present)

**Root cause (device read out of bounds).** The High-End programs are compiled with
`-DFRONTIER_HIGHEND_CWBVH_ONLY=1` (`CMakeLists.txt:480/483/531/533`), which routes every ray through

```slang
TraceSceneClosestCwbvh8(...) / TraceSceneAnyHitCwbvh8(...)
```

and those functions read `CwbvhTlasNodes[0u]` **unconditionally**. The node count comes from
`WorldUniforms.SurfelStepControl.w`. On an engine switch (and on a fresh level) that count is still `0`
while the descriptor is bound to the 64 B placeholder, so the very first High-End frame reads past the
allocation. The GPU reports `VK_ERROR_DEVICE_LOST`, which surfaces later at
`ImGuiOverlayRasterization::PresentImGuiBatches` — exactly the stack in the reported log.

**Fix.** Both CWBVH8 entry points now honour an empty-TLAS contract:

```slang
if (TlasNodeCount == 0u || MaxT <= MinT) { return Res/false; }
```

so a not-yet-uploaded acceleration structure fails soft (unshadowed frame) instead of faulting the device.

**Second device-lost path (stale sun-cascade table).** `SampleCascadedSunShadowFast` indexes
`SolarShadowDepthBuffer` with resolutions carried in `WorldUniforms`. When `UploadSolarCascadeDepth`
falls back it replaces the table with the 64 B placeholder but left `CachedFineSunCascade` /
`CachedSunCascade` resolutions at the **previous** level's values (and the struct defaults are 1024).
The shader then indexes a 16-float buffer with up to 1024² offsets. This is reachable from both
`RealTimeGiHighEnd` (specular pass, lines 5211/5605) and a level switch.

* C++ (`UploadSolarCascadeDepth`): the fallback branch now zeros resolution, half-span and depth-extent
  for **both** cascade levels, plus `CoarseShadowOffsetTexels`, in the same step that installs the
  placeholder.
* Shader: `ProjectBestSunCascade` refuses the coarse level unless the coarse offset is non-zero and
  `Res² + offset` fits inside a bounded table (`kMaxSunCascadeTableTexels = 2 × 1024²`);
  `SampleShadowVisBilinear` and `QueryCascadeCardinalOpen` independently validate `Res`/offset and fall
  back to "lit"/"no corridor". `ProjectCascadeLevel` also rejects `Res > 1024`.

**Third device-lost path (use of a destroyed buffer).** `EnsureBufferCapacity`,
`EnsureDeviceBufferCapacity` and `EnsureReadbackBufferCapacity` called `ReleaseBuffer` immediately after
`FlushAllAsyncDispatches()`. `FlushAllAsyncDispatches()` only retires *submitted* frames — the command
buffer being recorded for the current frame can already contain dispatches that bind the old `VkBuffer`,
which is then destroyed under it. Every engine switch and level load grows buffers, so this fires exactly
when the user flips engines.

* New `VulkanInterchange::RetireBuffer` parks the resource in a timeline-stamped queue (`AwaitTimeline` =
  the tick the next submit will signal), and `ReclaimRetiredBuffers` frees it only once that tick has
  completed. Reclamation happens at frame start, after `FlushAllAsyncDispatches`, and (forced) at
  teardown. All three growth paths now retire instead of destroying.

**Fourth device-lost path (descriptor holes).** An engine switch can leave a program slot without an
allocation; binding `VK_NULL_HANDLE` (or a null image view) makes the shader read address 0.
`ComputeDispatchEncoder` now substitutes a 256 B storage placeholder buffer, a 1×1 placeholder image and a
nearest/clamp sampler for any unbound slot, so a half-populated frame degrades instead of faulting.

## 4. Crash when switching levels from the Project Browser

**Root cause (freed pointers, and the cascade table above).** `PopulateWorldSceneSession` destroys
`ShowcaseBundle` and immediately builds the next level. Two problems:

* `VulkanWorldRenderSequence` keeps `AssetClusterTreeCache`, `CwbvhBlasCache`, `ActiveCwbvhBlasTable`,
  `ResidentClusterInstances`, … keyed by raw `const ClusterPyramid*` owned by the outgoing bundle;
  `SurfelGiRenderPass` keeps `PyramidForestCache` / `PyramidMaterialSummaries` keyed the same way. The
  next scene sync hashes and sizes from those dangling pointers.
* In-flight GPU work from the old level was never drained, and the sun-cascade metadata kept pointing at
  the old level's resolutions.

**Fix.**

* New `VulkanWorldRenderSequence::ReleaseSceneReferences()` — drains submissions, waits for device idle,
  reclaims parked buffers, clears every pointer-keyed cache, resets all scene-derived upload signatures,
  invalidates the cascade metadata, temporal history and progressive state, and forwards to the surfel
  pass.
* New `SurfelGiRenderPass::ReleaseSceneReferences()` — retires viewport/atlas images, reaps retired
  resources, clears the pyramid-forest/material-summary caches and resets the frame-history flags.
* `EditorLifecycle::PopulateWorldSceneSession` calls it **before** `ShowcaseBundle` is replaced.

## 5. Files touched

| File | Change |
|------|--------|
| `Engine/Shaders/GeometricRaster/WorldViewportRadiometricCompute.slang` | empty-TLAS guards, cascade range validation, occluder-aware MatCap soft shadow, two-ring cavity |
| `Engine/GeometricRaster/VulkanInterchange.h/.cpp` | `RetireBuffer` / `ReclaimRetiredBuffers` timeline-safe buffer recycling |
| `Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h/.cpp` | deferred retire in growth paths, `ReleaseSceneReferences`, cascade metadata invalidation, reclaim points |
| `Engine/GeometricRaster/SurfelGi/SurfelGiRenderPass.h/.cpp` | `ReleaseSceneReferences` |
| `Engine/GeometricRaster/Compute/ComputeDispatchEncoder.h/.cpp` | descriptor placeholders for unbound slots |
| `Engine/Lifecycle/EditorLifecycle.cpp` | level-switch drain/purge hook |

## 6. How to verify

1. **MatCap shadows** — Vehicle Clear Sky, MatCap engine, shadow mode 2. Orbit around the chassis: expect a
   single penumbra per silhouette, no offset copies, no shimmer on orbit.
2. **Cavity** — same scene, cavity on, strength 1.0. Shutlines, grille slats and wheel-arch lips darken;
   the studio floor under a raised chassis stays clean.
3. **High-End switch** — start MatCap → switch to High-End → back → repeat 5×, then switch on a freshly
   loaded level. No `VK_ERROR_DEVICE_LOST`; if the acceleration structure is not ready the first frame is
   simply unshadowed.
4. **Level switching** — Project Browser: Lobby 0 → 1 → 2 → 3 → 0 with High-End active and Surfel GI
   active in between. No crash, no dangling-pointer hash, no stale cascade table.
5. **VRAM** — keep an eye on the 4 GiB budget during repeated switches; parked buffers are reclaimed after
   the following submit, so the transient peak is one buffer generation.

## 7. Not changed / known limits

* The hardware tier budgets (`SystemHardwareProfile::MaxSafeHighEndTracePixels`) are still not consumed by
  the render sequence; High-End still traces at full viewport resolution on a 4 GiB GTX. That is a
  quality/perf issue, not one of the crashes addressed here — worth a follow-up commit.
* No build verification was possible in the patch environment (no Vulkan SDK / slangc). The changes are
  reviewed for API consistency but should be compiled and smoke-tested locally first.
