/*============================================================================================================================================
                                                    PARTICLELIFECYCLEPOOL.H
============================================================================================================================================*/
// Bounded particle lifecycle pool: fixed capacity, explicit free-list, kill-exactly-once semantics.
// Redo of the ParticleSpace spawn/death path (see Documentation/Plans/BoundedTyreSmokeParticleRedoPlan.md):
//   * Spawning ONLY ever allocates a slot that is currently dead (free-list pop). A live particle is never
//     overwritten to make room for new smoke (the old ring cursor overwrote live slots blindly).
//   * Death is a transition, not a state a slot drifts in: when age >= lifetime (or the integrator reports
//     death) the slot is parked (y = -10000 m, alpha = 0, velocity = 0) and pushed onto the free-list
//     exactly once. Dead slots are never integrated again, so they cost nothing and cannot ghost on screen.
//   * Invariant at every observable instant: AliveCount + FreeCount == Capacity, and the free-list contains
//     each dead slot exactly once. ValidateInvariant() checks both (used by the validation exhibit).
// The pool is deliberately free of engine/Vulkan dependencies so the exact lifecycle policy can be unit
// tested standalone and mirrored 1:1 in ParticleUnifiedCompute.slang (ring-window spawn + park-on-death).

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace Frontier::ParticleSpace
{

/// One pooled particle. Layout mirrors the CPU-side fields of ParticleRecord (80 B GPU record) that the
/// lifecycle policy touches; colour/auxiliary payloads stay owned by ParticleUnifiedSimulator.
struct ParticleLifecycleSlot
{
    std::array<float, 3> PositionMeters { 0.0f, -10000.0f, 0.0f }; // Parked below the world while dead
    std::array<float, 3> VelocityMps    { 0.0f, 0.0f, 0.0f };
    float                AgeSeconds     = 0.0f;
    float                LifetimeSeconds = 0.0f; // <= 0.01f means "never spawned / immortal-parked"
    float                Seed           = 0.0f;  // Deterministic per-slot seed (stable across respawns)
    uint32_t             Generation     = 0u;    // Incremented on every spawn; proves a slot was recycled
    uint64_t             StepsSimulated = 0ull;  // Integrator visits while alive (dead slots must not grow)
    bool                 Alive          = false;
};

struct ParticleLifecycleTelemetry
{
    uint32_t Capacity        = 0u;
    uint32_t AliveCount      = 0u;
    uint32_t FreeCount       = 0u;
    uint32_t HighWaterAlive  = 0u; // Peak simultaneous alive count (<= Capacity by construction)
    uint64_t TotalSpawned    = 0ull;
    uint64_t TotalKilled     = 0ull;
    uint64_t TotalStarved    = 0ull; // Spawn requests refused because every slot was alive (backpressure)
    uint64_t DoubleKillAttempts = 0ull; // Kill() on an already-dead slot (must stay 0 in correct callers)
};

/// Fills a freshly acquired (dead) slot. Called with the slot already marked alive-by-allocation intent;
/// the callback sets position/velocity/lifetime/seed. Generation is bumped by the pool before the call.
using ParticleSpawnFill = std::function<void(ParticleLifecycleSlot& slot, uint32_t slotIndex)>;

/// Integrates one alive slot for dt seconds. Return false to kill the slot this step (in addition to the
/// automatic age >= lifetime death). The pool integrates age itself after the callback returns true.
using ParticleIntegrateStep = std::function<bool(ParticleLifecycleSlot& slot, float dt)>;

class ParticleLifecyclePool
{
public:
    ParticleLifecyclePool() = default;

    /// Sizes the fixed pool. All slots start dead/parked and on the free-list. Re-initializing resets
    /// every counter; capacity never changes between Initialize calls (no growth, ever).
    void Initialize(uint32_t capacity);

    [[nodiscard]] bool Initialized() const noexcept { return Capacity_ > 0u; }
    [[nodiscard]] uint32_t Capacity() const noexcept { return Capacity_; }
    [[nodiscard]] uint32_t AliveCount() const noexcept { return AliveCount_; }
    [[nodiscard]] uint32_t FreeCount() const noexcept { return static_cast<uint32_t>(FreeSlots_.size()); }
    [[nodiscard]] const ParticleLifecycleTelemetry& Telemetry() const noexcept { return Telemetry_; }
    [[nodiscard]] const ParticleLifecycleSlot& SlotAt(uint32_t index) const noexcept { return Slots_[index]; }
    [[nodiscard]] ParticleLifecycleSlot& SlotAt(uint32_t index) noexcept { return Slots_[index]; }
    [[nodiscard]] std::span<const ParticleLifecycleSlot> Slots() const noexcept { return Slots_; }

    /// Allocates up to `count` dead slots and fills each via `fill`. Returns how many actually spawned.
    /// If fewer than `count` slots are free, the shortfall is counted as starved (never overwrites live).
    uint32_t Spawn(uint32_t count, const ParticleSpawnFill& fill);

    /// Kills one slot exactly once: parks it and returns it to the free-list. Returns false (and counts a
    /// double-kill attempt) if the slot was already dead. Out-of-range indices are ignored.
    bool Kill(uint32_t index);

    /// Kills every alive slot (scene reset). All slots end parked on the free-list.
    void KillAll();

    /// Steps every alive slot once. Dead slots are skipped entirely (not integrated, not touched).
    /// A slot dies this step if the callback returns false or age reaches its lifetime.
    /// Returns the number of slots killed during this step.
    uint32_t Step(float dt, const ParticleIntegrateStep& integrate);

    /// Full invariant audit: alive + free == capacity, free-list has no duplicates, every free slot is
    /// parked/dead, every alive slot appears exactly once as alive. O(capacity); validation/telemetry only.
    [[nodiscard]] bool ValidateInvariant() const;

    /// Ring-window spawn parity helper for the GPU mirror: returns the dead slots inside the ring window
    /// [ringHead, ringHead + releaseCount) modulo capacity, in ring order. The GPU shader spawns exactly
    /// these slots; the CPU simulator allocates through the free-list. Both agree on the invariant that
    /// only dead slots in the window may spawn, so CPU/GPU records cannot diverge by overwriting live data.
    [[nodiscard]] uint32_t CollectDeadInRingWindow(uint32_t ringHead, uint32_t releaseCount,
                                                     std::vector<uint32_t>& outIndices) const;

private:
    uint32_t                          Capacity_   = 0u;
    uint32_t                          AliveCount_ = 0u;
    std::vector<ParticleLifecycleSlot> Slots_     {};
    std::vector<uint32_t>             FreeSlots_  {}; // Stack of dead slot indices (LIFO, deterministic)
    ParticleLifecycleTelemetry        Telemetry_  {};
};

} // namespace Frontier::ParticleSpace
