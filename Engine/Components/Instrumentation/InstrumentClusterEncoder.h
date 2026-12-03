/*============================================================================================================================================
                                                    INSTRUMENTCLUSTERENCODER.H
============================================================================================================================================*/
// 🧩 Modular GPU primitive encoder for Surface 2: Digital Instrument Cluster with 4 switchable animated RPM gauge designs

#pragma once

#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"
#include "Engine/Components/Instrumentation/InstrumentSpringMotion.h"
#include "Engine/Components/Instrumentation/ReusableClusterWidgets.h"
#include "Engine/Components/Instrumentation/VehicleInstrumentReading.h"

namespace Frontier::Components::Instrumentation
{

class InstrumentClusterEncoder
{
public:
    static constexpr uint32_t DefaultWidthPx      = 1280u;
    static constexpr uint32_t DefaultHeightPx     = 480u;
    static constexpr float    BootDurationSeconds = 4.00f;

    void Initialize() noexcept;

    void BeginBootSequence() noexcept;

    void SkipBootSequence() noexcept;

    [[nodiscard]] bool QueryBootSequenceActive() const noexcept;

    [[nodiscard]] float QueryBootProgress01() const noexcept;

    [[nodiscard]] ClusterBootPhase QueryActiveBootPhase() const noexcept;

    void EncodeSurface(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration);

private:
    void EncodeSportChronoGForce(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration,
        float                              SmoothedRpm,
        float                              SmoothedSpeedKph,
        float                              SmoothedLateralG,
        float                              SmoothedLongitudinalG,
        float                              PeakCombinedG);

    void EncodeApexHockeyRibbon(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration,
        float                              SmoothedRpm,
        float                              SmoothedSpeedKph,
        bool                               RedlineFlashActive);

    void EncodeLuxuryFiligreeMedallion(
        InstrumentPrimitiveBuffer&      OutBuffer,
        const ProceduralTypefaceSheet&  Typeface,
        const VehicleInstrumentReading& Reading,
        float                           SmoothedRpm,
        float                           SmoothedSpeedKph);

    void EncodeCobaltDualDialShowcase(
        InstrumentPrimitiveBuffer&      OutBuffer,
        const ProceduralTypefaceSheet&  Typeface,
        const VehicleInstrumentReading& Reading,
        float                           SmoothedRpm,
        float                           SmoothedSpeedKph);

    void EncodeGrandTourerQuadWing(
        InstrumentPrimitiveBuffer&      OutBuffer,
        const ProceduralTypefaceSheet&  Typeface,
        const VehicleInstrumentReading& Reading,
        float                           SmoothedRpm,
        float                           SmoothedSpeedKph);

    DampedScalarMotion SmoothedRpm_           {};
    DampedScalarMotion SmoothedSpeedKph_      {};
    DampedScalarMotion SmoothedBoostBar_      {};
    DampedScalarMotion SmoothedLateralG_      {};
    DampedScalarMotion SmoothedLongitudinalG_ {};
    DampedScalarMotion GearScalePulse_        {};
    PeakHoldIndicator  PeakRpmTracker_        {};
    PeakHoldIndicator  PeakCombinedGTracker_  {};
    int32_t            PreviousGear_          = 0;
    bool               BootSequenceActive_    = false;
    float              BootElapsedSeconds_    = 0.0f;
    ClusterBootPhase   ActiveBootPhase_       = ClusterBootPhase::Inactive;
};

} // namespace Frontier::Components::Instrumentation
