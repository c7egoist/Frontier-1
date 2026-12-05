/*============================================================================================================================================
                                                   VEHICLETYREFLUIDCOUPLING.CPP
============================================================================================================================================*/
// 🧩 High-FPS Infinite World-Space 4-Wheel Tyre Smoke & Fire Coupling + Automatic Dynamic GI Fire Lighting

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/SimulationSpace/Fluid/VehicleTyreFluidCoupling.h"
#include "Engine/SimulationSpace/PhysicsSpace/RigidBodyDynamics.h"

#include <algorithm>
#include <cmath>

namespace Frontier::SimulationSpace::Fluid
{

//------------------------------------------------------------------------------------------------------------------------
//                                                LIFECYCLE & CONFIGURATION
//------------------------------------------------------------------------------------------------------------------------

VehicleTyreFluidCoupling::~VehicleTyreFluidCoupling()
{
    Teardown();
}

#if FRONTIER_FLUID_HAS_VULKAN
bool VehicleTyreFluidCoupling::AttachVulkanInterchange(GeometricRaster::VulkanInterchange* interchange) noexcept
{
    return Executor_.AttachVulkanInterchange(interchange);
}
#endif

void VehicleTyreFluidCoupling::ConfigureTyreFluidStepSettings() noexcept
{
    StepSettings_ = {};
    StepSettings_.Boundary             = FluidBoundaryOrdinal::InfiniteFloor;
    StepSettings_.Dissipation          = 0.986f; // Lingering rubber smoke trail in world space
    StepSettings_.Buoyancy             = 2.15f;  // Hot tyre smoke & flames rise cleanly off the tarmac
    StepSettings_.Gravity              = 0.14f;  // Cool dense tyre smoke hugs asphalt before lifting
    StepSettings_.AmbientTemperature   = 0.0f;
    StepSettings_.Cooling              = 0.58f;  // Natural flame-to-soot thermal cooling
    StepSettings_.Combustion           = 1.65f;  // Volatile rubber fuel ignites into hot buoyant flames
    StepSettings_.Expansion            = 0.85f;  // Thermal expansion pressure impulse in burning rubber
    StepSettings_.FireThreshold        = 1.15f;
    StepSettings_.FireSoftness         = 2.65f;
    StepSettings_.Vorticity            = Config_.VorticityConfinement;
    StepSettings_.ForceResponse        = 1.0f;
    StepSettings_.PressureIterations   = std::clamp(Config_.PressureIterations, 4u, 24u);
}

bool VehicleTyreFluidCoupling::Initialize(
    const VehicleTyreFluidConfiguration& config,
    const std::array<float, 3>& initialVehiclePosZUp,
    const std::filesystem::path& compiledShaderDirectory)
{
    Teardown();
    Config_ = config;
    ConfigureTyreFluidStepSettings();

    const float halfHeightY = static_cast<float>(Config_.GridCells[1]) * Config_.CellSizeMeters * 0.5f;
    const std::array<float, 3> initialCentreYUp {
        initialVehiclePosZUp[0],
        initialVehiclePosZUp[2] + halfHeightY - Config_.CellSizeMeters * 0.5f,
        -initialVehiclePosZUp[1]
    };

    if (!Executor_.Initialize(Config_.GridCells, Config_.CellSizeMeters, initialCentreYUp, compiledShaderDirectory))
    {
        return false;
    }
    Executor_.SetUseMacCormackAdvection(Config_.UseMacCormack);
    Executor_.SetIdleEarlyOutEnabled(Config_.EnableIdleEarlyOut, Config_.IdleSleepGraceSec);
    Executor_.SetFixedStepRateHz(Config_.FixedFluidStepHz);

    // Initialize headless CPU fallback state lazily only if not GPU-backed (keeps GPU-backed memory footprint tiny)
    if (!Executor_.InspectTelemetry().RealGpuDispatched &&
        Executor_.InspectTelemetry().Route == FluidExecutionRoute::HeadlessCpuMirror)
    {
        HeadlessState_.InitializeFixed(Config_.GridCells, Config_.CellSizeMeters, initialCentreYUp);
    }

    PrevBlowoutActive_  = { false, false, false, false };
    BlowoutBurstTimer_  = { 0.0f, 0.0f, 0.0f, 0.0f };
    WheelSmokeEngaged_  = { false, false, false, false };
    WheelSmokeRate_     = { 0.0f, 0.0f, 0.0f, 0.0f };
    SimClockSeconds_    = 0.0;
    LastGiLightCount_   = 0u;
    Telemetry_          = {};
    Telemetry_.GridCentreYUp = initialCentreYUp;
    Initialized_        = true;
    return true;
}

void VehicleTyreFluidCoupling::ConfigurePresentationOrdinal(const uint64_t Ordinal) noexcept
{
    Executor_.ConfigurePresentationOrdinal(Ordinal);
}

void VehicleTyreFluidCoupling::Teardown() noexcept
{
    Executor_.Teardown();
    HeadlessState_       = {};
    ActiveSourceCount_   = 0u;
    ActiveColliderCount_ = 0u;
    Telemetry_           = {};
    LastGiLightCount_    = 0u;
    Initialized_         = false;
}

//------------------------------------------------------------------------------------------------------------------------
//                                           4-WHEEL TYRE-TO-FLUID COUPLING
//------------------------------------------------------------------------------------------------------------------------

void VehicleTyreFluidCoupling::StepFromVehicleReading(
    const PhysicsSpace::VehicleReading& vehicleReading,
    float deltaTimeSeconds,
    GeometricRaster::WorldSceneSpecification* optionalWorldScene)
{
    StepFromVehicleCorners(
        vehicleReading.WorldPositionMeters,
        vehicleReading.WorldOrientation,
        vehicleReading.LinearVelocityWorldMps,
        std::span<const PhysicsSpace::WheelCornerReading, 4u>(vehicleReading.Corners),
        deltaTimeSeconds,
        optionalWorldScene);
}

void VehicleTyreFluidCoupling::StepFromVehicleCorners(
    const Mathematics::Axis3D& chassisPosZUp,
    const PhysicsSpace::RigidOrientationQuaternion& chassisOrientZUp,
    const Mathematics::Axis3D& chassisLinearVelZUp,
    std::span<const PhysicsSpace::WheelCornerReading, 4u> corners,
    float deltaTimeSeconds,
    GeometricRaster::WorldSceneSpecification* optionalWorldScene)
{
    if (!Initialized_ || deltaTimeSeconds <= 0.0f)
    {
        return;
    }

    const float dt = std::clamp(deltaTimeSeconds, 1.0f / 240.0f, 1.0f / 15.0f);
    SimClockSeconds_ += static_cast<double>(dt);

    // 1. Project the moving chassis OBB into Y-up fluid coordinates, retaining pitch, roll and yaw.
    const Mathematics::Axis3D fwdWorldZUp = PhysicsSpace::RigidBodyDynamics::RotateByQuaternion(
        chassisOrientZUp, Mathematics::Axis3D{ 1.0f, 0.0f, 0.0f });
    const Mathematics::Axis3D leftWorldZUp = PhysicsSpace::RigidBodyDynamics::RotateByQuaternion(
        chassisOrientZUp, Mathematics::Axis3D{ 0.0f, 1.0f, 0.0f });
    const Mathematics::Axis3D upWorldZUp  = PhysicsSpace::RigidBodyDynamics::RotateByQuaternion(
        chassisOrientZUp, Mathematics::Axis3D{ 0.0f, 0.0f, 1.0f });

    ActiveColliderCount_ = 0u;
    if (Config_.EnableChassisColliders)
    {
        ActiveChassisBox_.CentreMeters = WorldZUpToFluidYUp(chassisPosZUp + upWorldZUp * 0.40f);
        ActiveChassisBox_.Axes = {
            WorldZUpToFluidYUp(fwdWorldZUp), WorldZUpToFluidYUp(leftWorldZUp), WorldZUpToFluidYUp(upWorldZUp)
        };
        ActiveChassisBox_.HalfExtentMeters = { 2.15f, 0.78f, 0.48f };
        ActiveColliderCount_ = 1u;
    }

    // Forward live WorldScene sun direction into the half-res pre-integrated Sun/Zenith Transmittance pass
    if (optionalWorldScene != nullptr)
    {
        Executor_.SetSunLightParameters(
            WorldZUpToFluidYUp(optionalWorldScene->Sun.DirectionToSun),
            1.15f,
            1.35f);
    }

    // 2. Relocate the bounded rolling world-space volume by exact whole-cell integer shifts (keeps smoke
    // anchored in world!). Bounded-memory redo: the window centre now lags FollowRearBiasMeters behind
    // the car along its velocity (previous code centred the window ON the car, so half the trail was
    // immediately outside the trailing edge and got clipped by the next shift). The grid size itself is
    // clamped to kMaximumFluidVramBytes inside FluidVulkanGpuExecutor::Initialize — following never
    // reallocates, which is what makes the "infinite" drive safe.
    const float halfHeightY = static_cast<float>(Config_.GridCells[1]) * Config_.CellSizeMeters * 0.5f;
    const float speedXZ = std::sqrt(chassisLinearVelZUp.X * chassisLinearVelZUp.X
                                  + chassisLinearVelZUp.Y * chassisLinearVelZUp.Y);
    const float backX = (speedXZ > 0.05f) ? -(chassisLinearVelZUp.X / speedXZ) * Config_.FollowRearBiasMeters : 0.0f;
    const float backY = (speedXZ > 0.05f) ? -(chassisLinearVelZUp.Y / speedXZ) * Config_.FollowRearBiasMeters : 0.0f;
    const std::array<float, 3> targetCentreYUp {
        chassisPosZUp.X + backX,
        chassisPosZUp.Z + halfHeightY - Config_.CellSizeMeters * 0.5f,
        -(chassisPosZUp.Y + backY)
    };
    const FluidColliderBox* ChassisBox = InspectChassisBox();
    (void)Executor_.RelocateWorldGrid(HeadlessState_, targetCentreYUp, StepSettings_.Boundary, {}, ChassisBox);

    // 3. Build per-wheel contact-patch pyrolysis smoke & tyre fire sources using VehicleHmiPrototype's
    //    hysteresis onset (200W engage, 0.60 release, 0.05/0.08s ramp), tread fling momentum, and wheel-arch rising plumes!
    static constexpr const char* kCornerSourceIds[4u] = {
        "tyre_fl", "tyre_fr", "tyre_rl", "tyre_rr"
    };
    static constexpr const char* kArchSourceIds[4u] = {
        "arch_fl", "arch_fr", "arch_rl", "arch_rr"
    };
    static constexpr float kEngagePowerW  = 200.0f;
    static constexpr float kReleasePowerW = 120.0f; // 0.60 release hysteresis ratio
    static constexpr float kFullPowerW    = 18000.0f;
    static constexpr float kMinSlipMps    = 0.35f;
    static constexpr float kOnsetRiseSec  = 0.05f;
    static constexpr float kOnsetFallSec  = 0.08f;

    ActiveSourceCount_               = 0u;
    uint32_t activeSmokeWheels       = 0u;
    uint32_t activeFireWheels        = 0u;
    float    totalSmokeFlux          = 0.0f;
    float    peakFireIntensity01     = 0.0f;
    float    peakTreadTempK          = 293.15f;

    struct PendingArchPlume
    {
        uint32_t            CornerIdx = 0u;
        uint32_t            PrimarySourceIndex = 0u;
        float               Strength  = 0.0f;
        Mathematics::Axis3D PosZUp    {};
        Mathematics::Axis3D VelZUp    {};
        float               Temp      = 0.0f;
        float               Density   = 0.0f;
        float               RadiusM   = 0.38f;
    };
    std::array<PendingArchPlume, 4u> pendingArches {};
    uint32_t                         pendingArchCount = 0u;

    for (uint32_t i = 0u; i < 4u; ++i)
    {
        const PhysicsSpace::WheelCornerReading& w = corners[i];
        peakTreadTempK      = std::max(peakTreadTempK, w.TreadTempKelvin);
        peakFireIntensity01 = std::max(peakFireIntensity01, w.TireFireIntensity01);

        // Detect blowout edge trigger for short high-pressure pneumatic burst puff
        if (w.BlowoutActive && !PrevBlowoutActive_[i])
        {
            BlowoutBurstTimer_[i] = 0.55f;
        }
        PrevBlowoutActive_[i] = w.BlowoutActive;
        if (BlowoutBurstTimer_[i] > 0.0f)
        {
            BlowoutBurstTimer_[i] = std::max(0.0f, BlowoutBurstTimer_[i] - dt);
        }

        // Hysteresis onset combining VehicleHmiPrototype sliding power (W) & physics pyrolysis SmokeEmissionRate
        const float slidingPowerW = std::hypot(w.LongitudinalForceN, w.LateralForceN) * w.SlipSpeedMps;
        const float rawSmokeRate  = std::max(0.0f, w.SmokeEmissionRate);
        const bool  powerEligible = w.InContact && (w.SlipSpeedMps >= kMinSlipMps) &&
            (slidingPowerW >= (WheelSmokeEngaged_[i] ? kReleasePowerW : kEngagePowerW));
        const bool  pyroEligible  = (rawSmokeRate > 0.015f) || (BlowoutBurstTimer_[i] > 0.0f);
        WheelSmokeEngaged_[i]     = powerEligible || pyroEligible;

        const float PowerSmokeRate = powerEligible
            ? std::max(0.035f, std::clamp((slidingPowerW - kReleasePowerW) / (kFullPowerW - kReleasePowerW), 0.0f, 1.8f) * 1.15f)
            : 0.0f;
        const float TargetSmokeRate = std::max(rawSmokeRate, PowerSmokeRate);
        const float RampSeconds = (TargetSmokeRate > WheelSmokeRate_[i]) ? kOnsetRiseSec : kOnsetFallSec;
        const float RampWeight = 1.0f - std::exp(-dt / RampSeconds);
        WheelSmokeRate_[i] += (TargetSmokeRate - WheelSmokeRate_[i]) * RampWeight;
        if (WheelSmokeRate_[i] < 0.005f && !WheelSmokeEngaged_[i])
        {
            WheelSmokeRate_[i] = 0.0f;
        }

        // Filter the rate itself: an onset multiplier would otherwise cut smoke instantly below 200 W,
        // bypassing both the 120 W release threshold and the requested 80 ms falling ramp.
        const float smokeFlux = WheelSmokeRate_[i] + ((BlowoutBurstTimer_[i] > 0.0f) ? 1.45f : 0.0f);
        const float fireLevel      = std::clamp(w.TireFireIntensity01, 0.0f, 1.0f);
        const float fuelFlux       = std::max(0.0f, w.FireFuelRate);
        const bool  isSmoking      = smokeFlux > 0.015f;
        const bool  isBurning      = (fireLevel > 0.015f) || (fuelFlux > 0.03f);

        if (isSmoking) ++activeSmokeWheels;
        if (isBurning) ++activeFireWheels;
        totalSmokeFlux += smokeFlux;

        if (!isSmoking && !isBurning)
        {
            continue;
        }

        // Wheel heading & outward fender direction (even corners 0,2 = left +Y; odd corners 1,3 = right -Y)
        const float steerC = std::cos(w.SteerAngleRad);
        const float steerS = std::sin(w.SteerAngleRad);
        const Mathematics::Axis3D wheelHeadingZUp = fwdWorldZUp * steerC + leftWorldZUp * steerS;
        const float               sideSign        = ((i & 1u) == 0u) ? 1.0f : -1.0f;
        const Mathematics::Axis3D outwardZUp      = leftWorldZUp * sideSign;

        const float AxleOffsetSquared = w.WheelHubLocalMeters.X * w.WheelHubLocalMeters.X +
            w.WheelHubLocalMeters.Y * w.WheelHubLocalMeters.Y + w.WheelHubLocalMeters.Z * w.WheelHubLocalMeters.Z;
        const Mathematics::Axis3D hubWorldZUp = (w.InContact && AxleOffsetSquared < 1.0e-8f)
            ? w.ContactPointWorldM + upWorldZUp * 0.34f
            : chassisPosZUp + PhysicsSpace::RigidBodyDynamics::RotateByQuaternion(chassisOrientZUp, w.WheelHubLocalMeters);
        const Mathematics::Axis3D emitPosZUp = w.InContact
            ? (w.ContactPointWorldM + Mathematics::Axis3D{ 0.0f, 0.0f, 0.14f })
            : hubWorldZUp;

        // Tread fling momentum (0.35 of surface speed, capped at 9 m/s) rearward along tread + slip outwash + lift
        const float estRadiusM    = 0.34f;
        const float surfaceSpeed  = w.AngularVelocityRadS * estRadiusM;
        const float CarriedSpeed = chassisLinearVelZUp.X * wheelHeadingZUp.X +
            chassisLinearVelZUp.Y * wheelHeadingZUp.Y + chassisLinearVelZUp.Z * wheelHeadingZUp.Z;
        const float treadFlingMps = std::clamp((surfaceSpeed - CarriedSpeed) * 0.35f, -9.0f, 9.0f);
        const Mathematics::Axis3D slipVelZUp = w.GroundSlipVelocityWorldMps;
        const float wheelLiftMps  = std::clamp(std::fabs(w.AngularVelocityRadS) * 0.055f, 0.40f, 3.4f) + fireLevel * 2.6f;

        Mathematics::Axis3D ejectVelZUp {
            chassisLinearVelZUp.X * 0.28f - wheelHeadingZUp.X * treadFlingMps - slipVelZUp.X * 0.30f + outwardZUp.X * (0.65f + smokeFlux * 0.45f),
            chassisLinearVelZUp.Y * 0.28f - wheelHeadingZUp.Y * treadFlingMps - slipVelZUp.Y * 0.30f + outwardZUp.Y * (0.65f + smokeFlux * 0.45f),
            wheelLiftMps
        };

        // Clamp ejection speed for CFL numerical stability on the rolling world grid
        const float velMag = std::sqrt(ejectVelZUp.X * ejectVelZUp.X + ejectVelZUp.Y * ejectVelZUp.Y + ejectVelZUp.Z * ejectVelZUp.Z);
        if (velMag > 14.0f)
        {
            const float invScale = 14.0f / velMag;
            ejectVelZUp.X *= invScale;
            ejectVelZUp.Y *= invScale;
            ejectVelZUp.Z *= invScale;
        }

        // Thermal buoyancy + ignition temperature rate (FluidInjectCompute integrates state += dt * mask * rate)
        const float tempExcessNorm = std::clamp((std::max(w.FlashTempKelvin, w.TreadTempKelvin) - 390.0f) / 260.0f, 0.0f, 1.0f);
        const float fluidTemp      = isBurning
            ? (6.5f + fireLevel * Config_.FireTempGain)
            : (0.40f + tempExcessNorm * 0.30f); // Warm smoke stays below ignition and visible incandescence
        const float fluidFuel      = isBurning
            ? std::clamp(fuelFlux * Config_.FireFuelGain + fireLevel * 6.5f, 1.0f, 18.0f)
            : 0.0f;
        const float totalDensity   = std::clamp(smokeFlux * Config_.SmokeGain + fireLevel * 3.5f, 0.0f, 18.0f);
        const float archShare      = (Config_.WheelArchPlumeShare > 0.01f && isSmoking)
            ? std::clamp(Config_.WheelArchPlumeShare, 0.0f, 0.45f)
            : 0.0f;

        FluidReleaseSourceParameters& src = ActiveSources_[ActiveSourceCount_++];
        src                = {};
        src.SourceId       = kCornerSourceIds[i];
        src.Enabled        = true;
        src.Shape          = ReleaseSourceShapeOrdinal::Sphere;
        src.PositionMeters = WorldZUpToFluidYUp(emitPosZUp);
        src.RadiusMeters   = std::clamp(0.40f + smokeFlux * 0.09f + fireLevel * 0.16f, 0.36f, 0.72f);
        src.VelocityMps    = WorldZUpToFluidYUp(ejectVelZUp);
        src.Orientation    = { 0.0f, 1.0f, 0.0f };
        src.Density        = totalDensity; // Transfer the arch share only when a secondary slot is available
        src.Temperature    = fluidTemp;
        src.Fuel           = fluidFuel;
        src.Jitter         = 0.38f + fireLevel * 0.25f;
        src.PulseSeconds   = (BlowoutBurstTimer_[i] > 0.0f) ? 0.12f : 0.0f;
        src.EnvelopeWeight = 1.0f;

        if (isBurning)
        {
            // Air-facing sidewall and trailing tread seats, with the reference's 60/40 heat split.
            // A paired mask retains all four burning tyres inside the existing six-source GPU ABI.
            const Mathematics::Axis3D SidewallSeatZUp = hubWorldZUp + outwardZUp * 0.24f - upWorldZUp * (0.30f * estRadiusM);
            const Mathematics::Axis3D TrailingSeatZUp = hubWorldZUp - wheelHeadingZUp * (estRadiusM + 0.12f)
                - upWorldZUp * (0.15f * estRadiusM);
            src.Shape          = ReleaseSourceShapeOrdinal::SpherePair;
            src.PositionMeters = WorldZUpToFluidYUp((SidewallSeatZUp + TrailingSeatZUp) * 0.5f);
            src.Orientation    = WorldZUpToFluidYUp((SidewallSeatZUp - TrailingSeatZUp) * 0.5f);
            src.RadiusMeters   = std::max(Config_.CellSizeMeters, 0.30f);
            src.VelocityMps    = WorldZUpToFluidYUp({
                chassisLinearVelZUp.X * 0.28f + outwardZUp.X * 0.24f,
                chassisLinearVelZUp.Y * 0.28f + outwardZUp.Y * 0.24f,
                2.60f
            });
        }

        // Queue secondary wheel-arch rising plume (VehicleHmiPrototype: bills out from top/side of fender!)
        if (archShare > 0.01f && pendingArchCount < 4u)
        {
            PendingArchPlume& arch = pendingArches[pendingArchCount++];
            arch.CornerIdx = i;
            arch.PrimarySourceIndex = ActiveSourceCount_ - 1u;
            arch.Strength  = smokeFlux;
            arch.PosZUp    = hubWorldZUp + upWorldZUp * (0.52f * estRadiusM) + outwardZUp * (0.38f * estRadiusM);
            arch.VelZUp    = {
                chassisLinearVelZUp.X * 0.35f + outwardZUp.X * (1.15f + smokeFlux * 0.65f),
                chassisLinearVelZUp.Y * 0.35f + outwardZUp.Y * (1.15f + smokeFlux * 0.65f),
                1.65f + smokeFlux * 0.95f + fireLevel * 1.8f
            };
            arch.Density   = totalDensity * archShare;
            arch.Temp      = isBurning ? (fluidTemp * 0.55f) : (fluidTemp * 0.85f);
            arch.RadiusM   = std::clamp(0.38f + smokeFlux * 0.07f, 0.34f, 0.58f);
        }
    }

    // Emit the highest-intensity wheel-arch plumes into remaining source slots (up to 6 total per pass)
    if (pendingArchCount > 0u && ActiveSourceCount_ < ActiveSources_.size())
    {
        for (uint32_t a = 1u; a < pendingArchCount; ++a)
        {
            const PendingArchPlume key = pendingArches[a];
            uint32_t b = a;
            while (b > 0u && pendingArches[b - 1u].Strength < key.Strength)
            {
                pendingArches[b] = pendingArches[b - 1u];
                --b;
            }
            pendingArches[b] = key;
        }
        for (uint32_t k = 0u; k < pendingArchCount && ActiveSourceCount_ < ActiveSources_.size(); ++k)
        {
            const PendingArchPlume& arch = pendingArches[k];
            ActiveSources_[arch.PrimarySourceIndex].Density -= arch.Density;
            FluidReleaseSourceParameters& s = ActiveSources_[ActiveSourceCount_++];
            s                = {};
            s.SourceId       = kArchSourceIds[arch.CornerIdx];
            s.Enabled        = true;
            s.Shape          = ReleaseSourceShapeOrdinal::Sphere;
            s.PositionMeters = WorldZUpToFluidYUp(arch.PosZUp);
            s.RadiusMeters   = arch.RadiusM;
            s.VelocityMps    = WorldZUpToFluidYUp(arch.VelZUp);
            s.Orientation    = { 0.0f, 1.0f, 0.0f };
            s.Density        = arch.Density;
            s.Temperature    = arch.Temp;
            s.Fuel           = 0.0f;
            s.Jitter         = 0.42f;
            s.EnvelopeWeight = 1.0f;
        }
    }

    // 4. Optional rear aerodynamic slipstream wake source when car is moving while smoking
    const float speedMps = std::sqrt(
        chassisLinearVelZUp.X * chassisLinearVelZUp.X +
        chassisLinearVelZUp.Y * chassisLinearVelZUp.Y);
    if (Config_.WakeSlipstreamGain > 1.0e-4f && speedMps > 6.0f &&
        (ActiveSourceCount_ > 0u || Executor_.QueryHasActiveFluid()) && ActiveSourceCount_ < ActiveSources_.size())
    {
        const Mathematics::Axis3D wakePosZUp  = chassisPosZUp - fwdWorldZUp * 2.15f + Mathematics::Axis3D{ 0.0f, 0.0f, 0.55f };
        const Mathematics::Axis3D wakeVelZUp  {
            chassisLinearVelZUp.X * Config_.WakeSlipstreamGain,
            chassisLinearVelZUp.Y * Config_.WakeSlipstreamGain,
            std::clamp(speedMps * 0.07f, 0.3f, 2.2f)
        };

        FluidReleaseSourceParameters& wake = ActiveSources_[ActiveSourceCount_++];
        wake                = {};
        wake.SourceId       = "chassis_rear_wake";
        wake.Enabled        = true;
        wake.Shape          = ReleaseSourceShapeOrdinal::Sphere;
        wake.PositionMeters = WorldZUpToFluidYUp(wakePosZUp);
        wake.RadiusMeters   = 0.72f;
        wake.VelocityMps    = WorldZUpToFluidYUp(wakeVelZUp);
        wake.Orientation    = { 0.0f, 1.0f, 0.0f };
        wake.Density        = 0.0f; // Velocity-only wake vortex (adds zero spurious smoke!)
        wake.Temperature    = 0.0f; // A momentum-only wake must not refresh the smoke idle-sleep timer
        wake.Fuel           = 0.0f;
        wake.Jitter         = 0.25f;
        wake.EnvelopeWeight = 1.0f;
    }

    // 5. Step FluidVulkanGpuExecutor (0.00 ms early-out when idle; 30 Hz decoupled compute when active)
    const auto sourceSpan = std::span<const FluidReleaseSourceParameters>(ActiveSources_.data(), ActiveSourceCount_);
    Executor_.ExecuteStep(HeadlessState_, StepSettings_, sourceSpan, {}, {}, dt, ChassisBox);

    // 6. Automatically register / update / remove burning-tyre dynamic GI point lights in WorldSceneSpecification
    uint32_t giLightCount = 0u;
    if (Config_.EnableGiFireLights && optionalWorldScene != nullptr)
    {
        giLightCount = SynchronizeGiFireLights(corners, *optionalWorldScene);
    }

    // 7. Export live telemetry
    const auto& execTel               = Executor_.InspectTelemetry();
    Telemetry_.ActiveSmokeWheels      = activeSmokeWheels;
    Telemetry_.ActiveFireWheels       = activeFireWheels;
    Telemetry_.RegisteredGiFireLights = giLightCount;
    Telemetry_.ActiveSourceCount      = ActiveSourceCount_;
    Telemetry_.ActiveColliderCount    = ActiveColliderCount_;
    Telemetry_.ResidentSparseTiles    = execTel.ResidentSparseTiles;
    Telemetry_.RelocationCount        = execTel.RelocationCount;
    Telemetry_.FluidStepCount         = execTel.CompletedTicks;
    Telemetry_.IdleSkippedTicks       = execTel.IdleSkippedTicks;
    Telemetry_.TotalSmokeFlux         = totalSmokeFlux;
    Telemetry_.PeakFireIntensity01    = peakFireIntensity01;
    Telemetry_.PeakTreadTempKelvin    = peakTreadTempK;
    Telemetry_.FluidActive            = execTel.HasActiveFluid;
    Telemetry_.GpuResident            = execTel.RealGpuDispatched;
    Telemetry_.GridCentreYUp          = Executor_.QueryCentreMeters();
}

//------------------------------------------------------------------------------------------------------------------------
//                                       AUTOMATIC DYNAMIC GI FIRE LIGHT REGISTRATION
//------------------------------------------------------------------------------------------------------------------------

uint32_t VehicleTyreFluidCoupling::SynchronizeGiFireLights(
    std::span<const PhysicsSpace::WheelCornerReading, 4u> corners,
    GeometricRaster::WorldSceneSpecification& worldScene) noexcept
{
    // Remove previous tick's tyre-fire lights only (leaves all scene lamps, headlights, sun, and static probes intact!)
    auto& lights = worldScene.PointLights;
    const size_t prevSize = lights.size();
    lights.erase(
        std::remove_if(
            lights.begin(),
            lights.end(),
            [](const GeometricRaster::DirectPointLightSpec& light) noexcept
            {
                return light.LightRigGroupId == kTyreFireLightRigGroupId;
            }),
        lights.end());
    const bool removedAny = (lights.size() != prevSize);

    uint32_t addedLights = 0u;
    const float t = static_cast<float>(SimClockSeconds_);

    for (uint32_t i = 0u; i < 4u; ++i)
    {
        const PhysicsSpace::WheelCornerReading& w = corners[i];
        // Emit dynamic GI light for burning rubber flames (TireFireIntensity01 > 0.01) OR glowing red-hot embers (>585 K)
        const float emberGlow = std::clamp((w.TreadTempKelvin - 585.0f) / 110.0f, 0.0f, 0.25f);
        const float firePower = std::max(std::clamp(w.TireFireIntensity01, 0.0f, 1.0f), emberGlow);
        if (firePower <= 0.01f)
        {
            continue;
        }

        // Organic multi-harmonic flame flicker (distinct phase per wheel corner)
        const float phase = static_cast<float>(i) * 1.93f;
        const float flicker = 0.84f
            + 0.11f * std::sin(t * 17.3f + phase)
            + 0.05f * std::sin(t * 31.7f + phase * 2.1f);

        GeometricRaster::DirectPointLightSpec fireLight {};
        fireLight.PositionWorld = {
            w.ContactPointWorldM.X,
            w.ContactPointWorldM.Y,
            w.ContactPointWorldM.Z + 0.34f + firePower * 0.22f
        };
        fireLight.RangeMeters     = 5.5f + firePower * 12.5f; // Up to 18 m dynamic illumination over tarmac, fenders & surroundings
        fireLight.Color           = {
            1.00f,
            0.36f + firePower * 0.22f,
            0.07f + firePower * 0.09f
        };
        fireLight.Intensity       = (6.0f + firePower * 54.0f) * flicker;
        fireLight.RadiusMeters    = 0.28f + firePower * 0.18f; // Soft GGX area-sphere reflection on wet tarmac & car paint
        fireLight.Mobility        = GeometricRaster::LightMobility::Dynamic;
        fireLight.LightRigGroupId = kTyreFireLightRigGroupId;

        lights.push_back(fireLight);
        ++addedLights;
    }

    // Increment DynamicLightGeneration whenever fire lights are active or just extinguished — 0 StaticLightGeneration rebake!
    if (addedLights > 0u || removedAny)
    {
        worldScene.DynamicLightGeneration += 1ull;
    }
    LastGiLightCount_ = addedLights;
    return addedLights;
}

void VehicleTyreFluidCoupling::ClearGiFireLights(GeometricRaster::WorldSceneSpecification& worldScene) noexcept
{
    auto& lights = worldScene.PointLights;
    const size_t prevSize = lights.size();
    lights.erase(
        std::remove_if(
            lights.begin(),
            lights.end(),
            [](const GeometricRaster::DirectPointLightSpec& light) noexcept
            {
                return light.LightRigGroupId == kTyreFireLightRigGroupId;
            }),
        lights.end());
    if (lights.size() != prevSize)
    {
        worldScene.DynamicLightGeneration += 1ull;
    }
    LastGiLightCount_ = 0u;
}

} // namespace Frontier::SimulationSpace::Fluid
