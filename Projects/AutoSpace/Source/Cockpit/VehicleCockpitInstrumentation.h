/*============================================================================================================================================
                                                VEHICLECOCKPITINSTRUMENTATION.H
============================================================================================================================================*/
// 🚘 Native C++20 + Vulkan .slang automotive cockpit displays:
//    - Slot 0: Center-Console Android 14 Material You Tablet HMI (14 apps incl. Messenger, 3D Car Customizer, 3D Arcade, Live Camera)
//    - Slot 1: Recessed Dashboard Instrument Cluster (5 switchable RPM Cluster Editor designs + bespoke 4s OS boot & TTF SDF fonts)
//    - Slot 2: Optical Windshield Glass HUD (preserved)
//    - Slot 3: On-Screen Overlay HUD (preserved)

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Instrumentation/CenterConsoleHmiEncoder.h"
#include "Engine/Components/Instrumentation/InstrumentClusterEncoder.h"
#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"
#include "Engine/Components/Instrumentation/InstrumentPrimitiveSoftwareRasterizer.h"
#include "Engine/Components/Instrumentation/VehicleInstrumentReading.h"
#include "Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.h"
#include "Engine/Mathematics/CoordinateSpace.h"
#include "Engine/SimulationSpace/PhysicsSpace/VehicleDynamicsSolver.h"
#include "Source/Geometry/StudioProceduralSurface.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Frontier::GeometricRaster
{
class VulkanWorldRenderSequence;
}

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

// Legacy clickable button identifiers kept for CLI --hmi-click compatibility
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
    HmiCameraFeedMode FeedMode               = HmiCameraFeedMode::RearBackupCam;
    HmiEngineSyncMode EngineMode             = HmiEngineSyncMode::SyncToMain;
    bool              WindshieldHudEnabled   = true;
    bool              OnScreenHudEnabled     = true;
    HmiButtonId       HoveredButton          = HmiButtonId::None;
    HmiButtonId       LastClickedButton      = HmiButtonId::None;
    float             ClickFlashSeconds      = 0.0f;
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
    float       LateralAccelG         = 0.0f;
    float       LongitudinalAccelG    = 0.0f;
    float       RearSlipRatio         = 0.0f;
    float       WheelSlipRatios[4]    { 0.0f, 0.0f, 0.0f, 0.0f };
    float       DeltaTimeSeconds      = 1.0f / 60.0f;
    bool        StabilityAssistOn     = true;
    bool        AutomaticTransmission = true;
    bool        AbsActive             = false;
    bool        InteriorViewActive    = false;
    std::string ActiveCameraLabel     {};
    Frontier::GeometricRaster::WorldRenderEngine MainRenderEngine =
        Frontier::GeometricRaster::WorldRenderEngine::SurfelGi;
    Frontier::GeometricRaster::WorldRenderEngine ActiveHmiRenderEngine =
        Frontier::GeometricRaster::WorldRenderEngine::SurfelGi;
};

struct HmiRayHitResult
{
    bool                                               HitScreen     = false;
    float                                              U             = 0.0f;
    float                                              V             = 0.0f;
    HmiButtonId                                        HoveredButton = HmiButtonId::None;
    Frontier::Components::Instrumentation::HmiTouchCommand TouchCommand =
        Frontier::Components::Instrumentation::HmiTouchCommand::None;
};

// Vehicle-side state sync deltas emitted when the driver clicks interactive controls on the 3D Tablet HMI
struct HmiVehicleSyncDelta
{
    bool StabilityAssistChanged = false;
    bool StabilityAssistEnabled = true;
    bool WindshieldHudChanged   = false;
    bool WindshieldHudEnabled   = true;
    bool CameraFeedChanged      = false;
    HmiCameraFeedMode NewFeedMode = HmiCameraFeedMode::RearBackupCam;
};

// Owns the 4 packed cockpit RGBA8 display buffers:
//   Slot 0 (1280x720) = Android 14 Material You Tablet HMI (CenterConsoleHmiEncoder -> Vulkan .slang GPU or C++20 fallback)
//   Slot 1 (1280x480) = RPM Cluster Editor Digital Cluster (InstrumentClusterEncoder -> Vulkan .slang GPU or C++20 fallback)
//   Slot 2 (512x256)  = Optical Windshield Glass HUD (preserved)
//   Slot 3 (640x360)  = On-Screen Overlay HUD (preserved)
class VehicleCockpitInstrumentation
{
public:
    static constexpr uint32_t HmiWidthPx         = Frontier::Components::Instrumentation::CenterConsoleHmiEncoder::DefaultWidthPx;   // 1280
    static constexpr uint32_t HmiHeightPx        = Frontier::Components::Instrumentation::CenterConsoleHmiEncoder::DefaultHeightPx;  // 720
    static constexpr uint32_t HmiFeedWidthPx     = 304u;
    static constexpr uint32_t HmiFeedHeightPx    = 216u;
    static constexpr uint32_t ClusterWidthPx     = Frontier::Components::Instrumentation::InstrumentClusterEncoder::DefaultWidthPx;  // 1280
    static constexpr uint32_t ClusterHeightPx    = Frontier::Components::Instrumentation::InstrumentClusterEncoder::DefaultHeightPx; // 480
    static constexpr uint32_t WindshieldWidthPx  = 512u;
    static constexpr uint32_t WindshieldHeightPx = 256u;
    static constexpr uint32_t OverlayWidthPx     = 640u;
    static constexpr uint32_t OverlayHeightPx    = 360u;

