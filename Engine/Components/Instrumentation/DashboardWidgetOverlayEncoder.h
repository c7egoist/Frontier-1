/*============================================================================================================================================
                                                  DASHBOARDWIDGETOVERLAYENCODER.H
============================================================================================================================================*/
// 🧩 Modular GPU encoder for physical 3D Dashboard Surface 4: Watch-Ultra Complications, Bento Cards & 1-5s Self-Destructing Popups

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"
#include "Engine/Components/Instrumentation/ModularGaugeComponents.h"
#include "Engine/Components/Instrumentation/VehicleInstrumentReading.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Frontier::Components::Instrumentation
{

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct TransientDashboardPopup
{
    DashboardPopupKind Kind             = DashboardPopupKind::FuelLowWarning; // [-] - Automotive notification archetype
    std::string        Headline         {};                                   // [-] - Primary Title-Case toast headline
    std::string        Subline          {};                                   // [-] - Secondary telemetry / V2X message line
    float              TotalSeconds     = 3.5f;                               // [s] - Configured lifetime clamped to [1.0, 5.0] s
    float              RemainingSeconds = 3.5f;                               // [s] - Countdown until automatic destruction
    float              AgeSeconds       = 0.0f;                               // [s] - Time elapsed since popup spawn
};

struct DashboardWidgetTouchResult
{
    bool    LayoutModeCycled    = false; // [-] - True when user tapped a bottom-dock tab / purple hero orb
    uint8_t SelectedLayoutIndex = 0u;    // [-] - Target layout index when LayoutModeCycled is true
    int32_t DismissedPopupIndex = -1;    // [-] - Active popup index dismissed on tap, or -1
};

//------------------------------------------------------------------------------------------------------------------------
//                                             DASHBOARD WIDGET OVERLAY ENCODER
//------------------------------------------------------------------------------------------------------------------------

class DashboardWidgetOverlayEncoder final
{
public:
    static constexpr uint32_t DefaultWidthPx  = 1280u;
    static constexpr uint32_t DefaultHeightPx = 720u;
    static constexpr std::size_t MaxConcurrentPopups = 2u;

    void Initialize() noexcept;

    void SpawnPopup(
        DashboardPopupKind Kind,
        std::string_view   CustomHeadline = {},
        std::string_view   CustomSubline  = {},
        float              LifetimeSec    = 3.5f);

    void DismissPopupAt(std::size_t Index) noexcept;

    [[nodiscard]] std::size_t InspectActivePopupCount() const noexcept { return ActivePopups_.size(); }

    void EncodeSurface(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration);

    void Tick(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration)
    {
        EncodeSurface(OutBuffer, Typeface, Reading, Configuration);
    }

    [[nodiscard]] DashboardWidgetTouchResult EvaluateTouchNormalized(
        float NormalizedU,
        float NormalizedV) const noexcept;

    void Finalize() noexcept;

private:
    void AdvancePopupLifecycle(
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration);

    void AppendBottomNavigationDock(
        InstrumentPrimitiveBuffer&     OutBuffer,
        const ProceduralTypefaceSheet& Typeface,
        DashboardWidgetLayout          ActiveLayout) const;

    void AppendComplicationMatrix(
        InstrumentPrimitiveBuffer&      OutBuffer,
        const ProceduralTypefaceSheet&  Typeface,
        const VehicleInstrumentReading& Reading,
        bool                            CompactLeftHalf,
        float                           PopupPush01) const;

    void AppendHorologicalMatrix(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration,
        float                              PopupPush01) const;

    void AppendEvDynamicsSuite(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration,
        float                              PopupPush01) const;

    void AppendTelltaleMatrix(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration,
        float                              PopupPush01) const;

    void AppendBentoTelemetrySuite(
        InstrumentPrimitiveBuffer&         OutBuffer,
        const ProceduralTypefaceSheet&     Typeface,
        const VehicleInstrumentReading&    Reading,
        const HmiInteractiveConfiguration& Configuration,
        bool                               RightHalfCompact,
        float                              PopupPush01) const;

    void AppendTransientPopups(
        InstrumentPrimitiveBuffer&      OutBuffer,
        const ProceduralTypefaceSheet&  Typeface,
        const VehicleInstrumentReading& Reading) const;

    std::vector<TransientDashboardPopup> ActivePopups_        {};
    bool                                 PrevLowFuelLatched_  = false;
    bool                                 PrevHazardLatched_   = false;
    bool                                 PrevSlipLatched_     = false;
    uint32_t                             LastSurfaceWidthPx_  = DefaultWidthPx;
    uint32_t                             LastSurfaceHeightPx_ = DefaultHeightPx;
};

} // namespace Frontier::Components::Instrumentation
