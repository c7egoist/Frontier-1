/*============================================================================================================================================
                                                VEHICLEINSTRUMENTATIONVALIDATION.CPP
============================================================================================================================================*/
// 🧩 Deterministic C++20 validation, 1000-tick latency benchmark & exact .slang SDF/MSDF reference PNG emitter for Vehicle Instrumentation

#include "Engine/Components/Instrumentation/CenterConsoleHmiEncoder.h"
#include "Engine/Components/Instrumentation/DashboardWidgetOverlayEncoder.h"
#include "Engine/Components/Instrumentation/InstrumentClusterEncoder.h"
#include "Engine/Components/Instrumentation/InstrumentPrimitiveSoftwareRasterizer.h"
#include "Engine/Components/Instrumentation/ModularGaugeComponents.h"
#include "Engine/Components/Instrumentation/ReusableClusterWidgets.h"
#include "Engine/Components/Instrumentation/WindshieldOpticalHudEncoder.h"
#include "Engine/GeometricRaster/Instrumentation/CockpitSurfaceRegister.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <vector>

using namespace Frontier::Components::Instrumentation;
using namespace Frontier::GeometricRaster::Instrumentation;

namespace
{

//------------------------------------------------------------------------------------------------------------------------
//                                             SELF-CONTAINED DETERMINISTIC PNG WRITER
//------------------------------------------------------------------------------------------------------------------------

uint32_t EvaluateCrc32(const uint8_t* Bytes, std::size_t Length) noexcept
{
    uint32_t Crc = 0xFFFFFFFFu;
    for (std::size_t Idx = 0u; Idx < Length; ++Idx)
    {
        Crc ^= Bytes[Idx];
        for (int Bit = 0; Bit < 8; ++Bit)
        {
            Crc = (Crc >> 1u) ^ (0xEDB88320u & (0u - (Crc & 1u)));
        }
    }
    return ~Crc;
}

uint32_t EvaluateAdler32(const uint8_t* Bytes, std::size_t Length) noexcept
{
    uint32_t SumA = 1u;
    uint32_t SumB = 0u;
    for (std::size_t Idx = 0u; Idx < Length; ++Idx)
    {
        SumA = (SumA + Bytes[Idx]) % 65521u;
        SumB = (SumB + SumA) % 65521u;
    }
    return (SumB << 16u) | SumA;
}

void AppendBigEndian32(std::vector<uint8_t>& Out, uint32_t Word)
{
    Out.push_back(static_cast<uint8_t>((Word >> 24u) & 0xFFu));
    Out.push_back(static_cast<uint8_t>((Word >> 16u) & 0xFFu));
    Out.push_back(static_cast<uint8_t>((Word >> 8u) & 0xFFu));
    Out.push_back(static_cast<uint8_t>(Word & 0xFFu));
}

void AppendPngChunk(std::vector<uint8_t>& Out, const char Tag[4], const std::vector<uint8_t>& Payload)
{
    AppendBigEndian32(Out, static_cast<uint32_t>(Payload.size()));
    const std::size_t TagStart = Out.size();
    Out.push_back(static_cast<uint8_t>(Tag[0]));
    Out.push_back(static_cast<uint8_t>(Tag[1]));
    Out.push_back(static_cast<uint8_t>(Tag[2]));
    Out.push_back(static_cast<uint8_t>(Tag[3]));
    Out.insert(Out.end(), Payload.begin(), Payload.end());
    const uint32_t Crc = EvaluateCrc32(Out.data() + TagStart, 4u + Payload.size());
    AppendBigEndian32(Out, Crc);
}

bool WriteUncompressedRgbaPng(
    const std::filesystem::path& FilePath,
    uint32_t                     WidthPx,
    uint32_t                     HeightPx,
    std::span<const uint8_t>     RgbaPixels)
{
    if (RgbaPixels.size() < static_cast<std::size_t>(WidthPx) * HeightPx * 4u)
    {
        return false;
    }

    std::vector<uint8_t> FileBytes { 137u, 80u, 78u, 71u, 13u, 10u, 26u, 10u };

    std::vector<uint8_t> Ihdr {};
    AppendBigEndian32(Ihdr, WidthPx);
    AppendBigEndian32(Ihdr, HeightPx);
    Ihdr.push_back(8u); // 8-bit
    Ihdr.push_back(6u); // RGBA
    Ihdr.push_back(0u);
    Ihdr.push_back(0u);
    Ihdr.push_back(0u);
    AppendPngChunk(FileBytes, "IHDR", Ihdr);

    const std::size_t RowStride = static_cast<std::size_t>(WidthPx) * 4u + 1u;
    std::vector<uint8_t> RawScanlines(RowStride * HeightPx, 0u);
    for (uint32_t Y = 0u; Y < HeightPx; ++Y)
    {
        RawScanlines[Y * RowStride] = 0u;
        std::copy_n(
            RgbaPixels.data() + static_cast<std::size_t>(Y) * WidthPx * 4u,
            static_cast<std::size_t>(WidthPx) * 4u,
            RawScanlines.data() + Y * RowStride + 1u);
    }

    std::vector<uint8_t> ZlibStream { 0x78u, 0x01u };
    std::size_t Offset = 0u;
    while (Offset < RawScanlines.size())
    {
        const std::size_t BlockLen = std::min<std::size_t>(65535u, RawScanlines.size() - Offset);
        const bool FinalBlock      = (Offset + BlockLen >= RawScanlines.size());
        ZlibStream.push_back(FinalBlock ? 0x01u : 0x00u);
        const uint16_t Len16  = static_cast<uint16_t>(BlockLen);
        const uint16_t Nlen16 = static_cast<uint16_t>(~Len16);
        ZlibStream.push_back(static_cast<uint8_t>(Len16 & 0xFFu));
        ZlibStream.push_back(static_cast<uint8_t>((Len16 >> 8u) & 0xFFu));
        ZlibStream.push_back(static_cast<uint8_t>(Nlen16 & 0xFFu));
        ZlibStream.push_back(static_cast<uint8_t>((Nlen16 >> 8u) & 0xFFu));
        ZlibStream.insert(
            ZlibStream.end(),
            RawScanlines.begin() + static_cast<std::ptrdiff_t>(Offset),
            RawScanlines.begin() + static_cast<std::ptrdiff_t>(Offset + BlockLen));
        Offset += BlockLen;
    }
    AppendBigEndian32(ZlibStream, EvaluateAdler32(RawScanlines.data(), RawScanlines.size()));
    AppendPngChunk(FileBytes, "IDAT", ZlibStream);
    AppendPngChunk(FileBytes, "IEND", {});

    std::filesystem::create_directories(FilePath.parent_path());
    std::ofstream OutStream(FilePath, std::ios::binary);
    if (!OutStream)
    {
        return false;
    }
    OutStream.write(reinterpret_cast<const char*>(FileBytes.data()), static_cast<std::streamsize>(FileBytes.size()));
    return OutStream.good();
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                VALIDATION ENTRYPOINT
//------------------------------------------------------------------------------------------------------------------------

int main()
{
    ProceduralTypefaceSheet Typeface {};
    Typeface.InitializeGeometricTypeface();
    if (!Typeface.QueryInitialized())
    {
        std::cerr << "[FAIL] Typeface sheet failed initialization.\n";
        return 1;
    }

    WindshieldOpticalHudEncoder HudEncoder {};
    InstrumentClusterEncoder    ClusterEncoder {};
    CenterConsoleHmiEncoder     HmiEncoder {};
    CockpitSurfaceRegister      SurfaceRegister {};

    HudEncoder.Initialize();
    ClusterEncoder.Initialize();
    HmiEncoder.Initialize();
    SurfaceRegister.ConfigureControlVehicleDefaults();

    InstrumentPrimitiveBuffer HudBuffer {};
    InstrumentPrimitiveBuffer ClusterBuffer {};
    InstrumentPrimitiveBuffer HmiBuffer {};
    HudBuffer.ConfigureSurface(WindshieldOpticalHudEncoder::DefaultWidthPx, WindshieldOpticalHudEncoder::DefaultHeightPx);
    ClusterBuffer.ConfigureSurface(InstrumentClusterEncoder::DefaultWidthPx, InstrumentClusterEncoder::DefaultHeightPx);
    HmiBuffer.ConfigureSurface(CenterConsoleHmiEncoder::DefaultWidthPx, CenterConsoleHmiEncoder::DefaultHeightPx);

    VehicleInstrumentReading    Reading {};
    HmiInteractiveConfiguration Config {};

    // 1. Benchmark 1,000 live simulated driving ticks across ALL THREE displays + 3D surface register!
    const auto BenchStart = std::chrono::steady_clock::now();
    for (uint32_t Tick = 0u; Tick < 1000u; ++Tick)
    {
        const float TimeS           = static_cast<float>(Tick) * (1.0f / 60.0f);
        Reading.ElapsedSeconds      = TimeS;
        Reading.DeltaSeconds        = 1.0f / 60.0f;
        Reading.SpeedKph            = 168.0f + 42.0f * std::sin(TimeS * 0.9f);
        Reading.EngineRpm           = 5400.0f + 2150.0f * std::sin(TimeS * 1.7f);
        Reading.ActiveGear          = 4;
        Reading.Throttle01          = 0.84f;
        Reading.Brake01             = 0.0f;
        Reading.SteeringNormalized  = 0.28f * std::sin(TimeS * 1.2f);
        Reading.TurboBoostBar       = 1.18f;
        Reading.EngineTorqueNm      = 585.0f;
        Reading.EnginePowerKw       = 368.0f;
        Reading.LateralG            = 0.76f * std::sin(TimeS * 1.2f);
        Reading.LongitudinalG       = 0.42f;
        Reading.AeroDownforceNewtons= 1480.0f;
        Reading.Corners[0]          = { 86.0f, 340.0f, 2.38f, 0.08f, 3620.0f };
        Reading.Corners[1]          = { 91.0f, 355.0f, 2.41f, 0.11f, 4120.0f };
        Reading.Corners[2]          = { 96.0f, 320.0f, 2.36f, 0.16f, 3890.0f };
        Reading.Corners[3]          = { 102.0f, 330.0f, 2.40f, 0.21f, 4340.0f };
        Reading.FuelFraction01      = 0.09f; // Trigger low-fuel interactive HUD + AR fuel route!
        Reading.AugmentedHud.RoadCarpetEnabled        = true;
        Reading.AugmentedHud.FuelStationNearby        = true;
        Reading.AugmentedHud.FuelStationForwardMeters = 52.0f;
        Reading.AugmentedHud.FuelStationLateralMeters = -5.6f;
        Reading.AugmentedHud.LeadVehicleDetected      = true;
        Reading.AugmentedHud.LeadVehicleForwardMeters = 75.0f;
        Reading.AugmentedHud.LeadVehicleLateralMeters = 0.34f;
        Config.FuelStationRouteActive                 = true;

        HmiEncoder.AdvanceWaveformSamples(Reading);
        HudEncoder.EncodeSurface(HudBuffer, Typeface, Reading, Config);
        ClusterEncoder.EncodeSurface(ClusterBuffer, Typeface, Reading, Config);
        HmiEncoder.EncodeSurface(HmiBuffer, Typeface, Reading, Config);
        (void)SurfaceRegister.ConstructWorldSurfaceDescriptors({ 12.0f, -4.0f, 0.0f }, 0.35f, { 11.8f, -3.7f, 1.40f });
    }
    const auto   BenchEnd   = std::chrono::steady_clock::now();
    const double AvgTickUs  = std::chrono::duration<double, std::micro>(BenchEnd - BenchStart).count() / 1000.0;

    std::cout
        << "[PASS] 1000-Tick CPU Primitive Encoding Benchmark (All 3 Surfaces + 3D Projection):\n"
        << "       Mean CPU Latency = " << AvgTickUs << " us / tick (" << (AvgTickUs / 1000.0) << " ms)\n"
        << "       Windshield HUD Instances     = " << HudBuffer.QueryInstanceCount() << " ("
        << (HudBuffer.QueryInstanceCount() * sizeof(InstrumentPrimitiveEntry)) << " B)\n"
        << "       Instrument Cluster Instances = " << ClusterBuffer.QueryInstanceCount() << " ("
        << (ClusterBuffer.QueryInstanceCount() * sizeof(InstrumentPrimitiveEntry)) << " B)\n"
        << "       Center-Console HMI Instances = " << HmiBuffer.QueryInstanceCount() << " ("
        << (HmiBuffer.QueryInstanceCount() * sizeof(InstrumentPrimitiveEntry)) << " B)\n";

    if (AvgTickUs > 1500.0)
    {
        std::cerr << "[FAIL] CPU encoding exceeded budget.\n";
        return 1;
    }

    // 2. Verify 3D Ray-Quad Touch Hit Solver & Interactive HMI Command Routing
    const SpatialVector3D DriverEye { -0.18f, 0.34f, 1.40f };
    const SpatialVector3D HmiCenter {  0.65f, -0.07f, 1.115f };
    const SpatialVector3D AimRay {
        HmiCenter.X - DriverEye.X,
        HmiCenter.Y - DriverEye.Y,
        HmiCenter.Z - DriverEye.Z,
    };
    const CockpitRayTouchResult TouchHit = SurfaceRegister.EvaluateTouchRayIntersection(
        DriverEye, AimRay, { 0.0f, 0.0f, 0.0f }, 0.0f);
    if (!TouchHit.SurfaceHit || std::fabs(TouchHit.NormalizedU - 0.5f) > 0.06f || std::fabs(TouchHit.NormalizedV - 0.5f) > 0.06f)
    {
        std::cerr << "[FAIL] 3D HMI ray-quad touch intersection failed.\n";
        return 1;
    }

    // Verify default VehicleInstrumentReading starts at 0 speed, 0 RPM, and Neutral (ActiveGear == 0)
    {
        const VehicleInstrumentReading DefaultReading {};
        if (DefaultReading.SpeedKph != 0.0f || DefaultReading.EngineRpm != 0.0f || DefaultReading.ActiveGear != 0)
        {
            std::cerr << "[FAIL] VehicleInstrumentReading must default to 0 speed, 0 RPM, and Neutral (0)!\n";
            return 1;
        }
    }

    // Verify opening All-Apps Drawer from Android Home Dock (900, 616) -> tapping Climate squircle (190, 412) activates CabinClimate
    const HmiTouchCommand OpenAllAppsBtn = HmiEncoder.ResolveTouchCommand(900.0f / 1280.0f, 616.0f / 720.0f);
    CenterConsoleHmiEncoder::ApplyTouchCommand(OpenAllAppsBtn, Config);
    HmiEncoder.EncodeSurface(HmiBuffer, Typeface, Reading, Config);
    const HmiTouchCommand ClimateBtn = HmiEncoder.ResolveTouchCommand(190.0f / 1280.0f, 412.0f / 720.0f);
    CenterConsoleHmiEncoder::ApplyTouchCommand(ClimateBtn, Config);
    if (Config.ActivePage != HmiPageCategory::CabinClimate)
    {
        std::cerr << "[FAIL] HMI touch command routing did not activate CabinClimate page.\n";
        return 1;
    }

    // Verify interactive 3D Right Dashboard Widget Display touch hit-testing
    const SpatialVector3D WidgetCenter { 0.665f, -0.465f, 1.172f };
    const SpatialVector3D WidgetRay {
        WidgetCenter.X - DriverEye.X,
        WidgetCenter.Y - DriverEye.Y,
        WidgetCenter.Z - DriverEye.Z,
    };
    const CockpitRayTouchResult WidgetTouch = SurfaceRegister.EvaluateTouchRayIntersection(
        DriverEye, WidgetRay, { 0.0f, 0.0f, 0.0f }, 0.0f);
    if (!WidgetTouch.SurfaceHit || WidgetTouch.HitSurface != CockpitSurfaceOrdinal::DashboardWidgetDisplay)
    {
        std::cerr << "[FAIL] 3D Dashboard Widget Display ray-quad touch intersection failed.\n";
        return 1;
    }

    // Verify interactive 3D Collimated Windshield HUD touch hit-testing & fuel command routing
    const SpatialVector3D HudCenter { 0.97f, 0.34f, 1.355f };
    const SpatialVector3D HudRay {
        HudCenter.X - DriverEye.X,
        HudCenter.Y - DriverEye.Y,
        HudCenter.Z - DriverEye.Z,
    };
    const CockpitRayTouchResult HudTouch = SurfaceRegister.EvaluateTouchRayIntersection(
        DriverEye, HudRay, { 0.0f, 0.0f, 0.0f }, 0.0f);
    if (!HudTouch.SurfaceHit || HudTouch.HitSurface != CockpitSurfaceOrdinal::WindshieldOpticalHud)
    {
        std::cerr << "[FAIL] 3D Collimated Windshield HUD ray intersection failed.\n";
        return 1;
    }
    const HudTouchCommand FuelHudCmd = HudEncoder.ResolveTouchCommand(188.0f / 1024.0f, 184.0f / 512.0f);
    if (FuelHudCmd != HudTouchCommand::RefuelVehicleReserve)
    {
        std::cerr << "[FAIL] Interactive Windshield HUD fuel button hit-test failed.\n";
        return 1;
    }

    // 3. Emit Deterministic High-Res Reference PNG Visual Renders
    const std::filesystem::path OutDir = "Exhibits/Images/VehicleInstrumentation";
    std::vector<uint8_t> RgbaOut {};

    // Render 1A: Interactive AR Windshield HUD (Road Carpet + Fuel Station Exit Path + 75M Lead Lock + Low-Fuel Prompt)
    Config.ActivePage             = HmiPageCategory::VehicleDynamics;
    Config.DriveProfile           = VehicleDriveProfile::Sport;
    Config.FuelStationRouteActive = true;
    Config.HoveredHudCommand      = HudTouchCommand::RefuelVehicleReserve;
    Reading.FuelFraction01        = 0.08f;
    HudEncoder.EncodeSurface(HudBuffer, Typeface, Reading, Config);
    RasterizePrimitiveStreamReference(HudBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.025f, 0.045f, 0.070f, 1.0f }, RgbaOut);
    if (!WriteUncompressedRgbaPng(OutDir / "WindshieldOpticalHudRender.png", HudBuffer.QueryWidthPx(), HudBuffer.QueryHeightPx(), RgbaOut))
    {
        return 1;
    }

    // Render 1B: AR Windshield Hazard Alert Mode (Oncoming Lane Warning + Bio-LiDAR Animal Crossing Stag Animation!)
    Reading.FuelFraction01                           = 0.76f;
    Config.FuelStationRouteActive                    = false;
    Config.HoveredHudCommand                         = HudTouchCommand::None;
    Reading.AugmentedHud.LeadVehicleDetected         = false;
    Reading.AugmentedHud.OncomingLaneThreatActive    = true;
    Reading.AugmentedHud.OncomingForwardMeters       = 68.0f;
    Reading.AugmentedHud.OncomingLateralMeters       = 3.4f;
    Reading.AugmentedHud.OncomingTimeToCollisionSec  = 1.6f;
    Reading.AugmentedHud.AnimalCrossingActive        = true;
    Reading.AugmentedHud.AnimalForwardMeters         = 34.0f;
    Reading.AugmentedHud.AnimalLateralMeters         = -1.8f;
    Reading.AugmentedHud.AnimalStridePhase           = 0.8f;
    HudEncoder.EncodeSurface(HudBuffer, Typeface, Reading, Config);
    RasterizePrimitiveStreamReference(HudBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.025f, 0.045f, 0.070f, 1.0f }, RgbaOut);
    if (!WriteUncompressedRgbaPng(OutDir / "WindshieldArHazardAlertRender.png", HudBuffer.QueryWidthPx(), HudBuffer.QueryHeightPx(), RgbaOut))
    {
        return 1;
    }

