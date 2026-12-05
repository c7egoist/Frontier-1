/*============================================================================================================================================
                                                  BOUNDEDTYRESMOKEGRID.H
============================================================================================================================================*/
// Bounded rolling dense grid for vehicle tyre smoke/fire — the C++/Slang replication of the VehicleHMI
// demo's volumetric fluid idea (Experimental/FluidEditor: WorldGrid follow + Infinite sparse tiles),
// with the three failure modes of the previous attempts engineered out (see
// Documentation/Plans/BoundedTyreSmokeParticleRedoPlan.md):
//
//   1. VRAM is a hard budget, not a hope. The grid is a DENSE fixed-size volume whose cell count is
//      clamped at Initialize() so (cells x 8 B x fieldCount) <= TotalByteBudget. Nothing is ever
//      allocated after Initialize: following the car is a whole-cell window shift (exact texel move,
//      zero resampling), never a resize. The sparse-atlas alternative sized its textures from the slot
//      pool (slots x T^3 per field); with T=48 and 256 slots that is >2 GB and crashed the machine.
//   2. Smoke dies. Density dissipates every step; a sponge band on the trailing/top window faces ramps
//      density to zero before smoke can reach the edge (no pop-out); cells the window shifts past are
//      dropped by the shift itself; a shift >= window size clears everything (teleport safety); and
//      when no emitter is active and peak density falls below the death epsilon the whole grid is
//      cleared and put to sleep (callers skip GPU dispatch entirely = 0.00 ms).
//   3. Depth is never optional. ClipRayToScene() clips the march interval by [volume AABB] intersected
//      with scene depth. When no G-Buffer depth is supplied (depth = +inf) it still clips by the ground
//      plane and the vehicle OBB analytically, so smoke can never render in front of the car body.
//      (Previous attempt: no depth source -> only the ground plane clipped -> smoke in front of tyres.)
//
// This class is the dependency-free CPU reference/policy core. The Vulkan executor
// (FluidGpuSolver/FluidVolumeMarchCompute) implements the identical policy on GPU-resident dense 3D
// textures; both sides share the constants and formulas here. No Vulkan, no engine headers: the policy
// is unit-tested standalone by Exhibits/BoundedParticleFluidValidation.cpp.