    VehicleCockpitInstrumentation();

    // Configure repository root so .ttf SDF fonts (Workbench/Fonts/*.ttf) and ControlVehicle .face studio meshes load from any cwd
    void ConfigureRepositoryRoot(const std::filesystem::path& RepositoryRoot);

    [[nodiscard]] static const char* FeedModeShortLabel(HmiCameraFeedMode Mode) noexcept;
    [[nodiscard]] static const char* RenderEngineShortLabel(Frontier::GeometricRaster::WorldRenderEngine Engine) noexcept;
    [[nodiscard]] static const char* ClusterThemeShortLabel(Frontier::Components::Instrumentation::ClusterDesignTheme Theme) noexcept;
    [[nodiscard]] static const char* HmiPageShortLabel(Frontier::Components::Instrumentation::HmiPageCategory Page) noexcept;
    [[nodiscard]] static Frontier::GeometricRaster::WorldRenderEngine ResolveHmiRenderEngine(
        Frontier::GeometricRaster::WorldRenderEngine MainEngine,
        HmiEngineSyncMode                            SyncMode) noexcept;

    // Build camera basis for the secondary VulkanWorldRenderSequence feeding the HMI CameraTelemetry screen
    [[nodiscard]] static Frontier::GeometricRaster::PerspectiveCameraBasis BuildHmiFeedCamera(
        const Frontier::Mathematics::Axis3D& VehiclePosWorld,
        float                                VehicleYawDeg,
        HmiCameraFeedMode                    FeedMode) noexcept;

    // Transform local cockpit display anchors into live world-space specs for VulkanWorldRenderSequence
    [[nodiscard]] std::array<Frontier::GeometricRaster::CockpitDisplaySurfaceSpec, 4u> BuildWorldDisplaySpecs(
        const Frontier::Mathematics::Axis3D& VehiclePosWorld,
        float                                VehicleYawDeg,
        const HmiControlPanel&               HmiPanel,
        bool                                 IncludeInCarDisplays) const noexcept;

    // Exact 3D ray-plane intersection from main viewport cursor (NormX, NormY in [0..1]) against center-console Tablet HMI
    [[nodiscard]] HmiRayHitResult EvaluateHmiRayHit(
        const Frontier::GeometricRaster::PerspectiveCameraBasis& MainCamera,
        float                                                    CursorNormX,
        float                                                    CursorNormY,
        const Frontier::Mathematics::Axis3D&                     VehiclePosWorld,
        float                                                    VehicleYawDeg) const noexcept;

    // Update live hover highlight on the Tablet HMI touchscreen
    void SetHoveredTouchCommand(Frontier::Components::Instrumentation::HmiTouchCommand Command) noexcept;

    // Dispatch a resolved Tablet HMI touch command (returns vehicle sync deltas for AutoSpace physics/HUD)
    [[nodiscard]] HmiVehicleSyncDelta ApplyHmiTouchCommand(
        Frontier::Components::Instrumentation::HmiTouchCommand Command) noexcept;

    // Interactive left-drag turntable orbit on the 3D ControlVehicle viewport inside Home / Car Customizer
    void ApplyHmiStudioDrag(float DeltaU, float DeltaV) noexcept;

    // Direct cockpit instrumentation controls (keyboard shortcuts & CLI flags)
    void SetClusterTheme(Frontier::Components::Instrumentation::ClusterDesignTheme Theme, bool TriggerBoot = false) noexcept;
    void CycleClusterTheme(bool TriggerBoot = false) noexcept;
    void TriggerClusterBootSequence() noexcept;
    void SetHmiPage(Frontier::Components::Instrumentation::HmiPageCategory Page) noexcept;
    void CycleQuickHmiPage() noexcept;
    void CycleClusterTypeface();

    [[nodiscard]] Frontier::Components::Instrumentation::ClusterDesignTheme QueryClusterTheme() const noexcept
    {
        return HmiConfig_.ClusterTheme;
    }
    [[nodiscard]] Frontier::Components::Instrumentation::HmiPageCategory QueryHmiPage() const noexcept
    {
        return HmiConfig_.ActivePage;
    }
    [[nodiscard]] bool QueryCameraFeedActive() const noexcept
    {
        return HmiConfig_.ActivePage == Frontier::Components::Instrumentation::HmiPageCategory::CameraTelemetry;
    }
    [[nodiscard]] bool QueryStudioViewportActive() const noexcept
    {
        return HmiConfig_.ActivePage == Frontier::Components::Instrumentation::HmiPageCategory::AppLauncherHome ||
               HmiConfig_.ActivePage == Frontier::Components::Instrumentation::HmiPageCategory::VehicleCustomizerApp ||
               HmiConfig_.ActivePage == Frontier::Components::Instrumentation::HmiPageCategory::VehicleDynamics ||
               HmiConfig_.ActivePage == Frontier::Components::Instrumentation::HmiPageCategory::CameraTelemetry ||
               HmiConfig_.ActivePage == Frontier::Components::Instrumentation::HmiPageCategory::ArcadeRacerApp ||
               HmiConfig_.ActivePage == Frontier::Components::Instrumentation::HmiPageCategory::VehicleSensorsApp ||
               HmiConfig_.ActivePage == Frontier::Components::Instrumentation::HmiPageCategory::TyreDiagnosticsApp;
    }
    [[nodiscard]] std::string_view QueryClusterTypefaceLabel() const noexcept
    {
        return ClusterTypeface_.InspectActiveTypefaceLabel();
    }
    [[nodiscard]] const Frontier::Components::Instrumentation::HmiInteractiveConfiguration& InspectHmiConfig() const noexcept
    {
        return HmiConfig_;
    }

