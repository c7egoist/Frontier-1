/*============================================================================================================================================
                                                    INSTRUMENTCLUSTERENCODER.H
============================================================================================================================================*/
// 🧩 Modular GPU primitive encoder for Surface 2: Digital Instrument Cluster with 3 switchable animated RPM gauge designs

#pragma once

#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"
#include "Engine/Components/Instrumentation/InstrumentSpringMotion.h"
#include "Engine/Components/Instrumentation/VehicleInstrumentReading.h"

namespace Frontier::Components::Instrumentation
{

class InstrumentClusterEncoder
{
public:
    static constexpr uint32_t DefaultWidthPx  = 1280u;
    static constexpr uint32_t DefaultHeightPx = 480u;

    void Initialize() noexcept;

    void EncodeSurface(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration);

private:
    void EncodeChronoDualDial(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration,
        float                              SmoothedRpm,
        float                              NeedleVelocityRpmS,
        float                              PeakHeldRpm,
        float                              SmoothedSpeedKph,
        float                              SmoothedBoostBar,
        bool                               RedlineFlashActive);

    void EncodeHorizontalRibbonTach(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration,
        float                              SmoothedRpm,
        float                              PeakHeldRpm,
        float                              SmoothedSpeedKph,
        float                              SmoothedBoostBar,
        bool                               RedlineFlashActive);

    void EncodeMinimalistPerformanceHalo(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration,
        float                              SmoothedRpm,
        float                              SmoothedSpeedKph,
        float                              SmoothedBoostBar,
        bool                               RedlineFlashActive);

    DampedScalarMotion SmoothedRpm_       {};
    DampedScalarMotion SmoothedSpeedKph_  {};
    DampedScalarMotion SmoothedBoostBar_  {};
    DampedScalarMotion GearScalePulse_    {};
    PeakHoldIndicator  PeakRpmTracker_    {};
    int32_t            PreviousGear_      = 1;
};

} // namespace Frontier::Components::Instrumentation
