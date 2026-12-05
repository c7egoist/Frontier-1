/*============================================================================================================================================
                                                    VEHICLETYRESMOKEVALIDATION.CPP
============================================================================================================================================*/
// 🧩 End-to-end validation harness for Phases 1-5:
//    1) Complete 4-node thermal, Ideal-Gas pressure, pyrolysis smoke, self-sustaining tyre fire & blowout physics
//    2) Budgeted 3D FEM softbody tyres (live PSI, thermal softening, drift sidewall shear, blowout collapse, sleep cache, LOD)
//    3) Infinite world-space rolling fluid grid + SparseTileBank + 0.00 ms idle early-out + 30 Hz cadence
//    4) 4-wheel tyre-to-fluid coupling + moving chassis colliders + automatic Dynamic GI fire light registration (0 static rebakes)
//    5) Volumetric smoke shadow optical depth & fire lighting verification

#include "Engine/Codecs/LosslessPngEncoder.h"
#include "Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.h"
#include "Engine/Mathematics/CoordinateSpace.h"
#include "Engine/SimulationSpace/Deformable/VehicleTireDeformBridge.h"
#include "Engine/SimulationSpace/Fluid/FluidVolumeRenderer.h"
#include "Engine/SimulationSpace/Fluid/VehicleTyreFluidCoupling.h"
#include "Engine/SimulationSpace/PhysicsSpace/VehicleDynamicsSolver.h"
#include "Engine/SimulationSpace/SimulationViewportOverlayPass.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <cstdio>
#include <iostream>
#include <string_view>
#include <vector>

