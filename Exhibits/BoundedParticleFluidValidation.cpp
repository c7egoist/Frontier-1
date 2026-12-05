/*============================================================================================================================================
                                                BOUNDEDPARTICLEFLUIDVALIDATION.CPP
============================================================================================================================================*/
// Standalone validation for the bounded tyre-smoke redo (no Vulkan/engine linkage required):
//   g++ -std=c++20 -O2 -I. Exhibits/BoundedParticleFluidValidation.cpp
//       Engine/ParticleSpace/ParticleLifecyclePool.cpp
//       Engine/SimulationSpace/Fluid/BoundedTyreSmokeGrid.cpp -o /tmp/bpfv && /tmp/bpfv
// In the full engine build this file is also registered as the BoundedParticleFluidValidation exhibit
// (CMakeLists.txt frontier_register_exhibit), where it links FrontierEngine like every other exhibit.
//
// Proves the three previous-attempt failure modes are gone:
//   [1] VRAM: a car driving in circles FOREVER never grows memory. AllocationCount stays 1, bytes stay
//       <= budget, and an absurd preset (160^3 cells) is clamped into budget at Initialize.
//   [2] Death/recycling: emitters off -> density decays to zero, grid clears and sleeps (0-cost steps).
//       Particles: dead slots are parked, never integrated again, and recycled exactly once; spawning
//       starves (refuses) instead of overwriting live smoke; alive+free==capacity always.
//   [3] Depth: ClipRayToScene with NO G-Buffer depth (sceneDepth=+inf) still clips smoke behind the
//       vehicle OBB and the ground plane — smoke can never march in front of the car.

#include "Engine/ParticleSpace/ParticleLifecyclePool.h"
#include "Engine/SimulationSpace/Fluid/BoundedTyreSmokeGrid.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

