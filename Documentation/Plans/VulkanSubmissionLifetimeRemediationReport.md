# 🔍 `VulkanSubmissionLifetimeRemediationReport` — Queue Ownership, Editor Refresh & Visual Proof (`2026-12-02`)

> **TL;DR**: Corrected Vulkan command-buffer ownership across split High-End/path-traced submissions, preserved live resources after timeline timeouts, sized strip uniforms for the actual viewport, bounded chunk work by pixel count, restored MatCap editor invalidation, and made level screenshots reuse completed viewport pixels. The complete `HardwareScalingAndBrowserValidation` exhibit passes on SwiftShader with forced CWBVH8 traversal. Physical GTX/WDDM reproduction remains unverified because no NVIDIA device is available in this environment.

---

## 🔍 1. Findings & Corrections

| Area | Defect | Correction |
| :--- | :--- | :--- |
| **Split queue ownership** | Extra High-End/path-traced chunks were submitted without an explicit dependency on the preceding chunk; an unsuccessful final submission could erase the only recorded timeline tick while earlier chunks remained live. | `VulkanInterchange::DispatchCommandBufferAsync` accepts an optional timeline wait. Every subsequent chunk and the final submission waits on the prior tick. Each successful chunk updates slot ownership so failure paths retain all submitted command buffers. |
| **Timeout retirement** | A timeout was treated as permission to free command buffers or clear frame state even though the GPU could still be executing. | Frame, precompute, and transform retirement now return with resources intact after a healthy-device timeout. SurfelGi/High-End readback timeout paths retain the slot and skip stale readback. Device-lost retirement remains explicit. |
| **Slot reuse** | A frame slot containing an unfinished primary or extra chunk could be selected for new work. | World and SurfelGi dispatch reject unfinished slots rather than overwriting their ownership state. Teardown also releases primary and extra chunk handles. |
| **Strip uniform storage** | Fixed 64/48-block caps aliased later strips onto earlier uniform offsets while submissions were queued. | Per-slot uniform storage scales with viewport strip count and progressive batch count; the old clamps were removed. |
| **Chunk granularity** | Row-only limits allowed excessive pixel work on wide viewports. | High-End and software path-traced strips now apply pixel-derived row bounds while retaining eight-row dispatch alignment. |
| **MatCap editor refresh** | Shadow mode, cavity enable, and cavity strength were absent from display-change detection and its previous-value updates. | All three fields participate in `DisplayChanged`, causing a real viewport dispatch after an edit. Channel and rim behavior remains unchanged. |
| **Level screenshots** | Navigation could request another world render during a teardown boundary; fallback capture omitted MatCap settings. | Capture first reuses valid cached completed pixels. Fallback capture forwards MatCap channel, shadow, cavity, and rim settings and refreshes the cache after success. |

The source defects above were established by code inspection and focused regression coverage. This report does **not** claim that the original NVIDIA GTX failure was reproduced or root-caused on its physical driver.

---

## 🧩 2. Regression Coverage

`Exhibits/HardwareScalingAndBrowserValidation.cpp` now covers:

- SurfelGi camera-orbit rendering followed by High-End, path-traced, and OpenPBR engine transitions.
- Two independent Vulkan initialization/teardown cycles with distinct scene heap ownership and persistent content-hash cache checks.
- Deterministic MatCap images for shadows off/on and cavities off/on, including a correctly proportioned cube fixture instead of an edge-on non-uniformly scaled plane.
- Actual GPU-backed `EditorLifecycle` ticks after MatCap shadow/cavity edits, verified through `WorldDispatched`.
- Repeated blank-level → project-level → blank-level replacement, screenshot persistence, and Project Browser thumbnail reload.
- Hardware-only enforcement of warm serializable Vulkan ISA data. SwiftShader is reported separately because its pipeline cache contains only a 32-byte header in this environment.

The prior crash reproduction used an extreme test-only non-uniform plane scale and segfaulted inside `libvk_swiftshader.so`. Replacing that unsuitable fixture with a real cube asset removed the crash in subsequent complete runs. No application backtrace was available, so that isolated crash is not presented as proof of a production driver defect or a renderer fix.

---

## 🟢 3. Verification Ledger

| Check | Result | Evidence |
| :--- | :---: | :--- |
| Configure/build `HardwareScalingAndBrowserValidation` (`Editor`, `RelWithDebInfo`) | 🟢 PASS | CMake/Ninja build completed with exit code 0. |
| Hardware profile, CWD-independent cache root, CWBVH8 disk round-trip/hash guard, and 12 RTX shader artifacts | 🟢 PASS | All corresponding exhibit assertions passed. |
| Project Browser startup and four distinct AutoSpace lobby thumbnails | 🟢 PASS | Initialization remained below the 500 ms assertion. |
| SurfelGi → High-End → PathTracer → OpenPBR transitions | 🟢 PASS | Completed in repeated validation runs; no Vulkan timeout or device-loss message occurred in those runs. |
| MatCap shadow/cavity output | 🟢 PASS | Mean per-channel deltas: shadow `0.1297`, cavity `1.2843`; thresholds `0.05` and `0.005`. Images were inspected after rendering. |
| GPU editor MatCap invalidation | 🟢 PASS | Shadow disable/enable, cavity disable/enable, and cavity-strength edit each dispatched a new viewport frame. |
| Repeated level replacement and screenshot persistence | 🟢 PASS | `Level_0.png` saved as 3,737 bytes and reloaded by Project Browser at 320×190. |
| Full exhibit | 🟢 PASS | Final terminal result: `HardwareScalingAndBrowserValidation ALL CHECKS PASSED`, exit code 0. |
| `git diff --check` | 🟢 PASS | No whitespace errors. |

### Visual proofs

- [MatCap shadows off](../../Exhibits/Images/VulkanSubmissionLifetime/MatCap-Unshadowed.png)
- [MatCap soft shadows on](../../Exhibits/Images/VulkanSubmissionLifetime/MatCap-SoftShadow.png)
- [MatCap cavities off](../../Exhibits/Images/VulkanSubmissionLifetime/MatCap-NoCavity.png)
- [MatCap cavities on](../../Exhibits/Images/VulkanSubmissionLifetime/MatCap-Cavity.png)

### Reproduction command

```sh
PATH="$PWD/.venv/bin:$PATH" cmake --build build --target HardwareScalingAndBrowserValidation -j2
VK_ICD_FILENAMES="$PWD/ExternalPackages/VulkanCompute/SwiftShader/vk_swiftshader_icd.json" \
FRONTIER_FORCE_RAY_BACKEND=cwbvh ./build/HardwareScalingAndBrowserValidation
```

SwiftShader emits unsupported-capability warnings `4427` and `55`; these warnings were nonfatal and did not prevent the successful assertions.

---

## 🔴 4. Remaining Hardware Validation

- No NVIDIA GTX device, Windows WDDM session, or original user capture is available here. GTX visual correctness, driver timing, TDR avoidance, and Windows editor interaction remain unrun.
- The successful tests use small deterministic viewports; they exercise the queue/lifetime paths but are not a 4K stress benchmark or a performance claim.
- SwiftShader's lack of a serializable warm ISA payload is explicitly excluded from the hardware pipeline-cache assertion, not reported as a warm-cache success.
