/*============================================================================================================================================
                                                    STUDIOLOBBYWORLDBUILDER.CPP
============================================================================================================================================*/
// 🧩 Shared level-population helpers for studio rig aiming, luminaire placement, and deterministic scene hashing

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Source/Levels/StudioLobbyWorldBuilder.h"

#include "Engine/Constants/MathConstants.h"
#include "Engine/Constants/EngineConstants.h"

#include <algorithm>
#include <cmath>

namespace AutoSpace
{

using namespace Frontier::GeometricRaster;
using namespace Frontier::Mathematics;

HtmlAimAngles ComputeHtmlAimAngles(Axis3D FromHtml, Axis3D TargetHtml) noexcept
{
    const float Dx    = TargetHtml.X - FromHtml.X;
    const float Dy    = TargetHtml.Y - FromHtml.Y;
    const float Dz    = TargetHtml.Z - FromHtml.Z;
    const float Horiz = std::max(1.0e-5f, std::hypot(Dx, Dz));
    const float Yaw   = std::atan2(Dx, Dz) * Frontier::Constants::RadToDegFloat;
    const float Pitch = std::atan2(-Dy, Horiz) * Frontier::Constants::RadToDegFloat;
    return { Yaw, Pitch };
}

uint64_t HashStableId64(std::string_view Text) noexcept
{
    uint64_t H = Frontier::Constants::Fnv1a64OffsetBasis;
    for (const char Ch : Text)
    {
        H ^= static_cast<uint64_t>(static_cast<unsigned char>(Ch));
        H *= Frontier::Constants::Fnv1a64Prime;
    }
    return H;
}

PolygonalAreaQuadLight MakeAimedAreaQuadLight(
    Axis3D        CenterWorld,
    Axis3D        AimTargetWorld,
    float         WidthMeters,
    float         HeightMeters,
    LinearRGB     Radiance,
    bool          TwoSided,
    LightMobility Mobility,
    uint32_t      LightRigGroupId) noexcept
{
    const Axis3D AimDir = NormalizeAxis(AimTargetWorld - CenterWorld, { 0.0f, 0.0f, -1.0f });
    const Axis3D RefUp  = (std::fabs(AimDir.Z) < 0.96f) ? Axis3D{ 0.0f, 0.0f, 1.0f } : Axis3D{ 0.0f, 1.0f, 0.0f };
    Axis3D Right = NormalizeAxis(EvaluateCross(RefUp, AimDir), { 1.0f, 0.0f, 0.0f });
    if (std::fabs(AimDir.Z) >= 0.96f)
    {
        Right = { 1.0f, 0.0f, 0.0f };
    }
    const Axis3D Up = NormalizeAxis(EvaluateCross(AimDir, Right), { 0.0f, -1.0f, 0.0f });

    PolygonalAreaQuadLight Quad {};
    Quad.CenterWorld      = CenterWorld;
    Quad.RightTangent     = Right;
    Quad.UpBitangent      = Up;
    Quad.HalfWidthMeters  = WidthMeters * 0.5f;
    Quad.HalfHeightMeters = HeightMeters * 0.5f;
    Quad.EmittedRadiance  = Radiance;
    Quad.TwoSidedEmission = TwoSided;
    Quad.Mobility         = Mobility;
    Quad.LightRigGroupId  = LightRigGroupId;
    return Quad;
}

PhotometricPointRadiator MakeAimedPhotometricSpotLight(
    Axis3D        PosWorld,
    Axis3D        TargetWorld,
    LinearRGB     PeakRgb,
    float         RangeMeters,
    uint32_t      ProfileOrdinal,
    LightMobility Mobility,
    uint32_t      LightRigGroupId) noexcept
{
    const Axis3D BeamAxis = NormalizeAxis(TargetWorld - PosWorld, { 0.0f, 0.0f, -1.0f });
    const Axis3D RefUp    = (std::fabs(BeamAxis.Z) < 0.96f) ? Axis3D{ 0.0f, 0.0f, 1.0f } : Axis3D{ 1.0f, 0.0f, 0.0f };
    const Axis3D ZeroAz   = NormalizeAxis(EvaluateCross(RefUp, BeamAxis), { 1.0f, 0.0f, 0.0f });

    PhotometricPointRadiator Lamp {};
    Lamp.PositionWorld    = PosWorld;
    Lamp.BeamAxis         = BeamAxis;
    Lamp.ZeroAzimuthAxis  = ZeroAz;
    Lamp.PeakIntensityRgb = PeakRgb;
    Lamp.RangeMeters      = RangeMeters;
    Lamp.RadiusMeters     = 0.12f;
    Lamp.ProfileOrdinal   = ProfileOrdinal;
    Lamp.Mobility         = Mobility;
    Lamp.LightRigGroupId  = LightRigGroupId;
    return Lamp;
}

Axis3D ComputeAreaQuadEulerDegrees(const PolygonalAreaQuadLight& Quad) noexcept
{
    const Axis3D UnitX = NormalizeAxis(Quad.RightTangent, { 1.0f, 0.0f, 0.0f });
    const Axis3D RawY  = Quad.UpBitangent - UnitX * EvaluateDot(Quad.UpBitangent, UnitX);
    const Axis3D UnitY = NormalizeAxis(RawY, { 0.0f, 1.0f, 0.0f });
    const Axis3D UnitZ = NormalizeAxis(EvaluateCross(UnitX, UnitY), { 0.0f, 0.0f, 1.0f });
    return ExtractEulerZyxDegreesFromBasis(UnitX, UnitY, UnitZ);
}

Axis3D ComputePhotometricEulerDegrees(const PhotometricPointRadiator& Lamp) noexcept
{
    const Axis3D UnitZ = NormalizeAxis(Lamp.BeamAxis * -1.0f, { 0.0f, 0.0f, 1.0f });
    const Axis3D RawX  = Lamp.ZeroAzimuthAxis - UnitZ * EvaluateDot(Lamp.ZeroAzimuthAxis, UnitZ);
    const Axis3D UnitX = NormalizeAxis(RawX, { 1.0f, 0.0f, 0.0f });
    const Axis3D UnitY = NormalizeAxis(EvaluateCross(UnitZ, UnitX), { 0.0f, 1.0f, 0.0f });
    return ExtractEulerZyxDegreesFromBasis(UnitX, UnitY, UnitZ);
}

void AppendSplitControlVehicleToLobby(
    IStudioLobbySceneBuilderContext& Ctx,
    std::string_view                 StableIdPrefix,
    std::string_view                 DisplayTitlePrefix,
    std::string_view                 ChassisSubtitle,
    Axis3D                           WorldOriginZUp,
    const StudioMeshBakeTransform&   HtmlTransform,
    uint16_t                         BodyPaintSlot,
    uint16_t                         BrakeCaliperSlot,
    Frontier::World::InstanceToken   EnclosingFolder,
    bool                             IncludeCockpitInterior)
{
    const auto& Palette  = Ctx.InspectMaterialPalette();
    const auto& Template = Ctx.InspectControlVehicle();
    const StudioMeshBakeTransform LocalUnrotated { HtmlTransform.UniformScale, 0.0f, 0.0f, 0.0f };
    const Axis3D VehicleEulerDeg = ConvertHtmlBakeRotationToWorldEulerDegrees(HtmlTransform);

    const Frontier::World::InstanceToken ChassisTok = Ctx.AppendSurfaceEntity(
        StableIdPrefix,
        DisplayTitlePrefix,
        ChassisSubtitle,
        BuildControlVehicleChassisSurface(
            Template,
            Palette,
            BodyPaintSlot,
            BrakeCaliperSlot,
            LocalUnrotated,
            std::string(DisplayTitlePrefix) + "_Chassis",
            IncludeCockpitInterior),
        WorldOriginZUp,
        BodyPaintSlot,
        EnclosingFolder,
        true,
        VehicleEulerDeg);

    static constexpr const char* kCornerSuffixes[4] = { "-wheel-fl", "-wheel-fr", "-wheel-rl", "-wheel-rr" };
    static constexpr const char* kCornerLabels[4]   = { "Wheel FL", "Wheel FR", "Wheel RL", "Wheel RR" };
    static constexpr const char* kMeshTags[4]       = { "_WheelFL", "_WheelFR", "_WheelRL", "_WheelRR" };
    const uint16_t TyreSlot = Palette.Resolve(StudioMaterialCode::VehicleTireRubber);

    for (uint32_t CornerIdx = 0u; CornerIdx < 4u; ++CornerIdx)
    {
        Axis3D LocalHubZUp {};
        StudioBuiltMesh WheelMesh = BuildControlVehicleWheelCornerSurface(
            Template,
            Palette,
            BodyPaintSlot,
            BrakeCaliperSlot,
            CornerIdx,
            LocalHubZUp,
            LocalUnrotated,
            std::string(DisplayTitlePrefix) + kMeshTags[CornerIdx]);
        const Axis3D WorldHubPos = WorldOriginZUp + RotateVectorByEulerZyxDegrees(LocalHubZUp, VehicleEulerDeg);
        (void)Ctx.AppendSurfaceEntity(
            std::string(StableIdPrefix) + kCornerSuffixes[CornerIdx],
            std::string(DisplayTitlePrefix) + " " + kCornerLabels[CornerIdx],
            "Articulated Wheel Hub · Steer + Spin + FEM Tyre",
            std::move(WheelMesh),
            WorldHubPos,
            TyreSlot,
            ChassisTok.QueryValid() ? ChassisTok : EnclosingFolder,
            true,
            VehicleEulerDeg);
    }
}

} // namespace AutoSpace