namespace
{

int gPassed = 0;
int gFailures = 0;

void Check(bool condition, const char* label)
{
    if (!condition)
    {
        std::fprintf(stderr, "  [FAIL] %s\n", label);
        ++gFailures;
    }
    else
    {
        std::fprintf(stdout, "  [PASS] %s\n", label);
        ++gPassed;
    }
}

using Frontier::ParticleSpace::ParticleLifecyclePool;
using Frontier::ParticleSpace::ParticleLifecycleSlot;
using Frontier::SimulationSpace::Fluid::BoundedDepthObb;
using Frontier::SimulationSpace::Fluid::BoundedTyreSmokeConfiguration;
using Frontier::SimulationSpace::Fluid::BoundedTyreSmokeEmitter;
using Frontier::SimulationSpace::Fluid::BoundedTyreSmokeGrid;

std::array<float, 3> CarOnCircle(float timeSec, float radiusM, float speedMps)
{
    const float angle = (speedMps * timeSec) / radiusM;
    return { std::cos(angle) * radiusM, 0.0f, std::sin(angle) * radiusM };
}

std::array<float, 3> CarVelocityOnCircle(float timeSec, float radiusM, float speedMps)
{
    const float angle = (speedMps * timeSec) / radiusM;
    return { -std::sin(angle) * speedMps, 0.0f, std::cos(angle) * speedMps };
}

// ---------------------------------------------------------------------------
// [1] VRAM bound: infinite drive, fixed memory.
// ---------------------------------------------------------------------------
void VerifyBoundedVram()
{
    std::fprintf(stdout, "\n[Test 1] Bounded VRAM over an endless drive\n");
    BoundedTyreSmokeConfiguration config;
    // CPU-reference test size (the GPU path uses 96x32x96 dense textures; policy is size-independent).
    config.GridCells = { 64u, 20u, 64u };
    config.CellSizeMeters = 0.25f;
    config.TotalByteBudget = 64ull * 1024ull * 1024ull;
    config.FieldCount = 8u;

    BoundedTyreSmokeGrid grid;
    Check(grid.Initialize(config, { 30.0f, 0.0f, 0.0f }), "Initialize succeeds within budget");
    Check(grid.AllocatedBytes() <= config.TotalByteBudget, "Allocated bytes <= byte budget");
    Check(grid.AllocationCount() == 1u, "Exactly one allocation at Initialize");

    const uint64_t bytesAfterInit = grid.AllocatedBytes();
    const float dt = 1.0f / 60.0f;
    bool bytesHeld = true;
    bool allocHeld = true;
    // 60 simulated seconds of continuous drifting (3,600 render frames, 1,800 fluid steps, ~660 m
    // travelled on the circle — hundreds of whole-cell window shifts, zero reallocations).
    for (int frame = 0; frame < 3600; ++frame)
    {
        const float t = static_cast<float>(frame) * dt;
        const auto car = CarOnCircle(t, 30.0f, 11.0f);
        const auto vel = CarVelocityOnCircle(t, 30.0f, 11.0f);
        const std::array<BoundedTyreSmokeEmitter, 2> emitters {
            BoundedTyreSmokeEmitter { { car[0] - 1.4f, 0.18f, car[2] }, { -vel[0] * 0.25f, 0.5f, -vel[2] * 0.25f }, 0.32f, 2.6f, 0.35f, 0.05f, true },
            BoundedTyreSmokeEmitter { { car[0] + 1.4f, 0.18f, car[2] }, { -vel[0] * 0.25f, 0.5f, -vel[2] * 0.25f }, 0.32f, 2.6f, 0.35f, 0.05f, true }
        };
        grid.Step(dt, emitters, car, vel);
        bytesHeld = bytesHeld && (grid.AllocatedBytes() == bytesAfterInit);
        allocHeld = allocHeld && (grid.AllocationCount() == 1u);
        if (frame > 0 && frame % 900 == 0)
        {
            Check(grid.Telemetry().PeakDensity > 0.01f, "Smoke present while drifting (grid is live, not empty)");
        }
    }
    Check(bytesHeld, "Allocated bytes identical after 60 s of driving (no growth, ever)");
    Check(allocHeld, "AllocationCount still 1 after 3,600 frames (shift follows, never reallocates)");
    Check(grid.Telemetry().ShiftCount > 100ull, "Window followed the car by whole-cell shifts");
    std::fprintf(stdout, "         telemetry: shifts=%llu clears=%llu steps=%llu peak=%.3f total=%.1f centre=(%.1f, %.1f, %.1f)\n",
                 static_cast<unsigned long long>(grid.Telemetry().ShiftCount),
                 static_cast<unsigned long long>(grid.Telemetry().ClearWholeCount),
                 static_cast<unsigned long long>(grid.Telemetry().FixedStepCount),
                 grid.Telemetry().PeakDensity, grid.Telemetry().TotalDensity,
                 grid.Telemetry().CentreMeters[0], grid.Telemetry().CentreMeters[1], grid.Telemetry().CentreMeters[2]);

    // Absurd preset: 160^3 cells would be 160^3*8*8 = 256 MiB unclamped. Must clamp into budget.
    BoundedTyreSmokeConfiguration huge;
    huge.GridCells = { 160u, 160u, 160u };
    huge.CellSizeMeters = 0.1f;
    huge.TotalByteBudget = 32ull * 1024ull * 1024ull;
    huge.FieldCount = 8u;
    BoundedTyreSmokeGrid clampedGrid;
    Check(clampedGrid.Initialize(huge, { 0.0f, 0.0f, 0.0f }), "Oversized preset initializes (clamped, not crashed)");
    Check(clampedGrid.Telemetry().GridClampedToBudget, "Oversized preset reported as clamped");
    Check(clampedGrid.AllocatedBytes() <= huge.TotalByteBudget, "Clamped grid fits the smaller budget");
    std::fprintf(stdout, "         clamped cells: %u x %u x %u = %llu bytes (budget %llu)\n",
                 clampedGrid.Telemetry().GridCells[0], clampedGrid.Telemetry().GridCells[1], clampedGrid.Telemetry().GridCells[2],
                 static_cast<unsigned long long>(clampedGrid.AllocatedBytes()),
                 static_cast<unsigned long long>(huge.TotalByteBudget));

    // Impossible budget: even 8^3 must fit, otherwise Initialize refuses instead of over-allocating.
    BoundedTyreSmokeConfiguration impossible;
    impossible.TotalByteBudget = 1024ull;
    BoundedTyreSmokeGrid refused;
    Check(!refused.Initialize(impossible, { 0.0f, 0.0f, 0.0f }), "Impossible budget refused cleanly (no unbounded alloc)");
}

// ---------------------------------------------------------------------------
// [2a] Fluid death: emitters off -> smoke dies, grid clears and sleeps at zero cost.
// ---------------------------------------------------------------------------
void VerifyFluidDeathAndSleep()
{
    std::fprintf(stdout, "\n[Test 2a] Fluid death, trailing-edge kill, idle sleep\n");
    BoundedTyreSmokeConfiguration config;
    config.GridCells = { 64u, 24u, 64u };
    config.CellSizeMeters = 0.25f;
    config.TotalByteBudget = 64ull * 1024ull * 1024ull;
    // Per 30 Hz step: half-life ~2.9 s, so a burnout clears in ~15-20 s (GPU presets use 0.997-0.999
    // plus window-shift/sponge kill; the CPU mirror test uses the faster rate to stay interactive).
    config.Dissipation = 0.992f;
    config.IdleGraceSec = 0.5f;

    BoundedTyreSmokeGrid grid;
    Check(grid.Initialize(config, { 0.0f, 0.0f, 0.0f }), "Initialize for death test");
    Check(grid.Telemetry().Asleep, "Grid starts asleep (0 ms before first smoke)");

    const float dt = 1.0f / 60.0f;
    // Burnout for 3 s at a standstill, then stop emitting and watch it die.
    for (int frame = 0; frame < 180; ++frame)
    {
        const std::array<BoundedTyreSmokeEmitter, 1> emitters {
            BoundedTyreSmokeEmitter { { 0.0f, 0.18f, 0.0f }, { 0.3f, 0.5f, 0.0f }, 0.32f, 3.0f, 0.4f, 0.0f, true }
        };
        grid.Step(dt, emitters, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f });
    }
    Check(!grid.Telemetry().Asleep, "Grid awake while emitting");
    Check(grid.Telemetry().PeakDensity > 0.05f, "Burnout produced dense smoke");
    Check(grid.SampleDensity({ 0.0f, 0.2f, 0.0f }) > 0.01f, "Density sample at tyre contact patch is high");

