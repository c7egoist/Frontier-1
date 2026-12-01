/*============================================================================================================================================
                                                   WINDSHIELDOPTICALHUDENCODER.H
============================================================================================================================================*/
// 🧩 Modular GPU primitive encoder for Surface 1: Panoramic Interactive AR Windshield HUD (3D road path, fuel route, lead/oncoming/animal & touch)

#pragma once

#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"
#include "Engine/Components/Instrumentation/InstrumentSpringMotion.h"
#include "Engine/Components/Instrumentation/VehicleInstrumentReading.h"

#include <vector>

namespace Frontier::Components::Instrumentation
{

struct HudInteractiveRegion
{
    float           MinX    = 0.0f;
    float           MinY    = 0.0f;
    float           MaxX    = 0.0f;
    float           MaxY    = 0.0f;
    HudTouchCommand Command = HudTouchCommand::None;
};

struct ProjectedHudPoint
{
    float PixelX  = 512.0f;
    float PixelY  = 256.0f;
    float Scale   = 1.0f;   // Perspective scale factor (2.40m / forwardDistM)
    bool  Visible = false;
};

class WindshieldOpticalHudEncoder
{
public:
    static constexpr uint32_t DefaultWidthPx  = 1024u;
    static constexpr uint32_t DefaultHeightPx = 512u;

    void Initialize() noexcept;

    void EncodeSurface(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration);

    [[nodiscard]] ProjectedHudPoint ProjectVehicleLocalToHud(
        float ForwardX,
        float LateralLeftY,
        float UpZ) const noexcept;

    [[nodiscard]] HudTouchCommand ResolveTouchCommand(float NormalizedU, float NormalizedV) const noexcept;

    static void ApplyTouchCommand(
        HudTouchCommand              Command,
        HmiInteractiveConfiguration& InOutConfiguration,
        VehicleInstrumentReading&    InOutReading) noexcept;

private:
    DampedScalarMotion                SmoothedSpeedKph_ {};
    DampedScalarMotion                SmoothedRpm_      {};
    DampedScalarMotion                SmoothedLatG_     {};
    DampedScalarMotion                SmoothedLongG_    {};
    std::vector<HudInteractiveRegion> HitRegions_       {};
};

} // namespace Frontier::Components::Instrumentation
