# GTX Software-Path Regression Remediation Report

**TL;DR**: Every symptom reported on the GTX 1650 SUPER (stacked/ghost shadows on the Low engine, MatCap shadow
speckle + weak cavity, `VK_ERROR_DEVICE_LOST` when switching to High-End, crash when switching levels from the
Project Browser) was introduced by behavioral changes to the *shared software (GTX) render path* in
`d5a2f15` → `f73fb32` → `ec824ef`, none of which are RTX-only. The rendering core is restored byte-for-byte to
the last known-good commit `82be297`; only inert diagnostics and two defensive level-switch fixes are kept.
`ec824ef` is fully excluded as requested.

---

## 1. Decision Table — What Changed Relative to `ec824ef`

| # | Area | Action | Why |
| :-: | :--- | :--- | :--- |
| 1 | `VulkanWorldRenderSequence.{h,cpp}`, `WorldViewportRadiometricCompute.slang`, `SurfelGi/*`, `CompressedBvh8Accelerator.{h,cpp}`, `ComputeDispatchEncoder.{h,cpp}`, `UnifiedLuminairePacker.cpp`, `CMakeLists.txt` shader rules | 🔁 Restored to `82be297` | These commits rewrote GTX dispatch routing (legacy BVH4 bypass, cascade-zeroing → per-pixel shadow rays, High-End surfel-pool gating, always-on strip submits), the MatCap shadow/cavity/composite split, per-frame IGN jitter and the Surfel direct-lighting residual-shadow model. Restoring removes *all* candidate causes at once instead of guessing one. |
| 2 | RTX inline ray-query backend (`WorldHardwareRtAccelerator`, `FRONTIER_USE_HW_RAY_QUERY` kernels, `_RTX.comp.spv` targets) | 🗑 Removed | Untested on the target GPU (GTX has no RT cores); every regression above was shipped in the same change-set. Re-add later as an isolated, GTX-invariant change. |
| 3 | Persistent bake caches (`.cwbvh8pack`, `.fslhpack`, pack pruning), instant Project-Browser level screenshots (`EditorLifecycle` capture paths, `ProjectBrowser` placeholder cards, `AutoSpaceEditorSceneAdapter` runtime thumbs) | 🗑 Removed | Performance/feature work with its own regressions (2nd-launch HDD stall, extra GPU render + readback inside the ImGui frame on every level switch). Not requested. |
| 4 | `Engine/Configuration/SystemHardwareProfile.{h,cpp}` | 🟢 Kept (diagnostic only) | Prints the `[FrontierHardware] Tier… \| GPU … \| CPU … \| RAM … \| Storage …` line. It no longer drives `LowVramBudgetAdapter`, bake worker counts or eviction; the `82be297` Vulkan-adapter query remains the single source of truth. |
| 5 | `VulkanInterchange.{h,cpp}` (device-lost latch `NotifyDeviceLost`, low-VRAM host-visible allocation fallback, adapter scoring, pipeline-cache rename/persist fixes) | 🟢 Kept | Isolated; never changes dispatch order or shader inputs. The allocation fallback prevents `VK_NULL_HANDLE` buffers under 4 GiB VRAM pressure (which, with `robustBufferAccess = VK_FALSE`, is a device-loss path). |
| 6 | `ImGuiOverlayRasterization.cpp`, `WorldGizmoOverlayRasterization.cpp` device-lost guards | 🟢 Kept | Diagnostics + avoids blocking waits on a lost device. |
| 7 | Project-Browser level launch + "Projects" return | 🔧 Re-added deferral (from `ec824ef`), minus screenshots | `EnsureEditorLifecycleReady` / `EnsureProjectBrowserReady` rebuild GPU scenes, drain the timeline and pump OS events. Running that inside `ImGui::NewFrame()..Render()` re-enters ImGui. Now deferred to the top of the host loop after `vkDeviceWaitIdle`. |
| 8 | Level switch cache hygiene | ➕ New `VulkanWorldRenderSequence::ResetSceneAssetCaches()` + `SurfelGiRenderPass::ResetSceneAssetCaches()`, called from `EditorLifecycle::PopulateWorldSceneSession` before the outgoing `ShowcaseBundle` dies | `CwbvhBlasCache`, `AssetClusterTreeCache`, `PyramidForestCache` … are keyed by raw `ClusterPyramid*`. Destroying a level frees those pyramids; the next level's allocations frequently reuse the same addresses and can alias a stale BLAS/forest (wrong geometry or stale upload signatures → mismatched GPU buffer sizes). Drains GPU, purges caches, zeroes signatures so the next frame performs a full re-sync. |
| 9 | Host present-failure shutdown | 🔧 `PresentationFatalExit` | On present failure the loop exits and every host is torn down in reverse order instead of destroying the ImGui context while Project-Browser/Editor texture owners are still alive (crash-on-exit after a device loss). Process exit code is `1` on device loss / present failure. |