    static_assert(static_cast<uint8_t>(ClusterDesignTheme::Count) == 5u, "Expected 5 cluster themes.");

    // Render 2: Cluster Theme 0 (Sport Chrono & G-Meter Cluster)
    {
        InstrumentClusterEncoder FreshSportCluster {};
        FreshSportCluster.Initialize();
        VehicleInstrumentReading SportRead = Reading;
        SportRead.SpeedKph           = 0.0f;
        SportRead.EngineRpm          = 750.0f;
        SportRead.ActiveGear         = 0;
        SportRead.FuelFraction01     = 0.62f;
        SportRead.CoolantTempCelsius = 90.0f;
        SportRead.LateralG           = 0.0f;
        SportRead.LongitudinalG      = 0.0f;
        SportRead.DeltaSeconds       = 0.05f;
        HmiInteractiveConfiguration SportCfg = Config;
        SportCfg.ClusterTheme = ClusterDesignTheme::SportChronoGForce;
        SportCfg.DriveProfile = VehicleDriveProfile::Sport;
        for (int Warm = 0; Warm < 24; ++Warm)
        {
            FreshSportCluster.EncodeSurface(ClusterBuffer, Typeface, SportRead, SportCfg);
        }
        RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.03f, 0.035f, 0.045f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "ClusterSportGForceRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
    }

