/*============================================================================================================================================
                                                VEHICLECOCKPITINSTRUMENTATION.H
============================================================================================================================================*/
// 🚘 Native automotive cockpit displays: C++20 TabletHMI + RPM Cluster Editor + Optical Windshield HUD + On-Screen HUD

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Instrumentation/CenterConsoleHmiEncoder.h"
#include "Engine/Components/Instrumentation/InstrumentClusterEncoder.h"
#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"
#include "Engine/Components/Instrumentation/VehicleInstrumentReading.h"
#include "Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.h"
#include "Engine/Mathematics/CoordinateSpace.h"
#include "Engine/SimulationSpace/PhysicsSpace/VehicleDynamicsSolver.h"
#include "Source/Geometry/StudioProceduralSurface.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace AutoSpace
{

// Selectable camera feeds rendered by the secondary VulkanWorldRenderSequence inside the in-car HMI
enum class HmiCameraFeedMode : uint8_t
{
    RearBackupCam = 0u,
    ChaseFollowCam,
    FrontBumperCam,
    DriftWheelCam,
    Count
};

// Render engine override mode for the HMI secondary renderer (SyncToMain strictly mirrors main viewport engine)
enum class HmiEngineSyncMode : uint8_t
{
    SyncToMain = 0u,
    ForceOpenPbr,
    ForceSurfelGi,
    ForceMatCap,
    ForcePathTracer,
    Count
};

// Legacy quick-button aliases retained for CLI --click-hmi-btn compatibility
enum class HmiButtonId : uint8_t
{
    None = 0u,
    CycleFeedCam,
    CycleHmiEngine,
    ToggleWindshieldHud,
    ToggleStabilityAssist,
    ToggleTransmissionMode,
    Count
};

struct HmiControlPanel
{
    HmiCameraFeedMode FeedMode             = HmiCameraFeedMode::RearBackupCam;
    HmiEngineSyncMode EngineMode           = HmiEngineSyncMode::SyncToMain;
    bool              WindshieldHudEnabled = true;
    bool              OnScreenHudEnabled   = true;
    HmiButtonId       HoveredButton        = HmiButtonId::None;
    HmiButtonId       LastClickedButton    = HmiButtonId::None;
    Frontier::Components::Instrumentation::HmiTouchCommand HoveredHmiCommand =
        Frontier::Components::Instrumentation::HmiTouchCommand::None;
    Frontier::Components::Instrumentation::HmiTouchCommand LastClickedHmiCommand =
        Frontier::Components::Instrumentation::HmiTouchCommand::None;
    float             ClickFlashSeconds    = 0.0f;
};

struct HmiCommandSyncDirective
{
    bool              SyncDriverAssists     = false;
    bool              StabilityEscEnabled   = true;
    bool              TractionTcsEnabled    = true;
    bool              SyncWindshieldHud     = false;
    bool              WindshieldHudEnabled  = true;
    bool              SyncCameraFeedMode    = false;
    HmiCameraFeedMode FeedMode              = HmiCameraFeedMode::RearBackupCam;
};

struct CockpitTelemetryReading
{
    float       SpeedKph              = 0.0f;
    float       EngineRpm             = 850.0f;
    float       MaxRpm                = 7800.0f;
    int32_t     Gear                  = 1;
    float       Throttle01            = 0.0f;
    float       Brake01               = 0.0f;
    float       Handbrake01           = 0.0f;
    float       SteerInput            = 0.0f;
    float       VehicleYawDeg         = 0.0f;
    float       RearSlipRatio         = 0.0f;
    float       WheelSlipRatios[4]    { 0.0f, 0.0f, 0.0f, 0.0f };
    float       TurboBoostBar         = 0.0f;
    float       EngineTorqueNm        = 0.0f;
    float       EnginePowerKw         = 0.0f;
    float       CoolantTempCelsius    = 89.0f;
    float       OilTempCelsius        = 94.0f;
    float       FuelFraction01        = 0.78f;
    float       EstimatedRangeKm      = 342.0f;
    float       OdometerKm            = 1284.6f;
    float       LongitudinalG         = 0.0f;
    float       LateralG              = 0.0f;
    float       AeroDownforceNewtons  = 0.0f;
    bool        StabilityAssistOn     = true;
    bool        TractionAssistOn      = true;
    bool        AutomaticTransmission = true;
    bool        AbsActive             = false;
    bool        TcsIntervening        = false;
    bool        EscIntervening        = false;
    bool        RearWingAttached      = true;
    bool        InteriorViewActive    = false;
    std::array<float, 4u> WheelTreadTempC    { 32.0f, 32.0f, 32.0f, 32.0f };
    std::array<float, 4u> WheelBrakeTempC    { 36.0f, 36.0f, 36.0f, 36.0f };
    std::array<float, 4u> WheelVerticalLoadN { 3400.0f, 3400.0f, 3400.0f, 3400.0f };
    double      ElapsedSeconds        = 0.0;
    float       DeltaSeconds          = 1.0f / 60.0f;
    std::string ActiveCameraLabel     {};
    Frontier::GeometricRaster::WorldRenderEngine MainRenderEngine =
        Frontier::GeometricRaster::WorldRenderEngine::SurfelGi;
    Frontier::GeometricRaster::WorldRenderEngine ActiveHmiRenderEngine =
        Frontier::GeometricRaster::WorldRenderEngine::SurfelGi;
};

struct HmiRayHitResult
{
    bool        HitScreen     = false;
    float       U             = 0.0f;
    float       V             = 0.0f;
    HmiButtonId HoveredButton = HmiButtonId::None;
    Frontier::Components::Instrumentation::HmiTouchCommand HoveredCommand =
        Frontier::Components::Instrumentation::HmiTouchCommand::None;
};

// Owns the 4 packed cockpit RGBA8 display buffers (TabletHMI, RPM Cluster, Windshield Glass HUD, On-Screen HUD)
class VehicleCockpitInstrumentation
{
public:
    static constexpr uint32_t HmiWidthPx =
        Frontier::Components::Instrumentation::CenterConsoleHmiEncoder::DefaultWidthPx;
    static constexpr uint32_t HmiHeightPx =
        Frontier::Components::Instrumentation::CenterConsoleHmiEncoder::DefaultHeightPx;
    static constexpr uint32_t HmiFeedWidthPx     = 320u;
    static constexpr uint32_t HmiFeedHeightPx    = 180u;
    static constexpr uint32_t ClusterWidthPx =
        Frontier::Components::Instrumentation::InstrumentClusterEncoder::DefaultWidthPx;
    static constexpr uint32_t ClusterHeightPx =
        Frontier::Components::Instrumentation::InstrumentClusterEncoder::DefaultHeightPx;
    static constexpr uint32_t WindshieldWidthPx  = 512u;
    static constexpr uint32_t WindshieldHeightPx = 256u;
    static constexpr uint32_t OverlayWidthPx     = 640u;
    static constexpr uint32_t OverlayHeightPx    = 360u;

    VehicleCockpitInstrumentation();

    [[nodiscard]] static const char* FeedModeShortLabel(HmiCameraFeedMode Mode) noexcept;
    [[nodiscard]] static const char* RenderEngineShortLabel(Frontier::GeometricRaster::WorldRenderEngine Engine) noexcept;
    [[nodiscard]] static Frontier::GeometricRaster::WorldRenderEngine ResolveHmiRenderEngine(
        Frontier::GeometricRaster::WorldRenderEngine MainEngine,
        HmiEngineSyncMode                            SyncMode) noexcept;

    // Build camera basis for the secondary VulkanWorldRenderSequence feeding the HMI screen
    [[nodiscard]] static Frontier::GeometricRaster::PerspectiveCameraBasis BuildHmiFeedCamera(
        const Frontier::Mathematics::Axis3D& VehiclePosWorld,
        float                                VehicleYawDeg,
        HmiCameraFeedMode                    FeedMode) noexcept;

    [[nodiscard]] Frontier::GeometricRaster::PerspectiveCameraBasis BuildPageAwareHmiFeedCamera(
        const Frontier::Mathematics::Axis3D& VehiclePosWorld,
        float                                VehicleYawDeg,
        HmiCameraFeedMode                    FallbackFeedMode) const noexcept;

    [[nodiscard]] bool QueryAuxiliaryFeedRequired() const noexcept;

    // Transform local cockpit display anchors into live world-space specs for VulkanWorldRenderSequence
    [[nodiscard]] std::array<Frontier::GeometricRaster::CockpitDisplaySurfaceSpec, 4u> BuildWorldDisplaySpecs(
        const Frontier::Mathematics::Axis3D& VehiclePosWorld,
        float                                VehicleYawDeg,
        const HmiControlPanel&               HmiPanel,
        bool                                 IncludeInCarDisplays) const noexcept;

    // Exact 3D ray-plane intersection from main viewport cursor (NormX, NormY in [0..1]) against center-console TabletHMI
    [[nodiscard]] HmiRayHitResult EvaluateHmiRayHit(
        const Frontier::GeometricRaster::PerspectiveCameraBasis& MainCamera,
        float                                                    CursorNormX,
        float                                                    CursorNormY,
        const Frontier::Mathematics::Axis3D&                     VehiclePosWorld,
        float                                                    VehicleYawDeg) const noexcept;

    HmiCommandSyncDirective DispatchHmiTouchCommand(
        Frontier::Components::Instrumentation::HmiTouchCommand Command,
        HmiControlPanel&                                       InOutPanel) noexcept;

    void ReplayClusterBootSequence() noexcept;
    void SkipClusterBootSequence() noexcept;
    void CycleClusterTheme(bool ReplayBoot = true) noexcept;
    void SelectClusterTheme(
        Frontier::Components::Instrumentation::ClusterDesignTheme Theme,
        bool                                                      ReplayBoot = true) noexcept;
    void SelectHmiPage(Frontier::Components::Instrumentation::HmiPageCategory Page) noexcept;
    void OrbitAuxiliaryVehicleView(float DeltaYawRad, float DeltaPitchRad) noexcept;

    [[nodiscard]] const Frontier::Components::Instrumentation::HmiInteractiveConfiguration& InspectHmiConfiguration() const noexcept;
    [[nodiscard]] Frontier::Components::Instrumentation::HmiInteractiveConfiguration& AccessHmiConfiguration() noexcept;

    // Rasterize all 4 automotive displays + blit live 2nd-engine RGBA8 frame into WorldSceneSpecification buffer
    void PublishCockpitDisplaysToScene(
        Frontier::GeometricRaster::WorldSceneSpecification& Scene,
        const CockpitTelemetryReading&                      Telemetry,
        const HmiControlPanel&                              HmiPanel,
        const std::vector<uint8_t>&                         HmiFeedRgba8,
        uint32_t                                            HmiFeedW,
        uint32_t                                            HmiFeedH,
        const Frontier::Mathematics::Axis3D&                VehiclePosWorld,
        float                                               VehicleYawDeg,
        bool                                                IncludeInCarDisplays);

private:
    void RenderHmiCanvas(
        uint32_t*                                                       Dst,
        const Frontier::Components::Instrumentation::VehicleInstrumentReading& InstrumentReading,
        const HmiControlPanel&                                          Panel,
        const std::vector<uint8_t>&                                     FeedRgba8,
        uint32_t                                                        FeedW,
        uint32_t                                                        FeedH);

    void RenderClusterCanvas(
        uint32_t*                                                       Dst,
        const Frontier::Components::Instrumentation::VehicleInstrumentReading& InstrumentReading);

    void RenderWindshieldHudCanvas(
        uint32_t*                      Dst,
        const CockpitTelemetryReading& T) const;

    void RenderOnScreenOverlayCanvas(
        uint32_t*                      Dst,
        const CockpitTelemetryReading& T) const;

    [[nodiscard]] bool QueryLiveTabletAnimationActive() const noexcept;

    VehicleCockpitAnchorLayout                                             Layout_             {};
    Frontier::Components::Instrumentation::CenterConsoleHmiEncoder         HmiEncoder_         {};
    Frontier::Components::Instrumentation::InstrumentClusterEncoder        ClusterEncoder_     {};
    Frontier::Components::Instrumentation::InstrumentPrimitiveBuffer       HmiPrimitiveBuffer_ {};
    Frontier::Components::Instrumentation::InstrumentPrimitiveBuffer       ClusterBuffer_      {};
    Frontier::Components::Instrumentation::ProceduralTypefaceSheet         TabletTypeface_     {};
    Frontier::Components::Instrumentation::ProceduralTypefaceSheet         ClusterTypeface_    {};
    Frontier::Components::Instrumentation::HmiInteractiveConfiguration     HmiConfiguration_   {};
    std::vector<float>                                                     RasterScratch_      {};

    uint32_t       HmiOffset_            = 0u;
    uint32_t       ClusterOffset_        = 0u;
    uint32_t       WindOffset_           = 0u;
    uint32_t       OverlayOffset_        = 0u;
    uint32_t       TotalTexels_          = 0u;
    uint64_t       AtlasGen_             = 1ull;
    uint64_t       LastTabletSig_        = 0ull;
    uint64_t       LastClusterSig_       = 0ull;
    uint64_t       LastHudSig_           = 0ull;
    uint64_t       LastTelemetrySig_     = 0ull;
    const uint8_t* LastFeedPtr_          = nullptr;
    uint32_t       LastFeedW_            = 0u;
    uint32_t       LastFeedH_            = 0u;
    double         LastTabletClockSec_   = -100.0;
    double         LastClusterClockSec_  = -100.0;
    double         LastHudClockSec_      = -100.0;
    double         LastTimelineClockSec_ = -1.0;
};

} // namespace AutoSpace