    const std::array<BoundedTyreSmokeEmitter, 1> off {
        BoundedTyreSmokeEmitter { { 0.0f, 0.18f, 0.0f }, { 0.0f, 0.0f, 0.0f }, 0.32f, 0.0f, 0.0f, 0.0f, false }
    };
    bool died = false;
    for (int frame = 0; frame < 60 * 30 && !died; ++frame) // Up to 30 s to clear.
    {
        grid.Step(dt, off, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f });
        died = grid.Telemetry().Asleep && grid.Telemetry().PeakDensity < config.DeathEpsilon;
    }
    Check(died, "Smoke fully died (peak < epsilon) after emitters stopped");
    Check(grid.Telemetry().TotalDensity < 1.0f, "Total density ~0 after death (nothing left to render)");

    const uint64_t stepsAtSleep = grid.Telemetry().FixedStepCount;
    const uint64_t idleAtSleep = grid.Telemetry().IdleStepCount;
    for (int frame = 0; frame < 600; ++frame)
    {
        grid.Step(dt, off, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f });
    }
    Check(grid.Telemetry().FixedStepCount == stepsAtSleep, "Zero fluid steps while asleep (0.00 ms dispatch)");
    Check(grid.Telemetry().IdleStepCount > idleAtSleep, "Idle steps counted instead of simulated");

    // Wake again: emission must revive the grid (previous bug: dead smoke blocked new smoke).
    const std::array<BoundedTyreSmokeEmitter, 1> on {
        BoundedTyreSmokeEmitter { { 0.0f, 0.18f, 0.0f }, { 0.3f, 0.5f, 0.0f }, 0.32f, 3.0f, 0.4f, 0.0f, true }
    };
    for (int frame = 0; frame < 120; ++frame)
    {
        grid.Step(dt, on, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f });
    }
    Check(!grid.Telemetry().Asleep && grid.Telemetry().PeakDensity > 0.05f, "New smoke accepted after death (grid revives)");
}