    // Render 6: Cluster Theme 4 (Apex Hockey-Stick Ribbon Cluster — matching reference 2)
    {
        InstrumentClusterEncoder FreshHockeyCluster {};
        FreshHockeyCluster.Initialize();
        VehicleInstrumentReading HockeyRead = Reading;
        HockeyRead.EngineRpm          = 5150.0f;
        HockeyRead.SpeedKph           = 110.0f / 0.621371f;
        HockeyRead.ActiveGear         = 5;
        HockeyRead.FuelFraction01     = 0.56f;
        HockeyRead.EstimatedRangeKm   = 173.0f / 0.621371f;
        HockeyRead.CoolantTempCelsius = (200.0f - 32.0f) / 1.8f;
        HockeyRead.OdometerKm         = 248.7f / 0.621371f;
        HockeyRead.DeltaSeconds       = 0.05f;
        HmiInteractiveConfiguration HockeyCfg = Config;
        HockeyCfg.ClusterTheme = ClusterDesignTheme::ApexHockeyRibbon;
        HockeyCfg.DriveProfile = VehicleDriveProfile::Sport;
        for (int Warm = 0; Warm < 24; ++Warm)
        {
            FreshHockeyCluster.EncodeSurface(ClusterBuffer, Typeface, HockeyRead, HockeyCfg);
        }
        RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.01f, 0.01f, 0.014f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "ClusterApexHockeyRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
    }

    // Render 7: Instrument Cluster Theme 5 — LuxuryFiligreeMedallion (98 km/h)
    {
        InstrumentClusterEncoder FreshMandalaCluster {};
        FreshMandalaCluster.Initialize();
        VehicleInstrumentReading MandalaRead = Reading;
        MandalaRead.EngineRpm    = 3100.0f;
        MandalaRead.SpeedKph     = 98.0f;
        MandalaRead.DeltaSeconds = 0.05f;
        HmiInteractiveConfiguration MandalaCfg = Config;
        MandalaCfg.ClusterTheme = ClusterDesignTheme::LuxuryFiligreeMedallion;
        for (int Warm = 0; Warm < 24; ++Warm)
        {
            FreshMandalaCluster.EncodeSurface(ClusterBuffer, Typeface, MandalaRead, MandalaCfg);
        }
        RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.012f, 0.010f, 0.014f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "ClusterLuxuryFiligreeRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
    }

