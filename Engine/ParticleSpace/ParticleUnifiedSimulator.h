/*============================================================================================================================================
                                                      PARTICLEUNIFIEDSIMULATOR.H
============================================================================================================================================*/
// 🧩 Complete 1:1 C++20 deterministic simulator for all 102 ParticleEditor Final presets, Interactive 3D Ball, Effectors A/B, and ForceFields
// Reference: Experimental/FluidEditor/Engine/ParticleCore/{shaders.js, SoftwarePreviewEngine.js, ParticleEngineHost.js}

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/ParticleSpace/FireworkPatternSampler.h"
#include "Engine/ParticleSpace/ParticleUnifiedParameters.h"
#include "Engine/SimulationSpace/ForceFields/BoundedForceModel.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace Frontier::ParticleSpace
{

//------------------------------------------------------------------------------------------------------------------------
//                                                    RUNTIME STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

/// Interactive 3D thrown ball colliding with particles, Energy Shields, Mud Puddles, and Ground Fracture slabs.
struct ParticleBallBody
{
    bool                 Active          = false;
    std::array<float, 3> PositionMeters  { 0.0f, 1.8f, 0.0f };
    std::array<float, 3> VelocityMps     { 0.0f, 0.0f, 0.0f };
    float                RadiusMeters    = 0.42f;
    float                Bounce          = 0.68f;
    float                GravityMps2     = 9.81f;
    float                ThrowSpeedMps   = 10.5f;
    float                ImpulseScale    = 1.0f;
};

struct ParticleRibbonSample
{
    std::array<float, 3> PositionMeters { 0.0f, 0.0f, 0.0f };
    float                WidthMeters    = 0.02f;
};

struct ParticleSimulationSummary
{
    uint32_t             ActiveCount           = 0u;
    uint32_t             Capacity              = 0u;
    uint32_t             PackedExecutionMode   = 0u;
    uint32_t             DisplacedGridCount    = 0u;
    float                MaxEffectorDispMeters = 0.0f;
    float                MeanSpeedMps          = 0.0f;
    float                BokehHeadRadiusMeters = 0.0f;
    bool                 CrackImpactTriggered  = false;
    bool                 BallShieldReflected   = false;
};

//------------------------------------------------------------------------------------------------------------------------
//                                                 PARTICLEUNIFIEDSIMULATOR
//------------------------------------------------------------------------------------------------------------------------

class ParticleUnifiedSimulator
{
public:
    ParticleUnifiedSimulator() noexcept = default;

    /// Initializes buffers and pre-seeds particles for the given 102-preset configuration.
    void Initialize(const ParticleUnifiedParameters& parameters, uint32_t seedBase = 1u);

    /// Updates live parameters in-place (rebuilding capacity only if required).
    void UpdateParameters(const ParticleUnifiedParameters& parameters);

    /// Resets simulation clock, burst timers, trail history, and re-seeds initial particles.
    void Reset(uint32_t seedBase = 1u);

    /// Launches the interactive 3D ball from camera position toward target point.
    void LaunchBall(
        const std::array<float, 3>& originMeters,
        const std::array<float, 3>& targetMeters,
        float throwSpeedMps = 10.5f) noexcept;

    void ClearBall() noexcept { Ball.Active = false; }

    /// Advances the simulation by `deltaSeconds` (evaluates Mograph/Effector A/B displacement even when `deltaSeconds == 0`).
    void Step(
        float deltaSeconds,
        const SimulationSpace::ForceFields::AmbientWindParameters& ambientWind,
        std::span<const SimulationSpace::ForceFields::PreparedBoundedForce> boundedForces);

    /// Builds the 352-byte GPU uniform block matching the current simulation step.
    [[nodiscard]] ParticleUnifiedUniformBlock BuildGpuUniformBlock(float deltaSeconds) const noexcept;

    /// Builds the 240-byte global uniform block including active Interactive 3D Ball state.
    [[nodiscard]] ParticleGlobalUniformBlock BuildGlobalUniformBlock(
        const std::array<float, 3>& cameraPositionMeters,
        float deltaSeconds) const noexcept;

    [[nodiscard]] const ParticleUnifiedParameters& QueryParameters() const noexcept { return Parameters; }
    [[nodiscard]] const ParticleBallBody& QueryBall() const noexcept { return Ball; }
    [[nodiscard]] std::span<const ParticleRecord> QueryParticles() const noexcept { return Particles; }
    [[nodiscard]] std::span<const ParticleRibbonSample> QueryRibbonHistory(uint32_t particleIndex) const noexcept;
    [[nodiscard]] ParticleSimulationSummary QuerySummary() const noexcept;
    [[nodiscard]] float QuerySimulationTimeSeconds() const noexcept { return SimTimeSeconds; }
    [[nodiscard]] uint32_t QueryStepIndex() const noexcept { return StepIndex; }

private:
    void SeedInitialParticles();
    void ReleaseParticleBatch(uint32_t count);
    /// Bounded-lifecycle redo: parks a dead particle below the world with zero velocity/colour and
    /// clears its ribbon history. Called exactly once per particle at the death transition in Step();
    /// dead slots are then skipped by the integrator and may be recycled by ReleaseParticleBatch.
    void ParkParticle(uint32_t idx);
    void EvaluateGridSlot(uint32_t idx, float ageSeconds);
    void EvaluateFerroSlot(uint32_t idx, float ageSeconds);
    void EvaluateCrackSlot(uint32_t idx, float ageSeconds);
    void EvaluateStrandOrWebSlot(uint32_t idx, uint32_t packedMode, float ageSeconds);
    void EvaluateFireworkOrFlareSlot(uint32_t idx, uint32_t packedMode, float dt);
    void StepInteractiveBall(float dt);
    void RecordRibbonTrail(uint32_t idx, const std::array<float, 3>& posMeters, float widthMeters);

    ParticleUnifiedParameters         Parameters          {};
    ParticleBallBody                  Ball                {};
    std::vector<ParticleRecord>       Particles           {};
    std::vector<ParticleRibbonSample> RibbonRing          {};
    std::vector<uint32_t>             RibbonCounts        {};
    std::vector<std::array<float, 3>> GridRestAnchors     {};
    std::vector<std::array<float, 3>> GridRestNormals     {};

    float                             SimTimeSeconds      = 0.0f;
    float                             ReleaseAccumulator  = 0.0f;
    float                             BurstAccumulator    = 0.0f;
    uint32_t                          StepIndex           = 0u;
    uint32_t                          RingHead            = 0u;
    uint32_t                          SeedBase            = 1u;
    uint32_t                          LastReleaseCount    = 0u;
    uint32_t                          FireworkBurstIndex  = 0u;
    bool                              CrackHitActive      = false;
    float                             CrackHitX           = 0.0f;
    float                             CrackHitZ           = 0.0f;
    float                             CrackHitTimeSec     = -1.0f;
    bool                              BallShieldReflected = false;
};

} // namespace Frontier::ParticleSpace
