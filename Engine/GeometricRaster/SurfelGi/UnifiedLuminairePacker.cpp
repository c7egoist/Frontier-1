/*============================================================================================================================================
                                                        UNIFIEDLUMINAIREPACKER.CPP
============================================================================================================================================*/
// Packs AreaQuads, Photometric IES, PointLights, Directional Sun, and top-10 Emissive Clusters + Binary Importance Light Tree.

#include "Engine/GeometricRaster/SurfelGi/UnifiedLuminairePacker.h"
#include "Engine/Constants/MathConstants.h"
#include "Engine/MaterialSpace/Scattering/BlackbodyEmission.h"
#include "Engine/Mathematics/AxisCoordinates.h"
#include "Engine/Mathematics/LinearColors.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace Frontier::GeometricRaster
{
namespace
{

struct LumRecordInternal
{
    GpuSurfelLuminaire64 Gpu            {};
    float                FluxPower      = 0.0f;
    float                BoundRadius    = 0.25f;
    uint64_t             StableKey      = 0ull;
    uint32_t             RigGroupId     = 0u;
    LightMobility        Mobility       = LightMobility::Dynamic;
    bool                 PodEligible    = false; // IES & Point rigs eligible for Tier 2 CubeGridPodAtlas
    bool                 StaticEligible = false; // Static ambient fixtures eligible for Tier 3 StaticToroidalLightClipmap
};

// Evaluates exact 128x32 IES candela LUT on CPU (bit-exact match with SurfelGiCommon.slang SampleSurfelIesCandela)
[[nodiscard]] float SampleIesCandelaCpu(
    const std::vector<float>& IesProfiles,
    uint32_t                  IesCount,
    uint32_t                  ProfileIdx,
    float                     Theta,
    float                     Phi) noexcept
{
    if (IesCount == 0u || IesProfiles.empty()) return 1.0f;
    const uint32_t SafeProf  = std::min(ProfileIdx, IesCount - 1u);
    const float    U         = std::clamp(Theta / Constants::PiFloat, 0.0f, 1.0f) * 127.0f;
    const float    V         = std::clamp(Phi / (2.0f * Constants::PiFloat), 0.0f, 1.0f) * 31.0f;
    const uint32_t T0        = static_cast<uint32_t>(std::floor(U));
    const uint32_t T1        = std::min(127u, T0 + 1u);
    const uint32_t P0        = static_cast<uint32_t>(std::floor(V)) & 31u;
    const uint32_t P1        = (P0 + 1u) & 31u;
    const float    Ft        = U - static_cast<float>(T0);
    const float    Fp        = V - std::floor(V);
    const std::size_t Stride = static_cast<std::size_t>(SafeProf) * Codecs::PhotometricGridStride;

    const float C00 = IesProfiles[Stride + P0 * 128u + T0];
    const float C10 = IesProfiles[Stride + P0 * 128u + T1];
    const float C01 = IesProfiles[Stride + P1 * 128u + T0];
    const float C11 = IesProfiles[Stride + P1 * 128u + T1];
    const float Top = C00 + (C10 - C00) * Ft;
    const float Bot = C01 + (C11 - C01) * Ft;
    return Top + (Bot - Top) * Fp;
}

struct PreparedPodLuminaire
{
    uint32_t Category   = 0u;
    uint32_t ProfileIdx = 0u;
    float    Bx = 0.0f, By = 0.0f, Bz = -1.0f;
    float    Ux = 1.0f, Uy = 0.0f, Uz = 0.0f;
    float    Tx = 0.0f, Ty = 1.0f, Tz = 0.0f;
    float    PeakR = 0.0f, PeakG = 0.0f, PeakB = 0.0f;
};

// Re-bakes a CompiledCubeGridPod's octahedral tile using exact IES 128x32 LUT + Point candela so Tier 2 matches Tier 1 1:1
void BakeExactPhotometricOctahedralTile(
    OctahedralDirectionalTile&                   Tile,
    const std::vector<const LumRecordInternal*>& RigEntries,
    const std::vector<float>&                    IesProfiles,
    uint32_t                                     IesCount)
{
    const uint32_t Res = Tile.Resolution;
    if (Res == 0u || RigEntries.empty()) return;
    Tile.TexelsRgb.assign(static_cast<std::size_t>(Res) * Res * 3u, 0.0f);

    std::vector<PreparedPodLuminaire> Prepared {};
    Prepared.reserve(RigEntries.size());
    for (const LumRecordInternal* M : RigEntries)
    {
        const uint32_t Cat = static_cast<uint32_t>(M->Gpu.CenterAndCategory[3] + 0.5f);
        if (Cat != kSurfelLumCategoryIes && Cat != kSurfelLumCategoryPoint) continue;
        PreparedPodLuminaire Prep {};
        Prep.Category = Cat;
        Prep.PeakR    = M->Gpu.RadianceAndExtra[0];
        Prep.PeakG    = M->Gpu.RadianceAndExtra[1];
        Prep.PeakB    = M->Gpu.RadianceAndExtra[2];
        if (Cat == kSurfelLumCategoryIes)
        {
            Prep.Bx = M->Gpu.AxisVAndParamV[0];
            Prep.By = M->Gpu.AxisVAndParamV[1];
            Prep.Bz = M->Gpu.AxisVAndParamV[2];
            Prep.Ux = M->Gpu.AxisUAndParamU[0];
            Prep.Uy = M->Gpu.AxisUAndParamU[1];
            Prep.Uz = M->Gpu.AxisUAndParamU[2];
            // Bitangent = cross(BeamAxis, ZeroAzimuthAxis) hoisted once per luminaire!
            Prep.Tx = Prep.By * Prep.Uz - Prep.Bz * Prep.Uy;
            Prep.Ty = Prep.Bz * Prep.Ux - Prep.Bx * Prep.Uz;
            Prep.Tz = Prep.Bx * Prep.Uy - Prep.By * Prep.Ux;
            Prep.ProfileIdx = static_cast<uint32_t>(M->Gpu.RadianceAndExtra[3] + 0.5f);
        }
        Prepared.push_back(Prep);
    }

    for (uint32_t Y = 0u; Y < Res; ++Y)
    {
        const float V = (static_cast<float>(Y) + 0.5f) / static_cast<float>(Res);
        for (uint32_t X = 0u; X < Res; ++X)
        {
            const float U   = (static_cast<float>(X) + 0.5f) / static_cast<float>(Res);
            const auto  Dir = OctahedralDecodeMinusY(U, V);

            float Cr = 0.0f, Cg = 0.0f, Cb = 0.0f;
            for (const PreparedPodLuminaire& Prep : Prepared)
            {
                if (Prep.Category == kSurfelLumCategoryIes)
                {
                    const float CosPolar = std::clamp(Dir[0] * Prep.Bx + Dir[1] * Prep.By + Dir[2] * Prep.Bz, -1.0f, 1.0f);
                    if (CosPolar > -0.05f)
                    {
                        const float Theta = std::acos(CosPolar);
                        float Phi = std::atan2(Dir[0] * Prep.Tx + Dir[1] * Prep.Ty + Dir[2] * Prep.Tz,
                                               Dir[0] * Prep.Ux + Dir[1] * Prep.Uy + Dir[2] * Prep.Uz);
                        if (Phi < 0.0f) Phi += 2.0f * Constants::PiFloat;
                        const float Candela = SampleIesCandelaCpu(IesProfiles, IesCount, Prep.ProfileIdx, Theta, Phi);
                        Cr += Prep.PeakR * Candela;
                        Cg += Prep.PeakG * Candela;
                        Cb += Prep.PeakB * Candela;
                    }
                }
                else
                {
                    Cr += Prep.PeakR;
                    Cg += Prep.PeakG;
                    Cb += Prep.PeakB;
                }
            }
            const std::size_t TexelOffset = (static_cast<std::size_t>(Y) * Res + X) * 3u;
            Tile.TexelsRgb[TexelOffset + 0u] = Cr;
            Tile.TexelsRgb[TexelOffset + 1u] = Cg;
            Tile.TexelsRgb[TexelOffset + 2u] = Cb;
        }
    }
}

uint32_t BuildLightTreeRecursive(
    const std::vector<LumRecordInternal>& Lums,
    std::vector<uint32_t>&                Indices,
    uint32_t                              Start,
    uint32_t                              Count,
    std::vector<GpuSurfelLightTreeNode32>& OutEntries)
{
    const uint32_t EntryIdx = static_cast<uint32_t>(OutEntries.size());
    OutEntries.emplace_back();

    float MinX =  1.0e30f, MinY =  1.0e30f, MinZ =  1.0e30f;
    float MaxX = -1.0e30f, MaxY = -1.0e30f, MaxZ = -1.0e30f;
    float TotalFlux = 0.0f;

    for (uint32_t I = Start; I < Start + Count; ++I)
    {
        const auto& L = Lums[Indices[I]];
        const float R = L.BoundRadius;
        MinX = std::min(MinX, L.Gpu.CenterAndCategory[0] - R);
        MinY = std::min(MinY, L.Gpu.CenterAndCategory[1] - R);
        MinZ = std::min(MinZ, L.Gpu.CenterAndCategory[2] - R);
        MaxX = std::max(MaxX, L.Gpu.CenterAndCategory[0] + R);
        MaxY = std::max(MaxY, L.Gpu.CenterAndCategory[1] + R);
        MaxZ = std::max(MaxZ, L.Gpu.CenterAndCategory[2] + R);
        TotalFlux += L.FluxPower;
    }

    const float Cx  = 0.5f * (MinX + MaxX);
    const float Cy  = 0.5f * (MinY + MaxY);
    const float Cz  = 0.5f * (MinZ + MaxZ);
    const float Rad = std::max(0.05f, 0.5f * std::sqrt((MaxX - MinX) * (MaxX - MinX) + (MaxY - MinY) * (MaxY - MinY) + (MaxZ - MinZ) * (MaxZ - MinZ)));

    if (Count == 1u)
    {
        auto& N = OutEntries[EntryIdx];
        N.BoundsCenterAndRadius[0] = Cx;
        N.BoundsCenterAndRadius[1] = Cy;
        N.BoundsCenterAndRadius[2] = Cz;
        N.BoundsCenterAndRadius[3] = Rad;
        N.FluxLeftRightCone[0]     = TotalFlux;
        N.FluxLeftRightCone[1]     = std::bit_cast<float>(0x80000000u | Indices[Start]);
        N.FluxLeftRightCone[2]     = std::bit_cast<float>(0xFFFFFFFFu);
        N.FluxLeftRightCone[3]     = -1.0f;
        return EntryIdx;
    }

    const float    Ex   = MaxX - MinX, Ey = MaxY - MinY, Ez = MaxZ - MinZ;
    const uint32_t Axis = (Ex >= Ey && Ex >= Ez) ? 0u : ((Ey >= Ez) ? 1u : 2u);
    const uint32_t Mid  = Count >> 1u;
    std::nth_element(
        Indices.begin() + Start,
        Indices.begin() + Start + Mid,
        Indices.begin() + Start + Count,
        [&](uint32_t A, uint32_t B) noexcept
        {
            const float Ca = Lums[A].Gpu.CenterAndCategory[Axis];
            const float Cb = Lums[B].Gpu.CenterAndCategory[Axis];
            return (Ca != Cb) ? (Ca < Cb) : (A < B);
        });

    const uint32_t Left  = BuildLightTreeRecursive(Lums, Indices, Start, Mid, OutEntries);
    const uint32_t Right = BuildLightTreeRecursive(Lums, Indices, Start + Mid, Count - Mid, OutEntries);

    auto& N = OutEntries[EntryIdx];
    N.BoundsCenterAndRadius[0] = Cx;
    N.BoundsCenterAndRadius[1] = Cy;
    N.BoundsCenterAndRadius[2] = Cz;
    N.BoundsCenterAndRadius[3] = Rad;
    N.FluxLeftRightCone[0]     = TotalFlux;
    N.FluxLeftRightCone[1]     = std::bit_cast<float>(Left);
    N.FluxLeftRightCone[2]     = std::bit_cast<float>(Right);
    N.FluxLeftRightCone[3]     = -1.0f;
    return EntryIdx;
}

} // namespace

PackedSurfelLuminaires PackUnifiedSurfelLuminaires(const WorldSceneSpecification& Scene)
{
    PackedSurfelLuminaires Out {};
    std::vector<LumRecordInternal> Records {};
    Records.reserve(Scene.AreaLights.size() + Scene.PhotometricRadiators.size() + Scene.PointLights.size() + 16u);

    // 1. Directional Sun (Category 3)
    const float SunLuma = Mathematics::EvaluateRec709Luminance(Scene.Sun.SolarIrradiance.R, Scene.Sun.SolarIrradiance.G, Scene.Sun.SolarIrradiance.B);
    if (SunLuma > 1.0e-4f)
    {
        const auto& D = Scene.Sun.DirectionToSun;
        const float Dl = std::max(1.0e-6f, std::sqrt(D.X * D.X + D.Y * D.Y + D.Z * D.Z));
        LumRecordInternal R {};
        R.Gpu.CenterAndCategory[0] = D.X / Dl;
        R.Gpu.CenterAndCategory[1] = D.Y / Dl;
        R.Gpu.CenterAndCategory[2] = D.Z / Dl;
        R.Gpu.CenterAndCategory[3] = static_cast<float>(kSurfelLumCategorySun);
        R.Gpu.AxisUAndParamU[3]    = std::clamp(Scene.Sun.SunAngularRadiusRadians, 0.00465f, 0.25f);
        R.Gpu.RadianceAndExtra[0]  = Scene.Sun.SolarIrradiance.R;
        R.Gpu.RadianceAndExtra[1]  = Scene.Sun.SolarIrradiance.G;
        R.Gpu.RadianceAndExtra[2]  = Scene.Sun.SolarIrradiance.B;
        R.Gpu.RadianceAndExtra[3]  = 1.0f;
        R.FluxPower   = SunLuma * 25.0f;
        R.BoundRadius = 500.0f;
        R.StableKey   = (1ull << 56u);
        Records.push_back(R);
    }

    // 2. Polygonal Area Quads (Category 0)
    for (uint32_t Qi = 0u; Qi < static_cast<uint32_t>(Scene.AreaLights.size()); ++Qi)
    {
        const auto& Q = Scene.AreaLights[Qi];
        const float Luma = Mathematics::EvaluateRec709Luminance(Q.EmittedRadiance.R, Q.EmittedRadiance.G, Q.EmittedRadiance.B);
        if (Luma <= 1.0e-5f || Q.HalfWidthMeters <= 1.0e-4f || Q.HalfHeightMeters <= 1.0e-4f) continue;

        LumRecordInternal R {};
        R.Gpu.CenterAndCategory[0] = Q.CenterWorld.X;
        R.Gpu.CenterAndCategory[1] = Q.CenterWorld.Y;
        R.Gpu.CenterAndCategory[2] = Q.CenterWorld.Z;
        R.Gpu.CenterAndCategory[3] = static_cast<float>(kSurfelLumCategoryAreaQuad);
        R.Gpu.AxisUAndParamU[0]    = Q.RightTangent.X * Q.HalfWidthMeters;
        R.Gpu.AxisUAndParamU[1]    = Q.RightTangent.Y * Q.HalfWidthMeters;
        R.Gpu.AxisUAndParamU[2]    = Q.RightTangent.Z * Q.HalfWidthMeters;
        R.Gpu.AxisUAndParamU[3]    = Q.HalfWidthMeters;
        R.Gpu.AxisVAndParamV[0]    = Q.UpBitangent.X * Q.HalfHeightMeters;
        R.Gpu.AxisVAndParamV[1]    = Q.UpBitangent.Y * Q.HalfHeightMeters;
        R.Gpu.AxisVAndParamV[2]    = Q.UpBitangent.Z * Q.HalfHeightMeters;
        R.Gpu.AxisVAndParamV[3]    = Q.HalfHeightMeters;
        R.Gpu.RadianceAndExtra[0]  = Q.EmittedRadiance.R;
        R.Gpu.RadianceAndExtra[1]  = Q.EmittedRadiance.G;
        R.Gpu.RadianceAndExtra[2]  = Q.EmittedRadiance.B;
        R.Gpu.RadianceAndExtra[3]  = Q.TwoSidedEmission ? 1.0f : 0.0f;
        R.FluxPower      = Luma * (4.0f * Q.HalfWidthMeters * Q.HalfHeightMeters) * Constants::PiFloat;
        R.BoundRadius    = std::sqrt(Q.HalfWidthMeters * Q.HalfWidthMeters + Q.HalfHeightMeters * Q.HalfHeightMeters);
        R.StableKey      = (2ull << 56u) | static_cast<uint64_t>(Qi);
        R.RigGroupId     = Q.LightRigGroupId;
        R.Mobility       = Q.Mobility;
        R.PodEligible    = false;
        R.StaticEligible = (Q.Mobility == LightMobility::Static) && (Scene.AreaLights.size() > 6u);
        Records.push_back(R);
    }

    // 3. Photometric IES Luminaires (Category 1)
    for (uint32_t Ii = 0u; Ii < static_cast<uint32_t>(Scene.PhotometricRadiators.size()); ++Ii)
    {
        const auto& Ies = Scene.PhotometricRadiators[Ii];
        const float Luma = Mathematics::EvaluateRec709Luminance(Ies.PeakIntensityRgb.R, Ies.PeakIntensityRgb.G, Ies.PeakIntensityRgb.B);
        if (Luma <= 1.0e-5f || Ies.RangeMeters <= 1.0e-3f) continue;

        LumRecordInternal R {};
        R.Gpu.CenterAndCategory[0] = Ies.PositionWorld.X;
        R.Gpu.CenterAndCategory[1] = Ies.PositionWorld.Y;
        R.Gpu.CenterAndCategory[2] = Ies.PositionWorld.Z;
        R.Gpu.CenterAndCategory[3] = static_cast<float>(kSurfelLumCategoryIes);
        R.Gpu.AxisUAndParamU[0]    = Ies.ZeroAzimuthAxis.X;
        R.Gpu.AxisUAndParamU[1]    = Ies.ZeroAzimuthAxis.Y;
        R.Gpu.AxisUAndParamU[2]    = Ies.ZeroAzimuthAxis.Z;
        R.Gpu.AxisUAndParamU[3]    = std::max(0.04f, Ies.RadiusMeters);
        R.Gpu.AxisVAndParamV[0]    = Ies.BeamAxis.X;
        R.Gpu.AxisVAndParamV[1]    = Ies.BeamAxis.Y;
        R.Gpu.AxisVAndParamV[2]    = Ies.BeamAxis.Z;
        R.Gpu.AxisVAndParamV[3]    = Ies.RangeMeters;
        R.Gpu.RadianceAndExtra[0]  = Ies.PeakIntensityRgb.R;
        R.Gpu.RadianceAndExtra[1]  = Ies.PeakIntensityRgb.G;
        R.Gpu.RadianceAndExtra[2]  = Ies.PeakIntensityRgb.B;
        R.Gpu.RadianceAndExtra[3]  = static_cast<float>(Ies.ProfileOrdinal);
        R.FluxPower      = Luma * 2.4f;
        R.BoundRadius    = std::max(0.05f, Ies.RadiusMeters);
        R.StableKey      = (3ull << 56u) | static_cast<uint64_t>(Ii);
        R.RigGroupId     = Ies.LightRigGroupId;
        R.Mobility       = Ies.Mobility;
        R.PodEligible    = true;
        R.StaticEligible = (Ies.Mobility == LightMobility::Static);
        Records.push_back(R);
    }

    // 4. Spherical Point Lights (Category 4)
    for (uint32_t Pi = 0u; Pi < static_cast<uint32_t>(Scene.PointLights.size()); ++Pi)
    {
        const auto& Pt = Scene.PointLights[Pi];
        const float Ir = Pt.Color.R * Pt.Intensity;
        const float Ig = Pt.Color.G * Pt.Intensity;
        const float Ib = Pt.Color.B * Pt.Intensity;
        const float Luma = Mathematics::EvaluateRec709Luminance(Ir, Ig, Ib);
        if (Luma <= 1.0e-5f || Pt.RangeMeters <= 1.0e-3f) continue;

        LumRecordInternal R {};
        R.Gpu.CenterAndCategory[0] = Pt.PositionWorld.X;
        R.Gpu.CenterAndCategory[1] = Pt.PositionWorld.Y;
        R.Gpu.CenterAndCategory[2] = Pt.PositionWorld.Z;
        R.Gpu.CenterAndCategory[3] = static_cast<float>(kSurfelLumCategoryPoint);
        R.Gpu.AxisUAndParamU[3]    = std::max(0.03f, Pt.RadiusMeters);
        R.Gpu.AxisVAndParamV[3]    = Pt.RangeMeters;
        R.Gpu.RadianceAndExtra[0]  = Ir;
        R.Gpu.RadianceAndExtra[1]  = Ig;
        R.Gpu.RadianceAndExtra[2]  = Ib;
        R.Gpu.RadianceAndExtra[3]  = 0.0f;
        R.FluxPower      = Luma * 4.0f * Constants::PiFloat;
        R.BoundRadius    = std::max(0.05f, Pt.RadiusMeters);
        R.StableKey      = (4ull << 56u) | static_cast<uint64_t>(Pi);
        R.RigGroupId     = Pt.LightRigGroupId;
        R.Mobility       = Pt.Mobility;
        R.PodEligible    = true;
        R.StaticEligible = (Pt.Mobility == LightMobility::Static);
        Records.push_back(R);
    }

    // 5. Top-32 High-Flux Emissive Mesh Clusters (per-triangle directional extraction + spatial lamp splitting!)
    //    Directional lenses (e.g., vehicle headlights & taillights, LED strips, monitors) are packed as ONE-SIDED
    //    AreaQuads oriented strictly along their outward surface normal so light NEVER bleeds backwards/upwards
    //    onto vehicle spoilers, trunks, hoods, bumpers, or opposite ends. True 360-deg emissives (e.g., spherical
    //    orbs) remain omnidirectional PointLights.
    const uint32_t MatSlotCount = Scene.MaterialRegister.QuerySlotCount();
    std::vector<Mathematics::LinearRGB> EmissiveMatRad(MatSlotCount);
    std::vector<float>                  EmissiveMatLuma(MatSlotCount, 0.0f);
    bool                                AnyEmissiveMat = false;
    for (uint32_t MIdx = 0u; MIdx < MatSlotCount; ++MIdx)
    {
        const auto& M = Scene.MaterialRegister.InspectAuthoredMaterial(static_cast<uint16_t>(MIdx));
        if (M.PorosityLight.DynamicDisplaySlot != 0u) continue;
        const auto  BlackbodyRad = MaterialSpace::Scattering::EvaluatePlanckianBlackbodyRadiance(M.PorosityLight);
        const float Luma         = Mathematics::EvaluateRec709Luminance(BlackbodyRad.R, BlackbodyRad.G, BlackbodyRad.B);
        if (Luma > 0.15f)
        {
            EmissiveMatRad[MIdx]  = BlackbodyRad;
            EmissiveMatLuma[MIdx] = Luma;
            AnyEmissiveMat        = true;
        }
    }

    struct PreparedAreaQuadPlane
    {
        float Cx = 0.0f, Cy = 0.0f, Cz = 0.0f;
        float Nx = 0.0f, Ny = 0.0f, Nz = 1.0f;
        float Rx = 1.0f, Ry = 0.0f, Rz = 0.0f;
        float Ux = 0.0f, Uy = 1.0f, Uz = 0.0f;
        float HalfWPad = 0.0f;
        float HalfHPad = 0.0f;
    };
    std::vector<PreparedAreaQuadPlane> PreparedAreaPlanes {};
    if (AnyEmissiveMat && !Scene.AreaLights.empty())
    {
        PreparedAreaPlanes.reserve(Scene.AreaLights.size());
        for (const auto& Q : Scene.AreaLights)
        {
            const float QLuma = Mathematics::EvaluateRec709Luminance(Q.EmittedRadiance.R, Q.EmittedRadiance.G, Q.EmittedRadiance.B);
            if (QLuma <= 1.0e-5f || Q.HalfWidthMeters <= 1.0e-4f || Q.HalfHeightMeters <= 1.0e-4f) continue;
            const float Nx = Q.RightTangent.Y * Q.UpBitangent.Z - Q.RightTangent.Z * Q.UpBitangent.Y;
            const float Ny = Q.RightTangent.Z * Q.UpBitangent.X - Q.RightTangent.X * Q.UpBitangent.Z;
            const float Nz = Q.RightTangent.X * Q.UpBitangent.Y - Q.RightTangent.Y * Q.UpBitangent.X;
            const float InvNl = 1.0f / std::max(1.0e-6f, std::sqrt(Nx * Nx + Ny * Ny + Nz * Nz));
            PreparedAreaPlanes.push_back(PreparedAreaQuadPlane {
                Q.CenterWorld.X, Q.CenterWorld.Y, Q.CenterWorld.Z,
                Nx * InvNl, Ny * InvNl, Nz * InvNl,
                Q.RightTangent.X, Q.RightTangent.Y, Q.RightTangent.Z,
                Q.UpBitangent.X, Q.UpBitangent.Y, Q.UpBitangent.Z,
                Q.HalfWidthMeters + 0.12f,
                Q.HalfHeightMeters + 0.12f,
            });
        }
    }

    auto ColocatedWithActiveAreaLight = [&](float Wx, float Wy, float Wz) noexcept -> bool
    {
        for (const PreparedAreaQuadPlane& Plane : PreparedAreaPlanes)
        {
            const float Dx    = Wx - Plane.Cx;
            const float Dy    = Wy - Plane.Cy;
            const float Dz    = Wz - Plane.Cz;
            const float DistN = std::abs(Dx * Plane.Nx + Dy * Plane.Ny + Dz * Plane.Nz);
            if (DistN > 0.28f) continue;

            const float DistU = std::abs(Dx * Plane.Rx + Dy * Plane.Ry + Dz * Plane.Rz);
            const float DistV = std::abs(Dx * Plane.Ux + Dy * Plane.Uy + Dz * Plane.Uz);
            if (DistU <= Plane.HalfWPad && DistV <= Plane.HalfHPad)
            {
                return true;
            }
        }
        return false;
    };

    std::vector<LumRecordInternal> EmissiveCands {};
    if (AnyEmissiveMat)
    {
        struct EmissiveTriSample
        {
            float Lx0, Ly0, Lz0;
            float Lx1, Ly1, Lz1;
            float Lx2, Ly2, Lz2;
            float Cx, Cy, Cz; // Local-space centroid (for pose-invariant Left/Right lamp splitting)
            float Nx, Ny, Nz; // Local-space unit outward normal
            float Area;
        };
        struct LampIsland
        {
            float               SumArea = 0.0f;
            float               Cx = 0.0f, Cy = 0.0f, Cz = 0.0f; // Local-space weighted centroid
            float               Nx = 0.0f, Ny = 0.0f, Nz = 0.0f; // Local-space area-weighted normal sum
            std::vector<size_t> TriIndices {};
        };
        struct EmissiveMatGroup
        {
            uint16_t                       MatSlot = 0u;
            std::vector<EmissiveTriSample> Tris    {};
            std::vector<LampIsland>        Islands {};
        };
        struct PyramidEmissiveLookupKey
        {
            const void* PyramidPtr    = nullptr;
            std::size_t TriCount      = 0u;
            std::size_t PosCount      = 0u;
            uint16_t    InstMatSlot   = 0u;
            uint32_t    ScaleBitsX    = 0u;
            uint32_t    ScaleBitsY    = 0u;
            uint32_t    ScaleBitsZ    = 0u;
            uint64_t    ActiveEmitSig = 0ull;

            bool operator==(const PyramidEmissiveLookupKey& Other) const noexcept
            {
                return PyramidPtr == Other.PyramidPtr &&
                       TriCount == Other.TriCount &&
                       PosCount == Other.PosCount &&
                       InstMatSlot == Other.InstMatSlot &&
                       ScaleBitsX == Other.ScaleBitsX &&
                       ScaleBitsY == Other.ScaleBitsY &&
                       ScaleBitsZ == Other.ScaleBitsZ &&
                       ActiveEmitSig == Other.ActiveEmitSig;
            }
        };
        struct PyramidEmissiveLookupHasher
        {
            std::size_t operator()(const PyramidEmissiveLookupKey& K) const noexcept
            {
                uint64_t H = reinterpret_cast<std::uintptr_t>(K.PyramidPtr) * 11400714819323198485ull;
                H ^= (static_cast<uint64_t>(K.TriCount) << 17u) ^ static_cast<uint64_t>(K.PosCount);
                H ^= (static_cast<uint64_t>(K.InstMatSlot) * 0x9E3779B97F4A7C15ull);
                H ^= (static_cast<uint64_t>(K.ScaleBitsX) << 32u) ^ K.ScaleBitsY;
                H ^= (static_cast<uint64_t>(K.ScaleBitsZ) * 0xBF58476D1CE4E5B9ull) ^ K.ActiveEmitSig;
                return static_cast<std::size_t>(H);
            }
        };

        uint64_t ActiveEmitSig = 14695981039346656037ull;
        for (uint32_t SlotI = 0u; SlotI < MatSlotCount; ++SlotI)
        {
            if (EmissiveMatLuma[SlotI] > 0.15f)
            {
                ActiveEmitSig ^= (static_cast<uint64_t>(SlotI) + 0x9E3779B97F4A7C15ull);
                ActiveEmitSig *= 1099511628211ull;
            }
        }

        static thread_local std::unordered_map<
            PyramidEmissiveLookupKey,
            std::vector<EmissiveMatGroup>,
            PyramidEmissiveLookupHasher> sPyramidEmissiveLookup {};
        if (sPyramidEmissiveLookup.size() > 256u)
        {
            sPyramidEmissiveLookup.clear();
        }

        for (uint32_t InstIdx = 0u; InstIdx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++InstIdx)
        {
            const auto& Inst = Scene.ClusterInstances[InstIdx];
            if (!Inst.VisibilityEnabled || Inst.UniformScale <= 1.0e-4f || Inst.PyramidAsset == nullptr) continue;

            const float Sx   = Inst.UniformScale * Inst.NonUniformScale.X;
            const float Sy   = Inst.UniformScale * Inst.NonUniformScale.Y;
            const float Sz   = Inst.UniformScale * Inst.NonUniformScale.Z;
            const float MaxS = std::max({ std::abs(Sx), std::abs(Sy), std::abs(Sz), 1.0e-4f });
            if (MaxS <= 1.0e-4f) continue;

            // Fast exact analytical sphere / stretched capsule tube path (e.g. Dynamic Emissive Orb or scaled 360-deg LED Tube)
            if (Inst.AnalyticalShapeCode == 2u && Inst.MaterialSlot < MatSlotCount && EmissiveMatLuma[Inst.MaterialSlot] > 0.15f)
            {
                const float Wx = Inst.WorldTranslation.X;
                const float Wy = Inst.WorldTranslation.Y;
                const float Wz = Inst.WorldTranslation.Z;
                if (!ColocatedWithActiveAreaLight(Wx, Wy, Wz))
                {
                    const auto  BlackbodyRad = EmissiveMatRad[Inst.MaterialSlot];
                    const float RadLuma      = EmissiveMatLuma[Inst.MaterialSlot];
                    const float Ex           = std::max(0.02f, std::abs(Inst.LocalHalfExtents.X * Sx));
                    const float Ey           = std::max(0.02f, std::abs(Inst.LocalHalfExtents.Y * Sy));
                    const float Ez           = std::max(0.02f, std::abs(Inst.LocalHalfExtents.Z * Sz));
                    float HExt[3]            = { Ex, Ey, Ez };
                    uint32_t HOrd[3]         = { 0u, 1u, 2u };
                    if (HExt[0] > HExt[1]) { std::swap(HExt[0], HExt[1]); std::swap(HOrd[0], HOrd[1]); }
                    if (HExt[1] > HExt[2]) { std::swap(HExt[1], HExt[2]); std::swap(HOrd[1], HOrd[2]); }
                    if (HExt[0] > HExt[1]) { std::swap(HExt[0], HExt[1]); std::swap(HOrd[0], HOrd[1]); }

                    if (HExt[2] >= 0.15f && HExt[2] >= HExt[1] * 2.8f)
                    {
                        Mathematics::Axis3D Bx {}, By {}, Bz {};
                        Mathematics::EvaluateEulerZyxBasisDegrees(
                            { Inst.RotationXDegrees, Inst.RotationYDegrees, Inst.RotationZDegrees },
                            Bx, By, Bz);
                        const Mathematics::Axis3D MajorAxis = (HOrd[2] == 0u) ? Bx : ((HOrd[2] == 1u) ? By : Bz);
                        const float Ax = MajorAxis.X, Ay = MajorAxis.Y, Az = MajorAxis.Z;

                        const float HalfLen = std::clamp(HExt[2], 0.15f, 8.0f);
                        const float TubeRad = std::clamp(0.5f * (HExt[0] + HExt[1]), 0.015f, 0.60f);
                        const float CylArea = 4.0f * Constants::PiFloat * TubeRad * HalfLen;
                        const float Flux    = RadLuma * CylArea * 0.45f;
                        if (Flux >= 0.04f)
                        {
                            LumRecordInternal R {};
                            R.Gpu.CenterAndCategory[0] = Wx;
                            R.Gpu.CenterAndCategory[1] = Wy;
                            R.Gpu.CenterAndCategory[2] = Wz;
                            R.Gpu.CenterAndCategory[3] = static_cast<float>(kSurfelLumCategoryTube);
                            R.Gpu.AxisUAndParamU[0]    = Ax * HalfLen;
                            R.Gpu.AxisUAndParamU[1]    = Ay * HalfLen;
                            R.Gpu.AxisUAndParamU[2]    = Az * HalfLen;
                            R.Gpu.AxisUAndParamU[3]    = TubeRad;
                            R.Gpu.AxisVAndParamV[0]    = HalfLen;
                            R.Gpu.AxisVAndParamV[3]    = std::clamp(HalfLen * 10.0f + 5.0f, 6.0f, 24.0f);
                            R.Gpu.RadianceAndExtra[0]  = BlackbodyRad.R * TubeRad * HalfLen * 0.65f;
                            R.Gpu.RadianceAndExtra[1]  = BlackbodyRad.G * TubeRad * HalfLen * 0.65f;
                            R.Gpu.RadianceAndExtra[2]  = BlackbodyRad.B * TubeRad * HalfLen * 0.65f;
                            R.Gpu.RadianceAndExtra[3]  = 1.0f;
                            R.FluxPower   = Flux;
                            R.BoundRadius = std::sqrt(HalfLen * HalfLen + TubeRad * TubeRad);
                            R.StableKey   = (2ull << 56u) | (static_cast<uint64_t>(InstIdx) << 24u) | 0xFFFFEu;
                            EmissiveCands.push_back(R);
                        }
                    }
                    else
                    {
                        const float Rad  = std::clamp(std::max(0.04f, Inst.LocalHalfExtents.X * MaxS), 0.04f, 1.2f);
                        const float Flux = RadLuma * (4.0f * Constants::PiFloat * Rad * Rad) * Constants::PiFloat;
                        if (Flux >= 0.04f)
                        {
                            // Exact Lambertian spherical radiator radiant intensity: I = pi * R^2 * L_e
                            const float SphereIntensityScale = Constants::PiFloat * Rad * Rad;
                            LumRecordInternal R {};
                            R.Gpu.CenterAndCategory[0] = Wx;
                            R.Gpu.CenterAndCategory[1] = Wy;
                            R.Gpu.CenterAndCategory[2] = Wz;
                            R.Gpu.CenterAndCategory[3] = static_cast<float>(kSurfelLumCategoryPoint);
                            R.Gpu.AxisUAndParamU[3]    = Rad;
                            R.Gpu.AxisVAndParamV[3]    = std::clamp(Rad * 34.0f + 6.0f, 7.0f, 24.0f);
                            R.Gpu.RadianceAndExtra[0]  = BlackbodyRad.R * SphereIntensityScale;
                            R.Gpu.RadianceAndExtra[1]  = BlackbodyRad.G * SphereIntensityScale;
                            R.Gpu.RadianceAndExtra[2]  = BlackbodyRad.B * SphereIntensityScale;
                            R.Gpu.RadianceAndExtra[3]  = 1.0f;
                            R.FluxPower      = Flux;
                            R.BoundRadius    = Rad;
                            R.StableKey      = (5ull << 56u) | (static_cast<uint64_t>(InstIdx) << 24u) | 0xFFFFFu;
                            R.Mobility       = LightMobility::Dynamic;
                            R.PodEligible    = false;
                            R.StaticEligible = false;
                            EmissiveCands.push_back(R);
                        }
                    }
                }
                continue;
            }

            const auto& Pyr = *Inst.PyramidAsset;
            uint32_t SxBits = 0u, SyBits = 0u, SzBits = 0u;
            std::memcpy(&SxBits, &Sx, sizeof(uint32_t));
            std::memcpy(&SyBits, &Sy, sizeof(uint32_t));
            std::memcpy(&SzBits, &Sz, sizeof(uint32_t));
            const PyramidEmissiveLookupKey LookupKey {
                Inst.PyramidAsset,
                Pyr.Triangles.size(),
                Pyr.Positions.size(),
                Inst.MaterialSlot,
                SxBits,
                SyBits,
                SzBits,
                ActiveEmitSig
            };

            auto LookupIt = sPyramidEmissiveLookup.find(LookupKey);
            if (LookupIt == sPyramidEmissiveLookup.end())
            {
                const uint32_t FinestCount = (Pyr.FinestClusterCount > 0u)
                    ? std::min<uint32_t>(Pyr.FinestClusterCount, static_cast<uint32_t>(Pyr.Clusters.size()))
                    : static_cast<uint32_t>(Pyr.Clusters.size());

                std::vector<EmissiveMatGroup> BuiltGroups {};
                for (uint32_t C = 0u; C < FinestCount; ++C)
                {
                    const auto& Cl = Pyr.Clusters[C];
                    if (Cl.HierarchyLevel != 0u || Cl.TriangleCount == 0u) continue;
                    for (uint32_t K = 0u; K < Cl.TriangleCount; ++K)
                    {
                        const uint32_t TriIdx = Cl.TriangleStartOffset + K;
                        if (TriIdx >= Pyr.Triangles.size()) break;
                        const auto& Tri = Pyr.Triangles[TriIdx];
                        const uint16_t MatSlot = (Tri.MaterialOrdinal != 0u && Tri.MaterialOrdinal < MatSlotCount)
                            ? Tri.MaterialOrdinal
                            : Inst.MaterialSlot;
                        if (MatSlot >= MatSlotCount || EmissiveMatLuma[MatSlot] <= 0.15f) continue;
                        if (Tri.VertexIndex0 >= Pyr.Positions.size() ||
                            Tri.VertexIndex1 >= Pyr.Positions.size() ||
                            Tri.VertexIndex2 >= Pyr.Positions.size()) continue;

                        const auto& P0 = Pyr.Positions[Tri.VertexIndex0];
                        const auto& P1 = Pyr.Positions[Tri.VertexIndex1];
                        const auto& P2 = Pyr.Positions[Tri.VertexIndex2];
                        const float V0x = P0.X * Sx, V0y = P0.Y * Sy, V0z = P0.Z * Sz;
                        const float V1x = P1.X * Sx, V1y = P1.Y * Sy, V1z = P1.Z * Sz;
                        const float V2x = P2.X * Sx, V2y = P2.Y * Sy, V2z = P2.Z * Sz;

                        const float E1x = V1x - V0x, E1y = V1y - V0y, E1z = V1z - V0z;
                        const float E2x = V2x - V0x, E2y = V2y - V0y, E2z = V2z - V0z;
                        const float Crx = E1y * E2z - E1z * E2y;
                        const float Cry = E1z * E2x - E1x * E2z;
                        const float Crz = E1x * E2y - E1y * E2x;
                        const float CrL = std::sqrt(Crx * Crx + Cry * Cry + Crz * Crz);
                        const float Area = 0.5f * CrL;
                        if (Area <= 1.0e-6f) continue;

                        EmissiveMatGroup* Grp = nullptr;
                        for (auto& G : BuiltGroups)
                        {
                            if (G.MatSlot == MatSlot) { Grp = &G; break; }
                        }
                        if (Grp == nullptr)
                        {
                            if (BuiltGroups.size() >= 8u) continue;
                            BuiltGroups.push_back(EmissiveMatGroup { MatSlot, {}, {} });
                            Grp = &BuiltGroups.back();
                        }

                        Grp->Tris.push_back(EmissiveTriSample {
                            V0x, V0y, V0z,
                            V1x, V1y, V1z,
                            V2x, V2y, V2z,
                            (V0x + V1x + V2x) * (1.0f / 3.0f),
                            (V0y + V1y + V2y) * (1.0f / 3.0f),
                            (V0z + V1z + V2z) * (1.0f / 3.0f),
                            Crx / CrL, Cry / CrL, Crz / CrL,
                            Area
                        });
                    }
                }

                constexpr float kLampSplitRadiusSq = 0.55f * 0.55f;
                for (auto& Grp : BuiltGroups)
                {
                    auto& Islands = Grp.Islands;
                    for (size_t Ti = 0u; Ti < Grp.Tris.size(); ++Ti)
                    {
                        const auto& T = Grp.Tris[Ti];
                        int32_t BestIdx = -1;
                        float   BestD2  = kLampSplitRadiusSq;
                        for (size_t Ii = 0u; Ii < Islands.size(); ++Ii)
                        {
                            const auto& Isl = Islands[Ii];
                            const float InvA = 1.0f / std::max(1.0e-7f, Isl.SumArea);
                            const float Dx = T.Cx - Isl.Cx * InvA;
                            const float Dy = T.Cy - Isl.Cy * InvA;
                            const float Dz = T.Cz - Isl.Cz * InvA;
                            const float D2 = Dx * Dx + Dy * Dy + Dz * Dz;
                            if (D2 < BestD2)
                            {
                                BestD2  = D2;
                                BestIdx = static_cast<int32_t>(Ii);
                            }
                        }
                        if (BestIdx < 0 && Islands.size() < 8u)
                        {
                            BestIdx = static_cast<int32_t>(Islands.size());
                            Islands.emplace_back();
                        }
                        else if (BestIdx < 0)
                        {
                            BestIdx = 0;
                        }
                        auto& Isl = Islands[static_cast<size_t>(BestIdx)];
                        Isl.SumArea += T.Area;
                        Isl.Cx += T.Cx * T.Area;
                        Isl.Cy += T.Cy * T.Area;
                        Isl.Cz += T.Cz * T.Area;
                        Isl.Nx += T.Nx * T.Area;
                        Isl.Ny += T.Ny * T.Area;
                        Isl.Nz += T.Nz * T.Area;
                        Isl.TriIndices.push_back(Ti);
                    }

                    std::sort(Islands.begin(), Islands.end(), [](const LampIsland& A, const LampIsland& B)
                    {
                        const float InvA = 1.0f / std::max(1.0e-7f, A.SumArea);
                        const float InvB = 1.0f / std::max(1.0e-7f, B.SumArea);
                        const float Ax = A.Cx * InvA, Bx = B.Cx * InvB;
                        if (std::abs(Ax - Bx) > 0.05f) return Ax < Bx;
                        const float Ay = A.Cy * InvA, By = B.Cy * InvB;
                        if (std::abs(Ay - By) > 0.05f) return Ay < By;
                        return (A.Cz * InvA) < (B.Cz * InvB);
                    });
                }

                LookupIt = sPyramidEmissiveLookup.emplace(LookupKey, std::move(BuiltGroups)).first;
            }

            const auto& Groups = LookupIt->second;
            if (Groups.empty()) continue;

            Mathematics::Axis3D InstBx {}, InstBy {}, InstBz {};
            Mathematics::EvaluateEulerZyxBasisDegrees(
                { Inst.RotationXDegrees, Inst.RotationYDegrees, Inst.RotationZDegrees },
                InstBx, InstBy, InstBz);
            auto LocalToWorldPos = [&](float Lx, float Ly, float Lz, float& Wx, float& Wy, float& Wz) noexcept
            {
                Wx = Inst.WorldTranslation.X + InstBx.X * Lx + InstBy.X * Ly + InstBz.X * Lz;
                Wy = Inst.WorldTranslation.Y + InstBx.Y * Lx + InstBy.Y * Ly + InstBz.Y * Lz;
                Wz = Inst.WorldTranslation.Z + InstBx.Z * Lx + InstBy.Z * Ly + InstBz.Z * Lz;
            };
            auto LocalToWorldDir = [&](float Lx, float Ly, float Lz, float& Wx, float& Wy, float& Wz) noexcept
            {
                Wx = InstBx.X * Lx + InstBy.X * Ly + InstBz.X * Lz;
                Wy = InstBx.Y * Lx + InstBy.Y * Ly + InstBz.Y * Lz;
                Wz = InstBx.Z * Lx + InstBy.Z * Ly + InstBz.Z * Lz;
            };

            for (const auto& Grp : Groups)
            {
                const auto& Islands      = Grp.Islands;
                const auto  BlackbodyRad = EmissiveMatRad[Grp.MatSlot];
                const float RadLuma      = EmissiveMatLuma[Grp.MatSlot];

                for (uint32_t IslIdx = 0u; IslIdx < static_cast<uint32_t>(Islands.size()); ++IslIdx)
                {
                    const auto& Isl = Islands[IslIdx];
                    if (Isl.SumArea <= 1.0e-5f || Isl.TriIndices.empty()) continue;

                    const float InvA = 1.0f / Isl.SumArea;
                    const float LCx = Isl.Cx * InvA, LCy = Isl.Cy * InvA, LCz = Isl.Cz * InvA;
                    float WCx = 0.0f, WCy = 0.0f, WCz = 0.0f;
                    LocalToWorldPos(LCx, LCy, LCz, WCx, WCy, WCz);

                    if (ColocatedWithActiveAreaLight(WCx, WCy, WCz)) continue;

                    const float NLen      = std::sqrt(Isl.Nx * Isl.Nx + Isl.Ny * Isl.Ny + Isl.Nz * Isl.Nz);
                    const float Coherence = NLen * InvA; // ~1.0 for planar/directional lens, ~0.0 for 360-deg sphere

                    const uint64_t Key =
                        (5ull << 56u) |
                        (static_cast<uint64_t>(InstIdx & 0xFFFFu) << 28u) |
                        (static_cast<uint64_t>(Grp.MatSlot & 0xFFFFu) << 8u) |
                        static_cast<uint64_t>(IslIdx & 0xFFu);

                    if (Coherence >= 0.35f && NLen > 1.0e-6f)
                    {
                        // Directional surface emitter (vehicle taillight/headlight lens, LED strip, monitor):
                        // Pack as a strict ONE-SIDED AreaQuad facing outward along +EmitN!
                        const float LNx = Isl.Nx / NLen, LNy = Isl.Ny / NLen, LNz = Isl.Nz / NLen;
                        float ENx = 0.0f, ENy = 0.0f, ENz = 0.0f;
                        LocalToWorldDir(LNx, LNy, LNz, ENx, ENy, ENz);
                        const float ENl = std::max(1.0e-6f, std::sqrt(ENx * ENx + ENy * ENy + ENz * ENz));
                        ENx /= ENl; ENy /= ENl; ENz /= ENl;

                        // Build right-handed orthonormal (U, V) so cross(U, V) == +EmitN
                        const float RefX = (std::abs(ENz) < 0.9f) ? 0.0f : 1.0f;
                        const float RefY = 0.0f;
                        const float RefZ = (std::abs(ENz) < 0.9f) ? 1.0f : 0.0f;
                        float Ux = RefY * ENz - RefZ * ENy;
                        float Uy = RefZ * ENx - RefX * ENz;
                        float Uz = RefX * ENy - RefY * ENx;
                        const float Ul = std::max(1.0e-6f, std::sqrt(Ux * Ux + Uy * Uy + Uz * Uz));
                        Ux /= Ul; Uy /= Ul; Uz /= Ul;
                        const float Vx = ENy * Uz - ENz * Uy;
                        const float Vy = ENz * Ux - ENx * Uz;
                        const float Vz = ENx * Uy - ENy * Ux;

                        // Project all island vertices onto (U, V, EmitN) to fit a tight lens rectangle
                        float MinU =  1.0e30f, MaxU = -1.0e30f;
                        float MinV =  1.0e30f, MaxV = -1.0e30f;
                        for (size_t Ti : Isl.TriIndices)
                        {
                            const auto& T = Grp.Tris[Ti];
                            const float Lv[3][3] = {
                                { T.Lx0, T.Ly0, T.Lz0 },
                                { T.Lx1, T.Ly1, T.Lz1 },
                                { T.Lx2, T.Ly2, T.Lz2 },
                            };
                            for (int C = 0; C < 3; ++C)
                            {
                                float Pwx = 0.0f, Pwy = 0.0f, Pwz = 0.0f;
                                LocalToWorldPos(Lv[C][0], Lv[C][1], Lv[C][2], Pwx, Pwy, Pwz);
                                const float Dx = Pwx - WCx, Dy = Pwy - WCy, Dz = Pwz - WCz;
                                const float Pu = Dx * Ux + Dy * Uy + Dz * Uz;
                                const float Pv = Dx * Vx + Dy * Vy + Dz * Vz;
                                MinU = std::min(MinU, Pu); MaxU = std::max(MaxU, Pu);
                                MinV = std::min(MinV, Pv); MaxV = std::max(MaxV, Pv);
                            }
                        }

                        const float MidU = 0.5f * (MinU + MaxU);
                        const float MidV = 0.5f * (MinV + MaxV);
                        float HalfW = std::clamp(0.5f * (MaxU - MinU), 0.025f, 2.5f);
                        float HalfH = std::clamp(0.5f * (MaxV - MinV), 0.025f, 2.5f);

                        // Conserve physical emissive area (don't inflate curved/thin optical strips past true triangle area)
                        const float QuadArea = 4.0f * HalfW * HalfH;
                        if (QuadArea > Isl.SumArea * 1.15f)
                        {
                            const float ScaleA = std::sqrt((Isl.SumArea * 1.15f) / QuadArea);
                            HalfW = std::max(0.02f, HalfW * ScaleA);
                            HalfH = std::max(0.02f, HalfH * ScaleA);
                        }

                        // Nudge strictly outward along +EmitN so recessed lenses never sit behind solid car body metal
                        const float OutOffset = 0.012f;
                        const float FinalCx = WCx + Ux * MidU + Vx * MidV + ENx * OutOffset;
                        const float FinalCy = WCy + Uy * MidU + Vy * MidV + ENy * OutOffset;
                        const float FinalCz = WCz + Uz * MidU + Vz * MidV + ENz * OutOffset;

                        const float RadGain = 0.55f;
                        const float Flux = RadLuma * RadGain * (4.0f * HalfW * HalfH) * Constants::PiFloat;
                        if (Flux < 0.04f) continue;

                        LumRecordInternal R {};
                        R.Gpu.CenterAndCategory[0] = FinalCx;
                        R.Gpu.CenterAndCategory[1] = FinalCy;
                        R.Gpu.CenterAndCategory[2] = FinalCz;
                        R.Gpu.CenterAndCategory[3] = static_cast<float>(kSurfelLumCategoryAreaQuad);
                        R.Gpu.AxisUAndParamU[0]    = Ux * HalfW;
                        R.Gpu.AxisUAndParamU[1]    = Uy * HalfW;
                        R.Gpu.AxisUAndParamU[2]    = Uz * HalfW;
                        R.Gpu.AxisUAndParamU[3]    = HalfW;
                        R.Gpu.AxisVAndParamV[0]    = Vx * HalfH;
                        R.Gpu.AxisVAndParamV[1]    = Vy * HalfH;
                        R.Gpu.AxisVAndParamV[2]    = Vz * HalfH;
                        R.Gpu.AxisVAndParamV[3]    = HalfH;
                        R.Gpu.RadianceAndExtra[0]  = BlackbodyRad.R * RadGain;
                        R.Gpu.RadianceAndExtra[1]  = BlackbodyRad.G * RadGain;
                        R.Gpu.RadianceAndExtra[2]  = BlackbodyRad.B * RadGain;
                        R.Gpu.RadianceAndExtra[3]  = 0.0f; // STRICT ONE-SIDED: zero back-hemisphere bleed!
                        R.FluxPower   = Flux;
                        R.BoundRadius = std::max(0.05f, std::sqrt(HalfW * HalfW + HalfH * HalfH));
                        R.StableKey   = Key;
                        EmissiveCands.push_back(R);
                    }
                    else
                    {
                        // Omnidirectional 360-deg emissive mesh: classify elongated cylindrical tubes (Category 2) vs spherical orbs (Category 4)
                        float MaxR2    = 0.0f;
                        float WMinX    =  1.0e30f, WMaxX = -1.0e30f;
                        float WMinY    =  1.0e30f, WMaxY = -1.0e30f;
                        float WMinZ    =  1.0e30f, WMaxZ = -1.0e30f;
                        for (size_t Ti : Isl.TriIndices)
                        {
                            const auto& T = Grp.Tris[Ti];
                            const float Dx = T.Cx - LCx, Dy = T.Cy - LCy, Dz = T.Cz - LCz;
                            MaxR2 = std::max(MaxR2, Dx * Dx + Dy * Dy + Dz * Dz);

                            float Twx = 0.0f, Twy = 0.0f, Twz = 0.0f;
                            LocalToWorldPos(T.Cx, T.Cy, T.Cz, Twx, Twy, Twz);
                            WMinX = std::min(WMinX, Twx); WMaxX = std::max(WMaxX, Twx);
                            WMinY = std::min(WMinY, Twy); WMaxY = std::max(WMaxY, Twy);
                            WMinZ = std::min(WMinZ, Twz); WMaxZ = std::max(WMaxZ, Twz);
                        }

                        const float SpanX = std::max(0.01f, WMaxX - WMinX);
                        const float SpanY = std::max(0.01f, WMaxY - WMinY);
                        const float SpanZ = std::max(0.01f, WMaxZ - WMinZ);
                        float Spans[3] = { SpanX, SpanY, SpanZ };
                        if (Spans[0] > Spans[1]) std::swap(Spans[0], Spans[1]);
                        if (Spans[1] > Spans[2]) std::swap(Spans[1], Spans[2]);
                        if (Spans[0] > Spans[1]) std::swap(Spans[0], Spans[1]);

                        if (Spans[2] >= 0.30f && Spans[2] >= Spans[1] * 2.8f)
                        {
                            const float HalfLen = std::clamp(0.5f * Spans[2], 0.15f, 3.5f);
                            const float TubeRad = std::clamp(0.5f * Spans[1], 0.02f, 0.35f);
                            const float Flux    = RadLuma * (2.0f * Constants::PiFloat * TubeRad * (2.0f * HalfLen)) * 0.45f;
                            if (Flux < 0.05f) continue;

                            const bool MajorX = (SpanX >= SpanY && SpanX >= SpanZ);
                            const bool MajorY = (!MajorX && SpanY >= SpanZ);
                            LumRecordInternal R {};
                            R.Gpu.CenterAndCategory[0] = WCx;
                            R.Gpu.CenterAndCategory[1] = WCy;
                            R.Gpu.CenterAndCategory[2] = WCz;
                            R.Gpu.CenterAndCategory[3] = static_cast<float>(kSurfelLumCategoryTube);
                            R.Gpu.AxisUAndParamU[0]    = MajorX ? HalfLen : 0.0f;
                            R.Gpu.AxisUAndParamU[1]    = MajorY ? HalfLen : 0.0f;
                            R.Gpu.AxisUAndParamU[2]    = (!MajorX && !MajorY) ? HalfLen : 0.0f;
                            R.Gpu.AxisUAndParamU[3]    = TubeRad;
                            R.Gpu.AxisVAndParamV[3]    = std::clamp(HalfLen * 10.0f + 5.0f, 6.0f, 22.0f);
                            R.Gpu.RadianceAndExtra[0]  = BlackbodyRad.R * TubeRad * HalfLen * 0.65f;
                            R.Gpu.RadianceAndExtra[1]  = BlackbodyRad.G * TubeRad * HalfLen * 0.65f;
                            R.Gpu.RadianceAndExtra[2]  = BlackbodyRad.B * TubeRad * HalfLen * 0.65f;
                            R.Gpu.RadianceAndExtra[3]  = 1.0f;
                            R.FluxPower   = Flux;
                            R.BoundRadius = std::sqrt(HalfLen * HalfLen + TubeRad * TubeRad);
                            R.StableKey   = Key;
                            EmissiveCands.push_back(R);
                        }
                        else
                        {
                            const float Rad  = std::clamp(std::sqrt(MaxR2) * 0.85f, 0.04f, 1.2f);
                            const float Flux = RadLuma * (4.0f * Constants::PiFloat * Rad * Rad) * Constants::PiFloat;
                            if (Flux < 0.05f) continue;

                            const float SphereIntensityScale = Constants::PiFloat * Rad * Rad;
                            LumRecordInternal R {};
                            R.Gpu.CenterAndCategory[0] = WCx;
                            R.Gpu.CenterAndCategory[1] = WCy;
                            R.Gpu.CenterAndCategory[2] = WCz;
                            R.Gpu.CenterAndCategory[3] = static_cast<float>(kSurfelLumCategoryPoint);
                            R.Gpu.AxisUAndParamU[3]    = Rad;
                            R.Gpu.AxisVAndParamV[3]    = std::clamp(Rad * 34.0f + 6.0f, 7.0f, 24.0f);
                            R.Gpu.RadianceAndExtra[0]  = BlackbodyRad.R * SphereIntensityScale;
                            R.Gpu.RadianceAndExtra[1]  = BlackbodyRad.G * SphereIntensityScale;
                            R.Gpu.RadianceAndExtra[2]  = BlackbodyRad.B * SphereIntensityScale;
                            R.Gpu.RadianceAndExtra[3]  = 1.0f;
                            R.FluxPower      = Flux;
                            R.BoundRadius    = Rad;
                            R.StableKey      = Key;
                            R.Mobility       = LightMobility::Dynamic;
                            R.PodEligible    = false;
                            R.StaticEligible = false;
                            EmissiveCands.push_back(R);
                        }
                    }
                }
            }
        }
    }

    if (EmissiveCands.size() > 64u)
    {
        std::partial_sort(
            EmissiveCands.begin(), EmissiveCands.begin() + 64u, EmissiveCands.end(),
            [](const LumRecordInternal& A, const LumRecordInternal& B)
            {
                if (A.FluxPower != B.FluxPower) return A.FluxPower > B.FluxPower;
                return A.StableKey < B.StableKey;
            });
        EmissiveCands.resize(64u);
    }
    std::sort(
        EmissiveCands.begin(), EmissiveCands.end(),
        [](const LumRecordInternal& A, const LumRecordInternal& B) { return A.StableKey < B.StableKey; });
    Out.EmissiveAdded = static_cast<uint32_t>(EmissiveCands.size());
    for (const auto& E : EmissiveCands) Records.push_back(E);

    uint64_t TopoHash = 14695981039346656037ull;
    auto MixTopo = [&](uint64_t V) noexcept
    {
        TopoHash ^= V;
        TopoHash *= 1099511628211ull;
    };
    MixTopo(static_cast<uint64_t>(Records.size()));
    Out.Luminaires.reserve(std::max<std::size_t>(1u, Records.size()));
    float SumFlux = 0.0f;
    for (const auto& R : Records)
    {
        Out.Luminaires.push_back(R.Gpu);
        SumFlux += R.FluxPower;
        MixTopo(R.StableKey);
        MixTopo(static_cast<uint64_t>(static_cast<uint32_t>(R.Gpu.CenterAndCategory[3] + 0.5f)));
    }
    Out.TopologyHash   = TopoHash;
    Out.TotalFluxPower = SumFlux;

    if (!Records.empty())
    {
        std::vector<uint32_t> Indices(Records.size());
        for (uint32_t I = 0u; I < static_cast<uint32_t>(Records.size()); ++I) Indices[I] = I;
        BuildLightTreeRecursive(Records, Indices, 0u, static_cast<uint32_t>(Records.size()), Out.TreeNodes);
    }
    else
    {
        GpuSurfelLightTreeNode32 Empty {};
        Empty.FluxLeftRightCone[1] = std::bit_cast<float>(0xFFFFFFFFu);
        Empty.FluxLeftRightCone[2] = std::bit_cast<float>(0xFFFFFFFFu);
        Out.TreeNodes.push_back(Empty);
    }

    // 6. Pack Photometric IES LUTs (each 4096 floats = 32 phi x 128 theta, [Phi * 128 + Theta])
    Out.IesCount = static_cast<uint32_t>(Scene.PhotometricProfiles.size());
    const uint32_t AllocProfiles = std::max<uint32_t>(1u, Out.IesCount);
    Out.IesProfiles.assign(static_cast<std::size_t>(AllocProfiles) * Codecs::PhotometricGridStride, 1.0f);
    for (uint32_t P = 0u; P < Out.IesCount; ++P)
    {
        const auto& Src = Scene.PhotometricProfiles[P].NormalizedCandela;
        std::copy(Src.begin(), Src.end(), Out.IesProfiles.begin() + static_cast<std::size_t>(P) * Codecs::PhotometricGridStride);
    }

    // 7. Tier 2 (CubeGridPodAtlas Baked Octahedral Pods) & Tier 3 (StaticToroidalLightClipmap) Energy-Conserving Ownership
    //    Default metadata: PodIdx = 0xFF (standalone Tier 1), BakedStatic = 0, NearPromoteCm = 600 (6.0 m)
    Out.LuminaireTierMeta.assign(std::max<std::size_t>(1u, Records.size()), 0x000000FFu | (600u << 16u));

    // Group Pod-eligible IES & Point lights by explicit RigGroupId (or 4.0m spatial cell when RigGroupId == 0)
    struct PodBucket
    {
        uint32_t                              RigId = 0u;
        std::vector<uint32_t>                 RecordIndices {};
        std::vector<UnifiedLightSource>       UnifiedSources {};
        std::vector<const LumRecordInternal*> RecordPtrs {};
    };
    std::unordered_map<uint64_t, PodBucket> PodBuckets {};
    PodBuckets.reserve(Records.size());
    for (uint32_t Li = 0u; Li < static_cast<uint32_t>(Records.size()); ++Li)
    {
        const auto& R = Records[Li];
        if (!R.PodEligible) continue;

        uint64_t BucketKey = 0ull;
        uint32_t EffectiveRigId = R.RigGroupId;
        if (EffectiveRigId != 0u)
        {
            BucketKey = (1ull << 62u) | static_cast<uint64_t>(EffectiveRigId);
        }
        else
        {
            const int32_t Cx = static_cast<int32_t>(std::floor(R.Gpu.CenterAndCategory[0] * 0.25f));
            const int32_t Cy = static_cast<int32_t>(std::floor(R.Gpu.CenterAndCategory[1] * 0.25f));
            const int32_t Cz = static_cast<int32_t>(std::floor(R.Gpu.CenterAndCategory[2] * 0.25f));
            const uint64_t Ux = static_cast<uint64_t>(static_cast<uint32_t>(Cx + 32768)) & 0xFFFFFull;
            const uint64_t Uy = static_cast<uint64_t>(static_cast<uint32_t>(Cy + 32768)) & 0xFFFFFull;
            const uint64_t Uz = static_cast<uint64_t>(static_cast<uint32_t>(Cz + 32768)) & 0xFFFFFull;
            BucketKey = (Ux << 40u) | (Uy << 20u) | Uz;
            EffectiveRigId = static_cast<uint32_t>((Ux * 73856093ull ^ Uy * 19349663ull ^ Uz * 83492791ull) & 0x7FFFFFFFu) | 1u;
        }

        auto& B = PodBuckets[BucketKey];
        B.RigId = EffectiveRigId;
        B.RecordIndices.push_back(Li);
        B.RecordPtrs.push_back(&R);

        UnifiedLightSource U {};
        U.SourceId         = Li;
        U.RigGroupId       = EffectiveRigId;
        U.SubFixtureId     = Li;
        U.Mobility         = R.Mobility;
        U.PositionWorld    = { R.Gpu.CenterAndCategory[0], R.Gpu.CenterAndCategory[1], R.Gpu.CenterAndCategory[2] };
        const uint32_t Cat = static_cast<uint32_t>(R.Gpu.CenterAndCategory[3] + 0.5f);
        U.DirectionWorld   = (Cat == kSurfelLumCategoryIes)
            ? std::array<float, 3>{ R.Gpu.AxisVAndParamV[0], R.Gpu.AxisVAndParamV[1], R.Gpu.AxisVAndParamV[2] }
            : std::array<float, 3>{ 0.0f, 0.0f, -1.0f };
        U.ColorLinear      = { R.Gpu.RadianceAndExtra[0], R.Gpu.RadianceAndExtra[1], R.Gpu.RadianceAndExtra[2] };
        U.LuminousFlux     = std::max(0.01f, R.FluxPower);
        U.CosOuterCone     = (Cat == kSurfelLumCategoryIes) ? 0.0f : -1.0f;
        U.ApertureRadiusM  = std::max(0.04f, R.Gpu.AxisUAndParamU[3]);
        U.InfluenceRadiusM = std::max(2.0f, R.Gpu.AxisVAndParamV[3]);
        B.UnifiedSources.push_back(U);
    }

    std::vector<std::pair<uint64_t, PodBucket*>> OrderedPodEntries {};
    OrderedPodEntries.reserve(PodBuckets.size());
    for (auto& [BucketKey, Bucket] : PodBuckets)
    {
        OrderedPodEntries.emplace_back(BucketKey, &Bucket);
    }
    std::sort(
        OrderedPodEntries.begin(),
        OrderedPodEntries.end(),
        [](const auto& A, const auto& B) noexcept { return A.first < B.first; });

    std::vector<CompiledCubeGridPod>   CompiledPods {};
    std::vector<std::vector<uint32_t>> PodSourceIndices {};
    CompiledPods.reserve(OrderedPodEntries.size());
    PodSourceIndices.reserve(OrderedPodEntries.size());

    for (auto& [BucketKey, BucketPtr] : OrderedPodEntries)
    {
        (void)BucketKey;
        PodBucket& Bucket = *BucketPtr;
        if (CompiledPods.size() >= 64u) break; // Up to 64 compiled octahedral pods (>100+ individual lights!)
        CompiledCubeGridPod Pod = CompileCubeGridPod(Bucket.RigId, Bucket.UnifiedSources);

        // Refine Pod octahedral directional tiles with exact 128x32 IES LUT candela so Tier 2 matches Tier 1 1:1!
        BakeExactPhotometricOctahedralTile(Pod.UnifiedTileLod2, Bucket.RecordPtrs, Out.IesProfiles, Out.IesCount);
        BakeExactPhotometricOctahedralTile(Pod.CoarseTileLod3,  Bucket.RecordPtrs, Out.IesProfiles, Out.IesCount);
        if (Pod.BimodalPolesLod1.size() >= 2u && Bucket.RecordPtrs.size() >= 2u)
        {
            const auto& P0 = Pod.BimodalPolesLod1[0].AnchorWorld;
            const auto& P1 = Pod.BimodalPolesLod1[1].AnchorWorld;
            std::vector<const LumRecordInternal*> Half0 {}, Half1 {};
            for (const LumRecordInternal* M : Bucket.RecordPtrs)
            {
                const float Dx0 = M->Gpu.CenterAndCategory[0] - P0[0];
                const float Dy0 = M->Gpu.CenterAndCategory[1] - P0[1];
                const float Dz0 = M->Gpu.CenterAndCategory[2] - P0[2];
                const float Dx1 = M->Gpu.CenterAndCategory[0] - P1[0];
                const float Dy1 = M->Gpu.CenterAndCategory[1] - P1[1];
                const float Dz1 = M->Gpu.CenterAndCategory[2] - P1[2];
                if (Dx0 * Dx0 + Dy0 * Dy0 + Dz0 * Dz0 <= Dx1 * Dx1 + Dy1 * Dy1 + Dz1 * Dz1)
                {
                    Half0.push_back(M);
                }
                else
                {
                    Half1.push_back(M);
                }
            }
            if (!Half0.empty() && !Half1.empty())
            {
                BakeExactPhotometricOctahedralTile(Pod.BimodalPolesLod1[0].TileLod1, Half0, Out.IesProfiles, Out.IesCount);
                BakeExactPhotometricOctahedralTile(Pod.BimodalPolesLod1[1].TileLod1, Half1, Out.IesProfiles, Out.IesCount);
            }
            else
            {
                Pod.BimodalPolesLod1.clear();
            }
        }

        CompiledPods.push_back(std::move(Pod));
        PodSourceIndices.push_back(std::move(Bucket.RecordIndices));
    }

    if (!CompiledPods.empty())
    {
        const uint32_t SheetRes = (CompiledPods.size() > 16u) ? 512u : 256u;
        Out.PodAtlasSheet = PackPodAtlasSheetRgba32F(CompiledPods, SheetRes);
        Out.LightPods.reserve(CompiledPods.size());

        for (uint32_t Pi = 0u; Pi < static_cast<uint32_t>(CompiledPods.size()); ++Pi)
        {
            const auto& Pod = CompiledPods[Pi];
            // Keep studio hero IES/Point rigs (~4-7m from subject) in exact shadowed Tier 1 across the full stage;
            // distant architectural pods (> 8.5m) smoothly transition into Tier 2 baked octahedral pods.
            const float NearPromoteM = std::clamp(std::max(8.5f, 2.4f * Pod.BoundingDiameterM), 8.5f, 18.0f);
            float TotalFlux = 0.0f;
            float MaxAperture = 0.06f;
            for (uint32_t RecIdx : PodSourceIndices[Pi])
            {
                TotalFlux += Records[RecIdx].FluxPower;
                MaxAperture = std::max(MaxAperture, Records[RecIdx].Gpu.AxisUAndParamU[3]);
                const uint32_t PromCm = static_cast<uint32_t>(std::clamp(NearPromoteM * 100.0f, 100.0f, 65000.0f));
                Out.LuminaireTierMeta[RecIdx] = (Pi & 0xFFu) | (PromCm << 16u);
                ++Out.Tier2PodLightCount;
            }

            GpuSurfelLightPod96 G {};
            G.CenterAndDiameter[0] = Pod.FluxCentroidWorld[0];
            G.CenterAndDiameter[1] = Pod.FluxCentroidWorld[1];
            G.CenterAndDiameter[2] = Pod.FluxCentroidWorld[2];
            G.CenterAndDiameter[3] = Pod.BoundingDiameterM;
            G.RadiusAndPromote[0]  = Pod.InfluenceRadiusM;
            G.RadiusAndPromote[1]  = NearPromoteM;
            G.RadiusAndPromote[2]  = MaxAperture;
            G.RadiusAndPromote[3]  = TotalFlux;
            G.TilePack0[0] = (Pod.UnifiedTileLod2.AtlasOriginX & 0xFFFFu) | ((Pod.UnifiedTileLod2.AtlasOriginY & 0xFFFFu) << 16u);
            G.TilePack0[1] = (Pod.UnifiedTileLod2.Resolution & 0xFFFFu)   | ((Pod.CoarseTileLod3.Resolution & 0xFFFFu) << 16u);
            G.TilePack0[2] = (Pod.CoarseTileLod3.AtlasOriginX & 0xFFFFu)  | ((Pod.CoarseTileLod3.AtlasOriginY & 0xFFFFu) << 16u);
            G.TilePack0[3] = 0u;
            if (Pod.BimodalPolesLod1.size() >= 2u)
            {
                const auto& B0 = Pod.BimodalPolesLod1[0];
                const auto& B1 = Pod.BimodalPolesLod1[1];
                G.Pole0AnchorAndRad[0] = B0.AnchorWorld[0];
                G.Pole0AnchorAndRad[1] = B0.AnchorWorld[1];
                G.Pole0AnchorAndRad[2] = B0.AnchorWorld[2];
                G.Pole0AnchorAndRad[3] = B0.ApertureRadiusM;
                G.Pole1AnchorAndRad[0] = B1.AnchorWorld[0];
                G.Pole1AnchorAndRad[1] = B1.AnchorWorld[1];
                G.Pole1AnchorAndRad[2] = B1.AnchorWorld[2];
                G.Pole1AnchorAndRad[3] = B1.ApertureRadiusM;
                G.TilePack0[3] = 1u; // HasBimodal
                G.TilePack1[0] = (B0.TileLod1.AtlasOriginX & 0xFFFFu) | ((B0.TileLod1.AtlasOriginY & 0xFFFFu) << 16u);
                G.TilePack1[1] = B0.TileLod1.Resolution;
                G.TilePack1[2] = (B1.TileLod1.AtlasOriginX & 0xFFFFu) | ((B1.TileLod1.AtlasOriginY & 0xFFFFu) << 16u);
                G.TilePack1[3] = B1.TileLod1.Resolution;
            }
            Out.LightPods.push_back(G);
        }
    }
    else
    {
        Out.PodAtlasSheet.WidthPx  = 4u;
        Out.PodAtlasSheet.HeightPx = 4u;
        Out.PodAtlasSheet.Rgba32F.assign(4u * 4u * 4u, 0.0f);
    }

    // Tier 3 Static Toroidal Light Clipmap: collects Static local architectural lights NOT owned by a Tier 2 Pod
    for (uint32_t Li = 0u; Li < static_cast<uint32_t>(Records.size()); ++Li)
    {
        const auto& R = Records[Li];
        const uint32_t PodIdx = Out.LuminaireTierMeta[Li] & 0xFFu;
        if (!R.StaticEligible || PodIdx != 0xFFu) continue;

        UnifiedLightSource SYUp {};
        SYUp.SourceId   = Li;
        SYUp.RigGroupId = R.RigGroupId;
        SYUp.Mobility   = LightMobility::Static;
        // Swizzle Z-up Frontier (X, Y_horiz, Z_up) -> Y-up StaticToroidalLightClipmap (X, Y_up, Z_horiz)
        SYUp.PositionWorld    = { R.Gpu.CenterAndCategory[0], R.Gpu.CenterAndCategory[2], R.Gpu.CenterAndCategory[1] };
        SYUp.DirectionWorld   = { 0.0f, -1.0f, 0.0f };
        SYUp.ColorLinear      = { R.Gpu.RadianceAndExtra[0], R.Gpu.RadianceAndExtra[1], R.Gpu.RadianceAndExtra[2] };
        SYUp.LuminousFlux     = std::max(0.01f, R.FluxPower);
        SYUp.CosOuterCone     = -1.0f;
        SYUp.ApertureRadiusM  = std::max(0.15f, R.BoundRadius);
        SYUp.InfluenceRadiusM = std::max(6.0f, R.Gpu.AxisVAndParamV[3] > 0.5f ? R.Gpu.AxisVAndParamV[3] : 18.0f);
        Out.StaticClipmapSourcesYUp.push_back(SYUp);

        constexpr uint32_t StaticNearPromoteCm = 750u; // 7.5 m near-field promotion radius
        Out.LuminaireTierMeta[Li] = 0xFFu | 0x100u | (StaticNearPromoteCm << 16u);
        ++Out.Tier3StaticLightCount;
    }

    return Out;
}

} // namespace Frontier::GeometricRaster