// ---------------------------------------------------------------------------
// [2b] World anchoring: smoke stays in world space through window shifts; teleport clears it.
// ---------------------------------------------------------------------------
void VerifyWorldAnchoringAndTeleport()
{
    std::fprintf(stdout, "\n[Test 2b] World anchoring through shifts + teleport clear\n");
    BoundedTyreSmokeConfiguration config;
    config.GridCells = { 48u, 20u, 48u };
    config.CellSizeMeters = 0.25f;
    config.Dissipation = 1.0f; // No decay: isolates shift behaviour from dissipation.
    config.FollowRearBiasMeters = 0.0f;
    config.SpongeBandCells = 0u; // No sponge: isolates pure shift anchoring.
    config.IdleGraceSec = 100.0f; // Never sleep during this test.

    BoundedTyreSmokeGrid grid;
    Check(grid.Initialize(config, { 0.0f, 0.0f, 0.0f }), "Initialize for anchoring test");
    const float dt = 1.0f / 60.0f;
    const std::array<BoundedTyreSmokeEmitter, 1> on {
        BoundedTyreSmokeEmitter { { 0.0f, 0.2f, 0.0f }, { 0.0f, 0.1f, 0.0f }, 0.3f, 4.0f, 0.2f, 0.0f, true }
    };
    for (int frame = 0; frame < 90; ++frame)
    {
        grid.Step(dt, on, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f });
    }
    auto columnMaxAtOrigin = [&]() -> float {
        float best = 0.0f;
        for (float y = 0.1f; y <= 1.6f; y += 0.15f)
        {
            best = std::max(best, grid.SampleDensity({ 0.0f, y, 0.0f }));
        }
        return best;
    };
    const float densityBefore = columnMaxAtOrigin();
    Check(densityBefore > 0.05f, "Blob present at origin before driving away");

    // Drive 3 m in +X (12 cells): the blob must stay at world origin, not follow the window.
    const std::array<BoundedTyreSmokeEmitter, 1> off {
        BoundedTyreSmokeEmitter { { 0.0f, 0.2f, 0.0f }, { 0.0f, 0.0f, 0.0f }, 0.3f, 0.0f, 0.0f, 0.0f, false }
    };
    for (int frame = 0; frame < 120; ++frame)
    {
        const float x = 3.0f * static_cast<float>(frame) / 120.0f;
        grid.Step(dt, off, { x, 0.0f, 0.0f }, { 1.5f, 0.0f, 0.0f });
    }
    const float densityAtOriginAfter = columnMaxAtOrigin();
    Check(densityAtOriginAfter > densityBefore * 0.25f,
          "Smoke stayed world-anchored while window followed the car (no teleporting smoke)");
    Check(grid.Telemetry().ShiftCount > 0ull, "Window shifted during the drive");

    // Teleport 100 m: shift >= window size must clear everything (no ghost smoke at the new location).
    grid.Step(dt, off, { 100.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f });
    Check(grid.Telemetry().TotalDensity < 1.0f, "Teleport cleared the field (no ghost smoke)");
    Check(grid.Telemetry().ClearWholeCount >= 1ull, "Teleport counted as ClearWhole");
}