---

## 2. Symptom → Root Cause (post-`82be297` changes, all now removed)

| Reported Symptom | Change Responsible (commit) | Mechanism |
| :--- | :--- | :--- |
| "Many shadows" / stacked shadows on Low engine (GTX) | `BypassLegacyFlatClusterBvh` → *any* CWBVH8-ready scene (`d5a2f15`); `HasValidSolarCascadeBuffer` zeroes cascade resolution → `SampleCascadedSunShadowFast` / `EvaluateSolarShadow` fall back to per-pixel `TraceSceneAnyHit`; `EvaluateInterleavedGradientNoise01` changed from constant `0.5` to per-frame IGN (unguarded in High-End / MatCap paths); Surfel `RayBudgetBits` budget `2→4` and `ResidScale` removal (`d5a2f15`, `f73fb32`) | Different tracer per engine, hard shadow rays replacing PCSS cascades, and per-frame jittered 4-tap shadows without temporal accumulation read as duplicated/speckled shadow edges. |
| MatCap "many shadows", cavity not right | `SampleMatCapCheapShadow` rewritten to IGN-rotated Vogel disc, MatCap output split into base/sun-delta/emissive + 5×5 bilateral composite + screen-space curvature cavity (`d5a2f15` → `ec824ef`) | Stippled 4-tap penumbra plus curvature darkening on the studio floor. Restored to the `82be297` 4-tap cone + crevice-ray cavity. |
| `VK_ERROR_DEVICE_LOST` on switch to High-End (`ImGuiOverlayRasterization::PresentImGuiBatches` is only where the loss is first observed) | `WillSplitHighEndSubmits` always-on with `SubmitPreemptibleChunkAndReopen` mid-frame submits; `HighEndUsesPureCwbvh` gate routing High-End with portals/glass to the legacy path whose BVH4 is bypassed; `NeedSurfelPool` no longer synced for High-End; uniform buffer `22→64` strides (`d5a2f15`, `f73fb32`) | Shaders reading stale/empty legacy buffers or mismatched descriptors fault the GPU (`robustBufferAccess` is disabled, so OOB = device loss). |
| Crash when switching levels via Project Browser | GPU render + readback for the level screenshot inside the ImGui frame / inside `PopulateWorldSceneSession` before physics teardown; surface transitions executed inside `ImGui::NewFrame()..Render()` (`d5a2f15`, `ec824ef`); pointer-keyed cache aliasing across bundle destruction (pre-existing hazard, now closed by #8) | See rows 7, 8, 3. |

---

## 3. Verification Status

| Check | Result |
| :--- | :--- |
| Rendering core identical to `82be297` (`VulkanWorldRenderSequence`, shaders, Surfel pass, CWBVH8, encoder, Project Browser, `AutoSpace` adapter) | 🟢 `git diff 82be297 -- <paths>` empty apart from the explicit additions in §1 rows 4, 8 |
| No dangling references to removed RTX / screenshot / cache APIs | 🟢 repo-wide grep clean |
| `SystemHardwareProfile.cpp` compiles with `-std=c++20 -Wall -Wextra` (stubbed device) and prints a summary line | 🟢 verified on Linux sandbox |
| Engine build + on-GPU run (`Windows`, GTX 1650 SUPER) | 🔴 Not executable in this sandbox (no CMake / Vulkan SDK / GPU) — requires the user's machine |

---

## 4. User Validation Checklist (GTX 1650 SUPER, Windows)

| Step | Expected |
| :--- | :--- |
| Launch editor on Lobby 1–4 with the Low engine | Console shows `[FrontierHardware] Tier2-LowVramGTX …` then `[FrontierWorld] … RayBackend: Software CWBVH8`; shadows identical to `82be297` (no stacking while orbiting). |
| Switch engine → MatCap | Single studio-key soft shadow, crevice cavity as in `82be297`. |
| Switch engine → High-End CWBVH8 | Renders without `VK_ERROR_DEVICE_LOST`; if a loss still occurs the process now exits cleanly with code `1` and the `[VulkanInterchange] ERROR` context tag identifies the first failing call. |
| Project Browser → open a different level → "Projects" → open another | No crash; each open re-syncs the scene from scratch (cache purge). |
