/*============================================================================================================================================
                                                           GRITTYRXCODEC.CPP
============================================================================================================================================*/
// 🧩 Native GRIT .tyrx tyre specification parser, TOML serializer, Pacejka MF6.1 compiler, and Neo-Hookean carcass parameter mapping

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Codecs/GritTyrxCodec.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace Frontier::Codecs
{

namespace
{

[[nodiscard]] float ReadFloatOr(const toml::table* SectionPtr, std::string_view Key, float Fallback) noexcept
{
    if (SectionPtr == nullptr)
    {
        return Fallback;
    }
    if (const auto Val = (*SectionPtr)[Key].value<double>(); Val.has_value() && std::isfinite(*Val))
    {
        return static_cast<float>(*Val);
    }
    return Fallback;
}

[[nodiscard]] std::string ReadStringOr(const toml::table* SectionPtr, std::string_view Key, std::string_view Fallback)
{
    if (SectionPtr == nullptr)
    {
        return std::string(Fallback);
    }
    if (const auto Val = (*SectionPtr)[Key].value<std::string_view>(); Val.has_value() && !Val->empty())
    {
        return std::string(*Val);
    }
    return std::string(Fallback);
}

[[nodiscard]] std::string NormalizeGritBlockFormatToToml(std::string_view RawSource)
{
    if (RawSource.find("## ") == std::string_view::npos)
    {
        return std::string(RawSource);
    }

    auto TrimView = [](std::string_view S) noexcept -> std::string_view
    {
        while (!S.empty() && (S.front() == ' ' || S.front() == '\t' || S.front() == '\r')) S.remove_prefix(1u);
        while (!S.empty() && (S.back() == ' ' || S.back() == '\t' || S.back() == '\r')) S.remove_suffix(1u);
        return S;
    };

    std::ostringstream Out {};
    std::size_t Pos = 0u;
    while (Pos < RawSource.size())
    {
        const std::size_t End = RawSource.find('\n', Pos);
        std::string_view Line = (End == std::string_view::npos) ? RawSource.substr(Pos) : RawSource.substr(Pos, End - Pos);
        Pos = (End == std::string_view::npos) ? RawSource.size() : (End + 1u);

        Line = TrimView(Line);
        if (Line.empty())
        {
            Out << '\n';
            continue;
        }
        if (Line.rfind("## ", 0u) == 0u)
        {
            const std::string_view Block = TrimView(Line.substr(3u));
            if (Block == "TYRE_IDENTITY" || Block == "METADATA" || Block == "Metadata") Out << "[Metadata]\n";
            else if (Block == "GEOMETRY" || Block == "DIMENSION" || Block == "Dimension") Out << "[Dimension]\n";
            else if (Block == "INFLATION" || Block == "INFLATION_AND_LOAD" || Block == "Inflation") Out << "[Inflation]\n";
            else if (Block == "STRUCTURAL" || Block == "Structural") Out << "[Structural]\n";
            else if (Block == "THERMAL" || Block == "Thermal") Out << "[Thermal]\n";
            else if (Block == "PACEJKA_MF61" || Block == "PacejkaMF61") Out << "[PacejkaMF61]\n";
            else Out << "[" << Block << "]\n";
            continue;
        }
        if (Line.front() == '#' || Line.front() == '[')
        {
            Out << Line << '\n';
            continue;
        }

        // Strip trailing inline comment outside quotes
        bool InQuotes = false;
        std::size_t CommentAt = std::string_view::npos;
        for (std::size_t I = 0u; I < Line.size(); ++I)
        {
            if (Line[I] == '"') InQuotes = !InQuotes;
            else if (!InQuotes && Line[I] == '#') { CommentAt = I; break; }
        }
        std::string_view Clean = TrimView((CommentAt == std::string_view::npos) ? Line : Line.substr(0u, CommentAt));
        const std::size_t Colon = Clean.find(':');
        const std::size_t Equal = Clean.find('=');
        if (Colon != std::string_view::npos && (Equal == std::string_view::npos || Colon < Equal))
        {
            const std::string_view Key = TrimView(Clean.substr(0u, Colon));
            const std::string_view Val = TrimView(Clean.substr(Colon + 1u));
            if (!Key.empty() && !Val.empty())
            {
                const bool NumericOrQuoted =
                    Val.front() == '"' || Val.front() == '\'' || Val.front() == '-' || Val.front() == '+' ||
                    (Val.front() >= '0' && Val.front() <= '9') || Val == "true" || Val == "false";
                if (NumericOrQuoted) Out << Key << " = " << Val << '\n';
                else Out << Key << " = \"" << Val << "\"\n";
                continue;
            }
        }
        Out << Line << '\n';
    }
    return Out.str();
}

} // namespace

GritTyrxSpecification GritTyrxCodec::ConstructDefaultPilotSportCup2() noexcept
{
    return GritTyrxSpecification {};
}

bool GritTyrxCodec::DecodeFromText(
    std::string_view       TomlSource,
    GritTyrxSpecification& OutSpec,
    std::string&           OutDiagnostic)
{
    OutSpec = ConstructDefaultPilotSportCup2();
    const std::string NormalizedSource = NormalizeGritBlockFormatToToml(TomlSource);
    toml::table Root {};
    try
    {
        Root = toml::parse(NormalizedSource);
    }
    catch (const toml::parse_error& Err)
    {
        OutDiagnostic = std::string("GRIT .tyrx TOML parse error: ") + std::string(Err.description());
        return false;
    }

    const toml::table* MetaTbl   = Root["Metadata"].as_table();
    const toml::table* DimTbl    = Root["Dimension"].as_table();
    const toml::table* InfTbl    = Root["Inflation"].as_table();
    const toml::table* StructTbl = Root["Structural"].as_table();
    const toml::table* ThermTbl  = Root["Thermal"].as_table();
    const toml::table* Mf61Tbl   = Root["PacejkaMF61"].as_table();

    OutSpec.CompoundIdentifier   = ReadStringOr(MetaTbl, "CompoundIdentifier", OutSpec.CompoundIdentifier);
    OutSpec.ConstructionCode     = ReadStringOr(MetaTbl, "ConstructionCode", OutSpec.ConstructionCode);

    OutSpec.SectionWidthMm       = std::clamp(ReadFloatOr(DimTbl, "SectionWidthMm", OutSpec.SectionWidthMm), 125.0f, 455.0f);
    OutSpec.AspectRatioPercent   = std::clamp(ReadFloatOr(DimTbl, "AspectRatioPercent", OutSpec.AspectRatioPercent), 20.0f, 85.0f);
    OutSpec.RimDiameterInches    = std::clamp(ReadFloatOr(DimTbl, "RimDiameterInches", OutSpec.RimDiameterInches), 13.0f, 24.0f);
    const float DerivedRadiusM   = (0.5f * OutSpec.RimDiameterInches * 0.0254f) +
                                   (OutSpec.SectionWidthMm * 0.001f) * (OutSpec.AspectRatioPercent * 0.01f);
    OutSpec.OuterRadiusMeters    = std::clamp(ReadFloatOr(DimTbl, "OuterRadiusMeters", DerivedRadiusM), 0.22f, 0.85f);
    OutSpec.WheelMassKg          = std::clamp(ReadFloatOr(DimTbl, "WheelMassKg", OutSpec.WheelMassKg), 6.0f, 65.0f);
    OutSpec.WheelInertiaKgM2     = std::clamp(ReadFloatOr(DimTbl, "WheelInertiaKgM2", OutSpec.WheelInertiaKgM2), 0.20f, 8.0f);

    OutSpec.ColdPressurePsi      = std::clamp(ReadFloatOr(InfTbl, "ColdPressurePsi", OutSpec.ColdPressurePsi), 14.0f, 60.0f);
    OutSpec.NominalPressurePsi   = std::clamp(ReadFloatOr(InfTbl, "NominalPressurePsi", OutSpec.NominalPressurePsi), 14.0f, 65.0f);
    OutSpec.ReferenceCornerLoadN = std::clamp(ReadFloatOr(InfTbl, "ReferenceCornerLoadN", OutSpec.ReferenceCornerLoadN), 800.0f, 15000.0f);

    OutSpec.VerticalStiffnessNPerM = std::clamp(ReadFloatOr(StructTbl, "VerticalStiffnessNPerM", OutSpec.VerticalStiffnessNPerM), 60000.0f, 650000.0f);
    OutSpec.VerticalDampingNsPerM  = std::clamp(ReadFloatOr(StructTbl, "VerticalDampingNsPerM", OutSpec.VerticalDampingNsPerM), 150.0f, 12000.0f);
    OutSpec.RelaxationLongMeters   = std::clamp(ReadFloatOr(StructTbl, "RelaxationLongMeters", OutSpec.RelaxationLongMeters), 0.015f, 0.35f);
    OutSpec.RelaxationLatMeters    = std::clamp(ReadFloatOr(StructTbl, "RelaxationLatMeters", OutSpec.RelaxationLatMeters), 0.015f, 0.35f);
    OutSpec.CarcassYoungsModulusPa = std::clamp(ReadFloatOr(StructTbl, "CarcassYoungsModulusPa", OutSpec.CarcassYoungsModulusPa), 5.0e5f, 5.0e7f);
    OutSpec.CarcassPoissonRatio    = std::clamp(ReadFloatOr(StructTbl, "CarcassPoissonRatio", OutSpec.CarcassPoissonRatio), 0.30f, 0.495f);

    OutSpec.OptimalTempKelvin        = std::clamp(ReadFloatOr(ThermTbl, "OptimalTempKelvin", OutSpec.OptimalTempKelvin), 290.0f, 420.0f);
    OutSpec.OverheatTempKelvin       = std::clamp(ReadFloatOr(ThermTbl, "OverheatTempKelvin", OutSpec.OverheatTempKelvin), 330.0f, 480.0f);
    OutSpec.ColdGripFloor            = std::clamp(ReadFloatOr(ThermTbl, "ColdGripFloor", OutSpec.ColdGripFloor), 0.40f, 1.0f);
    OutSpec.InitialTreadDepthMm      = std::clamp(ReadFloatOr(ThermTbl, "InitialTreadDepthMm", OutSpec.InitialTreadDepthMm), 1.0f, 14.0f);
    OutSpec.RollingResistCoefficient = std::clamp(ReadFloatOr(ThermTbl, "RollingResistCoefficient", OutSpec.RollingResistCoefficient), 0.004f, 0.045f);

    OutSpec.NominalLoadFz0kN     = std::clamp(ReadFloatOr(Mf61Tbl, "NominalLoadFz0kN", OutSpec.NominalLoadFz0kN), 1.0f, 25.0f);
    OutSpec.PCx1                 = std::clamp(ReadFloatOr(Mf61Tbl, "PCx1", OutSpec.PCx1), 0.8f, 2.6f);
    OutSpec.PDx1                 = std::clamp(ReadFloatOr(Mf61Tbl, "PDx1", OutSpec.PDx1), 0.3f, 3.2f);
    OutSpec.PDx2                 = std::clamp(ReadFloatOr(Mf61Tbl, "PDx2", OutSpec.PDx2), -0.6f, 0.2f);
    OutSpec.PEx1                 = std::clamp(ReadFloatOr(Mf61Tbl, "PEx1", OutSpec.PEx1), -2.5f, 1.0f);
    OutSpec.PBx1                 = std::clamp(ReadFloatOr(Mf61Tbl, "PBx1", OutSpec.PBx1), 4.0f, 40.0f);
    OutSpec.PCy1                 = std::clamp(ReadFloatOr(Mf61Tbl, "PCy1", OutSpec.PCy1), 0.8f, 2.6f);
    OutSpec.PDy1                 = std::clamp(ReadFloatOr(Mf61Tbl, "PDy1", OutSpec.PDy1), 0.3f, 3.2f);
    OutSpec.PDy2                 = std::clamp(ReadFloatOr(Mf61Tbl, "PDy2", OutSpec.PDy2), -0.6f, 0.2f);
    OutSpec.PEy1                 = std::clamp(ReadFloatOr(Mf61Tbl, "PEy1", OutSpec.PEy1), -2.5f, 1.0f);
    OutSpec.PBy1                 = std::clamp(ReadFloatOr(Mf61Tbl, "PBy1", OutSpec.PBy1), 4.0f, 40.0f);
    OutSpec.RBx1                 = std::clamp(ReadFloatOr(Mf61Tbl, "RBx1", OutSpec.RBx1), 2.0f, 30.0f);
    OutSpec.RCx1                 = std::clamp(ReadFloatOr(Mf61Tbl, "RCx1", OutSpec.RCx1), 0.5f, 2.0f);
    OutSpec.RBy1                 = std::clamp(ReadFloatOr(Mf61Tbl, "RBy1", OutSpec.RBy1), 2.0f, 30.0f);
    OutSpec.RCy1                 = std::clamp(ReadFloatOr(Mf61Tbl, "RCy1", OutSpec.RCy1), 0.5f, 2.0f);
    OutSpec.CamberThrustGain     = std::clamp(ReadFloatOr(Mf61Tbl, "CamberThrustGain", OutSpec.CamberThrustGain), 0.0f, 0.5f);
    OutSpec.PneumaticTrailMeters = std::clamp(ReadFloatOr(Mf61Tbl, "PneumaticTrailMeters", OutSpec.PneumaticTrailMeters), 0.005f, 0.12f);

    OutDiagnostic.clear();
    return true;
}

bool GritTyrxCodec::DecodeFromFile(
    const std::filesystem::path& FilePath,
    GritTyrxSpecification&       OutSpec,
    std::string&                 OutDiagnostic)
{
    std::ifstream In(FilePath, std::ios::in | std::ios::binary);
    if (!In)
    {
        OutDiagnostic = "Unable to open GRIT .tyrx file: " + FilePath.generic_string();
        return false;
    }
    std::ostringstream Buffer {};
    Buffer << In.rdbuf();
    return DecodeFromText(Buffer.str(), OutSpec, OutDiagnostic);
}

GritTyrxSpecification GritTyrxCodec::LoadOrDefault(const std::filesystem::path& FilePath) noexcept
{
    GritTyrxSpecification Spec = ConstructDefaultPilotSportCup2();
    std::error_code Ec {};
    if (!FilePath.empty() && std::filesystem::exists(FilePath, Ec))
    {
        std::string Diag {};
        (void)DecodeFromFile(FilePath, Spec, Diag);
    }
    return Spec;
}

std::string GritTyrxCodec::EncodeToText(const GritTyrxSpecification& Spec)
{
    std::ostringstream Out {};
    Out << "# GRIT .tyrx Research Tyre Specification (Pacejka MF6.1 + Neo-Hookean Carcass)\n\n"
        << "[Metadata]\n"
        << "CompoundIdentifier = \"" << Spec.CompoundIdentifier << "\"\n"
        << "ConstructionCode = \"" << Spec.ConstructionCode << "\"\n\n"
        << "[Dimension]\n"
        << "SectionWidthMm = " << Spec.SectionWidthMm << "\n"
        << "AspectRatioPercent = " << Spec.AspectRatioPercent << "\n"
        << "RimDiameterInches = " << Spec.RimDiameterInches << "\n"
        << "OuterRadiusMeters = " << Spec.OuterRadiusMeters << "\n"
        << "WheelMassKg = " << Spec.WheelMassKg << "\n"
        << "WheelInertiaKgM2 = " << Spec.WheelInertiaKgM2 << "\n\n"
        << "[Inflation]\n"
        << "ColdPressurePsi = " << Spec.ColdPressurePsi << "\n"
        << "NominalPressurePsi = " << Spec.NominalPressurePsi << "\n"
        << "ReferenceCornerLoadN = " << Spec.ReferenceCornerLoadN << "\n\n"
        << "[Structural]\n"
        << "VerticalStiffnessNPerM = " << Spec.VerticalStiffnessNPerM << "\n"
        << "VerticalDampingNsPerM = " << Spec.VerticalDampingNsPerM << "\n"
        << "RelaxationLongMeters = " << Spec.RelaxationLongMeters << "\n"
        << "RelaxationLatMeters = " << Spec.RelaxationLatMeters << "\n"
        << "CarcassYoungsModulusPa = " << Spec.CarcassYoungsModulusPa << "\n"
        << "CarcassPoissonRatio = " << Spec.CarcassPoissonRatio << "\n\n"
        << "[Thermal]\n"
        << "OptimalTempKelvin = " << Spec.OptimalTempKelvin << "\n"
        << "OverheatTempKelvin = " << Spec.OverheatTempKelvin << "\n"
        << "ColdGripFloor = " << Spec.ColdGripFloor << "\n"
        << "InitialTreadDepthMm = " << Spec.InitialTreadDepthMm << "\n"
        << "RollingResistCoefficient = " << Spec.RollingResistCoefficient << "\n\n"
        << "[PacejkaMF61]\n"
        << "NominalLoadFz0kN = " << Spec.NominalLoadFz0kN << "\n"
        << "PCx1 = " << Spec.PCx1 << "\n"
        << "PDx1 = " << Spec.PDx1 << "\n"
        << "PDx2 = " << Spec.PDx2 << "\n"
        << "PEx1 = " << Spec.PEx1 << "\n"
        << "PBx1 = " << Spec.PBx1 << "\n"
        << "PCy1 = " << Spec.PCy1 << "\n"
        << "PDy1 = " << Spec.PDy1 << "\n"
        << "PDy2 = " << Spec.PDy2 << "\n"
        << "PEy1 = " << Spec.PEy1 << "\n"
        << "PBy1 = " << Spec.PBy1 << "\n"
        << "RBx1 = " << Spec.RBx1 << "\n"
        << "RCx1 = " << Spec.RCx1 << "\n"
        << "RBy1 = " << Spec.RBy1 << "\n"
        << "RCy1 = " << Spec.RCy1 << "\n"
        << "CamberThrustGain = " << Spec.CamberThrustGain << "\n"
        << "PneumaticTrailMeters = " << Spec.PneumaticTrailMeters << "\n";
    return Out.str();
}

void GritTyrxCodec::PopulatePacejkaSpecification(
    const GritTyrxSpecification&                             Source,
    SimulationSpace::PhysicsSpace::PacejkaTireSpecification& OutTire) noexcept
{
    OutTire.OuterRadiusMeters        = Source.OuterRadiusMeters;
    OutTire.WidthMeters              = Source.SectionWidthMm * 0.001f;
    OutTire.WheelMassKg              = Source.WheelMassKg;
    OutTire.WheelInertiaKgM2         = Source.WheelInertiaKgM2;
    OutTire.RollingResistBase        = Source.RollingResistCoefficient;
    OutTire.RelaxationLongMeters     = Source.RelaxationLongMeters;
    OutTire.RelaxationLatMeters      = Source.RelaxationLatMeters;
    OutTire.NominalLoadFz0kN         = Source.NominalLoadFz0kN;
    OutTire.PCx1                     = Source.PCx1;
    OutTire.PDx1                     = Source.PDx1;
    OutTire.PDx2                     = Source.PDx2;
    OutTire.PEx1                     = Source.PEx1;
    OutTire.PBx1                     = Source.PBx1;
    OutTire.PCy1                     = Source.PCy1;
    OutTire.PDy1                     = Source.PDy1;
    OutTire.PDy2                     = Source.PDy2;
    OutTire.PEy1                     = Source.PEy1;
    OutTire.PBy1                     = Source.PBy1;
    OutTire.RBx1                     = Source.RBx1;
    OutTire.RCx1                     = Source.RCx1;
    OutTire.RBy1                     = Source.RBy1;
    OutTire.RCy1                     = Source.RCy1;
    OutTire.CamberThrustGain         = Source.CamberThrustGain;
    OutTire.PneumaticTrailMeters     = Source.PneumaticTrailMeters;
    OutTire.OptimalTempK             = Source.OptimalTempKelvin;
    OutTire.OverheatTempK            = Source.OverheatTempKelvin;
    OutTire.ColdGripFloor            = Source.ColdGripFloor;
    OutTire.InitialTreadDepthMm      = Source.InitialTreadDepthMm;
    OutTire.CompileCoefficients();
}

void GritTyrxCodec::PopulateDeformPolicy(
    const GritTyrxSpecification&                       Source,
    SimulationSpace::Deformable::VehicleTireLodPolicy& OutPolicy) noexcept
{
    OutPolicy.ReferenceCornerLoadN     = Source.ReferenceCornerLoadN;
    OutPolicy.LiveFemMaxDistanceMeters = 28.0f;
    OutPolicy.LiveXpbdMaxDistanceMeters= 60.0f;
    OutPolicy.AllowAutoLodSwitch       = true;
}

} // namespace Frontier::Codecs
