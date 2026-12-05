/*============================================================================================================================================
                                                  BOUNDEDTYRESMOKEGRID.CPP
============================================================================================================================================*/
// Bounded rolling dense tyre-smoke grid implementation. See BoundedTyreSmokeGrid.h for the contract and
// the three failure modes this design eliminates. CPU reference/policy mirror of the GPU dense path in
// FluidGpuSolver.cpp + FluidVolumeMarchCompute.slang.

#include "Engine/SimulationSpace/Fluid/BoundedTyreSmokeGrid.h"

#include <algorithm>
#include <cmath>

namespace Frontier::SimulationSpace::Fluid
{

namespace
{

constexpr uint64_t kBytesPerCellField = 8ull; // RGBA16F on GPU; CPU mirror stores float4 but budgets GPU bytes

[[nodiscard]] uint32_t ClampAxis(uint32_t value) noexcept
{
    return std::clamp(value, 8u, 160u);
}

/// Centre-based trilinear sample: cell i's centre sits at coordinate i + 0.5 (identical convention to
/// SampleVolumeDense in FluidVolumeAccess.slang, where uvw is clamped to [0.5, N-0.5]/N). Mixing this
/// with index-space coordinates shifts every sample by half a cell: repeated advection then diffuses
/// mass every step and leaks it through the floor/walls (caught by BoundedParticleFluidValidation 2b).
[[nodiscard]] float TrilinearAt(const std::vector<std::array<float, 4>>& field,
                                const std::array<uint32_t, 3>& cells,
                                float x, float y, float z, uint32_t channel) noexcept
{
    const float cx = std::clamp(x, 0.5f, static_cast<float>(cells[0]) - 0.5f);
    const float cy = std::clamp(y, 0.5f, static_cast<float>(cells[1]) - 0.5f);
    const float cz = std::clamp(z, 0.5f, static_cast<float>(cells[2]) - 0.5f);
    const int32_t x0 = static_cast<int32_t>(std::floor(cx - 0.5f));
    const int32_t y0 = static_cast<int32_t>(std::floor(cy - 0.5f));
    const int32_t z0 = static_cast<int32_t>(std::floor(cz - 0.5f));
    const int32_t x1 = std::min(x0 + 1, static_cast<int32_t>(cells[0]) - 1);
    const int32_t y1 = std::min(y0 + 1, static_cast<int32_t>(cells[1]) - 1);
    const int32_t z1 = std::min(z0 + 1, static_cast<int32_t>(cells[2]) - 1);
    const float fx = (cx - 0.5f) - static_cast<float>(x0);
    const float fy = (cy - 0.5f) - static_cast<float>(y0);
    const float fz = (cz - 0.5f) - static_cast<float>(z0);
    auto at = [&](int32_t ix, int32_t iy, int32_t iz) noexcept -> float {
        const size_t idx = (static_cast<size_t>(iz) * cells[1] + static_cast<size_t>(iy)) * cells[0]
                         + static_cast<size_t>(ix);
        return field[idx][channel];
    };
    const float x00 = std::lerp(at(x0, y0, z0), at(x1, y0, z0), fx);
    const float x10 = std::lerp(at(x0, y1, z0), at(x1, y1, z0), fx);
    const float x01 = std::lerp(at(x0, y0, z1), at(x1, y0, z1), fx);
    const float x11 = std::lerp(at(x0, y1, z1), at(x1, y1, z1), fx);
    return std::lerp(std::lerp(x00, x10, fy), std::lerp(x01, x11, fy), fz);
}

/// Ray vs AABB slab test. Returns {tEnter, tExit}; tEnter < 0 when the origin is inside the box.
[[nodiscard]] std::array<float, 2> IntersectAabb(const std::array<float, 3>& origin,
                                                 const std::array<float, 3>& dir,
                                                 const std::array<float, 3>& boxMin,
                                                 const std::array<float, 3>& boxMax) noexcept
{
    float tNear = -1.0e30f;
    float tFar  =  1.0e30f;
    for (size_t a = 0u; a < 3u; ++a)
    {
        const float d = dir[a];
        if (std::fabs(d) < 1.0e-8f)
        {
            if (origin[a] < boxMin[a] || origin[a] > boxMax[a])
            {
                return { 1.0e30f, -1.0e30f };
            }
            continue;
        }
        float t0 = (boxMin[a] - origin[a]) / d;
        float t1 = (boxMax[a] - origin[a]) / d;
        if (t0 > t1) std::swap(t0, t1);
        tNear = std::max(tNear, t0);
        tFar  = std::min(tFar, t1);
    }
    return { tNear, tFar };
}

} // namespace

bool BoundedTyreSmokeGrid::Initialize(const BoundedTyreSmokeConfiguration& config,
                                      const std::array<float, 3>& initialCarPosYUp)
{
    Config_ = config;
    Cells_  = { ClampAxis(config.GridCells[0]), ClampAxis(config.GridCells[1]), ClampAxis(config.GridCells[2]) };
    CellSize_ = std::max(0.01f, config.CellSizeMeters);

    const uint64_t fieldCount = std::max(1u, config.FieldCount);
    const uint64_t budgetCells = (config.TotalByteBudget > 0ull)
        ? (config.TotalByteBudget / (kBytesPerCellField * fieldCount)) : 0ull;
    uint64_t cells = static_cast<uint64_t>(Cells_[0]) * Cells_[1] * Cells_[2];
    bool clamped = false;
    if (budgetCells < 512ull) // 8^3 minimum grid cannot fit: refuse rather than allocate unboundedly.
    {
        Ready_ = false;
        return false;
    }
    if (cells > budgetCells)
    {
        // Shrink uniformly (preserve aspect) until the byte budget fits. Cell size is unchanged, so the
        // window simply gets smaller — never larger than budgeted, on any machine, for any preset.
        const double scale = std::cbrt(static_cast<double>(budgetCells) / static_cast<double>(cells));
        Cells_[0] = std::max(8u, static_cast<uint32_t>(std::floor(static_cast<double>(Cells_[0]) * scale)));
        Cells_[1] = std::max(8u, static_cast<uint32_t>(std::floor(static_cast<double>(Cells_[1]) * scale)));
        Cells_[2] = std::max(8u, static_cast<uint32_t>(std::floor(static_cast<double>(Cells_[2]) * scale)));
        cells = static_cast<uint64_t>(Cells_[0]) * Cells_[1] * Cells_[2];
        clamped = true;
    }

    // The one and only allocation. AllocationCount is the machine-checkable proof of bounded VRAM:
    // it is set to 1 here and never touched again for the lifetime of the grid.
    Velocity_.assign(static_cast<size_t>(cells), std::array<float, 4> { 0.0f, 0.0f, 0.0f, 0.0f });
    State_.assign(static_cast<size_t>(cells), std::array<float, 4> { 0.0f, 0.0f, 0.0f, 0.0f });
    Scratch_.assign(static_cast<size_t>(cells), std::array<float, 4> { 0.0f, 0.0f, 0.0f, 0.0f });
    NextState_.assign(static_cast<size_t>(cells), std::array<float, 4> { 0.0f, 0.0f, 0.0f, 0.0f });

    Centre_ = FollowCentre(initialCarPosYUp, { 0.0f, 0.0f, 0.0f });
    OriginCells_ = {
        static_cast<int32_t>(std::floor((Centre_[0] - static_cast<float>(Cells_[0]) * CellSize_ * 0.5f) / CellSize_)),
        0,
        static_cast<int32_t>(std::floor((Centre_[2] - static_cast<float>(Cells_[2]) * CellSize_ * 0.5f) / CellSize_))
    };
    // Re-derive centre from the snapped origin so world<->cell mapping is exact (whole-cell lattice).
    Centre_ = {
        (static_cast<float>(OriginCells_[0]) + static_cast<float>(Cells_[0]) * 0.5f) * CellSize_,
        static_cast<float>(Cells_[1]) * CellSize_ * 0.5f,
        (static_cast<float>(OriginCells_[2]) + static_cast<float>(Cells_[2]) * 0.5f) * CellSize_
    };

    Telemetry_ = {};
    Telemetry_.GridCells = Cells_;
    Telemetry_.CellCount = cells;
    Telemetry_.AllocatedBytes = cells * kBytesPerCellField * fieldCount;
    Telemetry_.AllocationCount = 1ull;
    Telemetry_.GridClampedToBudget = clamped;
    Telemetry_.Asleep = true;
    Telemetry_.CentreMeters = Centre_;
    StepAccumulator_ = 0.0f;
    IdleTimer_ = 0.0f;
    AnyEmission_ = false;
    Ready_ = true;
    return true;
}

std::array<float, 3> BoundedTyreSmokeGrid::FollowCentre(const std::array<float, 3>& carPosYUp,
                                                        const std::array<float, 3>& carVelYUp) const noexcept
{
    const float speed = std::sqrt(carVelYUp[0] * carVelYUp[0] + carVelYUp[2] * carVelYUp[2]);
    float backX = 0.0f, backZ = 0.0f;
    if (speed > 0.05f)
    {
        backX = -(carVelYUp[0] / speed) * Config_.FollowRearBiasMeters;
        backZ = -(carVelYUp[2] / speed) * Config_.FollowRearBiasMeters;
    }
    const float halfHeight = static_cast<float>(Cells_[1]) * CellSize_ * 0.5f;
    return { carPosYUp[0] + backX, halfHeight, carPosYUp[2] + backZ };
}

void BoundedTyreSmokeGrid::Step(float deltaTimeSeconds,
                                std::span<const BoundedTyreSmokeEmitter> emitters,
                                const std::array<float, 3>& carPosYUp,
                                const std::array<float, 3>& carVelYUp)
{
    if (!Ready_ || deltaTimeSeconds <= 0.0f)
    {
        return;
    }
    bool emitting = false;
    for (const auto& e : emitters)
    {
        if (e.Enabled && (e.DensityRate > 1.0e-4f || e.Temperature > 0.01f || e.Fuel > 1.0e-4f))
        {
            emitting = true;
            break;
        }
    }
    AnyEmission_ = emitting;
    if (emitting)
    {
        IdleTimer_ = Config_.IdleGraceSec;
        Telemetry_.Asleep = false;
    }
    else if (IdleTimer_ > 0.0f)
    {
        IdleTimer_ = std::max(0.0f, IdleTimer_ - deltaTimeSeconds);
    }

    // Sleep gate: no emission, grace elapsed, and the field itself confirms death (peak < epsilon).
    // Until the density check passes we keep stepping so the sponge/dissipation can finish the job —
    // sleeping on a timer alone would either pop visible smoke or waste GPU time forever.
    if (!emitting && IdleTimer_ <= 0.0f && Telemetry_.Asleep)
    {
        Telemetry_.IdleStepCount += 1ull;
        return;
    }

    // Follow FIRST (every call, even when no fixed substep runs this frame): the window must track the
    // car at render rate, and injection below must use the new origin. Shifting is an exact whole-cell
    // copy, so smoke laid down in earlier steps stays world-anchored through it. (Previous attempt
    // shifted only on substep frames: a teleport on a substep-free frame was silently dropped.)
    const auto target = FollowCentre(carPosYUp, carVelYUp);
    const std::array<int32_t, 3> shift {
        static_cast<int32_t>(std::trunc((target[0] - Centre_[0]) / CellSize_)),
        0,
        static_cast<int32_t>(std::trunc((target[2] - Centre_[2]) / CellSize_))
    };
    if (shift[0] != 0 || shift[2] != 0)
    {
        ShiftWindow(shift);
    }

    const float fixedPeriod = 1.0f / std::max(1.0f, Config_.FixedStepHz);
    StepAccumulator_ = std::min(StepAccumulator_ + deltaTimeSeconds, fixedPeriod * 3.0f);
    int substeps = 0;
    while (StepAccumulator_ >= fixedPeriod && substeps < 3)
    {
        StepAccumulator_ -= fixedPeriod;
        FixedStep(fixedPeriod, emitters);
        ++substeps;
    }
    if (substeps == 0)
    {
        return; // Render frame faster than fluid cadence: zero fluid cost this frame (window already followed).
    }

    RecomputeTelemetryDensity();
    if (!emitting && IdleTimer_ <= 0.0f && Telemetry_.PeakDensity < Config_.DeathEpsilon)
    {
        // Death confirmed by the field itself: kill everything and sleep. Next wake is the next emission.
        ClearAll();
    }
}

void BoundedTyreSmokeGrid::FixedStep(float dt, std::span<const BoundedTyreSmokeEmitter> emitters)
{
    Telemetry_.FixedStepCount += 1ull;
    const uint32_t nx = Cells_[0], ny = Cells_[1], nz = Cells_[2];
    auto index = [&](uint32_t x, uint32_t y, uint32_t z) noexcept -> size_t {
        return (static_cast<size_t>(z) * ny + y) * nx + x;
    };

    // 1. Semi-Lagrangian RK2 advection (velocity + state), mirroring FluidAdvectCompute.slang.
    for (uint32_t z = 0u; z < nz; ++z)
    for (uint32_t y = 0u; y < ny; ++y)
    for (uint32_t x = 0u; x < nx; ++x)
    {
        const size_t i = index(x, y, z);
        const float cx = static_cast<float>(x) + 0.5f;
        const float cy = static_cast<float>(y) + 0.5f;
        const float cz = static_cast<float>(z) + 0.5f;
        const auto vel = Velocity_[i];
        const float mx = cx - 0.5f * dt * vel[0] / CellSize_;
        const float my = cy - 0.5f * dt * vel[1] / CellSize_;
        const float mz = cz - 0.5f * dt * vel[2] / CellSize_;
        const float midVx = TrilinearAt(Velocity_, Cells_, mx, my, mz, 0u);
        const float midVy = TrilinearAt(Velocity_, Cells_, mx, my, mz, 1u);
        const float midVz = TrilinearAt(Velocity_, Cells_, mx, my, mz, 2u);
        const float ox = cx - dt * midVx / CellSize_;
        const float oy = cy - dt * midVy / CellSize_;
        const float oz = cz - dt * midVz / CellSize_;
        const bool inside = ox >= 0.0f && oy >= 0.0f && oz >= 0.0f
            && ox <= static_cast<float>(nx) && oy <= static_cast<float>(ny)
            && oz <= static_cast<float>(nz);
        if (!inside)
        {
            Scratch_[i] = { 0.0f, 0.0f, 0.0f, 0.0f };
            NextState_[i] = State_[i]; // Departure left the window: keep the cell (floor/walls are solid here).
            continue;
        }
        Scratch_[i] = {
            TrilinearAt(Velocity_, Cells_, ox, oy, oz, 0u) * Config_.VelocityDissipation,
            TrilinearAt(Velocity_, Cells_, ox, oy, oz, 1u) * Config_.VelocityDissipation,
            TrilinearAt(Velocity_, Cells_, ox, oy, oz, 2u) * Config_.VelocityDissipation,
            0.0f
        };
        NextState_[i] = {
            TrilinearAt(State_, Cells_, ox, oy, oz, 0u) * Config_.Dissipation,
            TrilinearAt(State_, Cells_, ox, oy, oz, 1u) * Config_.Dissipation,
            TrilinearAt(State_, Cells_, ox, oy, oz, 2u) * Config_.Dissipation,
            0.0f
        };
    }
    Velocity_.swap(Scratch_);
    State_.swap(NextState_);

    // 2. Buoyancy + cooling + floor (window bottom is the world floor y=0; OpenAll sides/top).
    const float cool = std::exp(-std::max(0.0f, Config_.CoolingPerSec) * dt);
    for (uint32_t z = 0u; z < nz; ++z)
    for (uint32_t y = 0u; y < ny; ++y)
    for (uint32_t x = 0u; x < nx; ++x)
    {
        const size_t i = index(x, y, z);
        auto& st = State_[i];
        st[1] *= cool;
        // Fuel burns into heat + soot (simplified thermodynamics mirror; GPU path owns the full model).
        const float burn = std::min(st[2], std::max(0.0f, st[1] - 0.55f) * dt * 2.0f);
        if (burn > 0.0f)
        {
            st[2] -= burn;
            st[1] += burn * 1.5f;
            st[0] += burn * 0.8f;
        }
        auto& vel = Velocity_[i];
        vel[1] += Config_.Buoyancy * std::max(0.0f, st[1]) * dt;
        if (y == 0u && vel[1] < 0.0f)
        {
            vel[1] = 0.0f; // Floor: no penetration (InfiniteFloor boundary).
        }
    }

    // 3. Injection (contact patches). Only cells inside the current window can receive smoke; emitters
    //    outside the window are dropped this step and picked up once the window follows them in —
    //    the window is centred on the car, so its own tyres are always inside.
    for (const auto& e : emitters)
    {
        if (!e.Enabled || (e.DensityRate <= 1.0e-4f && e.Temperature <= 0.01f && e.Fuel <= 1.0e-4f))
        {
            continue;
        }
        const float rCells = std::max(0.75f, e.RadiusMeters / CellSize_);
        const float wx = e.PositionMeters[0] / CellSize_ - static_cast<float>(OriginCells_[0]);
        const float wy = e.PositionMeters[1] / CellSize_;
        const float wz = e.PositionMeters[2] / CellSize_ - static_cast<float>(OriginCells_[2]);
        const int32_t x0 = std::max(0, static_cast<int32_t>(std::floor(wx - rCells)));
        const int32_t x1 = std::min(static_cast<int32_t>(nx) - 1, static_cast<int32_t>(std::ceil(wx + rCells)));
        const int32_t y0 = std::max(0, static_cast<int32_t>(std::floor(wy - rCells)));
        const int32_t y1 = std::min(static_cast<int32_t>(ny) - 1, static_cast<int32_t>(std::ceil(wy + rCells)));
        const int32_t z0 = std::max(0, static_cast<int32_t>(std::floor(wz - rCells)));
        const int32_t z1 = std::min(static_cast<int32_t>(nz) - 1, static_cast<int32_t>(std::ceil(wz + rCells)));
        for (int32_t z = z0; z <= z1; ++z)
        for (int32_t y = y0; y <= y1; ++y)
        for (int32_t x = x0; x <= x1; ++x)
        {
            const float dx = static_cast<float>(x) + 0.5f - wx;
            const float dy = static_cast<float>(y) + 0.5f - wy;
            const float dz = static_cast<float>(z) + 0.5f - wz;
            const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            const float mask = std::clamp(1.0f - dist / rCells, 0.0f, 1.0f);
            if (mask <= 0.0f)
            {
                continue;
            }
            const size_t i = index(static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(z));
            State_[i][0] = std::min(4.0f, State_[i][0] + e.DensityRate * mask * dt);
            State_[i][1] = std::min(3.0f, State_[i][1] + e.Temperature * mask * dt);
            State_[i][2] = std::min(2.0f, State_[i][2] + e.Fuel * mask * dt);
            Velocity_[i][0] = std::lerp(Velocity_[i][0], e.VelocityMps[0], mask * 0.5f);
            Velocity_[i][1] = std::lerp(Velocity_[i][1], e.VelocityMps[1], mask * 0.5f);
            Velocity_[i][2] = std::lerp(Velocity_[i][2], e.VelocityMps[2], mask * 0.5f);
        }
    }

    // 4. Sponge kill-band: ramp density/temperature/fuel to zero across the band so trailing smoke
    //    fades out BEFORE the window edge instead of being clipped by the next shift.
    ApplySpongeBands();
}

void BoundedTyreSmokeGrid::ShiftWindow(const std::array<int32_t, 3>& shiftCells)
{
    const int32_t nx = static_cast<int32_t>(Cells_[0]);
    const int32_t ny = static_cast<int32_t>(Cells_[1]);
    const int32_t nz = static_cast<int32_t>(Cells_[2]);
    if (std::abs(shiftCells[0]) >= nx || std::abs(shiftCells[2]) >= nz)
    {
        // Teleport / fast travel: nothing overlaps the old window. Kill everything (the GPU shift
        // shader does the same via out-of-range source fetches returning zero).
        ClearAll();
        OriginCells_[0] += shiftCells[0];
        OriginCells_[2] += shiftCells[2];
        Centre_[0] += static_cast<float>(shiftCells[0]) * CellSize_;
        Centre_[2] += static_cast<float>(shiftCells[2]) * CellSize_;
        return;
    }
    auto shiftField = [&](std::vector<std::array<float, 4>>& field) {
        std::vector<std::array<float, 4>> next(field.size(), std::array<float, 4> { 0.0f, 0.0f, 0.0f, 0.0f });
        for (int32_t z = 0; z < nz; ++z)
        for (int32_t y = 0; y < ny; ++y)
        for (int32_t x = 0; x < nx; ++x)
        {
            const int32_t sx = x + shiftCells[0];
            const int32_t sz = z + shiftCells[2];
            if (sx < 0 || sx >= nx || sz < 0 || sz >= nz)
            {
                continue; // Vacated band stays zero; smoke beyond the trailing edge is dropped (killed).
            }
            const size_t dst = (static_cast<size_t>(z) * ny + y) * nx + x;
            const size_t src = (static_cast<size_t>(sz) * ny + y) * nx + sx;
            next[dst] = field[src];
        }
        field.swap(next);
    };
    shiftField(Velocity_);
    shiftField(State_);
    shiftField(Scratch_);
    shiftField(NextState_);
    OriginCells_[0] += shiftCells[0];
    OriginCells_[2] += shiftCells[2];
    Centre_[0] += static_cast<float>(shiftCells[0]) * CellSize_;
    Centre_[2] += static_cast<float>(shiftCells[2]) * CellSize_;
    Telemetry_.ShiftCount += 1ull;
    Telemetry_.CentreMeters = Centre_;
}

void BoundedTyreSmokeGrid::ApplySpongeBands()
{
    const uint32_t band = std::min(Config_.SpongeBandCells, std::min({ Cells_[0], Cells_[1], Cells_[2] }) / 4u);
    if (band == 0u)
    {
        return;
    }
    const uint32_t nx = Cells_[0], ny = Cells_[1], nz = Cells_[2];
    auto spongeFactor = [&](uint32_t distanceFromEdge) noexcept -> float {
        // Linear ramp 0 at the very edge -> 1 at the inner band boundary. Applied per fixed step as a
        // multiplier on (density, temperature, fuel); velocity is left to dissipation/advection.
        const float f = static_cast<float>(distanceFromEdge) / static_cast<float>(band);
        return std::clamp(f, 0.0f, 1.0f);
    };
    for (uint32_t z = 0u; z < nz; ++z)
    for (uint32_t y = 0u; y < ny; ++y)
    for (uint32_t x = 0u; x < nx; ++x)
    {
        float factor = 1.0f;
        factor = std::min(factor, spongeFactor(x));            // -X face
        factor = std::min(factor, spongeFactor(nx - 1u - x));  // +X face
        factor = std::min(factor, spongeFactor(z));            // -Z face
        factor = std::min(factor, spongeFactor(nz - 1u - z));  // +Z face
        factor = std::min(factor, spongeFactor(ny - 1u - y));  // Top face (floor face y=0 is solid, no sponge)
        if (factor >= 1.0f)
        {
            continue;
        }
        const size_t i = (static_cast<size_t>(z) * ny + y) * nx + x;
        State_[i][0] *= factor;
        State_[i][1] *= factor;
        State_[i][2] *= factor;
    }
}

void BoundedTyreSmokeGrid::ClearAll()
{
    std::fill(Velocity_.begin(), Velocity_.end(), std::array<float, 4> { 0.0f, 0.0f, 0.0f, 0.0f });
    std::fill(State_.begin(), State_.end(), std::array<float, 4> { 0.0f, 0.0f, 0.0f, 0.0f });
    std::fill(Scratch_.begin(), Scratch_.end(), std::array<float, 4> { 0.0f, 0.0f, 0.0f, 0.0f });
    std::fill(NextState_.begin(), NextState_.end(), std::array<float, 4> { 0.0f, 0.0f, 0.0f, 0.0f });
    Telemetry_.ClearWholeCount += 1ull;
    Telemetry_.PeakDensity = 0.0f;
    Telemetry_.TotalDensity = 0.0f;
    Telemetry_.Asleep = true;
    IdleTimer_ = 0.0f;
    AnyEmission_ = false;
}

void BoundedTyreSmokeGrid::RecomputeTelemetryDensity() noexcept
{
    float peak = 0.0f;
    double total = 0.0;
    for (const auto& cell : State_)
    {
        peak = std::max(peak, cell[0]);
        total += static_cast<double>(cell[0]);
    }
    Telemetry_.PeakDensity = peak;
    Telemetry_.TotalDensity = static_cast<float>(total);
}

float BoundedTyreSmokeGrid::SampleField(const std::vector<std::array<float, 4>>& field,
                                        const std::array<float, 3>& cellCoord) const noexcept
{
    if (field.empty())
    {
        return 0.0f;
    }
    const float x = cellCoord[0], y = cellCoord[1], z = cellCoord[2];
    if (x < 0.0f || y < 0.0f || z < 0.0f
        || x > static_cast<float>(Cells_[0]) || y > static_cast<float>(Cells_[1])
        || z > static_cast<float>(Cells_[2]))
    {
        return 0.0f;
    }
    return TrilinearAt(field, Cells_, x, y, z, 0u);
}

float BoundedTyreSmokeGrid::SampleDensity(const std::array<float, 3>& worldPosYUp) const noexcept
{
    return SampleField(State_, {
        worldPosYUp[0] / CellSize_ - static_cast<float>(OriginCells_[0]),
        worldPosYUp[1] / CellSize_,
        worldPosYUp[2] / CellSize_ - static_cast<float>(OriginCells_[2])
    });
}

float BoundedTyreSmokeGrid::SampleTemperature(const std::array<float, 3>& worldPosYUp) const noexcept
{
    if (State_.empty())
    {
        return 0.0f;
    }
    const std::array<float, 3> coord {
        worldPosYUp[0] / CellSize_ - static_cast<float>(OriginCells_[0]),
        worldPosYUp[1] / CellSize_,
        worldPosYUp[2] / CellSize_ - static_cast<float>(OriginCells_[2])
    };
    if (coord[0] < 0.0f || coord[1] < 0.0f || coord[2] < 0.0f
        || coord[0] > static_cast<float>(Cells_[0]) || coord[1] > static_cast<float>(Cells_[1])
        || coord[2] > static_cast<float>(Cells_[2]))
    {
        return 0.0f;
    }
    return TrilinearAt(State_, Cells_, coord[0], coord[1], coord[2], 1u);
}

bool BoundedTyreSmokeGrid::IsSolidCell(int32_t, int32_t, int32_t) const noexcept
{
    return false; // CPU reference core has no colliders; GPU path masks via FluidVolumeAccess colliders.
}

std::array<float, 2> BoundedTyreSmokeGrid::ClipRayToScene(
    const std::array<float, 3>& rayOrigin, const std::array<float, 3>& rayDirNormalized,
    const std::array<float, 3>& volumeCentreYUp, const std::array<float, 3>& volumeHalfExtentMeters,
    float sceneDepth, float groundY, const BoundedDepthObb* vehicleObb,
    float nearClip) noexcept
{
    const std::array<float, 3> boxMin {
        volumeCentreYUp[0] - volumeHalfExtentMeters[0],
        volumeCentreYUp[1] - volumeHalfExtentMeters[1],
        volumeCentreYUp[2] - volumeHalfExtentMeters[2]
    };
    const std::array<float, 3> boxMax {
        volumeCentreYUp[0] + volumeHalfExtentMeters[0],
        volumeCentreYUp[1] + volumeHalfExtentMeters[1],
        volumeCentreYUp[2] + volumeHalfExtentMeters[2]
    };
    const auto span = IntersectAabb(rayOrigin, rayDirNormalized, boxMin, boxMax);
    float tNear = std::max(span[0], nearClip);
    float tFar  = span[1];

    // Scene depth from the G-Buffer when available (2x2 min-depth in the GPU march; single tap here).
    tFar = std::min(tFar, sceneDepth);

    // Analytic ground plane — always applied, even with no G-Buffer.
    if (rayDirNormalized[1] < -1.0e-6f)
    {
        const float tGround = (groundY - rayOrigin[1]) / rayDirNormalized[1];
        if (tGround > 0.0f)
        {
            tFar = std::min(tFar, tGround);
        }
    }

    // Analytic vehicle OBB — the clip the previous attempt was missing. Without it, smoke with no
    // G-Buffer depth marched straight through the car body and rendered in front of the tyres.
    if (vehicleObb != nullptr)
    {
        const std::array<float, 3> offset {
            rayOrigin[0] - vehicleObb->CentreMeters[0],
            rayOrigin[1] - vehicleObb->CentreMeters[1],
            rayOrigin[2] - vehicleObb->CentreMeters[2]
        };
        std::array<float, 3> localOrigin {};
        std::array<float, 3> localDir {};
        for (size_t a = 0u; a < 3u; ++a)
        {
            const auto& axis = vehicleObb->Axes[a];
            localOrigin[a] = offset[0] * axis[0] + offset[1] * axis[1] + offset[2] * axis[2];
            localDir[a] = rayDirNormalized[0] * axis[0] + rayDirNormalized[1] * axis[1] + rayDirNormalized[2] * axis[2];
        }
        const std::array<float, 3> obbMin {
            -vehicleObb->HalfExtentMeters[0], -vehicleObb->HalfExtentMeters[1], -vehicleObb->HalfExtentMeters[2]
        };
        const std::array<float, 3> obbMax {
            vehicleObb->HalfExtentMeters[0], vehicleObb->HalfExtentMeters[1], vehicleObb->HalfExtentMeters[2]
        };
        const auto obbSpan = IntersectAabb(localOrigin, localDir, obbMin, obbMax);
        const float tObb = (obbSpan[0] > 0.0f) ? obbSpan[0] : obbSpan[1];
        if (tObb > 0.0f)
        {
            tFar = std::min(tFar, tObb);
        }
    }

    if (tFar <= tNear)
    {
        return { tNear, tNear }; // Fully occluded: march zero steps.
    }
    return { tNear, tFar };
}

} // namespace Frontier::SimulationSpace::Fluid