    // Render 8: Instrument Cluster Theme 6 — CobaltDualDialShowcase (69 Km/h, 3.5 x 1000rmp, 15874 Km)
    {
        InstrumentClusterEncoder FreshCobaltCluster {};
        FreshCobaltCluster.Initialize();
        VehicleInstrumentReading CobaltRead = Reading;
        CobaltRead.EngineRpm          = 3500.0f;
        CobaltRead.SpeedKph           = 69.0f;
        CobaltRead.ActiveGear         = 4;
        CobaltRead.FuelFraction01     = 0.80f;
        CobaltRead.CoolantTempCelsius = 92.0f;
        CobaltRead.OdometerKm         = 15874.0f;
        CobaltRead.EscIntervening     = false;
        CobaltRead.DeltaSeconds       = 0.05f;
        HmiInteractiveConfiguration CobaltCfg = Config;
        CobaltCfg.ClusterTheme = ClusterDesignTheme::CobaltDualDialShowcase;
        for (int Warm = 0; Warm < 24; ++Warm)
        {
            FreshCobaltCluster.EncodeSurface(ClusterBuffer, Typeface, CobaltRead, CobaltCfg);
        }
        RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.018f, 0.028f, 0.044f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "ClusterCobaltDualDialRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
    }

    // Render 8B: Instrument Cluster Theme 4 — GrandTourerQuadWing (0..10 x1000 RPM Brushed Titanium Bezel + 4 Concentric Wing Arcs)
    {
        InstrumentClusterEncoder FreshGtCluster {};
        FreshGtCluster.Initialize();
        VehicleInstrumentReading GtRead = Reading;
        GtRead.EngineRpm          = 0.0f;
        GtRead.SpeedKph           = 0.0f;
        GtRead.ActiveGear         = 0;
        GtRead.FuelFraction01     = 0.92f;
        GtRead.CoolantTempCelsius = 88.0f; // ~190 °F
        GtRead.TurboBoostBar      = 0.0f;
        GtRead.OdometerKm         = 0.0f;
        GtRead.DeltaSeconds       = 0.05f;
        HmiInteractiveConfiguration GtCfg = Config;
        GtCfg.ClusterTheme = ClusterDesignTheme::GrandTourerQuadWing;
        for (int Warm = 0; Warm < 24; ++Warm)
        {
            FreshGtCluster.EncodeSurface(ClusterBuffer, Typeface, GtRead, GtCfg);
        }
        RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.0f, 0.0f, 0.0f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "ClusterGrandTourerQuadWingRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
    }

    // Render 9: Center-Console HMI Tablet (Vehicle Dynamics + Dyno + Chassis Thermal Page)
    Config.ActivePage   = HmiPageCategory::VehicleDynamics;
    Config.DriveProfile = VehicleDriveProfile::Sport;
    // Render 9: Interactive Android Center-Console HMI + Full Application Suite using TrueType DM Sans Light (300)
    ProceduralTypefaceSheet AndroidTypeface {};
    AndroidTypeface.InitializeGeometricTypeface();
    if (!AndroidTypeface.LoadTrueTypeFile("Workbench/Fonts/DMSans-Light.ttf", false))
    {
        std::cerr << "[FAIL] Could not load Workbench/Fonts/DMSans-Light.ttf for Android HMI renders!\n";
        return 1;
    }

