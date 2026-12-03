/*============================================================================================================================================
                                                      INSTRUMENTSPRINGMOTION.H
============================================================================================================================================*/
// 🧩 Second-order spring-damper motion solver, peak-hold decay & rolling drum-digit state for dynamic automotive gauges

#pragma once

#include <cstdint>

namespace Frontier::Components::Instrumentation
{

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct DampedScalarMotion
{
    float Position    = 0.0f; // [-] - Current filtered scalar position
    float Velocity    = 0.0f; // [/s]- Current scalar rate of change (drives needle motion trail)
    bool  Seeded      = false;// [-] - True after initial sample

    void ResetToTarget(float InitialTarget) noexcept;
    float AdvanceMotion(float Target, float NaturalFrequencyRadS, float DampingRatio, float DeltaSeconds) noexcept;
};

struct PeakHoldIndicator
{
    float PeakPosition      = 0.0f; // [-] - Held peak reading (e.g. peak RPM or peak G-load)
    float HoldTimerSeconds  = 0.0f; // [s] - Remaining hold dwell before decay

    float AdvancePeak(float LiveSample, float HoldDurationSeconds, float DecayPerSecond, float DeltaSeconds) noexcept;
};

} // namespace Frontier::Components::Instrumentation
