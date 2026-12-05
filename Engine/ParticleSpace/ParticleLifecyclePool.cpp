/*============================================================================================================================================
                                                    PARTICLELIFECYCLEPOOL.CPP
============================================================================================================================================*/
// Bounded particle lifecycle pool implementation. See ParticleLifecyclePool.h for the contract.

#include "Engine/ParticleSpace/ParticleLifecyclePool.h"

#include <algorithm>

namespace Frontier::ParticleSpace
{

namespace
{

void ParkSlot(ParticleLifecycleSlot& slot) noexcept
{
    slot.PositionMeters = { 0.0f, -10000.0f, 0.0f };
    slot.VelocityMps    = { 0.0f, 0.0f, 0.0f };
    slot.Alive          = false;
    // AgeSeconds/LifetimeSeconds/Seed/Generation intentionally retained: age >= lifetime is the
    // machine-checkable "dead" predicate shared with the rasterizer (PosAge.w >= VelLife.w).
}

} // namespace

void ParticleLifecyclePool::Initialize(uint32_t capacity)
{
    Capacity_   = std::max(1u, capacity);
    AliveCount_ = 0u;
    Slots_.assign(Capacity_, ParticleLifecycleSlot {});
    FreeSlots_.clear();
    FreeSlots_.reserve(Capacity_);
    // Push in reverse so LIFO pops hand out slot 0, 1, 2, ... on a fresh pool (deterministic seeding).
    for (uint32_t i = Capacity_; i-- > 0u;)
    {
        ParkSlot(Slots_[i]);
        Slots_[i].AgeSeconds      = 0.0f;
        Slots_[i].LifetimeSeconds = 0.0f;
        Slots_[i].Generation      = 0u;
        Slots_[i].StepsSimulated  = 0ull;
        FreeSlots_.push_back(i);
    }
    Telemetry_ = {};
    Telemetry_.Capacity = Capacity_;
    Telemetry_.FreeCount = Capacity_;
}

uint32_t ParticleLifecyclePool::Spawn(uint32_t count, const ParticleSpawnFill& fill)
{
    uint32_t spawned = 0u;
    for (uint32_t n = 0u; n < count; ++n)
    {
        if (FreeSlots_.empty())
        {
            // Backpressure: refuse rather than overwrite a live particle. The caller keeps its spawn
            // accumulator honest by only consuming `spawned` worth of demand (see simulator redo).
            Telemetry_.TotalStarved += static_cast<uint64_t>(count - n);
            break;
        }
        const uint32_t index = FreeSlots_.back();
        FreeSlots_.pop_back();
        ParticleLifecycleSlot& slot = Slots_[index];
        slot.Generation += 1u;
        slot.AgeSeconds = 0.0f;
        slot.StepsSimulated = 0ull;
        slot.Alive = true;
        if (fill)
        {
            fill(slot, index);
        }
        // A fill that leaves lifetime <= 0.01 produced a stillborn slot: kill it back immediately so the
        // invariant (alive slots have a finite, positive lifetime unless deliberately immortal) holds.
        // Immortal-by-design callers set LifetimeSeconds = 1e9 explicitly.
        if (slot.LifetimeSeconds <= 0.01f)
        {
            ParkSlot(slot);
            slot.AgeSeconds = std::max(slot.LifetimeSeconds, 0.0f);
            FreeSlots_.push_back(index);
            Telemetry_.TotalKilled += 1ull;
            continue;
        }
        ++AliveCount_;
        ++spawned;
        ++Telemetry_.TotalSpawned;
        Telemetry_.HighWaterAlive = std::max(Telemetry_.HighWaterAlive, AliveCount_);
    }
    Telemetry_.AliveCount = AliveCount_;
    Telemetry_.FreeCount  = static_cast<uint32_t>(FreeSlots_.size());
    return spawned;
}

bool ParticleLifecyclePool::Kill(uint32_t index)
{
    if (index >= Capacity_)
    {
        return false;
    }
    ParticleLifecycleSlot& slot = Slots_[index];
    if (!slot.Alive)
    {
        Telemetry_.DoubleKillAttempts += 1ull;
        return false;
    }
    // Preserve the death predicate age >= lifetime before parking the kinematics.
    slot.AgeSeconds = std::max(slot.AgeSeconds, slot.LifetimeSeconds);
    ParkSlot(slot);
    --AliveCount_;
    FreeSlots_.push_back(index);
    Telemetry_.TotalKilled += 1ull;
    Telemetry_.AliveCount = AliveCount_;
    Telemetry_.FreeCount  = static_cast<uint32_t>(FreeSlots_.size());
    return true;
}

void ParticleLifecyclePool::KillAll()
{
    for (uint32_t i = 0u; i < Capacity_; ++i)
    {
        if (Slots_[i].Alive)
        {
            (void)Kill(i);
        }
    }
}

uint32_t ParticleLifecyclePool::Step(float dt, const ParticleIntegrateStep& integrate)
{
    if (dt <= 0.0f || Capacity_ == 0u)
    {
        return 0u;
    }
    uint32_t killed = 0u;
    // Collect first: Kill() mutates the free-list, never Slots_ ordering, so in-place iteration is safe,
    // but gathering keeps the loop obviously single-visit-per-slot.
    for (uint32_t i = 0u; i < Capacity_; ++i)
    {
        ParticleLifecycleSlot& slot = Slots_[i];
        if (!slot.Alive)
        {
            continue; // Dead slots are not simulated. Ever. (Previous bug: dead smoke kept integrating.)
        }
        slot.StepsSimulated += 1ull;
        bool stillAlive = integrate ? integrate(slot, dt) : true;
        slot.AgeSeconds += dt;
        if (stillAlive && slot.LifetimeSeconds > 0.01f && slot.AgeSeconds >= slot.LifetimeSeconds)
        {
            stillAlive = false;
        }
        if (!stillAlive)
        {
            if (Kill(i))
            {
                ++killed;
            }
        }
    }
    Telemetry_.AliveCount = AliveCount_;
    Telemetry_.FreeCount  = static_cast<uint32_t>(FreeSlots_.size());
    return killed;
}

bool ParticleLifecyclePool::ValidateInvariant() const
{
    if (Capacity_ == 0u || Slots_.size() != Capacity_)
    {
        return false;
    }
    if (static_cast<uint64_t>(AliveCount_) + static_cast<uint64_t>(FreeSlots_.size())
        != static_cast<uint64_t>(Capacity_))
    {
        return false;
    }
    // No duplicate free slots, and every free slot is parked/dead.
    std::vector<uint8_t> seen(Capacity_, 0u);
    for (const uint32_t index : FreeSlots_)
    {
        if (index >= Capacity_ || seen[index] != 0u || Slots_[index].Alive)
        {
            return false;
        }
        seen[index] = 1u;
    }
    uint32_t aliveSeen = 0u;
    for (uint32_t i = 0u; i < Capacity_; ++i)
    {
        if (Slots_[i].Alive)
        {
            ++aliveSeen;
            if (seen[i] != 0u)
            {
                return false;
            }
        }
        else if (Slots_[i].PositionMeters[1] > -9000.0f && Slots_[i].LifetimeSeconds > 0.01f
                 && Slots_[i].AgeSeconds >= Slots_[i].LifetimeSeconds && Slots_[i].Generation > 0u)
        {
            // A once-live dead slot must be parked below the world (never re-simulated, never drawn).
            // Generation-0 slots are pristine and exempt.
            return false;
        }
    }
    return aliveSeen == AliveCount_;
}

uint32_t ParticleLifecyclePool::CollectDeadInRingWindow(uint32_t ringHead, uint32_t releaseCount,
                                                          std::vector<uint32_t>& outIndices) const
{
    outIndices.clear();
    if (Capacity_ == 0u || releaseCount == 0u)
    {
        return 0u;
    }
    const uint32_t window = std::min(releaseCount, Capacity_);
    const uint32_t head   = ringHead % Capacity_;
    for (uint32_t n = 0u; n < window; ++n)
    {
        const uint32_t index = (head + n) % Capacity_;
        if (!Slots_[index].Alive)
        {
            outIndices.push_back(index);
        }
    }
    return static_cast<uint32_t>(outIndices.size());
}

} // namespace Frontier::ParticleSpace