// ---------------------------------------------------------------------------
// [2c] Particle lifecycle: dead parked + recycled exactly once, never re-simulated, never overwritten.
// ---------------------------------------------------------------------------
void VerifyParticleLifecycle()
{
    std::fprintf(stdout, "\n[Test 2c] Particle lifecycle pool (death, recycling, backpressure)\n");
    ParticleLifecyclePool pool;
    pool.Initialize(64u);
    Check(pool.Capacity() == 64u && pool.FreeCount() == 64u && pool.AliveCount() == 0u, "Fresh pool: all slots free");
    Check(pool.ValidateInvariant(), "Invariant holds on fresh pool");

    uint32_t nextSeed = 1u;
    auto fill = [&](ParticleLifecycleSlot& slot, uint32_t) {
        slot.PositionMeters = { 0.0f, 0.2f, 0.0f };
        slot.VelocityMps = { 0.5f, 1.0f, 0.0f };
        slot.LifetimeSeconds = 0.5f; // Short life so death/recycling cycles quickly.
        slot.Seed = static_cast<float>(nextSeed++);
    };
    auto integrate = [](ParticleLifecycleSlot& slot, float dt) -> bool {
        slot.PositionMeters[0] += slot.VelocityMps[0] * dt;
        slot.PositionMeters[1] += slot.VelocityMps[1] * dt;
        return true; // Death comes from age >= lifetime inside the pool.
    };

    // Spawn 40, step until all dead. Track parked positions to prove dead slots stop simulating.
    Check(pool.Spawn(40u, fill) == 40u, "Spawned 40 particles");
    Check(pool.AliveCount() == 40u && pool.FreeCount() == 24u, "Counts after spawn: 40 alive / 24 free");
    const float dt = 1.0f / 60.0f;
    for (int step = 0; step < 60 && pool.AliveCount() > 0u; ++step)
    {
        pool.Step(dt, integrate);
        Check(pool.ValidateInvariant(), "Invariant holds every step while dying");
    }
    Check(pool.AliveCount() == 0u && pool.FreeCount() == 64u, "All particles died and recycled to the free-list");
    Check(pool.Telemetry().TotalKilled == 40ull, "Exactly 40 kills (one per particle, no double-kill)");
    Check(pool.Telemetry().DoubleKillAttempts == 0ull, "No double-kill attempts from pool-internal deaths");

    // Dead slots must be parked and frozen: record positions, step 30 more times, expect no movement
    // and zero additional simulated steps on dead slots.
    std::array<std::array<float, 3>, 64> parkedPos {};
    std::array<uint64_t, 64> parkedSteps {};
    for (uint32_t i = 0u; i < 64u; ++i)
    {
        parkedPos[i] = pool.SlotAt(i).PositionMeters;
        parkedSteps[i] = pool.SlotAt(i).StepsSimulated;
    }
    for (int step = 0; step < 30; ++step)
    {
        pool.Step(dt, integrate);
    }
    bool deadFrozen = true;
    for (uint32_t i = 0u; i < 64u; ++i)
    {
        const auto& slot = pool.SlotAt(i);
        deadFrozen = deadFrozen && (slot.PositionMeters == parkedPos[i]) && (slot.StepsSimulated == parkedSteps[i]);
        deadFrozen = deadFrozen && (!slot.Alive) && (slot.PositionMeters[1] < -9000.0f);
    }
    Check(deadFrozen, "Dead particles parked below world and never re-simulated (StepsSimulated frozen)");

    // New smoke after death: generations must advance on recycled slots (proves reuse, not leakage).
    const uint32_t genBefore0 = pool.SlotAt(0).Generation;
    Check(pool.Spawn(10u, fill) == 10u, "Respawn after full death accepted (new smoke not blocked by corpses)");
    bool recycled = false;
    for (uint32_t i = 0u; i < 64u && !recycled; ++i)
    {
        recycled = pool.SlotAt(i).Alive && pool.SlotAt(i).Generation > genBefore0;
    }
    Check(recycled, "Recycled slots carry advanced generations (true reuse)");

    // Backpressure: fill the pool completely, then demand more. Live particles must survive untouched.
    (void)pool.Spawn(54u, fill); // 10 alive + 54 = 64 (full)
    Check(pool.AliveCount() == 64u && pool.FreeCount() == 0u, "Pool saturated at capacity");
    std::array<float, 64> seedsBefore {};
    for (uint32_t i = 0u; i < 64u; ++i)
    {
        seedsBefore[i] = pool.SlotAt(i).Seed;
    }
    const uint32_t spawnedWhenFull = pool.Spawn(16u, fill);
    Check(spawnedWhenFull == 0u, "Spawn on a full pool refuses (starves) instead of overwriting live smoke");
    bool liveUntouched = true;
    for (uint32_t i = 0u; i < 64u; ++i)
    {
        liveUntouched = liveUntouched && pool.SlotAt(i).Alive && (pool.SlotAt(i).Seed == seedsBefore[i]);
    }
    Check(liveUntouched, "Every live particle untouched by refused spawn (no silent overwrite)");
    Check(pool.Telemetry().TotalStarved == 16ull, "Starved demand counted (16) for telemetry/backpressure");
    Check(pool.Telemetry().HighWaterAlive == 64u, "High-water alive == capacity (never exceeded)");
    Check(pool.ValidateInvariant(), "Invariant holds at saturation");

    // Long-run stability: 10,000 steps of spawn/step churn; invariant + bounds must hold throughout.
    pool.KillAll();
    bool stable = pool.ValidateInvariant();
    for (int iter = 0; iter < 10000 && stable; ++iter)
    {
        (void)pool.Spawn(3u, fill);
        pool.Step(dt, integrate);
        stable = pool.ValidateInvariant()
            && pool.AliveCount() <= pool.Capacity()
            && pool.AliveCount() + pool.FreeCount() == pool.Capacity();
    }
    Check(stable, "10,000 churn steps: invariant alive+free==capacity held every step");
    Check(pool.Telemetry().DoubleKillAttempts == 0ull, "Still zero double-kills after churn");

    // Ring-window parity helper (GPU mirror contract): only dead slots in the window are listed.
    pool.Initialize(64u); // Fresh pool: deterministic LIFO allocation (slots 0..4 on first spawns).
    (void)pool.Spawn(5u, fill); // Slots 0..4 alive on a fresh LIFO stack.
    std::vector<uint32_t> deadInWindow;
    const uint32_t found = pool.CollectDeadInRingWindow(0u, 8u, deadInWindow);
    bool windowOk = (found == 3u) && deadInWindow.size() == 3u;
    for (const uint32_t idx : deadInWindow)
    {
        windowOk = windowOk && !pool.SlotAt(idx).Alive && idx >= 5u && idx < 8u;
    }
    Check(windowOk, "Ring-window helper lists exactly the dead slots (5,6,7) for GPU spawn parity");
}