#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace Frontier::SimulationSpace::Fluid
{

struct BoundedTyreSmokeConfiguration
{
    std::array<uint32_t, 3> GridCells          { 96u, 32u, 96u }; // Dense window (cells), Y = up axis index 1
    float                   CellSizeMeters     = 0.25f;           // [m]  - Isotropic cell pitch (24 m x 8 m x 24 m)
    uint64_t                TotalByteBudget    = 64ull * 1024ull * 1024ull; // [B] - ALL fluid fields combined
    uint32_t                FieldCount         = 8u;              // vel,state,pressure,curl,div,scratchA,scratchB,sun(half-res counted full: conservative)
    float                   FixedStepHz        = 30.0f;           // [Hz] - Decoupled solver cadence (render may run faster)
    float                   Dissipation        = 0.9985f;         // [-]  - Density survival per fixed step (tyre smoke clears in ~4-8 s)
    float                   VelocityDissipation = 0.9995f;        // [-]  - Velocity survival per fixed step
    float                   Buoyancy           = 0.55f;           // [m/s^2 per unit temperature] - Hot rubber smoke rises gently, then cools
    float                   CoolingPerSec      = 0.45f;           // [1/s] - Temperature decay toward ambient
    uint32_t                SpongeBandCells    = 6u;              // [-]  - Trailing/top kill-band width (cells)
    float                   FollowRearBiasMeters = 5.0f;          // [m]  - Window centre sits this far BEHIND the car (trail room)
    float                   DeathEpsilon       = 0.002f;          // [-]  - Peak density below this + no emitters => clear & sleep
    float                   IdleGraceSec       = 1.5f;            // [s]  - Grace period after last emission before death check
};

/// One tyre contact-patch emitter for one step (mirrors FluidReleaseSourceParameters essentials).
struct BoundedTyreSmokeEmitter
{
    std::array<float, 3> PositionMeters { 0.0f, 0.15f, 0.0f }; // Fluid Y-up world (floor at y = 0)
    std::array<float, 3> VelocityMps    { 0.0f, 0.4f, 0.0f };   // Initial gas velocity (tyre fling + slipstream)
    float                RadiusMeters   = 0.30f;
    float                DensityRate    = 0.0f;  // [density/s] added inside the emitter mask
    float                Temperature    = 0.0f;  // [-] injected temperature (drives buoyancy + fire glow)
    float                Fuel           = 0.0f;  // [-] injected fuel (burns to temperature, soot = density)
    bool                 Enabled        = false;
};

struct BoundedTyreSmokeTelemetry
{
    std::array<uint32_t, 3> GridCells       { 0u, 0u, 0u }; // After budget clamping
    uint64_t                CellCount       = 0ull;
    uint64_t                AllocatedBytes  = 0ull; // <= TotalByteBudget, fixed after Initialize
    uint64_t                AllocationCount = 0ull; // Must remain 1 forever (proves no growth)
    uint64_t                ShiftCount      = 0ull; // Whole-cell window relocations
    uint64_t                ClearWholeCount = 0ull; // Teleport / death clears
    uint64_t                FixedStepCount  = 0ull;
    uint64_t                IdleStepCount   = 0ull; // Steps skipped at zero cost while asleep
    float                   PeakDensity     = 0.0f;
    float                   TotalDensity    = 0.0f; // Sum over all cells (death accounting)
    bool                    GridClampedToBudget = false;
    bool                    Asleep          = true; // True until first emission (0 ms dispatch)
    std::array<float, 3>    CentreMeters    { 0.0f, 0.0f, 0.0f }; // Y-up window centre (bottom face sits on y=0)
};

/// Oriented box (vehicle body) for analytic depth clipping, fluid Y-up coordinates.
struct BoundedDepthObb
{
    std::array<float, 3>                CentreMeters     { 0.0f, 0.0f, 0.0f };
    std::array<std::array<float, 3>, 3> Axes             {{ { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } }};
    std::array<float, 3>                HalfExtentMeters { 2.15f, 0.48f, 0.78f }; // x=fwd, y=up, z=side (Y-up fluid space)
};

class BoundedTyreSmokeGrid
{
public:
    BoundedTyreSmokeGrid() = default;

    /// Clamps the requested grid to the byte budget and allocates the fixed fields exactly once.
    /// Returns false only if even the minimum grid (8^3) cannot fit the budget.
    bool Initialize(const BoundedTyreSmokeConfiguration& config,
                    const std::array<float, 3>& initialCarPosYUp = { 0.0f, 0.0f, 0.0f });

    [[nodiscard]] bool Ready() const noexcept { return Ready_; }
    [[nodiscard]] const BoundedTyreSmokeConfiguration& Configuration() const noexcept { return Config_; }
    [[nodiscard]] const BoundedTyreSmokeTelemetry& Telemetry() const noexcept { return Telemetry_; }
    [[nodiscard]] uint64_t AllocatedBytes() const noexcept { return Telemetry_.AllocatedBytes; }
    [[nodiscard]] uint32_t AllocationCount() const noexcept { return static_cast<uint32_t>(Telemetry_.AllocationCount); }

    /// World-space window centre for a car at `carPosYUp` moving with `carVelYUp` (Y-up, floor y=0).
    /// The window lags behind the car along its velocity (trail room) and never sinks below the floor.
    [[nodiscard]] std::array<float, 3> FollowCentre(const std::array<float, 3>& carPosYUp,
                                                    const std::array<float, 3>& carVelYUp) const noexcept;

    /// Advances the simulation. Emitters with DensityRate/Temperature/Fuel > 0 wake the grid; the window
    /// follows `carPosYUp/carVelYUp` by exact whole-cell shifts. Safe to call every render frame: internal
    /// fixed-step accumulator substeps at FixedStepHz (max 3 substeps, excess time dropped, never spiral).
    void Step(float deltaTimeSeconds,
              std::span<const BoundedTyreSmokeEmitter> emitters,
              const std::array<float, 3>& carPosYUp,
              const std::array<float, 3>& carVelYUp);

    /// Immediately kills all smoke/fire and puts the grid to sleep. Counted as a ClearWhole.
    void ClearAll();

    /// Trilinear density sample at a world position (0 outside the window). For tests/preview mirrors.
    [[nodiscard]] float SampleDensity(const std::array<float, 3>& worldPosYUp) const noexcept;
    [[nodiscard]] float SampleTemperature(const std::array<float, 3>& worldPosYUp) const noexcept;

    /// Depth-correct march interval: [max(volume entry, near), min(volume exit, sceneDepth, ground, OBB)].
    /// `sceneDepth` may be +inf when no G-Buffer is bound — the analytic ground/OBB clips still apply, so
    /// the result is always safe to march. Returns {tNear, tFar} with tFar <= tNear when fully occluded.
    /// Static and allocation-free: shared 1:1 by the CPU mirror and FluidVolumeMarchCompute.slang.
    [[nodiscard]] static std::array<float, 2> ClipRayToScene(
        const std::array<float, 3>& rayOrigin, const std::array<float, 3>& rayDirNormalized,
        const std::array<float, 3>& volumeCentreYUp, const std::array<float, 3>& volumeHalfExtentMeters,
        float sceneDepth, float groundY, const BoundedDepthObb* vehicleObb,
        float nearClip) noexcept;

private:
    void FixedStep(float dt, std::span<const BoundedTyreSmokeEmitter> emitters);
    void ShiftWindow(const std::array<int32_t, 3>& shiftCells);
    void ApplySpongeBands();
    void RecomputeTelemetryDensity() noexcept;
    [[nodiscard]] float SampleField(const std::vector<std::array<float, 4>>& field,
                                    const std::array<float, 3>& cellCoord) const noexcept;
    [[nodiscard]] bool IsSolidCell(int32_t x, int32_t y, int32_t z) const noexcept;

    BoundedTyreSmokeConfiguration Config_ {};
    BoundedTyreSmokeTelemetry     Telemetry_ {};
    bool                          Ready_ = false;

    std::array<uint32_t, 3>       Cells_ { 0u, 0u, 0u };
    float                         CellSize_ = 0.25f;
    std::array<float, 3>          Centre_ { 0.0f, 0.0f, 0.0f }; // Y-up; Centre.y - halfHeight == 0 (floor-locked)
    std::array<int32_t, 3>        OriginCells_ { 0, 0, 0 };     // World cell index of window corner (x,z shift; y pinned 0)

    // Dense fields, allocated once in Initialize and never resized (the VRAM bound is structural).
    std::vector<std::array<float, 4>> Velocity_ {}; // xyz = velocity, w unused
    std::vector<std::array<float, 4>> State_ {};    // x = density, y = temperature, z = fuel, w unused
    std::vector<std::array<float, 4>> Scratch_ {};  // Velocity advection output (ping-pong target)
    std::vector<std::array<float, 4>> NextState_ {}; // State advection output (never advect in-place: Gauss-Seidel smear bug)

    float StepAccumulator_ = 0.0f;
    float IdleTimer_       = 0.0f;
    bool  AnyEmission_     = false;
};

} // namespace Frontier::SimulationSpace::Fluid