namespace
{

int gPassed = 0;
int gFailures = 0;

void Check(bool condition, const char* label)
{
    if (!condition)
    {
        std::cerr << "  [FAIL] " << label << "\n";
        ++gFailures;
    }
    else
    {
        ++gPassed;
        std::cout << "  [PASS] " << label << "\n";
    }
}

Frontier::SimulationSpace::PhysicsSpace::WheelCornerReading MakeCorner(
    float posX, float posY, float posZ,
    float treadTempK, float flashTempK, float carcassTempK, float gasTempK,
    float pressurePsi, float smokeRate, float fireFuel, float fireIntensity,
    float slipVelX, float slipVelY, float loadN, float fyN, float omegaRadS, bool blowout)
{
    Frontier::SimulationSpace::PhysicsSpace::WheelCornerReading w {};
    w.InContact                  = true;
    w.ContactPointWorldM         = { posX, posY, posZ };
    w.VerticalLoadNewtons        = loadN;
    w.LateralForceN              = fyN;
    w.LongitudinalForceN         = 1800.0f;
    w.AngularVelocityRadS        = omegaRadS;
    w.TreadTempKelvin            = treadTempK;
    w.FlashTempKelvin            = flashTempK;
    w.CarcassTempKelvin          = carcassTempK;
    w.GasTempKelvin              = gasTempK;
    w.InflationPressurePsi       = pressurePsi;
    w.SmokeEmissionRate          = smokeRate;
    w.FireFuelRate               = fireFuel;
    w.TireFireIntensity01        = fireIntensity;
    w.BlowoutActive              = blowout;
    w.GroundSlipVelocityWorldMps = { slipVelX, slipVelY, 0.0f };
    w.SlipSpeedMps               = std::hypot(slipVelX, slipVelY);
    return w;
}

void VerifyChassisObstructionCpu()
{
    using namespace Frontier::SimulationSpace::Fluid;
    using namespace Frontier::SimulationSpace::PhysicsSpace;
    using Frontier::Mathematics::Axis3D;

    std::cout << "\n[Test 5B] Moving Chassis Oriented-Box Obstruction\n";
    const auto OrientationYUp = RigidBodyDynamics::NormalizeQuaternion({ 0.12f, 0.18f, 0.31f, 0.92f });
    const auto OrientationZUp = RigidBodyDynamics::NormalizeQuaternion(
        { OrientationYUp.X, -OrientationYUp.Z, OrientationYUp.Y, OrientationYUp.W });
    bool QuaternionBasisParity = true;
    for (const Axis3D LocalYUp : { Axis3D{ 1.0f, 0.0f, 0.0f }, Axis3D{ 0.0f, 1.0f, 0.0f }, Axis3D{ 0.0f, 0.0f, 1.0f } })
    {
        const auto ExpectedZUp = Frontier::Mathematics::ConvertVectorBetweenBases(
            RigidBodyDynamics::RotateByQuaternion(OrientationYUp, LocalYUp),
            Frontier::Mathematics::WorldCoordinateBasis::RightHandedYUp,
            Frontier::Mathematics::WorldCoordinateBasis::RightHandedZUp);
        const auto ActualZUp = RigidBodyDynamics::RotateByQuaternion(OrientationZUp,
            Frontier::Mathematics::ConvertVectorBetweenBases(LocalYUp,
                Frontier::Mathematics::WorldCoordinateBasis::RightHandedYUp,
                Frontier::Mathematics::WorldCoordinateBasis::RightHandedZUp));
        QuaternionBasisParity = QuaternionBasisParity &&
            std::fabs(ExpectedZUp.X - ActualZUp.X) < 1.0e-5f &&
            std::fabs(ExpectedZUp.Y - ActualZUp.Y) < 1.0e-5f &&
            std::fabs(ExpectedZUp.Z - ActualZUp.Z) < 1.0e-5f;
    }
    Check(QuaternionBasisParity, "Full Jolt quaternion conversion matches vector basis conversion on all three axes");
    VehicleTyreFluidCoupling Coupling {};
    VehicleTyreFluidConfiguration Configuration {};
    Configuration.GridCells = { 12u, 8u, 12u };
    Check(Coupling.Initialize(Configuration), "Chassis obstruction validation initialized");
    const auto Rotation = RigidBodyDynamics::NormalizeQuaternion({ 0.12f, 0.18f, 0.31f, 0.92f });
    const Axis3D ChassisPosition { 10.0f, -7.0f, 1.0f };
    const std::array<WheelCornerReading, 4> ColdCorners {};
    Coupling.StepFromVehicleCorners(ChassisPosition, Rotation, {}, ColdCorners, 1.0f / 60.0f);
    const auto* ChassisBox = Coupling.InspectChassisBox();
    Check(ChassisBox != nullptr && Coupling.InspectTelemetry().ActiveColliderCount == 1u,
          "The chassis uses an OBB rather than an overlapping sphere chain");
    if (ChassisBox == nullptr) return;

    SparseTileBank Coordinates {};
    Coordinates.ConfigureFixed({ 24u, 16u, 24u }, 0.20f, { 0.0f, 1.5f, 0.0f });
    const auto PackedBox = Coordinates.BuildVolumeUniforms(FluidBoundaryOrdinal::InfiniteFloor, {}, ChassisBox);
    Check(PackedBox.LookupOriginCount[3] == FluidBoxColliderEncoding && sizeof(PackedBox) == 160u,
          "One oriented box occupies the existing 160-byte volume uniform layout");
    bool AxisQueriesCorrect = true;
    for (size_t Axis = 0u; Axis < 3u; ++Axis)
    {
        for (float Direction : { -1.0f, 1.0f })
        {
            auto Interior = ChassisBox->CentreMeters;
            auto Exterior = Interior;
            for (size_t Component = 0u; Component < 3u; ++Component)
            {
                Interior[Component] += ChassisBox->Axes[Axis][Component] * ChassisBox->HalfExtentMeters[Axis] * Direction * 0.9f;
                Exterior[Component] += ChassisBox->Axes[Axis][Component] * ChassisBox->HalfExtentMeters[Axis] * Direction * 1.1f;
            }
            AxisQueriesCorrect = AxisQueriesCorrect && IsSolidAtFluidWorld(PackedBox, Interior) && !IsSolidAtFluidWorld(PackedBox, Exterior);
        }
    }
    Check(AxisQueriesCorrect, "All six OBB faces respect the chassis pitch, roll and yaw in Y-up coordinates");
    const auto PreviousCentre = ChassisBox->CentreMeters;
    Coupling.StepFromVehicleCorners(ChassisPosition + Axis3D{ 20.0f, 0.0f, 0.0f }, Rotation, {}, ColdCorners, 1.0f / 60.0f);
    const auto MovedBox = Coordinates.BuildVolumeUniforms(FluidBoundaryOrdinal::InfiniteFloor, {}, Coupling.InspectChassisBox());
    Check(IsSolidAtFluidWorld(MovedBox, Coupling.InspectChassisBox()->CentreMeters) && !IsSolidAtFluidWorld(MovedBox, PreviousCentre),
          "Translation moves the obstruction without leaving a solid trail");

    FluidColliderBox TransportBox = *Coupling.InspectChassisBox();
    TransportBox.CentreMeters = { 0.0f, 1.0f, 0.0f };
    TransportBox.HalfExtentMeters = { 0.65f, 0.28f, 0.45f };
    FluidCpuSimulationState Simulation {};
    Simulation.InitializeFixed({ 24u, 16u, 24u }, 0.20f, { 0.0f, 1.5f, 0.0f });
    FluidReleaseSourceParameters Source {};
    Source.PositionMeters = TransportBox.CentreMeters;
    Source.RadiusMeters = 1.5f;
    Source.Density = 3.0f;
    Source.Temperature = 0.5f;
    Source.Fuel = 0.0f;
    const std::array<FluidReleaseSourceParameters, 1> Sources { Source };
    FluidStepSettings Settings {};
    Settings.Boundary = FluidBoundaryOrdinal::InfiniteFloor;
    Settings.Advection = FluidAdvectionOrdinal::MacCormack;
    Settings.PressureIterations = 12u;
    for (uint32_t Tick = 0u; Tick < 3u; ++Tick)
    {
        StepFluidSimulationCpu(Simulation, Settings, Sources, {}, {}, 1.0f / 30.0f, &TransportBox);
    }
    const auto Volume = Simulation.TileBank.BuildVolumeUniforms(Settings.Boundary, {}, &TransportBox);
    uint32_t SolidCells = 0u;
    uint32_t OccupiedFluidCells = 0u;
    bool SolidFieldsZero = true;
    for (uint32_t Z = 0u; Z < Simulation.State.Depth; ++Z)
    {
        for (uint32_t Y = 0u; Y < Simulation.State.Height; ++Y)
        {
            for (uint32_t X = 0u; X < Simulation.State.Width; ++X)
            {
                const auto Index = Simulation.State.LinearIndex(X, Y, Z);
                if (IsSolidAtFluidCell(Volume, { static_cast<int32_t>(X), static_cast<int32_t>(Y), static_cast<int32_t>(Z) }))
                {
                    ++SolidCells;
                    SolidFieldsZero = SolidFieldsZero && Simulation.State.Cells[Index] == std::array<float, 4>{} &&
                        Simulation.Velocity.Cells[Index] == std::array<float, 4>{};
                }
                else if (Simulation.State.Cells[Index][0] > 0.01f)
                {
                    ++OccupiedFluidCells;
                }
            }
        }
    }
    Check(SolidCells > 20u && SolidFieldsZero, "Injection, transport, thermodynamics and projection keep OBB cells empty and motionless");
    Check(OccupiedFluidCells > 100u, "Smoke remains in the fluid cells around the OBB");

    FluidVulkanGpuExecutor RollingSolver {};
    FluidCpuSimulationState RollingVolume {};
    const std::array<float, 3> InitialCentre { 0.07f, 1.50f, 0.11f };
    Check(RollingSolver.Initialize({ 16u, 8u, 16u }, 0.32f, InitialCentre), "Offset-centre rolling-window regression initialized");
    RollingVolume.InitializeFixed({ 16u, 8u, 16u }, 0.32f, InitialCentre);
    RollingVolume.State.Cells[RollingVolume.State.LinearIndex(8, 4, 8)] = { 3.0f, 0.0f, 0.0f, 0.0f };
    RollingVolume.Pressure.Cells[RollingVolume.Pressure.LinearIndex(8, 4, 8)] = { 2.0f, 0.0f, 0.0f, 0.0f };
    Check(RollingSolver.RelocateWorldGrid(RollingVolume, { 0.61f, 1.50f, 0.11f }, Settings.Boundary, {}),
          "A sub-two-cell target displacement queues exactly one whole-cell translation");
    Check(RollingVolume.TileBank.QueryGridCentre() == RollingSolver.QueryCentreMeters() &&
          std::fabs(RollingSolver.QueryCentreMeters()[0] - 0.39f) < 1.0e-5f &&
          RollingVolume.State.Cells[RollingVolume.State.LinearIndex(7, 4, 8)][0] == 3.0f &&
          RollingVolume.Pressure.Cells[RollingVolume.Pressure.LinearIndex(7, 4, 8)][0] == 2.0f,
          "CPU relocation preserves the executor's initial offset and exact integer shift for scalar and pressure fields");
    Check(RollingSolver.RelocateWorldGrid(RollingVolume, { 10000.0f, 1.50f, 0.11f }, Settings.Boundary, {}),
          "A distant teleport clears the rolling volume");
    Check(std::all_of(RollingVolume.State.Cells.begin(), RollingVolume.State.Cells.end(), [](const auto& Cell) { return Cell[0] == 0.0f; }),
          "A whole-window teleport cannot wrap stale density onto the new vehicle position");

    FluidVulkanGpuExecutor SleepingSolver {};
    FluidCpuSimulationState SleepingVolume {};
    Check(SleepingSolver.Initialize({ 8u, 8u, 8u }, 0.20f, { 0.0f, 0.8f, 0.0f }), "Idle restart regression initialized");
    SleepingVolume.InitializeFixed({ 8u, 8u, 8u }, 0.20f, { 0.0f, 0.8f, 0.0f });
    SleepingSolver.SetIdleEarlyOutEnabled(true, 0.5f);
    FluidReleaseSourceParameters SleepSource {};
    SleepSource.PositionMeters = { 0.0f, 0.7f, 0.0f };
    SleepSource.Density = 8.0f;
    SleepSource.Temperature = 0.5f;
    SleepSource.Fuel = 0.0f;
    std::array<FluidReleaseSourceParameters, 1> SleepSources { SleepSource };
    SleepingSolver.ExecuteStep(SleepingVolume, Settings, SleepSources, {}, {}, 1.0f / 30.0f);
    for (uint32_t Tick = 0u; Tick < 20u; ++Tick) SleepingSolver.ExecuteStep(SleepingVolume, Settings, {}, {}, {}, 0.05f);
    Check(!SleepingSolver.InspectTelemetry().HasActiveFluid &&
          std::any_of(SleepingVolume.State.Cells.begin(), SleepingVolume.State.Cells.end(), [](const auto& Cell) { return Cell[0] > 0.001f; }),
          "Sleep hides a still-resident tail without paying to clear the volume on idle ticks");
    SleepSources[0].Density = 0.0f;
    SleepingSolver.ExecuteStep(SleepingVolume, Settings, SleepSources, {}, {}, 1.0f / 30.0f);
    Check(std::all_of(SleepingVolume.State.Cells.begin(), SleepingVolume.State.Cells.end(), [](const auto& Cell) { return Cell[0] == 0.0f; }),
          "The first wake solve clears expired smoke before injecting new heat");

    const std::array<FluidColliderSphere, 1> Spheres { FluidColliderSphere{ { 0.0f, 1.0f, 0.0f }, 0.5f } };
    const auto SphereVolume = Coordinates.BuildVolumeUniforms(Settings.Boundary, Spheres);
    Check(SphereVolume.LookupOriginCount[3] == 1 && IsSolidAtFluidWorld(SphereVolume, Spheres[0].CentreMeters) &&
          !IsSolidAtFluidWorld(SphereVolume, { 0.6f, 1.0f, 0.0f }), "Existing sphere-only fluid presets retain their encoding");
    Configuration.EnableChassisColliders = false;
    Check(Coupling.Initialize(Configuration), "Optional chassis obstruction validation reinitialized");
    Coupling.StepFromVehicleCorners({}, Rotation, {}, ColdCorners, 1.0f / 60.0f);
    Check(Coupling.InspectChassisBox() == nullptr && Coupling.InspectTelemetry().ActiveColliderCount == 0u,
          "Disabling chassis obstruction removes the OBB");

    constexpr uint32_t Width = 240u;
    constexpr uint32_t Height = 160u;
    const auto Camera = BuildFluidPerspectiveCamera({ 4.0f, 3.0f, 5.0f }, { 0.0f, 1.0f, 0.0f }, 0.7f, Width, Height);
    FluidVolumeRenderSettings Optics {};
    Optics.Steps = 40;
    Optics.ShadowSteps = 4;
    Optics.DensityScale = 0.08f;
    Optics.Absorption = 1.2f;
    const auto Uniforms = BuildFluidVolumeRaymarchUniforms(Volume, Optics, Camera, false);
    std::vector<uint8_t> Pixels(Width * Height * 4u, 255u);
    for (uint32_t Y = 0u; Y < Height; ++Y)
    {
        for (uint32_t X = 0u; X < Width; ++X)
        {
            const auto Rgba = RenderFluidVolumePixelCpu(Uniforms, Simulation.State, Simulation.Pressure,
                static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f);
            for (size_t Channel = 0u; Channel < 3u; ++Channel)
            {
                Pixels[(static_cast<size_t>(Y) * Width + X) * 4u + Channel] =
                    static_cast<uint8_t>(std::clamp(Rgba[Channel], 0.0f, 1.0f) * 255.0f + 0.5f);
            }
        }
    }
    Check(Frontier::Codecs::WriteLosslessRgba8PngFile("Exhibits/Images/VehicleTyreFluid/ChassisObstruction.png", Width, Height, Pixels),
          "CPU oriented-box renderer diagnostic PNG written (not an AutoSpace car capture)");
}

#if FRONTIER_FLUID_HAS_VULKAN && FRONTIER_SIM_OVERLAY_HAS_VULKAN
bool ReadNativeFluidWords(
    Frontier::GeometricRaster::VulkanInterchange& Device,
    const Frontier::GeometricRaster::DeviceImageResource& Image,
    std::vector<uint16_t>& Words)
{
    Words.clear();
    const size_t WordCount = static_cast<size_t>(Image.WidthPx) * Image.HeightPx * Image.DepthPx * 4u;
    auto Staging = Device.AllocateBuffer(WordCount * sizeof(uint16_t), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (Staging.HostAddress == nullptr)
    {
        if (Staging.BufferHandle != VK_NULL_HANDLE) Device.ReleaseBuffer(Staging);
        return false;
    }
    VkCommandBuffer Commands = Device.BeginSingleTimeCommands();
    if (Commands == VK_NULL_HANDLE)
    {
        Device.ReleaseBuffer(Staging);
        return false;
    }
    VkImageMemoryBarrier Transfer { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    Transfer.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
    Transfer.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    Transfer.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    Transfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    Transfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    Transfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    Transfer.image = Image.ImageHandle;
    Transfer.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
    vkCmdPipelineBarrier(Commands, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
        0u, 0u, nullptr, 0u, nullptr, 1u, &Transfer);
    VkBufferImageCopy Copy {};
    Copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u };
    Copy.imageExtent = { Image.WidthPx, Image.HeightPx, Image.DepthPx };
    vkCmdCopyImageToBuffer(Commands, Image.ImageHandle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, Staging.BufferHandle, 1u, &Copy);
    Transfer.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    Transfer.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    Transfer.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    Transfer.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    vkCmdPipelineBarrier(Commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        0u, 0u, nullptr, 0u, nullptr, 1u, &Transfer);
    const uint64_t Signal = Device.DispatchCommandBufferAsync(Commands);
    const bool Completed = Signal != 0u && Device.AwaitTimelineTick(Signal);
    if (Completed)
    {
        Words.resize(WordCount);
        std::memcpy(Words.data(), Staging.HostAddress, WordCount * sizeof(uint16_t));
    }
    Device.FreeCommandBuffer(Commands);
    Device.ReleaseBuffer(Staging);
    return Completed;
}

void VerifyNativeFluidOcclusion(const std::filesystem::path& ShaderDirectory)
{
    using namespace Frontier::GeometricRaster;
    using namespace Frontier::SimulationSpace;
    using namespace Frontier::SimulationSpace::Fluid;

    std::cout << "\n[Test 6] Native Vulkan Half-Resolution Fluid Depth Occlusion\n";
    VulkanInterchange Device {};
    std::string Diagnostic;
    const bool DeviceReady = Device.InitializeInterchange(".", &Diagnostic);
    Check(DeviceReady, "Vulkan interchange initialized for native optical verification");
    if (!DeviceReady)
    {
        std::cerr << Diagnostic << "\n";
        return;
    }

    FluidVulkanGpuExecutor Solver {};
    Check(Solver.AttachVulkanInterchange(&Device), "Native verification uses the existing Frontier solver");
    Check(Solver.Initialize({ 32u, 16u, 32u }, 0.20f, { 0.0f, 1.5f, 0.0f }, ShaderDirectory), "Native fluid grid initialized");
    if (Solver.InspectTelemetry().Route != FluidExecutionRoute::VulkanComputeGpu)
    {
        Check(false, "Native verification must never silently fall back to CPU simulation");
        return;
    }
    FluidCpuSimulationState UnusedCpuFallback {};
    FluidStepSettings Settings {};
    Settings.Boundary = FluidBoundaryOrdinal::InfiniteFloor;
    Settings.PressureIterations = 12u;
    Settings.Vorticity = 2.0f;
    Settings.FireThreshold = 1.15f;
    Settings.FireSoftness = 2.65f;
    std::array<FluidReleaseSourceParameters, 2u> Sources {};
    Sources[0].PositionMeters = { -0.8f, 0.45f, 0.0f };
    Sources[0].VelocityMps = { 0.0f, 1.6f, 0.0f };
    Sources[0].RadiusMeters = 0.55f;
    Sources[0].Density = 10.0f;
    Sources[0].Temperature = 0.70f;
    Sources[0].Fuel = 0.0f;
    Sources[1] = Sources[0];
    Sources[1].Shape = ReleaseSourceShapeOrdinal::SpherePair;
    Sources[1].PositionMeters = { 0.80f, 0.45f, 0.0f };
    Sources[1].Orientation = { 0.22f, 0.0f, 0.0f };
    Sources[1].RadiusMeters = 0.35f;
    Sources[1].Temperature = 8.0f;
    Sources[1].Fuel = 4.0f;
    Solver.SetSunLightParameters({ 0.45f, 0.80f, 0.38f }, 1.15f, 1.35f);
    for (uint32_t Tick = 0u; Tick < 40u; ++Tick)
    {
        Solver.ExecuteStep(UnusedCpuFallback, Settings, Sources, {}, {}, 1.0f / 30.0f);
    }
    const auto Feed = Solver.InspectVolumeGpuFeed();
    Check(Feed.GpuResident && Feed.StateViewHandle != 0u && Feed.SunLightViewHandle != 0u && Feed.CoverageBufferHandle != 0u,
          "State, pre-integrated sunlight and active bounds are native GPU resources");
    Check(UnusedCpuFallback.State.Cells.empty(), "The Vulkan solve never allocates or runs the CPU volume");
    Check(Solver.InspectTelemetry().CompletedTicks == 40u && Solver.InspectTelemetry().TotalDispatches > 800u,
          "Repeated solves wrap retired descriptor slots across hundreds of compute dispatches");
    (void)Device.AwaitTimelineTick(Feed.LastSubmittedTimeline);

    SimulationViewportOverlayPass Optics {};
    const bool OpticsReady = Optics.InitializeOverlay(&Device, ShaderDirectory);
    Check(OpticsReady && Optics.QueryFluidComputeReady(), "The half-resolution march and HDR stack are native Vulkan compute programs");
    if (!OpticsReady || !Optics.QueryFluidComputeReady()) return;

    constexpr uint32_t Width = 321u;
    constexpr uint32_t Height = 181u;
    std::vector<uint8_t> WorldPixels(Width * Height * 4u, 255u);
    std::vector<std::array<float, 4>> Positions(Width * Height);
    const auto ObstructedPixel = [](uint32_t X, uint32_t Y)
    {
        return X >= Width / 2u - 32u && X < Width / 2u + 8u && Y >= 40u && Y < Height - 10u;
    };
    for (uint32_t Y = 0u; Y < Height; ++Y)
    {
        for (uint32_t X = 0u; X < Width; ++X)
        {
            const size_t Pixel = (static_cast<size_t>(Y) * Width + X) * 4u;
            WorldPixels[Pixel] = ObstructedPixel(X, Y) ? 96u : 60u;
            WorldPixels[Pixel + 1u] = ObstructedPixel(X, Y) ? 104u : 68u;
            WorldPixels[Pixel + 2u] = ObstructedPixel(X, Y) ? 112u : 80u;
        }
    }
    auto WorldImage = Device.AllocateImage2D(Width, Height, VK_FORMAT_R8G8B8A8_UNORM,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    auto PositionImage = Device.AllocateImage2D(Width, Height, VK_FORMAT_R32G32B32A32_SFLOAT,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    Check(WorldImage.ImageHandle != VK_NULL_HANDLE && PositionImage.ImageHandle != VK_NULL_HANDLE,
          "Synthetic world display and Z-up G-Buffer allocated at odd viewport dimensions");
    if (WorldImage.ImageHandle == VK_NULL_HANDLE || PositionImage.ImageHandle == VK_NULL_HANDLE)
    {
        if (WorldImage.ImageHandle != VK_NULL_HANDLE) Device.ReleaseImage2D(WorldImage);
        if (PositionImage.ImageHandle != VK_NULL_HANDLE) Device.ReleaseImage2D(PositionImage);
        return;
    }

    const auto UploadPixels = [&](const DeviceImageResource& Image, std::span<const std::byte> Bytes,
                                  VkImageLayout PreviousLayout, VkImageLayout FinalLayout)
    {
        auto Staging = Device.AllocateBuffer(Bytes.size_bytes(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (Staging.HostAddress == nullptr)
        {
            if (Staging.BufferHandle != VK_NULL_HANDLE) Device.ReleaseBuffer(Staging);
            return false;
        }
        std::memcpy(Staging.HostAddress, Bytes.data(), Bytes.size_bytes());
        VkCommandBuffer Commands = Device.BeginSingleTimeCommands();
        if (Commands == VK_NULL_HANDLE)
        {
            Device.ReleaseBuffer(Staging);
            return false;
        }
        VkImageMemoryBarrier Transfer { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        Transfer.srcAccessMask = (PreviousLayout == VK_IMAGE_LAYOUT_UNDEFINED)
            ? VkAccessFlags{ 0u }
            : VkAccessFlags{ VK_ACCESS_SHADER_READ_BIT };
        Transfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        Transfer.oldLayout = PreviousLayout;
        Transfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        Transfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        Transfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        Transfer.image = Image.ImageHandle;
        Transfer.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
        vkCmdPipelineBarrier(Commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            0u, 0u, nullptr, 0u, nullptr, 1u, &Transfer);
        VkBufferImageCopy Copy {};
        Copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u };
        Copy.imageExtent = { Width, Height, 1u };
        vkCmdCopyBufferToImage(Commands, Staging.BufferHandle, Image.ImageHandle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &Copy);
        Transfer.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        Transfer.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        Transfer.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        Transfer.newLayout = FinalLayout;
        vkCmdPipelineBarrier(Commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u, 0u, nullptr, 0u, nullptr, 1u, &Transfer);
        const uint64_t Signal = Device.DispatchCommandBufferAsync(Commands);
        (void)Device.AwaitTimelineTick(Signal);
        Device.FreeCommandBuffer(Commands);
        Device.ReleaseBuffer(Staging);
        return Signal != 0u;
    };
    Check(UploadPixels(WorldImage, std::as_bytes(std::span(WorldPixels)), VK_IMAGE_LAYOUT_UNDEFINED,
                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL), "World display uploaded");
    Check(UploadPixels(PositionImage, std::as_bytes(std::span(Positions)), VK_IMAGE_LAYOUT_UNDEFINED,
                       VK_IMAGE_LAYOUT_GENERAL), "Unobstructed G-Buffer uploaded");

    SimulationViewportCompositeRequest Request {};
    Request.WorldSourceView = WorldImage.ViewHandle;
    Request.WorldGBufPosMatView = PositionImage.ViewHandle;
    Request.TargetWidthPx = Width;
    Request.TargetHeightPx = Height;
    Request.HasPerspectiveCamera = true;
    Request.PerspectiveCamera.CameraOrigin = { 0.0f, -8.0f, 2.7f };
    Request.PerspectiveCamera.TargetPoint = { 0.0f, 0.0f, 0.9f };
    Request.PerspectiveCamera.ViewportWidthPx = Width;
    Request.PerspectiveCamera.ViewportHeightPx = Height;
    Request.RenderFeed.FluidVolume = Feed;
    Request.RenderFeed.SimulationSeconds = 40.0 / 30.0;
    Request.FluidRaymarchSteps = 40.0f;
    Request.DrawParticles = false;
    Request.DrawDeformables = false;
    SimulationViewportCompositeResult Result {};
    std::vector<uint8_t> UnoccludedPixels;
    std::vector<uint8_t> OccludedPixels;
    uint32_t ReadWidth = 0u;
    uint32_t ReadHeight = 0u;
    const bool FirstStack = Optics.CompositeOntoGpuViewport(Request, Result);
    const bool FirstReadback = FirstStack && Optics.ReadbackLastCompositeRgba8(UnoccludedPixels, ReadWidth, ReadHeight);
    Check(FirstReadback && ReadWidth == Width && ReadHeight == Height && Result.FluidDepthSource == 1u,
          "Native half-resolution fluid output read back at odd dimensions with texture-backed depth");
    const std::filesystem::path OutputDirectory = "Exhibits/Images/VehicleTyreFluid";
    if (FirstReadback)
    {
        Check(Frontier::Codecs::WriteLosslessRgba8PngFile(OutputDirectory / "NativeFluidUnoccluded.png", Width, Height, UnoccludedPixels),
              "Unoccluded native fluid diagnostic PNG written");
    }

    const auto Basis = ComputeCameraBasis(Request.PerspectiveCamera);
    const auto NearSurface = Basis.CameraOrigin + Basis.ForwardAxis;
    for (uint32_t Y = 0u; Y < Height; ++Y)
    {
        for (uint32_t X = 0u; X < Width; ++X)
        {
            if (ObstructedPixel(X, Y)) Positions[static_cast<size_t>(Y) * Width + X] = { NearSurface.X, NearSurface.Y, NearSurface.Z, 1.0f };
        }
    }
    Check(UploadPixels(PositionImage, std::as_bytes(std::span(Positions)), VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL),
          "Opaque Z-up foreground depths uploaded");
    const bool SecondStack = Optics.CompositeOntoGpuViewport(Request, Result);
    const bool SecondReadback = SecondStack && Optics.ReadbackLastCompositeRgba8(OccludedPixels, ReadWidth, ReadHeight);
    Check(SecondReadback, "Depth-occluded native fluid output read back");
    if (FirstReadback && SecondReadback)
    {
        uint32_t UnoccludedChanged = 0u;
        uint32_t OccludedChanged = 0u;
        uint32_t VisibleSmokePixels = 0u;
        for (uint32_t Y = 44u; Y < Height - 14u; ++Y)
        {
            for (uint32_t X = 4u; X < Width - 4u; ++X)
            {
                const size_t Pixel = (static_cast<size_t>(Y) * Width + X) * 4u;
                if (X >= Width / 2u - 28u && X < Width / 2u + 4u)
                {
                    if (std::memcmp(UnoccludedPixels.data() + Pixel, WorldPixels.data() + Pixel, 4u) != 0) ++UnoccludedChanged;
                    if (std::memcmp(OccludedPixels.data() + Pixel, WorldPixels.data() + Pixel, 4u) != 0) ++OccludedChanged;
                }
                else if (X > Width / 2u + 12u && std::memcmp(OccludedPixels.data() + Pixel, WorldPixels.data() + Pixel, 4u) != 0)
                {
                    ++VisibleSmokePixels;
                }
            }
        }
        Check(UnoccludedChanged > 20u, "Control image contains actual native fluid over the foreground test region");
        Check(OccludedChanged == 0u, "Opaque foreground pixels remain bit-exact after 2x2 min-depth fluid occlusion");
        Check(VisibleSmokePixels > 20u, "Unblocked smoke/fire remains visible beside the occluder");
        Check(std::memcmp(OccludedPixels.data(), WorldPixels.data(), 4u) == 0, "An untouched sky pixel is bit-exact through inverse/forward ACES compositing");
        Check(Frontier::Codecs::WriteLosslessRgba8PngFile(OutputDirectory / "NativeFluidDepthOcclusion.png", Width, Height, OccludedPixels),
              "Depth-occluded native fluid diagnostic PNG written");
    }

    auto PositionBuffer = Device.AllocateBuffer(Positions.size() * sizeof(Positions[0]), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    auto NormalBuffer = Device.AllocateBuffer(Positions.size() * sizeof(Positions[0]), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    const bool BufferDepthReady = PositionBuffer.HostAddress != nullptr && NormalBuffer.HostAddress != nullptr;
    Check(BufferDepthReady, "Portal-route position/normal storage buffers allocated for depth parity");
    if (BufferDepthReady)
    {
        auto* PositionWords = static_cast<std::array<float, 4>*>(PositionBuffer.HostAddress);
        auto* NormalWords = static_cast<std::array<float, 4>*>(NormalBuffer.HostAddress);
        for (size_t Pixel = 0u; Pixel < Positions.size(); ++Pixel)
        {
            PositionWords[Pixel] = Positions[Pixel];
            const bool OpaqueHit = Positions[Pixel][3] != 0.0f;
            PositionWords[Pixel][3] = OpaqueHit ? 0.0f : -1.0f;
            // A sky position can retain a first-hit glass pick token; its negative mask must still exclude it.
            NormalWords[Pixel] = { 0.0f, 0.0f, 1.0f, 1.0f };
        }
        Request.WorldGBufPosMatView = VK_NULL_HANDLE;
        Request.WorldGBufPositionBuffer = PositionBuffer.BufferHandle;
        Request.WorldGBufNormalBuffer = NormalBuffer.BufferHandle;
        std::vector<uint8_t> BufferOccludedPixels {};
        const bool BufferStack = Optics.CompositeOntoGpuViewport(Request, Result);
        const bool BufferRead = BufferStack && Optics.ReadbackLastCompositeRgba8(BufferOccludedPixels, ReadWidth, ReadHeight);
        Check(BufferRead && Result.FluidDepthSource == 2u, "Native buffer-backed 2x2 depth march and HDR stack read back");
        Check(BufferRead && SecondReadback && BufferOccludedPixels == OccludedPixels,
              "Portal-route buffers preserve opaque zero masks, ignore sky and match the SurfelGi texture result bit-exactly");
        Request.WorldGBufPosMatView = PositionImage.ViewHandle;
        Request.WorldGBufPositionBuffer = VK_NULL_HANDLE;
        Request.WorldGBufNormalBuffer = VK_NULL_HANDLE;
    }
    if (PositionBuffer.BufferHandle != VK_NULL_HANDLE) Device.ReleaseBuffer(PositionBuffer);
    if (NormalBuffer.BufferHandle != VK_NULL_HANDLE) Device.ReleaseBuffer(NormalBuffer);

    Solver.SetFixedStepRateHz(30.0f);
    Check(Solver.RelocateWorldGrid(UnusedCpuFallback, { 0.64f, 1.5f, 0.0f }, Settings.Boundary, {}), "A native rolling-window relocation is queued");
    Solver.ExecuteStep(UnusedCpuFallback, Settings, Sources, {}, {}, 1.0f / 120.0f);
    Check(std::fabs(Solver.InspectVolumeGpuFeed().CentreMeters[0] - Feed.CentreMeters[0]) < 1.0e-5f,
          "A render tick before the next 30 Hz solve retains the resident volume's world coordinates");
    for (uint32_t Tick = 0u; Tick < 3u; ++Tick) Solver.ExecuteStep(UnusedCpuFallback, Settings, Sources, {}, {}, 1.0f / 120.0f);
    Check(Solver.InspectVolumeGpuFeed().CentreMeters[0] > Feed.CentreMeters[0] + 0.5f,
          "The published centre advances only after the texture shift is submitted");
    (void)Device.AwaitTimelineTick(Solver.InspectVolumeGpuFeed().LastSubmittedTimeline);
    Solver.SetFixedStepRateHz(0.0f);
    FluidColliderBox SolidBox {};
    SolidBox.CentreMeters = { -0.80f, 0.55f, 0.0f };
    SolidBox.Axes = {{ { 0.8f, 0.0f, 0.6f }, { 0.0f, 1.0f, 0.0f }, { -0.6f, 0.0f, 0.8f } }};
    SolidBox.HalfExtentMeters = { 0.65f, 0.35f, 0.40f };
    for (uint32_t Tick = 0u; Tick < 4u; ++Tick)
    {
        Solver.ExecuteStep(UnusedCpuFallback, Settings, Sources, {}, {}, 1.0f / 30.0f, &SolidBox);
    }
    const auto ObstructedFeed = Solver.InspectVolumeGpuFeed();
    (void)Device.AwaitTimelineTick(ObstructedFeed.LastSubmittedTimeline);
    std::vector<uint16_t> StateWords;
    std::vector<uint16_t> VelocityWords;
    const bool StateRead = ReadNativeFluidWords(Device, Solver.InspectActiveStateImage(), StateWords);
    const bool VelocityRead = ReadNativeFluidWords(Device, Solver.InspectActiveVelocityImage(), VelocityWords);
    Check(StateRead && VelocityRead, "Native OBB scalar and velocity fields read back for CPU/Slang solid-cell agreement");
    if (StateRead && VelocityRead)
    {
        SparseTileBank Coordinates {};
        Coordinates.ConfigureFixed(ObstructedFeed.GridCells, ObstructedFeed.CellSizeMeters, ObstructedFeed.CentreMeters);
        const auto Volume = Coordinates.BuildVolumeUniforms(Settings.Boundary, {}, &SolidBox);
        uint32_t SolidCells = 0u;
        uint32_t OccupiedCells = 0u;
        bool SolidFieldsZero = true;
        for (uint32_t Z = 0u; Z < ObstructedFeed.GridCells[2]; ++Z)
        {
            for (uint32_t Y = 0u; Y < ObstructedFeed.GridCells[1]; ++Y)
            {
                for (uint32_t X = 0u; X < ObstructedFeed.GridCells[0]; ++X)
                {
                    const size_t Word = ((static_cast<size_t>(Z) * ObstructedFeed.GridCells[1] + Y) * ObstructedFeed.GridCells[0] + X) * 4u;
                    if (IsSolidAtFluidCell(Volume, { static_cast<int32_t>(X), static_cast<int32_t>(Y), static_cast<int32_t>(Z) }))
                    {
                        ++SolidCells;
                        for (size_t Channel = 0u; Channel < 4u; ++Channel)
                        {
                            SolidFieldsZero = SolidFieldsZero && (StateWords[Word + Channel] & 0x7fffu) == 0u &&
                                (VelocityWords[Word + Channel] & 0x7fffu) == 0u;
                        }
                    }
                    else if ((StateWords[Word] & 0x7fffu) != 0u)
                    {
                        ++OccupiedCells;
                    }
                }
            }
        }
        Check(SolidCells > 20u && SolidFieldsZero, "Native Slang transport leaves every CPU-classified OBB cell empty and motionless");
        Check(OccupiedCells > 100u, "Native fluid remains active outside the OBB");
    }
    Solver.SetIdleEarlyOutEnabled(true, 0.5f);
    Solver.ExecuteStep(UnusedCpuFallback, Settings, Sources, {}, {}, 1.0f / 30.0f);
    for (uint32_t Tick = 0u; Tick < 20u; ++Tick) Solver.ExecuteStep(UnusedCpuFallback, Settings, {}, {}, {}, 0.05f);
    const auto SleepingTicks = Solver.InspectTelemetry().CompletedTicks;
    const auto SleepingDispatches = Solver.InspectTelemetry().TotalDispatches;
    Solver.ExecuteStep(UnusedCpuFallback, Settings, {}, {}, {}, 0.05f);
    Check(!Solver.InspectTelemetry().HasActiveFluid && Solver.InspectTelemetry().CompletedTicks == SleepingTicks &&
          Solver.InspectTelemetry().TotalDispatches == SleepingDispatches, "Native idle ticks dispatch no fluid work");
    std::array<FluidReleaseSourceParameters, 1> HeatOnly { Sources[0] };
    HeatOnly[0].Density = 0.0f;
    HeatOnly[0].Temperature = 0.5f;
    HeatOnly[0].Fuel = 0.0f;
    Solver.ExecuteStep(UnusedCpuFallback, Settings, HeatOnly, {}, {}, 1.0f / 30.0f);
    (void)Device.AwaitTimelineTick(Solver.InspectVolumeGpuFeed().LastSubmittedTimeline);
    const bool WokenRead = ReadNativeFluidWords(Device, Solver.InspectActiveStateImage(), StateWords);
    bool ExpiredDensityCleared = WokenRead;
    for (size_t Word = 0u; Word < StateWords.size(); Word += 4u) ExpiredDensityCleared = ExpiredDensityCleared && (StateWords[Word] & 0x7fffu) == 0u;
    Check(ExpiredDensityCleared, "The native wake solve clears stale smoke with the existing GPU shift program");
    const auto BeforeBudgetTicks = Solver.InspectTelemetry().CompletedTicks;
    Solver.ConfigurePresentationOrdinal(900u);
    for (uint32_t Substep = 0u; Substep < 4u; ++Substep)
    {
        Solver.ConfigurePresentationOrdinal(900u);
        Solver.ExecuteStep(UnusedCpuFallback, Settings, HeatOnly, {}, {}, 1.0f / 30.0f);
    }
    Check(Solver.InspectTelemetry().CompletedTicks == BeforeBudgetTicks + 1u,
          "Four native fixed callbacks sharing one presentation ordinal execute exactly one solve");
    Solver.ConfigurePresentationOrdinal(901u);
    Solver.ExecuteStep(UnusedCpuFallback, Settings, HeatOnly, {}, {}, 1.0f / 30.0f);
    Check(Solver.InspectTelemetry().CompletedTicks == BeforeBudgetTicks + 2u,
          "The next native presentation ordinal permits one new solve");
    (void)Device.AwaitTimelineTick(Solver.InspectVolumeGpuFeed().LastSubmittedTimeline);
    Optics.TeardownOverlay();
    Solver.Teardown();
    Device.ReleaseImage2D(PositionImage);
    Device.ReleaseImage2D(WorldImage);
}
#endif

} // namespace

int main(int ArgumentCount, char** Arguments)
{
    using namespace Frontier::SimulationSpace;
    using namespace Frontier::SimulationSpace::Fluid;
    using namespace Frontier::SimulationSpace::Deformable;
    using namespace Frontier::SimulationSpace::PhysicsSpace;
    using namespace Frontier::GeometricRaster;
    using namespace Frontier::Mathematics;

    std::cout << "=== Frontier Vehicle Tyre Physics + 3D FEM + Infinite World Smoke/Fire + GI Validation ===\n";

    // -----------------------------------------------------------------------------------------------------------------
    // TEST 1: Phase 1 Tyre Specification & Physical Constants Sanity
    // -----------------------------------------------------------------------------------------------------------------
    std::cout << "\n[Test 1] Phase 1 PacejkaTireSpecification 4-Node Thermal & Pyrolysis Defaults\n";
    {
        PacejkaTireSpecification spec {};
        Check(spec.ColdInflationPsi > 25.0f && spec.ColdInflationPsi < 50.0f, "ColdInflationPsi realistic (35 PSI)");
        Check(spec.SmokeOnsetTempK < spec.SmokeFullTempK, "Pyrolysis smoke onset < full temp");
        Check(spec.SmokeFullTempK < spec.IgnitionTempK, "Smoke full temp < rubber vapour ignition temp");
        Check(spec.IgnitionTempK < spec.BlowoutTempK, "Ignition temp < blowout temp");
        Check(spec.FlashThermalMassJPerK < spec.TreadThermalMassJPerK && spec.TreadThermalMassJPerK < spec.CarcassThermalMassJPerK,
              "4-node thermal mass hierarchy (C_flash < C_tread < C_carcass)");
    }

    // -----------------------------------------------------------------------------------------------------------------
    // TEST 2: Phase 2 3D Neo-Hookean FEM Softbody Tyres (Live PSI, Sidewall Shear, Blowout, Sleep Cache, LOD)
    // -----------------------------------------------------------------------------------------------------------------
    std::cout << "\n[Test 2] Phase 2 3D FEM Softbody Tyres (Live PSI, Shear, Blowout, Sleep Cache, LOD)\n";
    {
        VehicleTireDeformBridge fem {};
        VehicleTireLodPolicy policy {};
        policy.LiveFemMaxDistanceMeters  = 18.0f;
        policy.LiveXpbdMaxDistanceMeters = 45.0f;
        policy.MaxRealtimeSubsteps       = 4u;
        policy.AllowStationarySleepCache = true;
        fem.Initialize(policy, nullptr);
        Check(fem.Initialized(), "VehicleTireDeformBridge initialized");

        std::array<VehicleWheelDeformInput, 4u> inputs {};
        for (uint32_t i = 0u; i < 4u; ++i)
        {
            inputs[i].InContact           = true;
            inputs[i].VerticalLoadNewtons = 4200.0f;
            inputs[i].AngularVelocityRadS = 0.0f;
            inputs[i].CarcassTempKelvin   = 300.0f;
            inputs[i].ColdPressurePsi     = 35.0f;
            inputs[i].LivePressurePsi     = 35.0f;
            inputs[i].LateralForceNewtons = 0.0f;
            inputs[i].BlowoutActive       = false;
        }

        // First solve settles parked wheels
        fem.StepAllWheels(inputs, 1.0f / 60.0f, 0.016f, 8.0f);
        const auto telFirst = fem.InspectTelemetry(WheelCornerOrdinal::RearLeft);
        Check(telFirst.ActiveTier == WheelSolverTier::LiveFem3D, "Close camera (8m) selects LiveFem3D");
        Check(std::fabs(telFirst.EffectivePressurePsi - 35.0f) < 0.1f, "Live Ideal-Gas PSI fed directly into FEM");
        Check(!telFirst.SkippedViaSleepCache, "Initial solve runs FEM");

        // Second parked frame MUST hit stationary sleep cache (0.00 ms!)
        const auto tSleep0 = std::chrono::steady_clock::now();
        fem.StepAllWheels(inputs, 1.0f / 60.0f, 0.033f, 8.0f);
        const auto tSleep1 = std::chrono::steady_clock::now();
        const double sleepUs = std::chrono::duration<double, std::micro>(tSleep1 - tSleep0).count();
        const auto telParked = fem.InspectTelemetry(WheelCornerOrdinal::RearLeft);
        Check(telParked.SkippedViaSleepCache, "Parked wheel hits stationary sleep cache (0.00 ms)");
        std::cout << "    [Info] Parked 4-wheel FEM sleep-cache time = " << sleepUs << " us\n";

        // High-G drift with hot tyre + lateral load + pressure rise
        for (uint32_t i = 0u; i < 4u; ++i)
        {
            inputs[i].AngularVelocityRadS = 24.0f;
            inputs[i].CarcassTempKelvin   = 445.0f;
            inputs[i].LivePressurePsi     = 41.5f;
            inputs[i].LateralForceNewtons = 3900.0f;
        }
        const auto tDrift0 = std::chrono::steady_clock::now();
        fem.StepAllWheels(inputs, 1.0f / 60.0f, 0.050f, 8.0f);
        const auto tDrift1 = std::chrono::steady_clock::now();
        const double driftMs = std::chrono::duration<double, std::milli>(tDrift1 - tDrift0).count();
        const auto telDrift = fem.InspectTelemetry(WheelCornerOrdinal::RearLeft);
        Check(!telDrift.SkippedViaSleepCache, "Active drifting wheel wakes FEM solver");
        Check(telDrift.SidewallShearMeters > 0.01f, "Drift lateral force generates realistic sidewall shear");
        Check(std::fabs(telDrift.EffectivePressurePsi - 41.5f) < 0.1f, "Hot Ideal-Gas PSI propagated to FEM");
        std::cout << "    [Info] Active 4-wheel 3D FEM drift step = " << driftMs << " ms, shear = "
                  << (telDrift.SidewallShearMeters * 1000.0f) << " mm\n";

        // Blowout collapse test
        inputs[2].BlowoutActive   = true;
        inputs[2].LivePressurePsi = 0.0f;
        fem.StepAllWheels(inputs, 1.0f / 60.0f, 0.066f, 8.0f);
        const auto telBlowout = fem.InspectTelemetry(WheelCornerOrdinal::RearLeft);
        Check(telBlowout.EffectivePressurePsi <= 0.01f, "Blowout collapses FEM pneumatic pressure to 0 PSI");
        Check(telBlowout.SidewallShearMeters > telDrift.SidewallShearMeters, "Blowout softens lateral sidewall stiffness");

        // Distance LOD test
        fem.StepAllWheels(inputs, 1.0f / 60.0f, 0.083f, 30.0f);
        Check(fem.InspectTelemetry(WheelCornerOrdinal::FrontLeft).ActiveTier == WheelSolverTier::LivePneumaticXpbd,
              "Mid-distance (30m) auto-switches to LivePneumaticXpbd");
        Check(fem.SelectTierForDistance(60.0f) == WheelSolverTier::LivePneumaticXpbd,
              "Far distance (60m) safely falls back to LivePneumaticXpbd when no baked VAT atlas is bound");
    }

    // -----------------------------------------------------------------------------------------------------------------
    // TEST 3 & 4: Infinite World-Space Tyre Smoke & Fire + 0.00 ms Idle Early-Out + Dynamic GI Fire Lights
    // -----------------------------------------------------------------------------------------------------------------
    std::cout << "\n[Test 3 & 4] Infinite World-Space Smoke/Fire, Idle Early-Out, World Relocation & GI Fire Lights\n";
    {
        VehicleTyreFluidCoupling coupling {};
        VehicleTyreFluidConfiguration cfg {};
        cfg.GridCells          = { 32u, 14u, 32u }; // Fast headless CPU validation resolution
        cfg.CellSizeMeters     = 0.35f;
        cfg.FixedFluidStepHz   = 30.0f;
        cfg.PressureIterations = 10u;
        cfg.EnableGiFireLights = true;
        cfg.EnableIdleEarlyOut = true;

        Check(coupling.Initialize(cfg, { 0.0f, 0.0f, 0.0f }), "VehicleTyreFluidCoupling initialized");

        WorldSceneSpecification worldScene {};
        const uint64_t initialStaticGen  = worldScene.StaticLightGeneration;
        const uint64_t initialDynamicGen = worldScene.DynamicLightGeneration;

        // 3A. Cold idle driving: MUST skip 100% of fluid dispatches (0.00 ms!) and add 0 GI lights
        std::array<WheelCornerReading, 4u> coldCorners {
            MakeCorner( 1.3f,  0.8f, 0.0f, 305.0f, 308.0f, 302.0f, 300.0f, 35.2f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4000.0f, 0.0f, 20.0f, false),
            MakeCorner( 1.3f, -0.8f, 0.0f, 305.0f, 308.0f, 302.0f, 300.0f, 35.2f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4000.0f, 0.0f, 20.0f, false),
            MakeCorner(-1.3f,  0.8f, 0.0f, 305.0f, 308.0f, 302.0f, 300.0f, 35.2f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4000.0f, 0.0f, 20.0f, false),
            MakeCorner(-1.3f, -0.8f, 0.0f, 305.0f, 308.0f, 302.0f, 300.0f, 35.2f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4000.0f, 0.0f, 20.0f, false)
        };
        const RigidOrientationQuaternion identQ { 0.0f, 0.0f, 0.0f, 1.0f };

        const auto tIdle0 = std::chrono::steady_clock::now();
        for (int f = 0; f < 120; ++f)
        {
            coupling.StepFromVehicleCorners(
                { static_cast<float>(f) * 0.25f, 0.0f, 0.45f },
                identQ,
                { 15.0f, 0.0f, 0.0f },
                coldCorners,
                1.0f / 60.0f,
                &worldScene);
        }
        const auto tIdle1 = std::chrono::steady_clock::now();
        const double idleUsPerFrame = std::chrono::duration<double, std::micro>(tIdle1 - tIdle0).count() / 120.0;
        const auto telIdle = coupling.InspectTelemetry();
        Check(telIdle.FluidStepCount == 0ull, "Idle early-out executes 0 fluid steps when tyres are cold");
        Check(telIdle.IdleSkippedTicks == 120ull, "All 120 cold ticks skipped cleanly");
        Check(!telIdle.FluidActive, "FluidActive is false when idle (0.00 ms raymarch skip)");
        Check(worldScene.PointLights.empty(), "Zero GI fire lights registered when tyres are cold");
        Check(worldScene.StaticLightGeneration == initialStaticGen, "StaticLightGeneration untouched (0 clipmap rebakes)");
        std::cout << "    [Info] Idle cruising overhead = " << idleUsPerFrame << " us/frame\n";

        // 3B. Rear-tyre burnout + drift turn + tyre fire ignition
        const float startX = 30.0f;
        std::array<WheelCornerReading, 4u> burnCorners {
            MakeCorner(startX + 1.3f,  0.8f, 0.0f, 360.0f, 375.0f, 340.0f, 330.0f, 38.2f, 0.0f,  0.0f,  0.0f,  0.0f,  0.0f, 3800.0f,  400.0f, 18.0f, false),
            MakeCorner(startX + 1.3f, -0.8f, 0.0f, 360.0f, 375.0f, 340.0f, 330.0f, 38.2f, 0.0f,  0.0f,  0.0f,  0.0f,  0.0f, 3800.0f,  400.0f, 18.0f, false),
            MakeCorner(startX - 1.3f,  0.8f, 0.0f, 625.0f, 650.0f, 540.0f, 470.0f, 51.4f, 1.35f, 1.25f, 0.82f, 14.0f, 6.5f, 4400.0f, 3400.0f, 88.0f, false),
            MakeCorner(startX - 1.3f, -0.8f, 0.0f, 635.0f, 660.0f, 550.0f, 480.0f, 52.1f, 1.45f, 1.35f, 0.88f, 14.0f, 6.5f, 4400.0f, 3400.0f, 92.0f, false)
        };

        // Step 12 frames (0.2s) while turning & drifting across multiple world cells
        for (int f = 0; f < 12; ++f)
        {
            const float dx = static_cast<float>(f) * 0.30f;
            const float dy = static_cast<float>(f) * 0.22f;
            for (uint32_t c = 0u; c < 4u; ++c)
            {
                burnCorners[c].ContactPointWorldM.X += 0.30f;
                burnCorners[c].ContactPointWorldM.Y += 0.22f;
            }
            const float yaw = static_cast<float>(f) * 0.14f;
            const RigidOrientationQuaternion turnQ { 0.0f, 0.0f, std::sin(yaw * 0.5f), std::cos(yaw * 0.5f) };
            coupling.StepFromVehicleCorners(
                { startX + dx, dy, 0.45f },
                turnQ,
                { 9.0f, 6.5f, 0.0f },
                burnCorners,
                1.0f / 60.0f,
                &worldScene);
        }

        const auto telBurn = coupling.InspectTelemetry();
        Check(telBurn.FluidActive, "FluidActive transitions true during burnout/fire");
        Check(telBurn.ActiveSmokeWheels == 2u, "Both smoking rear tyres coupled (ActiveSmokeWheels == 2)");
        Check(telBurn.ActiveFireWheels == 2u, "Both burning rear tyres coupled (ActiveFireWheels == 2)");
        Check(telBurn.ActiveColliderCount == 1u, "One moving chassis OBB obstructs the fluid");
        Check(telBurn.FluidStepCount >= 5ull, "30 Hz fluid cadence stepped smoothly during 60 Hz ticks");
        Check(telBurn.RelocationCount > 0ull, "Infinite world-space grid relocated by whole cells as car turned");
        Check(telBurn.ResidentSparseTiles > 0u, "SparseTileBank pinned active world tiles");

        // Verify world-space smoke density & temperature actually accumulated in the fluid volume!
        float peakDensity = 0.0f;
        float peakTemp    = 0.0f;
        for (const auto& cell : coupling.InspectHeadlessState().State.Cells)
        {
            peakDensity = std::max(peakDensity, cell[0]);
            peakTemp    = std::max(peakTemp, cell[1]);
        }
        Check(peakDensity > 0.25f, "Dense rubber pyrolysis smoke accumulated in world-space volume");
        Check(peakTemp > 1.15f, "Burning tyre flame temperature exceeds combustion threshold in volume");
        std::cout << "    [Info] World-space volume peakDensity = " << peakDensity
                  << ", peakTemp = " << peakTemp
                  << ", relocations = " << telBurn.RelocationCount
                  << ", sparseTiles = " << telBurn.ResidentSparseTiles << "\n";

        // Verify GI Dynamic Fire Lights registered properly!
        Check(telBurn.RegisteredGiFireLights == 2u, "2 burning rear tyres registered 2 dynamic GI point lights");
        Check(worldScene.PointLights.size() == 2u, "WorldSceneSpecification::PointLights holds both tyre fire lights");
        Check(worldScene.DynamicLightGeneration > initialDynamicGen, "DynamicLightGeneration incremented for live GI updates");
        Check(worldScene.StaticLightGeneration == initialStaticGen, "StaticLightGeneration UNCHANGED (0 static clipmap invalidations!)");
        if (worldScene.PointLights.size() == 2u)
        {
            const auto& L0 = worldScene.PointLights[0];
            Check(L0.Mobility == LightMobility::Dynamic, "Fire point light mobility is LightMobility::Dynamic");
            Check(L0.LightRigGroupId == VehicleTyreFluidCoupling::kTyreFireLightRigGroupId, "Fire light tagged with 'TFIR' rig group");
            Check(L0.Intensity > 20.0f && L0.RangeMeters > 10.0f, "Fire light has realistic blazing intensity & range");
            Check(L0.Color.R > L0.Color.G && L0.Color.G > L0.Color.B, "Fire light has warm blackbody flame chromaticity");
        }

        // Verify Volumetric Shadowing (SunOpticalDepth) & Fire Radiance on active volume (Phase 5!)
        const auto& cpuSim = coupling.InspectHeadlessState();
        FluidVolumeRenderSettings renderCfg {};
        renderCfg.DensityScale   = 2.35f;
        renderCfg.Absorption     = 1.35f;
        renderCfg.FireIntensity  = 2.85f;
        renderCfg.FireThreshold  = 0.85f;
        renderCfg.ShadowSteps    = 8u;
        const auto volUbo = cpuSim.TileBank.BuildVolumeUniforms(FluidBoundaryOrdinal::InfiniteFloor, {});
        const auto cam    = BuildFluidPerspectiveCamera(
            { startX + 3.0f, 3.5f, 6.0f },
            { startX + 2.0f, 0.8f, 1.5f },
            0.785398f,
            640u,
            360u);
        const auto rayUbo = BuildFluidVolumeRaymarchUniforms(volUbo, renderCfg, cam, false, 1u);
        const std::array<float, 3> halfExt {
            static_cast<float>(volUbo.GridBoundary[0]) * volUbo.GridCentreCellSize[3] * 0.5f,
            static_cast<float>(volUbo.GridBoundary[1]) * volUbo.GridCentreCellSize[3] * 0.5f,
            static_cast<float>(volUbo.GridBoundary[2]) * volUbo.GridCentreCellSize[3] * 0.5f
        };
        const std::array<float, 3> boxMin {
            volUbo.GridCentreCellSize[0] - halfExt[0],
            volUbo.GridCentreCellSize[1] - halfExt[1],
            volUbo.GridCentreCellSize[2] - halfExt[2]
        };
        const std::array<float, 3> boxMax {
            volUbo.GridCentreCellSize[0] + halfExt[0],
            volUbo.GridCentreCellSize[1] + halfExt[1],
            volUbo.GridCentreCellSize[2] + halfExt[2]
        };
        const std::array<float, 3> shadowSampleWorld {
            burnCorners[2].ContactPointWorldM.X,
            0.05f,
            -burnCorners[2].ContactPointWorldM.Y
        };
        const float sunTau = EvaluateSunOpticalDepthCpu(rayUbo, cpuSim.State, shadowSampleWorld, boxMin, boxMax);
        const auto fireRgb = EvaluateFireRadianceCpu(rayUbo, peakTemp);
        Check(sunTau > 0.01f, "Volumetric smoke casts nonzero sun optical-depth shadow onto tarmac below tyre");
        Check(fireRgb[0] > 0.5f && fireRgb[0] > fireRgb[2], "Volumetric fire radiance outputs hot orange-yellow flame emission");
        std::cout << "    [Info] Tarmac cast smoke shadow optical depth tau = " << sunTau
                  << " (transmittance = " << std::exp(-sunTau) << "), fireRadiance = ("
                  << fireRgb[0] << ", " << fireRgb[1] << ", " << fireRgb[2] << ")\n";

        // 3C. Extinguish fire -> verify clean GI point light removal without touching static lights
        coupling.StepFromVehicleCorners({ startX + 4.0f, 2.8f, 0.45f }, identQ, { 10.0f, 0.0f, 0.0f }, coldCorners, 1.0f / 60.0f, &worldScene);
        Check(worldScene.PointLights.empty(), "Extinguished tyre fire cleanly removes dynamic GI point lights");
        Check(worldScene.StaticLightGeneration == initialStaticGen, "StaticLightGeneration still untouched after fire extinguish");
    }

    // -----------------------------------------------------------------------------------------------------------------
    // TEST 5: Source hysteresis, thermal separation, six-slot budgeting, paired flame seats and moving idle shutdown
    // -----------------------------------------------------------------------------------------------------------------
    std::cout << "\n[Test 5] Unified Fluid Source Projection Regressions\n";
    {
        const VehicleTyreFluidConfiguration Defaults {};
        Check(Defaults.GridCells == std::array<uint32_t, 3>{ 80u, 24u, 80u } && Defaults.PressureIterations == 12u,
              "AutoSpace uses the budgeted 80x24x80 grid and 12 pressure sweeps");
        Check(Defaults.FixedFluidStepHz == 30.0f && Defaults.IdleSleepGraceSec == 12.0f && Defaults.UseMacCormack,
              "30 Hz MacCormack solver retains the 12 second smoke tail");
        Check(sizeof(FluidInjectUniformBlock) == 560u && sizeof(FluidSunTransmittanceUniformBlock) == 208u,
              "Injection and sunlight shader uniform byte sizes remain compatible");

        VehicleTyreFluidCoupling Projection {};
        VehicleTyreFluidConfiguration Configuration {};
        Configuration.GridCells          = { 12u, 8u, 12u };
        Configuration.FixedFluidStepHz   = 0.0f;
        Configuration.PressureIterations = 4u;
        Configuration.IdleSleepGraceSec  = 0.5f;
        Check(Projection.Initialize(Configuration), "Compact source-projection validation initialized");
        WorldSceneSpecification Lighting {};
        const uint64_t StaticGeneration = Lighting.StaticLightGeneration;
        std::array<WheelCornerReading, 4u> Corners {};
        for (uint32_t Corner = 0u; Corner < 4u; ++Corner)
        {
            Corners[Corner].InContact = true;
            Corners[Corner].ContactPointWorldM = { (Corner < 2u) ? 1.30f : -1.30f, (Corner & 1u) ? -0.8f : 0.8f, 0.0f };
            Corners[Corner].WheelHubLocalMeters = { Corners[Corner].ContactPointWorldM.X, Corners[Corner].ContactPointWorldM.Y, 0.34f };
        }
        const auto ColdCorners = Corners;
        const RigidOrientationQuaternion Rotation { 0.0f, 0.0f, 0.0f, 1.0f };
        const auto Advance = [&](uint32_t Ticks, const Axis3D& Velocity = Axis3D{})
        {
            for (uint32_t Tick = 0u; Tick < Ticks; ++Tick)
            {
                Projection.StepFromVehicleCorners({ 0.0f, 0.0f, 0.45f }, Rotation, Velocity, Corners, 1.0f / 60.0f, &Lighting);
            }
        };

        Corners[2].LongitudinalForceN = 150.0f;
        Corners[2].SlipSpeedMps = 1.0f;
        Advance(20u);
        Check(!Projection.InspectTelemetry().FluidActive, "150 W cannot engage a previously cold tyre");
        Corners[2].LongitudinalForceN = 250.0f;
        Advance(20u);
        Check(Projection.InspectTelemetry().ActiveSmokeWheels == 1u, "250 W engages smoke without a pyrolysis reading");
        Corners[2].LongitudinalForceN = 150.0f;
        Advance(20u);
        Check(Projection.InspectTelemetry().ActiveSmokeWheels == 1u, "An engaged tyre keeps smoking at 150 W (120 W release)");
        const float PreviousFlux = Projection.InspectTelemetry().TotalSmokeFlux;
        Corners[2].LongitudinalForceN = 0.0f;
        Advance(1u);
        Check(Projection.InspectTelemetry().TotalSmokeFlux > 0.0f && Projection.InspectTelemetry().TotalSmokeFlux < PreviousFlux,
              "Release uses a falling ramp instead of an instantaneous cutoff");
        Advance(80u);
        Check(!Projection.InspectTelemetry().FluidActive, "The compact idle grace expires after release");

        for (auto& Corner : Corners)
        {
            Corner.SmokeEmissionRate = 1.0f;
            Corner.SlipSpeedMps = 0.0f;
            Corner.FlashTempKelvin = 850.0f;
            Corner.TreadTempKelvin = 650.0f;
        }
        Advance(25u);
        const auto SmokeSources = Projection.InspectLastSources();
        Check(SmokeSources.size() == kMaximumReleaseSources, "Four smoking tyres plus two prioritized arches fill exactly six slots");
        float DensitySum = 0.0f;
        bool SmokeThermalsValid = true;
        uint32_t ArchCount = 0u;
        for (const auto& Source : SmokeSources)
        {
            DensitySum += Source.Density;
            SmokeThermalsValid = SmokeThermalsValid && Source.Fuel == 0.0f &&
                Source.Temperature < Projection.InspectFluidStepSettings().FireThreshold * 0.65f;
            if (Source.SourceId.starts_with("arch_")) ++ArchCount;
        }
        Check(ArchCount == 2u, "Arch selection respects the existing injection ABI");
        Check(std::fabs(DensitySum - Projection.InspectTelemetry().TotalSmokeFlux * Configuration.SmokeGain) < 1.0e-3f,
              "Unselected arch shares stay at the tyre instead of losing smoke density");
        Check(SmokeThermalsValid, "Hot non-burning rubber cannot become incandescent fire or a fire-glow field");

        for (auto& Corner : Corners)
        {
            Corner.TireFireIntensity01 = 0.8f;
            Corner.FireFuelRate = 1.0f;
        }
        Advance(1u);
        uint32_t FlamePairs = 0u;
        bool FlamePairOffsetsValid = true;
        for (const auto& Source : Projection.InspectLastSources())
        {
            if (Source.Shape != ReleaseSourceShapeOrdinal::SpherePair) continue;
            ++FlamePairs;
            const float OffsetLength = std::sqrt(Source.Orientation[0] * Source.Orientation[0] +
                Source.Orientation[1] * Source.Orientation[1] + Source.Orientation[2] * Source.Orientation[2]);
            FlamePairOffsetsValid = FlamePairOffsetsValid && OffsetLength > 0.15f && Source.Fuel > 0.0f;
        }
        Check(FlamePairs == 4u && Projection.InspectLastSources().size() <= kMaximumReleaseSources,
              "All four burning tyres receive two flame seats without dropping a wheel or increasing the uniform ABI");
        Check(FlamePairOffsetsValid, "Sidewall and trailing-tread flame seats are spatially separated and fueled");
        Check(Lighting.PointLights.size() == 4u && Lighting.StaticLightGeneration == StaticGeneration,
              "Four TFIR lights affect dynamic lighting only");

        FluidReleaseSourceParameters Pair {};
        Pair.Shape = ReleaseSourceShapeOrdinal::SpherePair;
        Pair.PositionMeters = { 0.0f, 0.0f, 0.0f };
        Pair.Orientation = { 0.30f, 0.0f, 0.0f };
        Pair.RadiusMeters = 0.12f;
        Pair.Jitter = 0.0f;
        FluidVolumeUniformBlock Volume {};
        Volume.GridCentreCellSize[3] = 0.05f;
        const std::array<FluidReleaseSourceParameters, 1> PairSources { Pair };
        const auto Uniforms = BuildFluidInjectUniforms(Volume, 1u, PairSources, 1.0f / 30.0f, 0.0f);
        Check(std::fabs(EvaluateReleaseSourceMaskCpu(Uniforms, 0, { 0.30f, 0.0f, 0.0f }) - 0.6f) < 1.0e-5f &&
              std::fabs(EvaluateReleaseSourceMaskCpu(Uniforms, 0, { -0.30f, 0.0f, 0.0f }) - 0.4f) < 1.0e-5f,
              "Paired injection preserves the reference's 60/40 sidewall/tread weighting");
        Check(EvaluateReleaseSourceMaskCpu(Uniforms, 0, { 0.0f, 0.0f, 0.0f }) == 0.0f,
              "A paired source is two seats, not a larger replacement sphere");

        constexpr uint32_t Width = 320u;
        constexpr uint32_t Height = 96u;
        std::vector<uint8_t> MaskPixels(Width * Height * 4u, 255u);
        for (uint32_t Y = 0u; Y < Height; ++Y)
        {
            for (uint32_t X = 0u; X < Width; ++X)
            {
                const float Mask = EvaluateReleaseSourceMaskCpu(Uniforms, 0, {
                    (static_cast<float>(X) + 0.5f) / static_cast<float>(Width) * 1.20f - 0.60f,
                    (static_cast<float>(Y) + 0.5f) / static_cast<float>(Height) * 0.36f - 0.18f,
                    0.0f
                });
                const size_t Pixel = (static_cast<size_t>(Y) * Width + X) * 4u;
                MaskPixels[Pixel] = static_cast<uint8_t>(18.0f + Mask * 230.0f);
                MaskPixels[Pixel + 1u] = static_cast<uint8_t>(20.0f + Mask * 130.0f);
                MaskPixels[Pixel + 2u] = static_cast<uint8_t>(24.0f + Mask * 30.0f);
            }
        }
        const std::filesystem::path OutputDirectory = "Exhibits/Images/VehicleTyreFluid";
        std::filesystem::create_directories(OutputDirectory);
        Check(Frontier::Codecs::WriteLosslessRgba8PngFile(OutputDirectory / "FlameSeatMask.png", Width, Height, MaskPixels),
              "Deterministic paired-source mask PNG written (source-mask diagnostic, not a viewport capture)");

        Corners = ColdCorners;
        Advance(120u, { 12.0f, 0.0f, 0.0f });
        Check(!Projection.InspectTelemetry().FluidActive && Lighting.PointLights.empty(),
              "The momentum-only chassis wake cannot prevent sleep or retain TFIR lights while cruising");
        const uint64_t SleepingSteps = Projection.InspectTelemetry().FluidStepCount;
        Advance(10u, { 12.0f, 0.0f, 0.0f });
        Check(Projection.InspectTelemetry().FluidStepCount == SleepingSteps, "Sleeping cruise ticks perform no further fluid steps");

        Configuration.FixedFluidStepHz = 30.0f;
        Check(Projection.Initialize(Configuration), "Fixed-rate source validation reinitialized");
        Corners[2].SmokeEmissionRate = 1.0f;
        Projection.StepFromVehicleCorners({}, Rotation, {}, Corners, 1.0f / 15.0f);
        Check(Projection.InspectTelemetry().FluidStepCount == 1u, "A long game tick executes at most one fluid step");
        const auto Feed = Projection.InspectVolumeGpuFeed();
        Check(Feed.SunGridCells == std::array<uint32_t, 3>{ 6u, 4u, 6u }, "The native solver publishes half-resolution sunlight dimensions");
        Check(!Feed.GpuResident && Feed.StateViewHandle == 0u, "CPU-only validation never claims a resident GPU volume");

        Corners[2].AngularVelocityRadS = 10.0f / 0.34f;
        Projection.StepFromVehicleCorners({}, Rotation, { 10.0f, 0.0f, 0.0f }, Corners, 1.0f / 60.0f);
        Check(std::fabs(Projection.InspectLastSources()[0].VelocityMps[0] - 2.8f) < 1.0e-4f,
              "Rolling tread subtracts carried road speed before the 0.35 fling share");
        Corners[2].AngularVelocityRadS = 1000.0f;
        Projection.StepFromVehicleCorners({}, Rotation, {}, Corners, 1.0f / 60.0f);
        Check(std::fabs(Projection.InspectLastSources()[0].VelocityMps[0] + 9.0f) < 1.0e-4f,
              "Positive tread fling remains capped at nine metres per second");
        Corners[2].AngularVelocityRadS = -1000.0f;
        Projection.StepFromVehicleCorners({}, Rotation, {}, Corners, 1.0f / 60.0f);
        Check(std::fabs(Projection.InspectLastSources()[0].VelocityMps[0] - 9.0f) < 1.0e-4f,
              "Reverse tread fling remains capped at nine metres per second");
        const auto BeforeBudgetTicks = Projection.InspectTelemetry().FluidStepCount;
        Projection.ConfigurePresentationOrdinal(17u);
        for (uint32_t Substep = 0u; Substep < 4u; ++Substep)
        {
            Projection.ConfigurePresentationOrdinal(17u);
            Projection.StepFromVehicleCorners({}, Rotation, {}, Corners, 1.0f / 15.0f);
        }
        Check(Projection.InspectTelemetry().FluidStepCount == BeforeBudgetTicks + 1u,
              "Fixed callbacks sharing a presentation ordinal cannot multiply solver work");
        Projection.ConfigurePresentationOrdinal(18u);
        Projection.StepFromVehicleCorners({}, Rotation, {}, Corners, 1.0f / 60.0f);
        Check(Projection.InspectTelemetry().FluidStepCount == BeforeBudgetTicks + 2u,
              "A new presentation ordinal restores the one-step solver budget");
    }

    VerifyChassisObstructionCpu();

    if (ArgumentCount > 1 && std::string_view(Arguments[1]) == "--gpu")
    {
#if FRONTIER_FLUID_HAS_VULKAN && FRONTIER_SIM_OVERLAY_HAS_VULKAN
        VerifyNativeFluidOcclusion((ArgumentCount > 2) ? std::filesystem::path(Arguments[2]) : std::filesystem::path("CompiledShaders"));
#else
        Check(false, "--gpu requires a build with Vulkan headers and volk");
#endif
    }

    std::cout << "\n=== Validation Complete: passed=" << gPassed << ", failures=" << gFailures << " ===\n";
    return (gFailures == 0) ? 0 : 1;
}
