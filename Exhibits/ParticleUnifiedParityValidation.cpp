/*============================================================================================================================================
                                                PARTICLEUNIFIEDPARITYVALIDATION.CPP
============================================================================================================================================*/
// 🧩 Standalone C++20 validation exhibit verifying all 102 .ParticleSpace presets, 352B GPU uniform parity,
//    15-driver ColourRamp parity, thin bokeh head sizing, paused Effector A/B 3D displacement, and Interactive 3D Ball physics

#include "Engine/ParticleSpace/ParticleUnifiedParameters.h"
#include "Engine/ParticleSpace/ParticleUnifiedSimulator.h"
#include "Engine/SimulationSpace/ForceFields/BoundedForceModel.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

using namespace Frontier::ParticleSpace;
using namespace Frontier::SimulationSpace::ForceFields;

int main()
{
    int failures = 0;

    // 1. Load all 102 unified .ParticleSpace presets from EngineContent/Simulation/ParticlePresets
    ParticleUnifiedPresetRegistry registry {};
    std::string errorText;
    if (!registry.LoadFromDirectory("EngineContent/Simulation/ParticlePresets", &errorText))
    {
        std::fprintf(stderr, "FAIL LoadFromDirectory: %s\n", errorText.c_str());
        return 1;
    }
    if (registry.QueryPresetCount() != kUnifiedPresetCount)
    {
        std::fprintf(stderr, "FAIL expected %u presets, loaded %u\n", kUnifiedPresetCount, registry.QueryPresetCount());
        return 1;
    }

    // Emit packed Sys.Mol + ColourRamp summary for every preset for live JS parity comparison
    AmbientWindParameters wind {};
    wind.Enabled = true;
    wind.SpeedMps = 3.2f;
    wind.BearingDegrees = 70.0f;

    std::vector<PreparedBoundedForce> forces;
    forces.push_back(PrepareBoundedForceSource(ConstructBoundedForceSource(BoundedForceModelOrdinal::WindGenerator, true), wind, 0.5f));
    forces.push_back(PrepareBoundedForceSource(ConstructBoundedForceSource(BoundedForceModelOrdinal::TwisterColumn, true), wind, 0.5f));

    uint32_t activePresets = 0u;
    for (const ParticleUnifiedPresetEntry& entry : registry.QueryPresets())
    {
        ParticleRuntimeStepInputs stepIn {};
        stepIn.OriginMeters   = entry.Parameters.OriginMeters;
        stepIn.DeltaSeconds   = 1.0f / 60.0f;
        stepIn.SimTimeSeconds = 0.5f;
        stepIn.StepIndex      = 30u;
        stepIn.Capacity       = entry.Parameters.Capacity;
        const ParticleUnifiedUniformBlock u = PackUnifiedParticleUniforms(entry.Parameters, stepIn);

        std::printf("PRESET %s %.4f %.4f %.4f %.4f %.4f %.4f\n",
            entry.Id.c_str(),
            u.Mol[0], u.Mol[1], u.Mol[2], u.Mol[3],
            u.ColourCfg[0], u.ColourCfg[1]);

        ParticleUnifiedSimulator sim {};
        sim.Initialize(entry.Parameters, 42u);
        for (int s = 0; s < 4; ++s)
        {
            sim.Step(1.0f / 60.0f, wind, forces);
        }
        const ParticleSimulationSummary sum = sim.QuerySummary();
        if (sum.ActiveCount == 0u)
        {
            std::fprintf(stderr, "FAIL preset %s produced 0 active particles\n", entry.Id.c_str());
            ++failures;
        }
        else
        {
            ++activePresets;
        }
    }

    // 2. Verify Bokeh Stream Ribbons: spline-matched thin bokeh head radius + ribbon history recording
    const ParticleUnifiedPresetEntry* bokeh = registry.FindById("bokeh-stream-ribbons");
    if (bokeh == nullptr)
    {
        std::fprintf(stderr, "FAIL missing bokeh-stream-ribbons\n");
        ++failures;
    }
    else
    {
        ParticleUnifiedSimulator sim {};
        sim.Initialize(bokeh->Parameters, 7u);
        for (int s = 0; s < 6; ++s) sim.Step(1.0f / 60.0f, wind, forces);
        const ParticleSimulationSummary sum = sim.QuerySummary();
        const float expectedHead = EvaluateBokehHeadRadius(
            bokeh->Parameters.SizeStartMeters,
            bokeh->Parameters.SizeScale,
            bokeh->Parameters.StreakThin,
            bokeh->Parameters.HeadScale);
        if (std::abs(sum.BokehHeadRadiusMeters - expectedHead) > 1.0e-5f || sim.QueryRibbonHistory(0u).size() < 4u)
        {
            std::fprintf(stderr, "FAIL bokeh head radius or ribbon trail recording\n");
            ++failures;
        }
        std::printf("BOKEH %.6f %zu\n", sum.BokehHeadRadiusMeters, sim.QueryRibbonHistory(0u).size());
    }

    // 3. Verify Mograph/Grid live Effector A/B 3D displacement EVEN WHILE PAUSED (dt == 0)
    const ParticleUnifiedPresetEntry* cubeGrid = registry.FindById("effector-grid-cubes");
    if (cubeGrid == nullptr)
    {
        std::fprintf(stderr, "FAIL missing effector-grid-cubes\n");
        ++failures;
    }
    else
    {
        ParticleUnifiedParameters gridParams = cubeGrid->Parameters;
        gridParams.EffectorA.Enabled = false;
        gridParams.EffectorB.Enabled = false;
        ParticleUnifiedSimulator sim {};
        sim.Initialize(gridParams, 11u);
        sim.Step(0.0f, wind, {});
        const ParticleSimulationSummary sumOff = sim.QuerySummary();
        if (sumOff.DisplacedGridCount != 0u)
        {
            std::fprintf(stderr, "FAIL disabled effectors displaced %u grid particles\n", sumOff.DisplacedGridCount);
            ++failures;
        }

        // Enable Effector A right in the grid centre and step with dt == 0.0f (PAUSED)
        gridParams.EffectorA.Enabled = true;
        gridParams.EffectorA.Shape = EffectorVolumeShapeOrdinal::Sphere;
        gridParams.EffectorA.CentreMeters = gridParams.OriginMeters;
        gridParams.EffectorA.SizeMeters = 1.6f;
        sim.UpdateParameters(gridParams);
        sim.Step(0.0f, wind, {});
        const ParticleSimulationSummary sumOn = sim.QuerySummary();
        if (sumOn.DisplacedGridCount == 0u || sumOn.MaxEffectorDispMeters < 0.2f)
        {
            std::fprintf(stderr, "FAIL paused enabled Effector A failed to displace grid (%u, max=%.4f)\n",
                sumOn.DisplacedGridCount, sumOn.MaxEffectorDispMeters);
            ++failures;
        }
        std::printf("GRID_EFF %u %u %.6f\n", sumOff.DisplacedGridCount, sumOn.DisplacedGridCount, sumOn.MaxEffectorDispMeters);
    }

    // 4. Verify Interactive 3D Ball: Ground Fracture impact trigger + Energy Shield reflection
    const ParticleUnifiedPresetEntry* fracture = registry.FindById("ice-shatter");
    if (fracture == nullptr)
    {
        // Locate first crackMode > 0 preset
        for (const ParticleUnifiedPresetEntry& e : registry.QueryPresets())
        {
            if (e.Parameters.CrackMode > 0u) { fracture = &e; break; }
        }
    }
    if (fracture != nullptr)
    {
        ParticleUnifiedSimulator sim {};
        sim.Initialize(fracture->Parameters, 19u);
        sim.LaunchBall({ 0.0f, 1.5f, 0.0f }, { 0.0f, 0.0f, 0.0f }, 8.0f);
        for (int s = 0; s < 35; ++s) sim.Step(1.0f / 60.0f, wind, {});
        if (!sim.QuerySummary().CrackImpactTriggered)
        {
            std::fprintf(stderr, "FAIL Interactive 3D Ball did not trigger CrackImpact on %s\n", fracture->Id.c_str());
            ++failures;
        }
    }

    const ParticleUnifiedPresetEntry* shield = registry.FindById("energy-hex-shield");
    if (shield == nullptr)
    {
        for (const ParticleUnifiedPresetEntry& e : registry.QueryPresets())
        {
            if (e.Parameters.SpriteShape == 16u) { shield = &e; break; }
        }
    }
    if (shield != nullptr)
    {
        ParticleUnifiedSimulator sim {};
        sim.Initialize(shield->Parameters, 23u);
        sim.LaunchBall(
            { shield->Parameters.OriginMeters[0], shield->Parameters.OriginMeters[1], shield->Parameters.OriginMeters[2] + 4.5f },
            shield->Parameters.OriginMeters,
            12.0f);
        for (int s = 0; s < 40; ++s) sim.Step(1.0f / 60.0f, wind, {});
        if (!sim.QuerySummary().BallShieldReflected)
        {
            std::fprintf(stderr, "FAIL Interactive 3D Ball did not reflect off Energy Shield %s\n", shield->Id.c_str());
            ++failures;
        }
    }

    // 5. Verify 15-driver ColourRamp output for JS parity comparison
    ParticleUnifiedParameters rampProbe = ConstructDefaultUnifiedParameters();
    rampProbe.ColourRamp.StopCount = 3u;
    rampProbe.ColourRamp.Stops[0] = { 0.0f, { 0.1f, 0.2f, 0.9f, 1.0f } };
    rampProbe.ColourRamp.Stops[1] = { 0.5f, { 0.9f, 0.8f, 0.2f, 1.0f } };
    rampProbe.ColourRamp.Stops[2] = { 1.0f, { 1.0f, 0.1f, 0.1f, 0.5f } };
    rampProbe.ColourRamp.MinRange = 0.0f;
    rampProbe.ColourRamp.MaxRange = 4.0f;
    for (uint32_t driver = 0u; driver < 15u; ++driver)
    {
        rampProbe.ColourRamp.Driver = static_cast<ParticleColourDriverOrdinal>(driver);
        const std::array<float, 4> c = EvaluateParticleAttributeColour(
            rampProbe, 0.37f, { 1.2f, 2.1f, -0.8f }, { 1.5f, 0.9f, -0.6f },
            0.75f, 2.0f, 0.18f, 17.0f, 1.25f, { 0.0f, 3.0f, 8.0f }, 1.1f);
        std::printf("RAMP %u %.6f %.6f %.6f %.6f\n", driver, c[0], c[1], c[2], c[3]);
    }

    std::printf("SUMMARY %u/%u failures=%d\n", activePresets, registry.QueryPresetCount(), failures);
    return failures == 0 ? 0 : 1;
}