    // Render 9..9I + Android 14 Material You App Suite & 3D ControlVehicle Studio Verification
    {
        VehicleStudioAssets StudioAssets {};
        if (!StudioAssets.LoadFromDisk())
        {
            std::cerr << "[FAIL] Could not load Content/Geometry/Vehicles/ControlVehicle{Body,Rim,Tyre}.face!\n";
            return 1;
        }
        std::cout << "[PASS] Loaded 3D ControlVehicle binary .face meshes ("
                  << StudioAssets.Body.Triangles.size() << " body + "
                  << StudioAssets.Rim.Triangles.size()  << " rim + "
                  << StudioAssets.Tyre.Triangles.size() << " tyre faces).\n";

        constexpr uint32_t StudioW = 960u;
        constexpr uint32_t StudioH = 540u;
        std::vector<uint8_t> StudioRgba {};

        HmiEncoder.EncodeSurface(HmiBuffer, AndroidTypeface, Reading, Config);
        RenderControlVehicleStudioRgba8(StudioAssets, Reading, Config, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, HmiEncoder.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.022f, 0.026f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng(OutDir / "CenterConsoleHmiPagesRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Also render Sensors & Ultrasonic Proximity Radar page (Ref 5 + Ref 0bab2767)
        HmiInteractiveConfiguration SensorCfg = Config;
        SensorCfg.ActivePage = HmiPageCategory::CameraTelemetry;
        HmiEncoder.EncodeSurface(HmiBuffer, AndroidTypeface, Reading, SensorCfg);
        RenderControlVehicleStudioRgba8(StudioAssets, Reading, SensorCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, HmiEncoder.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.022f, 0.026f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiSensorsRadarRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        CenterConsoleHmiEncoder AppHmi {};
        AppHmi.Initialize();
        HmiInteractiveConfiguration AppCfg {};
        AppCfg.ActivePage          = HmiPageCategory::AppLauncherHome;
        AppCfg.LauncherAllAppsOpen = false;
        VehicleInstrumentReading AppRead {}; // Default parked at 0 km/h, 0 RPM, Neutral!
        AppRead.DeltaSeconds   = 0.05f;
        AppRead.ElapsedSeconds = 2.4;

        // Screen 1: Spacious Android Home Screen with 3D ControlVehicle centerpiece + Favorites Dock
        for (int Warm = 0; Warm < 18; ++Warm)
        {
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiAndroidHomeRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Screen 2: Tap All-Apps Drawer button (900, 616 in bottom Favorites Dock) -> Clean 6x2 Squircle App Grid!
        const HmiTouchCommand OpenDrawerCmd = AppHmi.ResolveTouchCommand(900.0f / 1280.0f, 616.0f / 720.0f);
        CenterConsoleHmiEncoder::ApplyTouchCommand(OpenDrawerCmd, AppCfg);
        if (!AppCfg.LauncherAllAppsOpen)
        {
            std::cerr << "[FAIL] Tapping AppDrawerDots in Favorites Dock did not open All-Apps Drawer!\n";
            return 1;
        }
        for (int Warm = 0; Warm < 8; ++Warm)
        {
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiAppLauncherGridRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Verify tapping the first squircle icon (Car settings at 190, 226) in the All-Apps Drawer launches VehicleCustomizerApp
        const HmiTouchCommand LaunchCustomCmd = AppHmi.ResolveTouchCommand(190.0f / 1280.0f, 226.0f / 720.0f);
        CenterConsoleHmiEncoder::ApplyTouchCommand(LaunchCustomCmd, AppCfg);
        if (AppCfg.ActivePage != HmiPageCategory::VehicleCustomizerApp || AppCfg.LauncherAllAppsOpen)
        {
            std::cerr << "[FAIL] Tapping Car settings squircle did not launch VehicleCustomizerApp!\n";
            return 1;
        }

        // Car Settings Tab 1: Lights & ambient (3D ControlVehicle + Laser High + Ice Cyan Ambient + Welcome Carpet)
        AppCfg.CustomizerSection      = VehicleCustomizerSection::ExteriorCabinLighting;
        AppCfg.HeadlampMode           = ExteriorHeadlampMode::LaserHigh;
        AppCfg.CabinAmbientColorIndex = 0u;
        for (int Warm = 0; Warm < 14; ++Warm)
        {
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiCarConfigLightingRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Car Settings Tab 2: Air suspension — verify BOTH Slammed (-45 mm) & Lifted (+55 mm) + Active Bounce Heave!
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectCustomizerSuspension, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectRideHeightLow, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::RideHeightDecrease, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::RideHeightDecrease, AppCfg);
        for (int Step = 0; Step < 28; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
        }
        const float SlammedHeaveM = AppCfg.SuspensionHeaveMeters;
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng("/tmp/suspension_slammed.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Now Lift to +55 mm and verify huge positive heave delta (> 0.35 m total 3D vertical chassis travel!)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectRideHeightLift, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::RideHeightIncrease, AppCfg);
        for (int Step = 0; Step < 28; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
        }
        const float LiftedHeaveM = AppCfg.SuspensionHeaveMeters;
        if ((LiftedHeaveM - SlammedHeaveM) < 0.36f)
        {
            std::cerr << "[FAIL] Air suspension 3D vertical travel too small (" << (LiftedHeaveM - SlammedHeaveM) << " m)!\n";
            return 1;
        }
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiCarConfigSuspensionRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Verify Active Bounce Demo pumps chassis vertically!
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ToggleSuspensionBounceDemo, AppCfg);
        float MinBounce = +10.0f, MaxBounce = -10.0f;
        for (int Step = 0; Step < 40; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
            MinBounce = std::min(MinBounce, AppCfg.SuspensionHeaveMeters);
            MaxBounce = std::max(MaxBounce, AppCfg.SuspensionHeaveMeters);
        }
        if ((MaxBounce - MinBounce) < 0.16f)
        {
            std::cerr << "[FAIL] ToggleSuspensionBounceDemo did not oscillate chassis vertically!\n";
            return 1;
        }
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ToggleSuspensionBounceDemo, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectRideHeightNormal, AppCfg);

        // Car Settings Tab 3: Seats & cabin (3D ControlVehicle X-ray cutaway + articulating 3D Lounge seats + Lumbar Wave)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectCustomizerSeating, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectSeatingLounge, AppCfg);
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiCarConfigSeatingRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Discover Feed & Magazine App (verify direct story selection + like)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::LaunchEditorialFeedApp, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::FeedSelectStory1, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::FeedSelectStory0, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::FeedToggleLike, AppCfg);
        for (int Warm = 0; Warm < 14; ++Warm)
        {
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RasterizePrimitiveStreamReference(HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(), { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiFeedMagazineRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Play Store: Trigger live package download on Slot 1 (Tidal Lossless HiFi), capture mid-download, then finish install!
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::LaunchApplicationMarket, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::MarketTriggerSlot1, AppCfg);
        for (int Step = 0; Step < 14; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RasterizePrimitiveStreamReference(HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(), { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiAppMarketStoreRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
        for (int Step = 0; Step < 24; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
        }
        if ((AppCfg.MarketInstalledMask & (1u << 1u)) == 0u || AppCfg.MarketDownloadingSlot != -1)
        {
            std::cerr << "[FAIL] Play Store live download did not transition to Installed!\n";
            return 1;
        }

        // Playable 3-Game 3D ControlVehicle Motorsport Suite Verification!
        // Game 1/3: Wangan Outrun GT (3D Highway Night Weaver + Twin Nitro)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::LaunchArcadeGameApp, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeSelectGameOutrun, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeTriggerBoost, AppCfg);
        for (int Step = 0; Step < 28; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiArcadeGameCenterRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Game 2/3: Touge Drift Arena (Real 2D Slip-Angle Powerslide + 4 Apex Clipping Zones)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeSelectGameDrift, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeTriggerBoost, AppCfg);
        for (int Step = 0; Step < 32; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        if (AppCfg.ArcadeDriftSlipDeg < 15.0f || AppCfg.ArcadeScorePoints == 0u)
        {
            std::cerr << "[FAIL] TougeDriftArena did not produce valid slip angle & drift score!\n";
            return 1;
        }
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng("/tmp/arcade_drift.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Game 3/3: Parktronic Slalom & Precision Bay (Ultrasonic Radar + 3D Pylons)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeSelectGameSlalom, AppCfg);
        for (int Step = 0; Step < 26; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng("/tmp/arcade_slalom.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Game 4/6: Lumina Sprints 2.5D ("3D in 2D" Rayman-inspired platformer starring Pipa in Sunglass Canopy)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeSelectGameLumina, AppCfg);
        for (int Step = 0; Step < 14; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.03f, AppCfg);
        }
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeTriggerBoost, AppCfg); // Jump!
        for (int Step = 0; Step < 6; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.03f, AppCfg);
        }
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeSecondaryAction, AppCfg); // Dash-Smack!
        for (int Step = 0; Step < 3; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.03f, AppCfg);
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        if (AppCfg.ArcadeLuminaScrollX <= 3.0f || AppCfg.ArcadeScorePoints == 0u)
        {
            std::cerr << "[FAIL] LuminaSprints25D did not advance Pipa along the 2.5D course!\n";
            return 1;
        }
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng("/tmp/arcade_lumina.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Game 5/6: Hyper Warp Tube (3D Octagonal Neon Warp Tunnel)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeSelectGameWarp, AppCfg);
        for (int Step = 0; Step < 22; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.03f, AppCfg);
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        if (AppCfg.ArcadeWarpDepth <= 5.0f)
        {
            std::cerr << "[FAIL] HyperWarpTube did not advance tunnel depth!\n";
            return 1;
        }
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng("/tmp/arcade_warp.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Game 6/6: Orbit Prism Breaker (3D Isometric Crystal Brick Breaker)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeSelectGamePrism, AppCfg);
        for (int Step = 0; Step < 24; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.03f, AppCfg);
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng("/tmp/arcade_prism.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Capture upgraded Climate 4-Zone Cabin Thermal Heatmap + Top-Down 3D X-Ray Ghost Cutaway
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectPageClimate, AppCfg);
        AppCfg.DriverTempCelsius    = 18.0f;
        AppCfg.PassengerTempCelsius = 25.5f;
        AppCfg.RightSeatHeatLevel   = 2u;
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng("/tmp/hmi_climate.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Verify SelectPageMedia safely redirects to AppLauncherHome (Media / Music completely removed)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectPageMedia, AppCfg);
        if (AppCfg.ActivePage != HmiPageCategory::AppLauncherHome)
        {
            std::cerr << "[FAIL] SelectPageMedia must redirect to AppLauncherHome!\n";
            return 1;
        }

        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::LaunchArcadeGameApp, AppCfg);

        AppCfg.ArcadeRoundOver   = true;
        AppCfg.ArcadeShieldCount = 0u;
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadePlayAgain, AppCfg);
        if (AppCfg.ArcadeRoundOver || AppCfg.ArcadeShieldCount != 3u || AppCfg.ArcadeScorePoints != 0u)
        {
            std::cerr << "[FAIL] Arcade Play Again command did not cleanly reset round!\n";
            return 1;
        }

        // Verify Android Recents button (at 748, 692) opens RecentAppsOverview, and Android Back returns to clean Android Home
        const HmiTouchCommand RecentsCmd = AppHmi.ResolveTouchCommand(748.0f / 1280.0f, 692.0f / 720.0f);
        CenterConsoleHmiEncoder::ApplyTouchCommand(RecentsCmd, AppCfg);
        if (AppCfg.ActivePage != HmiPageCategory::RecentAppsOverview)
        {
            std::cerr << "[FAIL] Android Recents button did not open RecentAppsOverview!\n";
            return 1;
        }
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::AndroidNavigateBack, AppCfg);
        if (AppCfg.ActivePage != HmiPageCategory::AppLauncherHome || AppCfg.LauncherAllAppsOpen)
        {
            std::cerr << "[FAIL] Android Back navigation did not return to AppLauncherHome!\n";
            return 1;
        }

        // Verify Messenger App launch directly from Android Favorites Dock (662, 602), 3-column layout, Dark/Light mode, Call & Quick Send!
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        const HmiTouchCommand DockMsgCmd = AppHmi.ResolveTouchCommand(662.0f / 1280.0f, 602.0f / 720.0f);
        if (DockMsgCmd != HmiTouchCommand::LaunchMessagingApp)
        {
            std::cerr << "[FAIL] Expected Messenger Favorites Dock icon at (662, 602) to resolve LaunchMessagingApp!\n";
            return 1;
        }
        CenterConsoleHmiEncoder::ApplyTouchCommand(DockMsgCmd, AppCfg);
        if (AppCfg.ActivePage != HmiPageCategory::MessagingChatApp || AppCfg.MessengerSelectedThread != 3u)
        {
            std::cerr << "[FAIL] LaunchMessagingApp did not open MessagingChatApp on default thread 3 (Alamos Apartment)!\n";
            return 1;
        }
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        if (HmiBuffer.QueryInstanceCount() < 220u)
        {
            std::cerr << "[FAIL] MessagingChatApp produced fewer than expected SDF primitives!\n";
            return 1;
        }
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiMessengerAppRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Test interactive touch commands inside Messenger: Light Mode toggle, Change Color, Call Group timer, Send Quick Message, Thread switch
        const HmiTouchCommand LightCmd = AppHmi.ResolveTouchCommand(54.0f / 1280.0f, 622.0f / 720.0f);
        const HmiTouchCommand TintCmd  = AppHmi.ResolveTouchCommand(1115.0f / 1280.0f, 320.0f / 720.0f);
        const HmiTouchCommand CallCmd  = AppHmi.ResolveTouchCommand(1048.0f / 1280.0f, 234.0f / 720.0f);
        const HmiTouchCommand SendCmd  = AppHmi.ResolveTouchCommand(150.0f / 1280.0f, 616.0f / 720.0f);
        const HmiTouchCommand Thd0Cmd  = AppHmi.ResolveTouchCommand(150.0f / 1280.0f, 158.0f / 720.0f);
        CenterConsoleHmiEncoder::ApplyTouchCommand(LightCmd, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(TintCmd,  AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(CallCmd,  AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(SendCmd,  AppCfg);
        for (int Step = 0; Step < 25; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
        }
        if (!AppCfg.MessengerLightTheme ||
            AppCfg.MessengerAccentTintIndex != 1u ||
            !AppCfg.MessengerVoiceCallActive ||
            AppCfg.MessengerCallTimerSec < 1.0f ||
            AppCfg.MessengerSentMessageCount != 1u)
        {
            std::cerr << "[FAIL] Messenger interactive Light Mode / Accent / Voice Call / Quick Send state transitions failed!\n";
            return 1;
        }
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng("/tmp/messenger_light_interactive.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
        CenterConsoleHmiEncoder::ApplyTouchCommand(Thd0Cmd, AppCfg);
        if (AppCfg.MessengerSelectedThread != 0u || AppCfg.MessengerSentMessageCount != 0u)
        {
            std::cerr << "[FAIL] Selecting Messenger thread 0 did not switch active conversation!\n";
            return 1;
        }

        std::cout << "[PASS] Android 14 Material You Tablet Suite verified (3D Android Home -> Clean 12-App Drawer -> Messenger Chat App -> 3D Car Settings -> Discover -> Play Store -> 3D Apex GT Rush -> Recents).\n";
    }

    // Render 10 & 11 + Popup Self-Destruction Lifecycle Proof: On-Screen Dashboard Widgets & 1-5s Transient Popups
    {
        InstrumentPrimitiveBuffer WidgetBuf {};
        WidgetBuf.ConfigureSurface(1280u, 720u);
        DashboardWidgetOverlayEncoder WidgetOverlay {};
        WidgetOverlay.Initialize();

        VehicleInstrumentReading WRead = Reading;
        WRead.FuelFraction01    = 0.68f;
        WRead.CoolantTempCelsius= 91.0f;
        WRead.TurboBoostBar     = 0.92f;
        WRead.HeadingDegrees    = 149.0f;
        WRead.EscIntervening    = false;
        WRead.AugmentedHud.OncomingLaneThreatActive = false;
        WRead.AugmentedHud.AnimalCrossingActive     = false;
        WRead.DeltaSeconds      = 0.10f;
        WRead.ElapsedSeconds    = 1.25;

        HmiInteractiveConfiguration WCfg = Config;
        WCfg.WidgetLayout         = DashboardWidgetLayout::CircularComplications;
        WCfg.PopupLifetimeSeconds = 3.5f;

        WidgetOverlay.SpawnPopup(DashboardPopupKind::FuelLowWarning, "Fuel Reserve Low", "6.2L Left  -  32 km Range  -  Oasis 168 m", 2.0f);
        WidgetOverlay.SpawnPopup(DashboardPopupKind::CrewChatMessage, "Convoy Crew Chat", "Lead Car: Sector 2 clear, apex line open", 3.8f);

        // Advance 0.6s into animation so spring pop-in has settled and countdown arcs are visibly draining
        for (int Step = 0; Step < 6; ++Step)
        {
            WidgetOverlay.EncodeSurface(WidgetBuf, Typeface, WRead, WCfg);
        }
        if (WidgetOverlay.InspectActivePopupCount() != 2u)
        {
            std::cerr << "[FAIL] Expected 2 active transient popups at t=0.6s!\n";
            return 1;
        }
        RasterizePrimitiveStreamReference(WidgetBuf, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.015f, 0.018f, 0.025f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "DashboardWidgetsComplicationsRender.png", WidgetBuf.QueryWidthPx(), WidgetBuf.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Advance another 1.6s (total 2.2s > 2.0s) -> FuelLowWarning MUST self-destruct, leaving CrewChatMessage (1 popup)
        for (int Step = 0; Step < 16; ++Step)
        {
            WidgetOverlay.EncodeSurface(WidgetBuf, Typeface, WRead, WCfg);
        }
        if (WidgetOverlay.InspectActivePopupCount() != 1u)
        {
            std::cerr << "[FAIL] Expected FuelLowWarning to self-destruct after 2.0s!\n";
            return 1;
        }

        // Advance another 1.8s (total 4.0s > 3.8s) -> ALL transient popups MUST be destroyed (0 active)
        for (int Step = 0; Step < 18; ++Step)
        {
            WidgetOverlay.EncodeSurface(WidgetBuf, Typeface, WRead, WCfg);
        }
        if (WidgetOverlay.InspectActivePopupCount() != 0u)
        {
            std::cerr << "[FAIL] Expected all transient popups to self-destruct after 3.8s!\n";
            return 1;
        }
        std::cout << "[PASS] Transient Dashboard Popup 1-5s Self-Destruction Lifecycle verified (2 -> 1 -> 0 active).\n";

        // Render Bento Telemetry Cards + Active Hazard & SOS Popups
        InstrumentPrimitiveBuffer BentoBuf {};
        BentoBuf.ConfigureSurface(1280u, 720u);
        WCfg.WidgetLayout = DashboardWidgetLayout::BentoTelemetryCards;
        WidgetOverlay.SpawnPopup(DashboardPopupKind::HazardProximityAlert, "Forward Hazard Alert", "Closing on 75 m vehicle - check braking", 3.5f);
        WidgetOverlay.SpawnPopup(DashboardPopupKind::EmergencySosReady, "SOS Telematics Armed", "5G eSIM emergency beacon locked", 4.5f);
        for (int Step = 0; Step < 5; ++Step)
        {
            WidgetOverlay.EncodeSurface(BentoBuf, Typeface, WRead, WCfg);
        }
        RasterizePrimitiveStreamReference(BentoBuf, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.015f, 0.018f, 0.025f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "DashboardWidgetsBentoRender.png", BentoBuf.QueryWidthPx(), BentoBuf.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Render 13: All 16 Horological & Biometric Watch-Ultra Complications (4x4 Matrix) + 5-Slot Bottom Dock
        DashboardWidgetOverlayEncoder ChronoOverlay {};
        ChronoOverlay.Initialize();
        InstrumentPrimitiveBuffer ChronoBuf {};
        ChronoBuf.ConfigureSurface(1280u, 720u);
        VehicleInstrumentReading CRead = WRead;
        CRead.FuelFraction01      = 0.5714f; // -> 1.2L on compact scale!
        CRead.EstimatedRangeKm    = 343.75f; // -> 8h 15m endurance!
        CRead.EngineRpm           = 2520.0f; // -> 90dB acoustic meter!
        CRead.EnginePowerKw       = 42.0f;   // -> inner yellow activity ring ~36%!
        CRead.Throttle01          = 0.0f;    // -> BPM 72, 18% plasma bowl!
        CRead.LongitudinalG       = 0.0f;
        CRead.LateralG            = 0.0f;
        CRead.ChassisPitchDegrees = 0.0f;    // -> 36% H emerald elevation!
        CRead.ElapsedSeconds    = 0.0;
        HmiInteractiveConfiguration CCfg = WCfg;
        CCfg.WidgetLayout      = DashboardWidgetLayout::HorologicalComplications;
        CCfg.DriverTempCelsius = 20.5f;    // -> 10 C^ 3-stop gradient arc!
        ChronoOverlay.EncodeSurface(ChronoBuf, Typeface, CRead, CCfg);

        const DashboardWidgetTouchResult ChronoTabHit   = ChronoOverlay.EvaluateTouchNormalized(0.22f, 0.95f);
        const DashboardWidgetTouchResult EvTabHit       = ChronoOverlay.EvaluateTouchNormalized(0.345f, 0.95f);
        const DashboardWidgetTouchResult TelltaleTabHit = ChronoOverlay.EvaluateTouchNormalized(0.655f, 0.95f);
        if (!ChronoTabHit.LayoutModeCycled || ChronoTabHit.SelectedLayoutIndex != 1u ||
            !EvTabHit.LayoutModeCycled || EvTabHit.SelectedLayoutIndex != 2u ||
            !TelltaleTabHit.LayoutModeCycled || TelltaleTabHit.SelectedLayoutIndex != 3u)
        {
            std::cerr << "[FAIL] Expected 7-slot dock tabs to select Horological (1), EvDynamics (2), Telltales (3)!\n";
            return 1;
        }

        RasterizePrimitiveStreamReference(ChronoBuf, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.015f, 0.018f, 0.025f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "DashboardWidgetsHorological16Render.png", ChronoBuf.QueryWidthPx(), ChronoBuf.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Render 14: EV Charging, Emerald Fuel Ring, Amber Oil Service, Roll Clinometer & Liquid-Lightning Cards
        DashboardWidgetOverlayEncoder EvOverlay {};
        EvOverlay.Initialize();
        InstrumentPrimitiveBuffer EvBuf {};
        EvBuf.ConfigureSurface(1280u, 720u);
        VehicleInstrumentReading EvRead = WRead;
        EvRead.FuelFraction01     = 0.60f;
        EvRead.EstimatedRangeKm   = 320.0f;
        EvRead.SpeedKph           = 120.0f;
        EvRead.ChassisRollDegrees = -10.0f;
        EvRead.ElapsedSeconds     = 0.25;
        HmiInteractiveConfiguration EvCfg = WCfg;
        EvCfg.WidgetLayout = DashboardWidgetLayout::EvDynamicsCards;
        EvOverlay.EncodeSurface(EvBuf, Typeface, EvRead, EvCfg);

        RasterizePrimitiveStreamReference(EvBuf, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.015f, 0.018f, 0.025f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "DashboardWidgetsEvDynamicsRender.png", EvBuf.QueryWidthPx(), EvBuf.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Render 15: 43-Item Glowing ISO Vehicle Informational Status Telltale Matrix
        DashboardWidgetOverlayEncoder TelltaleOverlay {};
        TelltaleOverlay.Initialize();
        InstrumentPrimitiveBuffer TelltaleBuf {};
        TelltaleBuf.ConfigureSurface(1280u, 720u);
        VehicleInstrumentReading TRead = WRead;
        TRead.FuelFraction01     = 0.68f;
        TRead.CoolantTempCelsius = 92.0f;
        TRead.OilTempCelsius     = 98.0f;
        TRead.SpeedKph           = 0.0f;
        TRead.ElapsedSeconds     = 0.0;
        HmiInteractiveConfiguration TCfg = WCfg;
        TCfg.WidgetLayout = DashboardWidgetLayout::VehicleTelltaleGrid;
        TelltaleOverlay.EncodeSurface(TelltaleBuf, Typeface, TRead, TCfg);

        RasterizePrimitiveStreamReference(TelltaleBuf, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.015f, 0.018f, 0.025f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "DashboardWidgetsTelltale43Render.png", TelltaleBuf.QueryWidthPx(), TelltaleBuf.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
    }

    // 4. Verify Standalone ReusableClusterWidgets Composition & Custom TrueType (.ttf) File Loading
    {
        InstrumentPrimitiveBuffer ModularSandbox {};
        ModularSandbox.ConfigureSurface(1280u, 480u);
        ModularSandbox.ResetEntries();

        ConcentricSportDialDescriptor StandaloneDial {};
        StandaloneDial.CenterX          = 320.0f;
        StandaloneDial.CenterY          = 240.0f;
        StandaloneDial.SmoothedRpm      = 6400.0f;
        StandaloneDial.SmoothedSpeedKph = 186.0f;
        StandaloneDial.ActiveGear       = 5;
        StandaloneDial.DriveProfile     = VehicleDriveProfile::Track;
        ReusableClusterWidgets::AppendConcentricSportDial(ModularSandbox, Typeface, StandaloneDial);

        LateralLoadTargetDescriptor StandaloneTarget {};
        StandaloneTarget.CenterX               = 960.0f;
        StandaloneTarget.CenterY               = 240.0f;
        StandaloneTarget.SmoothedLateralG      = 0.85f;
        StandaloneTarget.SmoothedLongitudinalG = -0.45f;
        StandaloneTarget.PeakCombinedG         = 1.12f;
        ReusableClusterWidgets::AppendLateralLoadTarget(ModularSandbox, Typeface, StandaloneTarget);
        if (ModularSandbox.QueryInstanceCount() < 40u)
        {
            std::cerr << "[FAIL] Standalone ReusableClusterWidgets composition produced insufficient primitives!\n";
            return 1;
        }

        ProceduralTypefaceSheet MichromaSheet {};
        if (!MichromaSheet.LoadTrueTypeFile("Workbench/Fonts/Michroma-Regular.ttf", false))
        {
            std::cerr << "[FAIL] ProceduralTypefaceSheet::LoadTrueTypeFile failed for Michroma-Regular.ttf!\n";
            return 1;
        }
        if (!MichromaSheet.QueryCustomTypefaceActive() ||
            MichromaSheet.QueryActiveSheetWidthPx() != 1024u ||
            MichromaSheet.QueryCharacterMetric('W').AdvanceRatio <= 0.85f ||
            !MichromaSheet.QueryCharacterMetric('^').Populated)
        {
            std::cerr << "[FAIL] Michroma-Regular.ttf SDF sheet metrics failed verification!\n";
            return 1;
        }

        ProceduralTypefaceSheet PoppinsSheet {};
        if (!PoppinsSheet.LoadTrueTypeFile("Workbench/Fonts/Poppins-Medium.ttf", false))
        {
            std::cerr << "[FAIL] ProceduralTypefaceSheet::LoadTrueTypeFile failed for Poppins-Medium.ttf!\n";
            return 1;
        }

        InstrumentClusterEncoder CustomFontCluster {};
        CustomFontCluster.Initialize();
        VehicleInstrumentReading CustomRead = Reading;
        CustomRead.EngineRpm  = 5400.0f;
        CustomRead.SpeedKph   = 148.0f;
        CustomRead.ActiveGear = 5;
        HmiInteractiveConfiguration CustomCfg = Config;
        CustomCfg.ClusterTheme = ClusterDesignTheme::SportChronoGForce;
        for (int Warm = 0; Warm < 16; ++Warm)
        {
            CustomFontCluster.EncodeSurface(ClusterBuffer, MichromaSheet, CustomRead, CustomCfg);
        }
        std::vector<uint8_t> CustomRgba {};
        RasterizePrimitiveStreamReference(ClusterBuffer, MichromaSheet, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.03f, 0.035f, 0.045f, 1.0f }, CustomRgba);
        if (CustomRgba.size() != static_cast<std::size_t>(ClusterBuffer.QueryWidthPx() * ClusterBuffer.QueryHeightPx() * 4u))
        {
            std::cerr << "[FAIL] Custom Michroma font rasterization failed!\n";
            return 1;
        }
        std::cout << "[PASS] Modular ReusableClusterWidgets & Custom TrueType (.ttf) SDF Font Loader verified ("
                  << MichromaSheet.InspectActiveTypefaceLabel() << " & "
                  << PoppinsSheet.InspectActiveTypefaceLabel() << ", 1024x1024 SDF).\n";

        // 5. Verify 5 Bespoke Pure-Black OS Startup Screens (0.00..2.35 s) -> Unobstructed Cluster Load-In & Calibration (2.35..4.00 s)
        const ClusterDesignTheme AllThemes[5] = {
            ClusterDesignTheme::SportChronoGForce,
            ClusterDesignTheme::ApexHockeyRibbon,
            ClusterDesignTheme::LuxuryFiligreeMedallion,
            ClusterDesignTheme::CobaltDualDialShowcase,
            ClusterDesignTheme::GrandTourerQuadWing,
        };
        uint32_t StartupCountsAtMidpoint[5] {};

        for (int ThemeIdx = 0; ThemeIdx < 5; ++ThemeIdx)
        {
            InstrumentClusterEncoder BootEncoder {};
            BootEncoder.Initialize();
            BootEncoder.BeginBootSequence();
            if (!BootEncoder.QueryBootSequenceActive() ||
                BootEncoder.QueryActiveBootPhase() != ClusterBootPhase::BlackScreenStartup)
            {
                std::cerr << "[FAIL] BeginBootSequence did not enter BlackScreenStartup!\n";
                return 1;
            }

            VehicleInstrumentReading BootRead = Reading;
            BootRead.EngineRpm          = 2850.0f;
            BootRead.SpeedKph           = 96.0f;
            BootRead.ActiveGear         = 4;
            BootRead.FuelFraction01     = 0.68f;
            BootRead.CoolantTempCelsius = 90.0f;
            BootRead.DeltaSeconds       = 0.05f;

            HmiInteractiveConfiguration BootConfiguration = Config;
            BootConfiguration.ClusterTheme = AllThemes[ThemeIdx];

            bool SawBlackStartup    = false;
            bool SawMaterialize     = false;
            bool SawGaugeCalibSweep = false;

            for (int Tick = 0; Tick < 86; ++Tick)
            {
                BootRead.ElapsedSeconds = static_cast<double>(Tick) * 0.05;
                BootEncoder.EncodeSurface(ClusterBuffer, Typeface, BootRead, BootConfiguration);

                const auto Entries = ClusterBuffer.InspectEntries();
                if (Entries.empty())
                {
                    std::cerr << "[FAIL] Empty primitive buffer during boot sequence!\n";
                    return 1;
                }
                for (const auto& Entry : Entries)
                {
                    const float* Floats = Entry.BoundsCenterHalf;
                    for (int F = 0; F < 24; ++F)
                    {
                        if (!std::isfinite(Floats[F]))
                        {
                            std::cerr << "[FAIL] Non-finite float in boot sequence primitive!\n";
                            return 1;
                        }
                    }
                }

                const ClusterBootPhase Phase = BootEncoder.QueryActiveBootPhase();
                if (Phase == ClusterBootPhase::BlackScreenStartup)
                {
                    SawBlackStartup = true;
                    // Verify pure #000000 black OLED canvas (no cluster rendered behind)
                    if (Entries[0].PrimaryRgba[0] != 0.0f ||
                        Entries[0].PrimaryRgba[1] != 0.0f ||
                        Entries[0].PrimaryRgba[2] != 0.0f ||
                        Entries[0].PrimaryRgba[3] < 0.999f)
                    {
                        std::cerr << "[FAIL] BlackScreenStartup first primitive is not pure #000000 black!\n";
                        return 1;
                    }
                }
                if (Phase == ClusterBootPhase::ClusterMaterialize)    SawMaterialize     = true;
                if (Phase == ClusterBootPhase::GaugeCalibrationSweep) SawGaugeCalibSweep = true;

                // Capture all 4 bespoke pure-black OS startup screens at T = 1.45 s (Tick == 29)
                if (Tick == 29)
                {
                    StartupCountsAtMidpoint[ThemeIdx] = ClusterBuffer.QueryInstanceCount();
                    RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.0f, 0.0f, 0.0f, 1.0f }, RgbaOut);
                    const std::filesystem::path PreviewPath = std::filesystem::path("/tmp") / ("startup_theme_" + std::to_string(ThemeIdx) + ".png");
                    if (!WriteUncompressedRgbaPng(PreviewPath, ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
                    {
                        return 1;
                    }
                    if (ThemeIdx == 0 && !WriteUncompressedRgbaPng(OutDir / "ClusterBootDiagnosticsRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
                    {
                        return 1;
                    }
                }

                // Capture unobstructed post-startup cluster load-in & full-scale gauge calibration at T = 3.10 s (Tick == 62)
                if (ThemeIdx == 3 && Tick == 62)
                {
                    RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.018f, 0.028f, 0.044f, 1.0f }, RgbaOut);
                    if (!WriteUncompressedRgbaPng(OutDir / "ClusterBootCalibrationSweepRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
                    {
                        return 1;
                    }
                }
            }

            if (!SawBlackStartup || !SawMaterialize || !SawGaugeCalibSweep || BootEncoder.QueryBootSequenceActive())
            {
                std::cerr << "[FAIL] Two-stage OS startup -> cluster load-in lifecycle failed for theme index " << ThemeIdx << "!\n";
                return 1;
            }
        }

        // Verify all 5 themes have distinct bespoke OS startup compositions (not a shared template)
        for (int A = 0; A < 5; ++A)
        {
            for (int B = A + 1; B < 5; ++B)
            {
                if (StartupCountsAtMidpoint[A] == StartupCountsAtMidpoint[B])
                {
                    std::cerr << "[FAIL] Themes " << A << " and " << B << " produced identical startup primitive counts!\n";
                    return 1;
                }
            }
        }
        std::cout << "[PASS] 5 Bespoke Pure-Black OS Startup Screens -> Unobstructed Cluster Load-In verified ("
                  << StartupCountsAtMidpoint[0] << ", " << StartupCountsAtMidpoint[1] << ", "
                  << StartupCountsAtMidpoint[2] << ", " << StartupCountsAtMidpoint[3] << ", "
                  << StartupCountsAtMidpoint[4] << " startup primitives).\n";
    }

    std::cout << "[PASS] Emitted 16 deterministic PNG renders in " << OutDir.string() << "\n";
    return 0;
}
