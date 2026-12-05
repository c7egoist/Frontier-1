/*============================================================================================================================================
                                                   BOUNDEDFORCEEFFECTORVALIDATION.CPP
============================================================================================================================================*/
// 🧩 Standalone C++20 numerical parity validation for BoundedForceModel (17 models + Ambient Wind + Effector A/B SDFs + Fluid region shift)

#include "Engine/SimulationSpace/Fluid/FluidRegionTypes.h"
#include "Engine/SimulationSpace/ForceFields/BoundedForceModel.h"
#include "Engine/SimulationSpace/ForceFields/ForceFieldSampler.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace Frontier::SimulationSpace::ForceFields;
using namespace Frontier::SimulationSpace::Fluid;

int main()
{
    int failures = 0;

    // 1. Emit deterministic samples for all 17 bounded models at a probe position
    const AmbientWindParameters wind {
        .Enabled = true,
        .Bounded = true,
        .RegionRadiusMeters = 8.5f,
        .BearingDegrees = 68.0f,
        .SpeedMps = 4.5f,
        .GustStrength = 0.25f,
        .GustFrequencyHz = 0.14f,
        .Shear = 0.14f,
        .VeerDegrees = 6.0f,
        .Turbulence = 0.36f,
        .TurbulenceScaleM = 2.2f,
        .NoiseSeed = 7331,
        .GroundHeightM = 0.0f,
        .MesoscaleScaleM = 16.0f,
        .MesoscaleStrength = 0.18f,
        .IncludeTurbulence = true,
    };

    const std::array<float, 3> probe { 0.85f, 1.45f, -0.55f };
    const float simTime = 1.25f;

    std::array<float, 3> windOut { 0.0f, 0.0f, 0.0f };
    EvaluateAmbientWind(wind, probe, simTime, 0.5f, windOut);
    std::printf("WIND %.6f %.6f %.6f\n", windOut[0], windOut[1], windOut[2]);

    for (uint32_t code = 0u; code < kBoundedForceModelCount; ++code)
    {
        const auto ordinal = static_cast<BoundedForceModelOrdinal>(code);
        BoundedForceSource src = ConstructBoundedForceSource(ordinal, true);
        if (ordinal == BoundedForceModelOrdinal::BlastWave)
        {
            // Place wavefront near probe at simTime = 0.45 s
            src.CentreMeters = { 0.0f, 1.0f, 0.0f };
        }
        const float evalTime = (ordinal == BoundedForceModelOrdinal::BlastWave) ? 0.45f : simTime;
        const PreparedBoundedForce prepared = PrepareBoundedForceSource(src, wind, evalTime);
        BoundedForceFieldSample sample {};
        (void)EvaluatePreparedBoundedForce(prepared, wind, probe, evalTime, sample);

        const std::string_view tomlId = QueryBoundedForceTomlId(ordinal);
        BoundedForceModelOrdinal parsed = BoundedForceModelOrdinal::WindGenerator;
        if (!ParseBoundedForceTomlId(tomlId, parsed) || parsed != ordinal)
        {
            std::fprintf(stderr, "FAIL ParseBoundedForceTomlId for %.*s\n", static_cast<int>(tomlId.size()), tomlId.data());
            ++failures;
        }

        std::printf("MODEL %.*s %.6f %.6f %.6f %.6f %.6f %.6f %.6f\n",
            static_cast<int>(tomlId.size()), tomlId.data(),
            sample.AirStreamMps[0], sample.AirStreamMps[1], sample.AirStreamMps[2],
            sample.AccelerationMps2[0], sample.AccelerationMps2[1], sample.AccelerationMps2[2],
            sample.DampingRatePerSec);
    }

    // 2. Test all 5 Effector SDF shapes + Dual Effector 3D displacement
    const std::array<float, 3> anchor { 0.45f, 1.25f, -0.30f };
    const std::array<float, 3> normal { 0.0f, 1.0f, 0.0f };
    for (uint32_t shapeIdx = 0u; shapeIdx < kEffectorVolumeShapeCount; ++shapeIdx)
    {
        const auto shape = static_cast<EffectorVolumeShapeOrdinal>(shapeIdx);
        const float sdf = EvaluateEffectorVolumeSdf({ 0.35f, -0.20f, 0.25f }, shape, 0.9f);
        std::printf("EFF_SDF %u %.6f\n", shapeIdx, sdf);
    }

    EffectorVolumeParameters effA {};
    effA.Enabled = true;
    effA.Shape = EffectorVolumeShapeOrdinal::Sphere;
    effA.CentreMeters = { 0.2f, 1.1f, -0.1f };
    effA.SizeMeters = 0.9f;

    EffectorVolumeParameters effB {};
    effB.Enabled = false;
    effB.Shape = EffectorVolumeShapeOrdinal::Box;
    effB.CentreMeters = { 0.45f, 1.25f, -0.30f };
    effB.SizeMeters = 1.2f;

    const EffectorDisplacementResult disp = EvaluateDualEffectorDisplacement(effA, effB, anchor, normal, 0.85f);
    std::printf("EFF_DISP %.6f %.6f %.6f %.6f\n",
        disp.Weight, disp.DisplacedMeters[0], disp.DisplacedMeters[1], disp.DisplacedMeters[2]);

    // Disabled effectors must produce zero displacement
    effA.Enabled = false;
    const EffectorDisplacementResult dispOff = EvaluateDualEffectorDisplacement(effA, effB, anchor, normal, 0.85f);
    if (dispOff.Weight != 0.0f || dispOff.DisplacedMeters != anchor)
    {
        std::fprintf(stderr, "FAIL disabled effectors displaced anchor\n");
        ++failures;
    }

    // 3. Test Fluid->Particle adapter & Fluid region translation
    ForceModelNode fluidForce {};
    fluidForce.NodeId = "vortex-1";
    fluidForce.ModelCode = ForceModelOrdinal::RotationalColumn;
    fluidForce.Name = "Campfire Swirl";
    fluidForce.Enabled = true;
    fluidForce.PositionMeters = { 1.0f, 2.5f, -1.0f };
    fluidForce.Direction = { 0.0f, 1.0f, 0.0f };
    fluidForce.Strength = 8.0f;
    fluidForce.RadiusMeters = 2.4f;

    BoundedForceSource adapted {};
    if (!ConvertFluidForceToBoundedSource(fluidForce, 0.5f, 1.0f, adapted) ||
        adapted.ModelCode != BoundedForceModelOrdinal::TwisterColumn ||
        std::abs(adapted.CentreMeters[1] - 1.5f) > 1.0e-5f)
    {
        std::fprintf(stderr, "FAIL ConvertFluidForceToBoundedSource\n");
        ++failures;
    }

    FluidRegionParameters region {};
    ResolveFluidRegionGrid(region);
    const std::array<float, 3> delta = TranslateFluidRegionCentre(region, { 2.5f, 1.25f, -3.0f });
    const std::array<float, 3> updatedCentre = ComputeGridWindowCentre(region);
    if (std::abs(updatedCentre[0] - 2.5f) > 1.0e-5f ||
        std::abs(updatedCentre[1] - 1.25f) > 1.0e-5f ||
        std::abs(updatedCentre[2] + 3.0f) > 1.0e-5f ||
        std::abs(delta[0] - 2.5f) > 1.0e-5f)
    {
        std::fprintf(stderr, "FAIL TranslateFluidRegionCentre\n");
        ++failures;
    }

    return failures == 0 ? 0 : 1;
}