    // Encode Tablet HMI (Slot 0) & RPM Cluster (Slot 1) via C++20 encoders and rasterize via Vulkan .slang GPU
    // (when OptionalGpuRenderer is ready) with seamless exact C++20 software fallback; preserves Slots 2 & 3 verbatim.
    void PublishCockpitDisplaysToScene(
        Frontier::GeometricRaster::WorldSceneSpecification&  Scene,
        const CockpitTelemetryReading&                       Telemetry,
        const HmiControlPanel&                               HmiPanel,
        const std::vector<uint8_t>&                          HmiFeedRgba8,
        uint32_t                                             HmiFeedW,
        uint32_t                                             HmiFeedH,
        const Frontier::Mathematics::Axis3D&                 VehiclePosWorld,
        float                                                VehicleYawDeg,
        bool                                                 IncludeInCarDisplays,
        Frontier::GeometricRaster::VulkanWorldRenderSequence* OptionalGpuRenderer = nullptr);

private:
    void LoadClusterTypefaceByIndex(uint32_t FontIndex);
    void EnsureStudioAssetsLoaded();
    [[nodiscard]] Frontier::Components::Instrumentation::VehicleInstrumentReading BuildInstrumentReading(
        const CockpitTelemetryReading& Telemetry) const noexcept;

    void RenderWindshieldHudCanvas(
        uint32_t*                      Dst,
        const CockpitTelemetryReading& T) const;

    void RenderOnScreenOverlayCanvas(
        uint32_t*                      Dst,
        const CockpitTelemetryReading& T) const;

    VehicleCockpitAnchorLayout  Layout_        {};
    std::filesystem::path       RepositoryRoot_ {};
    uint32_t                    HmiOffset_     = 0u;
    uint32_t                    ClusterOffset_ = 0u;
    uint32_t                    WindOffset_    = 0u;
    uint32_t                    OverlayOffset_ = 0u;
    uint32_t                    TotalTexels_   = 0u;
    uint64_t                    AtlasGen_      = 1ull;

    // Native C++20 Instrumentation Encoders (exact parity with WebGL2 TabletHmi.html & ClusterEditor.html)
    Frontier::Components::Instrumentation::CenterConsoleHmiEncoder     HmiEncoder_        {};
    Frontier::Components::Instrumentation::InstrumentClusterEncoder    ClusterEncoder_    {};
    Frontier::Components::Instrumentation::InstrumentPrimitiveBuffer   HmiPrimitives_     {};
    Frontier::Components::Instrumentation::InstrumentPrimitiveBuffer   ClusterPrimitives_ {};
    Frontier::Components::Instrumentation::ProceduralTypefaceSheet     HmiTypeface_       {};
    Frontier::Components::Instrumentation::ProceduralTypefaceSheet     ClusterTypeface_   {};
    Frontier::Components::Instrumentation::HmiInteractiveConfiguration HmiConfig_         {};
    Frontier::Components::Instrumentation::VehicleStudioAssets         StudioAssets_      {};
    bool                                                               StudioLoadTried_   = false;
    uint32_t                                                           ClusterFontIndex_  = 0u;
    double                                                             ElapsedSeconds_    = 0.0;
    float                                                              LastSpeedKph_      = 0.0f;
    float                                                              LastYawDeg_        = 0.0f;
    std::array<float, 4u>                                              WheelBrakeTempC_   { 42.0f, 42.0f, 38.0f, 38.0f };
    std::array<float, 4u>                                              WheelTreadTempC_   { 48.0f, 48.0f, 46.0f, 46.0f };
    std::vector<uint8_t>                                               StudioScratchRgba8_ {};
    std::vector<uint8_t>                                               FlippedFeedRgba8_   {};
    double                                                             LastStudioClockSec_ = -100.0;
    uint64_t                                                           LastStudioSig_      = 0ull;
    bool                                                               InteractiveDirty_   = true;

    uint64_t                    LastInteractiveSig_ = 0ull;
    uint64_t                    LastTelemetrySig_   = 0ull;
    const uint8_t*              LastFeedPtr_        = nullptr;
    double                      LastRasterClockSec_ = -100.0;
};

} // namespace AutoSpace
