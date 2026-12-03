/*============================================================================================================================================
                                                     COCKPITSURFACEREGISTER.H
============================================================================================================================================*/
// 🧩 Post-world 3D cockpit surface projection register & collimated windshield virtual-image basis (zero GlobalIllumination coupling)

#pragma once

#include <array>
#include <cstdint>

namespace Frontier::GeometricRaster::Instrumentation
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class CockpitSurfaceOrdinal : uint8_t
{
    WindshieldOpticalHud   = 0u,
    InstrumentCluster      = 1u,
    CenterConsoleHmi       = 2u,
    DashboardWidgetDisplay = 3u,
    Count                  = 4u,
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct SpatialVector3D
{
    float X = 0.0f; // [m]
    float Y = 0.0f; // [m]
    float Z = 0.0f; // [m]
};

struct LocalCockpitSurfaceMount
{
    SpatialVector3D OriginLocal                {};     // [m] - Bottom-left corner in RH Z-up vehicle local space (+X fwd, +Y left, +Z up)
    SpatialVector3D RightAxisLocal             {};     // [-] - Unit right vector along display u in [0..1]
    SpatialVector3D UpAxisLocal                {};     // [-] - Unit up vector along display v in [0..1]
    float           PhysicalWidthMeters        = 0.36f;// [m]
    float           PhysicalHeightMeters       = 0.16f;// [m]
    float           LuminanceGain              = 1.25f;// [-]
    float           CollimatedDistanceMeters   = 2.20f;// [m] - Virtual focal distance ahead of driver eye (Windshield HUD)
    float           CollimatedSpanScale        = 1.85f;// [-] - Collimated virtual image width scale relative to aperture
    bool            CollimatedOpticalCombiner  = false;
    bool            SurfaceEnabled             = true;
};

struct alignas(16) GpuCockpitSurfaceDescriptorStd140
{
    float    OriginLuminanceGain[4]    {}; // xyz = WorldOrigin [m], w = LuminanceGain
    float    RightAxisWidthMeters[4]   {}; // xyz = RightAxisWorld, w = WidthMeters
    float    UpAxisHeightMeters[4]     {}; // xyz = UpAxisWorld,    w = HeightMeters
    float    VirtualPlaneOriginDist[4] {}; // xyz = CollimatedVirtualCenter [m], w = SpanScale
    float    TouchCursorPacked[4]      {}; // xy  = TouchUV [0..1], z = HoverActive, w = PressPulse
    uint32_t SurfaceModePacked[4]      {}; // x   = Ordinal, y = CollimatedOptical, z = Enabled, w = Reserved
};
static_assert(sizeof(GpuCockpitSurfaceDescriptorStd140) == 96u, "GpuCockpitSurfaceDescriptorStd140 must equal 96 bytes.");

struct CockpitRayTouchResult
{
    bool                  SurfaceHit   = false;
    CockpitSurfaceOrdinal HitSurface   = CockpitSurfaceOrdinal::CenterConsoleHmi;
    float                 NormalizedU  = 0.0f; // [0..1] left to right
    float                 NormalizedV  = 0.0f; // [0..1] top to bottom
    float                 HitDistanceM = 0.0f; // [m]
};

//------------------------------------------------------------------------------------------------------------------------
//                                                COCKPIT SURFACE REGISTER
//------------------------------------------------------------------------------------------------------------------------

class CockpitSurfaceRegister
{
public:
    void ConfigureControlVehicleDefaults() noexcept;

    void AssignSurfaceEnabled(CockpitSurfaceOrdinal Ordinal, bool Enabled) noexcept;
    void AssignHmiTouchFeedback(float NormalizedU, float NormalizedV, bool HoverActive, float PressPulse01) noexcept;

    [[nodiscard]] std::array<GpuCockpitSurfaceDescriptorStd140, 4u> ConstructWorldSurfaceDescriptors(
        const SpatialVector3D& VehiclePositionWorld,
        float                  VehicleYawRadians,
        const SpatialVector3D& DriverEyeWorld) const noexcept;

    [[nodiscard]] CockpitRayTouchResult EvaluateTouchRayIntersection(
        const SpatialVector3D& RayOriginWorld,
        const SpatialVector3D& RayDirectionWorld,
        const SpatialVector3D& VehiclePositionWorld,
        float                  VehicleYawRadians) const noexcept;

private:
    std::array<LocalCockpitSurfaceMount, 4u> Mounts_      {};
    float                                    TouchU_      = 0.5f;
    float                                    TouchV_      = 0.5f;
    bool                                     HoverActive_ = false;
    float                                    PressPulse_  = 0.0f;
};

} // namespace Frontier::GeometricRaster::Instrumentation
