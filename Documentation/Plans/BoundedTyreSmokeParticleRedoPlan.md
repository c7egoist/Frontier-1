# Bounded Tyre-Smoke Particle & Fluid Redo — Completion Report

> **Status (`2026-12-05`)**: **Implemented and validated (85/85 CPU checks)** on branch `arena/cd312cfd-frontier-1`.
> Reference idea: the VehicleHMI volumetric demo (`Experimental/FluidEditor`, Fluid Studio) — a rolling
> Eulerian 3D grid that follows the car and feels "infinite", implemented here on the existing
> C++20 / Vulkan / Slang fluid + particle stack instead of a wholesale copy.

## The four failures this redo fixes (from previous attempts)

| # | Previous failure | Root cause found in the imported code | Fix in this redo |
|---|---|---|---|
| 1 | **Actually-infinite grid exhausted VRAM and crashed the PC** | Sparse infinite mode sized its atlas from slot count alone: `ConfigureInfinite(16, …, 64)` could request a 256-slot × 48³-tile atlas (>2 GB); nothing clamped bytes. | **Hard VRAM budget, enforced at allocation time.** `kMaximumFluidVramBytes = 128 MiB` (`FluidRegionTypes.h`). Dense grid cells are clamped by uniform cbrt shrink in `FluidGpuSolver::Initialize` *before* any allocation; sparse slots are clamped by `min(maxSlots, 160, byCells, byBytes)` plus an atlas-dimension shrink loop in `SparseTileBank::ConfigureInfinite`. The dense grid is allocated **exactly once** (`AllocationCount == 1` forever); following only whole-cell shifts it. |
| 2 | **No depth — smoke rendered in front of objects it should be behind** | `FluidVolumeMarchCompute.slang`: when `DimsFrameGBuf.w == 0` (no opaque depth bound) the fallback clipped **only the ground plane**. Smoke marched through the car body. | **Analytic depth always applies.** New `AnalyticSceneDepthYUp` (ground plane + vehicle OBB entry / sphere colliders, read from the existing volume uniforms — zero new bindings). G-Buffer hits only ever *tighten* the clip. CPU mirror: `BoundedTyreSmokeGrid::ClipRayToScene`. |
| 3 | **Finished smoke never freed — resource usage kept growing** | Sparse tile bank freed tiles only on an occupancy readback that was never fed (`ScheduleTiles(…, {})`); reused slots were never cleared; GPU particle dead records kept stale position/velocity forever. | **Death is an explicit, exactly-once transition everywhere.** Fluid: dissipation + sponge kill-band + shift drops cells + peak<ε sleep. Particles: `ParkParticle` (CPU) / park writes (GPU) move dead records below the world with zero velocity/colour. Sparse tiles now also distance-evict beyond 16 tiles from any source even without readback. |
| 4 | **Dead particles re-simulated; new smoke never added** | Unified GPU shader: `if (dead) return;` with `ReleaseCount`/`RingHead` packed but **never read** — after generation 1 died, nothing ever respawned. Cloud update: Bernoulli `rate·dt` made spawn rate proportional to dead count (burst→starve). CPU release overwrote live slots blindly. | **Dead-slots-only spawn.** Unified: dead slot inside the frame's ring window respawns in-shader (CPU-mirrored hash chain); live slots in the window are never overwritten. Cloud: cycle-thinned respawn whose expected rate equals the requested rate. CPU: ring-window scan (`ReleaseParticleBatch`) + free-list pool (`ParticleLifecyclePool`) with starve/backpressure instead of overwrite. |

## Design

**Fluid — bounded rolling dense grid** (`BoundedTyreSmokeGrid`, CPU reference/policy core; GPU kernels unchanged):
- Fixed allocation: `cells × 8 B × 10 fields ≤ budget`, clamped at `Initialize`; refuse (don't guess) if <8³ fits.
- Follow = whole-cell shift of the window (smoke stays world-anchored; mass is conserved across shifts — verified). Shift ≥ window ⇒ teleport clear. Window centre lags `FollowRearBiasMeters` (default 5 m) behind the car so the trail has room (previous coupling centred the window *on* the car, clipping half the trail).
- Death: per-step dissipation, sponge band ramps density to zero at trailing/top edges, cells leaving the window drop, and when peak density < ε with no emitters the grid clears and **sleeps** (zero-cost idle steps, revives on emission).
- Idle-shift preservation in `FluidGpuSolver`: a pending shift smaller than the window is no longer silently discarded on the idle early-out (that teleported smoke on wake).

**Particles — free-list lifecycle** (`ParticleLifecyclePool`, no Vulkan deps):
- Spawn pops a dead slot only; kill parks + pushes the free list exactly once; dead slots are never integrated. Invariant `alive + free == capacity` is checkable (`ValidateInvariant`). Backpressure (starvation counter) replaces overwrite.
- Same policy wired into `ParticleUnifiedSimulator` (CPU ring scan + `ParkParticle`) and both GPU shaders (`ParticleUnifiedCompute.slang`, `ParticleUpdateCompute.slang` + CPU mirror in `ParticleGpuSimulation.cpp`).

**Depth — analytic always, G-Buffer tightens** (see failure #2): ground plane always; vehicle OBB/spheres from existing uniforms; opaque G-Buffer minimum wins when present.

**Sparse infinite mode** (kept, now safe): byte-clamped atlas, distance eviction, real occupancy feed from the completed readback ring, real per-tile headless occupancy (was one fake texel).

## Validation — `Exhibits/BoundedParticleFluidValidation.cpp` (85 checks, all passing)

```
g++ -std=c++20 -O2 -I. Exhibits/BoundedParticleFluidValidation.cpp \
    Engine/SimulationSpace/Fluid/BoundedTyreSmokeGrid.cpp \
    Engine/ParticleSpace/ParticleLifecyclePool.cpp -o bpfv && ./bpfv
```
Also registered in CMake as `BoundedParticleFluidValidation`.

Proven: allocation bytes + `AllocationCount == 1` invariant over a 3600-frame endless drive (1800 shifts, 0 clears); a 160³ preset clamped to 80³ / 32,768,000 B ≤ 32 MiB budget; an impossible 1024 B budget refused; fluid death → clear → sleep (zero fixed steps) → revive; world anchoring through shifts; particle park/freeze/recycle/backpressure/10k-churn pool invariant; depth clips with **no** G-Buffer (vehicle OBB, ground, inside-OBB, yawed OBB, chase view) and G-Buffer winning when present.

Two real bugs were caught and fixed by this validation during development: (1) window follow was gated on fixed-substep execution, silently dropping teleports on substep-free frames — now follows first, every call; (2) CPU trilinear sampling used index-space coordinates while advection feeds centre-based coordinates (GPU `SampleVolumeDense` convention) — a half-cell systematic shift per step that diffused mass to zero; fixed to centre-based, matching the GPU.

## Known limitations / follow-ups

- GPU Slang edits are review-checked but not compiled here (`slangc` download is blocked by this sandbox's proxy); run the normal shader build on a workstation to confirm.
- GPU occupancy-compute dispatch into the dense path is still not wired — the sparse bank is fed from the headless per-tile occupancy path.
- Test-grid dissipation in the validation exhibit is 0.992/step (half-life ≈2.9 s at 30 Hz) so the death test stays interactive; GPU presets use 0.997–0.999 plus shift/sponge kill.
- The dense grid remains the simulated path; sparse tiles are metadata/scheduling only (pre-existing GAP1, unchanged by this redo).
