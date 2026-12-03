/*============================================================================================================================================
                                                     INSTRUMENTSPRINGMOTION.CPP
============================================================================================================================================*/
// 🧩 Sub-stepped second-order spring-damper integrator & peak-hold envelope tracker for automotive instrument clusters

#include "Engine/Components/Instrumentation/InstrumentSpringMotion.h"

#include <algorithm>
#include <cmath>

namespace Frontier::Components::Instrumentation
{

void DampedScalarMotion::ResetToTarget(float InitialTarget) noexcept
{
    Position = InitialTarget;
    Velocity = 0.0f;
    Seeded   = true;
}

float DampedScalarMotion::AdvanceMotion(
    float Target,
    float NaturalFrequencyRadS,
    float DampingRatio,
    float DeltaSeconds) noexcept
{
    if (!Seeded)
    {
        ResetToTarget(Target);
        return Position;
    }

    const float ClampedDt = std::clamp(DeltaSeconds, 0.0f, 0.1f);
    const int   SubSteps  = std::max(1, static_cast<int>(std::ceil(ClampedDt * NaturalFrequencyRadS * 0.35f)));
    const float StepDt    = ClampedDt / static_cast<float>(SubSteps);
    const float OmegaSq   = NaturalFrequencyRadS * NaturalFrequencyRadS;
    const float TwoZetaW  = 2.0f * DampingRatio * NaturalFrequencyRadS;

    for (int Step = 0; Step < SubSteps; ++Step)
    {
        const float Accel = OmegaSq * (Target - Position) - TwoZetaW * Velocity;
        Velocity += Accel * StepDt;
        Position += Velocity * StepDt;
    }
    return Position;
}

float PeakHoldIndicator::AdvancePeak(
    float LiveSample,
    float HoldDurationSeconds,
    float DecayPerSecond,
    float DeltaSeconds) noexcept
{
    const float ClampedDt = std::clamp(DeltaSeconds, 0.0f, 0.25f);
    if (LiveSample >= PeakPosition)
    {
        PeakPosition     = LiveSample;
        HoldTimerSeconds = HoldDurationSeconds;
    }
    else if (HoldTimerSeconds > 0.0f)
    {
        HoldTimerSeconds = std::max(0.0f, HoldTimerSeconds - ClampedDt);
    }
    else
    {
        PeakPosition = std::max(LiveSample, PeakPosition - DecayPerSecond * ClampedDt);
    }
    return PeakPosition;
}

} // namespace Frontier::Components::Instrumentation
