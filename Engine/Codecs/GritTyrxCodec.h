/*============================================================================================================================================
                                                            GRITTYRXCODEC.H
============================================================================================================================================*/
// 🧩 Native GRIT .tyrx tyre specification parser, TOML serializer, Pacejka MF6.1 compiler, and Neo-Hookean carcass parameter mapping

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/SimulationSpace/Deformable/VehicleTireDeformBridge.h"
#include "Engine/SimulationSpace/PhysicsSpace/VehicleSpecifications.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace Frontier::Codecs
{

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct GritTyrxSpecification
{
    std::string CompoundIdentifier      = "Michelin_PilotSportCup2_305_30ZR20";
    std::string ConstructionCode        = "Radial_AramidBelt_DualCompound";

    // [Dimension]
    float       SectionWidthMm          = 305.0f;   // [mm]
    float       AspectRatioPercent      = 30.0f;    // [%]
    float       RimDiameterInches       = 20.0f;    // [in]
    float       OuterRadiusMeters       = 0.50855f; // [m]
    float       WheelMassKg             = 21.0f;    // [kg]
    float       WheelInertiaKgM2        = 1.45f;    // [kg*m^2]

    // [Inflation]
    float       ColdPressurePsi         = 32.5f;    // [psi]
    float       NominalPressurePsi      = 34.0f;    // [psi]
    float       ReferenceCornerLoadN    = 3850.0f;  // [N]

    // [Structural]
    float       VerticalStiffnessNPerM  = 235000.0f;// [N/m]
    float       VerticalDampingNsPerM   = 1850.0f;  // [N*s/m]
    float       RelaxationLongMeters    = 0.082f;   // [m]
    float       RelaxationLatMeters     = 0.075f;   // [m]
    float       CarcassYoungsModulusPa  = 4.8e6f;   // [Pa]
    float       CarcassPoissonRatio     = 0.47f;    // [-]

    // [Thermal]
    float       OptimalTempKelvin       = 358.15f;  // [K]
    float       OverheatTempKelvin      = 403.15f;  // [K]
    float       ColdGripFloor           = 0.85f;    // [-]
    float       InitialTreadDepthMm     = 5.4f;     // [mm]
    float       RollingResistCoefficient= 0.0108f;  // [-]

    // [PacejkaMF61]
    float       NominalLoadFz0kN        = 6.8f;     // [kN]
    float       PCx1                    = 1.76f;
    float       PDx1                    = 1.78f;
    float       PDx2                    = -0.058f;
    float       PEx1                    = -0.135f;
    float       PBx1                    = 20.2f;
    float       PCy1                    = 1.68f;
    float       PDy1                    = 1.82f;
    float       PDy2                    = -0.095f;
    float       PEy1                    = -1.22f;
    float       PBy1                    = 18.1f;
    float       RBx1                    = 12.8f;
    float       RCx1                    = 1.06f;
    float       RBy1                    = 10.6f;
    float       RCy1                    = 1.05f;
    float       CamberThrustGain        = 0.145f;
    float       PneumaticTrailMeters    = 0.039f;
};

//------------------------------------------------------------------------------------------------------------------------
//                                                  FUNCTION PROTOTYPES
//------------------------------------------------------------------------------------------------------------------------

struct GritTyrxCodec
{
    [[nodiscard]] static GritTyrxSpecification ConstructDefaultPilotSportCup2() noexcept;

    [[nodiscard]] static bool DecodeFromText(
        std::string_view       TomlSource,
        GritTyrxSpecification& OutSpec,
        std::string&           OutDiagnostic);

    [[nodiscard]] static bool DecodeFromFile(
        const std::filesystem::path& FilePath,
        GritTyrxSpecification&       OutSpec,
        std::string&                 OutDiagnostic);

    [[nodiscard]] static GritTyrxSpecification LoadOrDefault(
        const std::filesystem::path& FilePath) noexcept;

    [[nodiscard]] static std::string EncodeToText(
        const GritTyrxSpecification& Spec);

    static void PopulatePacejkaSpecification(
        const GritTyrxSpecification&                    Source,
        SimulationSpace::PhysicsSpace::PacejkaTireSpecification& OutTire) noexcept;

    static void PopulateDeformPolicy(
        const GritTyrxSpecification&                         Source,
        SimulationSpace::Deformable::VehicleTireLodPolicy&   OutPolicy) noexcept;
};

} // namespace Frontier::Codecs