// ---------------------------------------------------------------------------
// [3] Depth: no G-Buffer must still mean smoke behind the car, never in front.
// ---------------------------------------------------------------------------
void VerifyDepthClipping()
{
    std::fprintf(stdout, "\n[Test 3] Depth clipping without a G-Buffer (the 'smoke in front' bug)\n");
    const std::array<float, 3> volumeCentre { 0.0f, 2.0f, 0.0f };
    const std::array<float, 3> volumeHalf { 6.0f, 2.0f, 6.0f };
    const float inf = std::numeric_limits<float>::infinity();

    BoundedDepthObb car;
    car.CentreMeters = { 0.0f, 0.6f, 0.0f };
    car.HalfExtentMeters = { 2.15f, 0.48f, 0.78f }; // x=fwd, y=up, z=side
    car.Axes = std::array<std::array<float, 3>, 3> {{ { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } }};

    // Camera 8 m behind the car (-X), looking +X straight through the car into the smoke volume.
    const std::array<float, 3> origin { -8.0f, 0.8f, 0.0f }; // y=0.8 is inside the OBB vertical span [0.12, 1.08]
    const std::array<float, 3> dir { 1.0f, 0.0f, 0.0f };
    const auto noGBuf = BoundedTyreSmokeGrid::ClipRayToScene(origin, dir, volumeCentre, volumeHalf, inf, 0.0f, &car, 0.1f);
    // Car near face is at x = -2.15 => t = 5.85. Smoke must stop there even with NO scene depth.
    Check(std::fabs(noGBuf[1] - 5.85f) < 0.02f, "No-GBuffer ray clips at car body (t=5.85), smoke stays behind car");
    Check(noGBuf[1] > noGBuf[0], "Visible smoke interval exists in front of the car");

    // Camera inside the car OBB's shadow: ray origin beyond the car, smoke entirely behind the body
    // from this viewpoint must yield an empty interval (zero march steps).
    const auto behindCar = BoundedTyreSmokeGrid::ClipRayToScene({ -1.0f, 0.6f, 0.0f }, dir, volumeCentre, volumeHalf, inf, 0.0f, &car, 0.1f);
    // Origin is inside the OBB: exit face at x=+2.15 => tFar=3.15, tNear=0.1 (near clip) -> smoke INSIDE
    // the body box is clipped to the body interior only; crucially tFar must not exceed the OBB exit.
    Check(behindCar[1] <= 3.16f, "Origin inside OBB: march cannot pass the far body face");

    // With G-Buffer depth at t=3 (something occludes mid-volume), G-Buffer wins over everything.
    const auto withGBuf = BoundedTyreSmokeGrid::ClipRayToScene(origin, dir, volumeCentre, volumeHalf, 3.0f, 0.0f, &car, 0.1f);
    Check(std::fabs(withGBuf[1] - 3.0f) < 0.02f, "G-Buffer depth clips tighter than OBB when present");

    // Ground clip: looking down-forward with no G-Buffer and no car, march ends at the floor.
    const float inv = 1.0f / std::sqrt(2.0f);
    const auto groundClip = BoundedTyreSmokeGrid::ClipRayToScene({ 0.0f, 4.0f, 0.0f }, { 0.0f, -inv, inv }, volumeCentre, volumeHalf, inf, 0.0f, nullptr, 0.1f);
    const float expectedGroundT = 4.0f / inv; // Travel until y reaches 0.
    Check(std::fabs(groundClip[1] - expectedGroundT) < 0.05f, "Ground plane clips the march with no G-Buffer");

    // Smoke fully behind the car from a rear chase view: camera behind car, volume only beyond car.
    // (Covered by the first check; here the volume sits entirely past the OBB and depth is inf.)
    const auto chase = BoundedTyreSmokeGrid::ClipRayToScene({ -10.0f, 0.8f, 0.0f }, dir, volumeCentre, volumeHalf, inf, 0.0f, &car, 0.1f);
    Check(std::fabs(chase[1] - 7.85f) < 0.02f, "Chase view: march clips at body rear face (t=7.85), zero smoke in front of the car");

    // Rotated OBB (car yawed 90 degrees: length along Z). Ray along +X must clip at the side face.
    BoundedDepthObb yawed;
    yawed.CentreMeters = { 0.0f, 0.6f, 0.0f };
    yawed.Axes = std::array<std::array<float, 3>, 3> {{ { 0.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f }, { -1.0f, 0.0f, 0.0f } }}; // Local X (length) -> world Z
    yawed.HalfExtentMeters = { 2.15f, 0.48f, 0.78f };
    const auto yawedClip = BoundedTyreSmokeGrid::ClipRayToScene(origin, dir, volumeCentre, volumeHalf, inf, 0.0f, &yawed, 0.1f);
    Check(std::fabs(yawedClip[1] - (8.0f - 0.78f)) < 0.02f, "Yawed car: ray clips at side face (t=7.22), OBB rotation respected");
}

} // namespace

int main()
{
    std::fprintf(stdout, "BoundedParticleFluidValidation — tyre-smoke redo (VRAM bound / death+recycling / depth)\n");
    VerifyBoundedVram();
    VerifyFluidDeathAndSleep();
    VerifyWorldAnchoringAndTeleport();
    VerifyParticleLifecycle();
    VerifyDepthClipping();
    std::fprintf(stdout, "\n==== %d passed, %d failed ====\n", gPassed, gFailures);
    return gFailures == 0 ? 0 : 1;
}
