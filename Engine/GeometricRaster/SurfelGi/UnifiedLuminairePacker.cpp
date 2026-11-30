/*============================================================================================================================================
                                                        UNIFIEDLUMINAIREPACKER.CPP
============================================================================================================================================*/
// Packs AreaQuads, Photometric IES, PointLights, Directional Sun, and top-10 Emissive Clusters + Binary Importance Light Tree.

#include "Engine/GeometricRaster/SurfelGi/UnifiedLuminairePacker.h"
#include "Engine/MaterialSpace/Scattering/BlackbodyEmission.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Frontier::GeometricRaster
{
namespace
{

constexpr float kPiLocal = 3.14159265358979323846f;

[[nodiscard]] inline float U32ToF32Bits(uint32_t U) noexcept
{
    float F = 0.0f;
    std::memcpy(&F, &U, sizeof(F));
    return F;
}

[[nodiscard]] inline float LumaRgb(float R, float G, float B) noexcept
{
    return R * 0.2126f + G * 0.7152f + B * 0.0722f;
}

struct LumRecordInternal
{
    GpuSurfelLuminaire64 Gpu         {};
    float                FluxPower   = 0.0f;
    float                BoundRadius = 0.25f;
    uint64_t             StableKey   = 0ull;
};

uint32_t BuildLightTreeRecursive(
    const std::vector<LumRecordInternal>& Lums,
    std::vector<uint32_t>&                Indices,
    uint32_t                              Start,
    uint32_t                              Count,
    std::vector<GpuSurfelLightTreeNode32>& OutNodes)
{
    const uint32_t NodeIdx = static_cast<uint32_t>(OutNodes.size());
    OutNodes.emplace_back();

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
        auto& N = OutNodes[NodeIdx];
        N.BoundsCenterAndRadius[0] = Cx;
        N.BoundsCenterAndRadius[1] = Cy;
        N.BoundsCenterAndRadius[2] = Cz;
        N.BoundsCenterAndRadius[3] = Rad;
        N.FluxLeftRightCone[0]     = TotalFlux;
        N.FluxLeftRightCone[1]     = U32ToF32Bits(0x80000000u | Indices[Start]);
        N.FluxLeftRightCone[2]     = U32ToF32Bits(0xFFFFFFFFu);
        N.FluxLeftRightCone[3]     = -1.0f;
        return NodeIdx;
    }

    const float Ex = MaxX - MinX, Ey = MaxY - MinY, Ez = MaxZ - MinZ;
    const uint32_t Axis = (Ex >= Ey && Ex >= Ez) ? 0u : ((Ey >= Ez) ? 1u : 2u);
    std::sort(Indices.begin() + Start, Indices.begin() + Start + Count, [&](uint32_t A, uint32_t B)
    {
        return Lums[A].Gpu.CenterAndCategory[Axis] < Lums[B].Gpu.CenterAndCategory[Axis];
    });

    const uint32_t Mid   = Count >> 1u;
    const uint32_t Left  = BuildLightTreeRecursive(Lums, Indices, Start, Mid, OutNodes);
    const uint32_t Right = BuildLightTreeRecursive(Lums, Indices, Start + Mid, Count - Mid, OutNodes);

    auto& N = OutNodes[NodeIdx];
    N.BoundsCenterAndRadius[0] = Cx;
    N.BoundsCenterAndRadius[1] = Cy;
    N.BoundsCenterAndRadius[2] = Cz;
    N.BoundsCenterAndRadius[3] = Rad;
    N.FluxLeftRightCone[0]     = TotalFlux;
    N.FluxLeftRightCone[1]     = U32ToF32Bits(Left);
    N.FluxLeftRightCone[2]     = U32ToF32Bits(Right);
    N.FluxLeftRightCone[3]     = -1.0f;
    return NodeIdx;
}

} // namespace

PackedSurfelLuminaires PackUnifiedSurfelLuminaires(const WorldSceneSpecification& Scene)
{
    PackedSurfelLuminaires Out {};
    std::vector<LumRecordInternal> Records {};
    Records.reserve(Scene.AreaLights.size() + Scene.PhotometricRadiators.size() + Scene.PointLights.size() + 16u);

    // 1. Directional Sun (Category 3)
    const float SunLuma = LumaRgb(Scene.Sun.SolarIrradiance.R, Scene.Sun.SolarIrradiance.G, Scene.Sun.SolarIrradiance.B);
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
        const float Luma = LumaRgb(Q.EmittedRadiance.R, Q.EmittedRadiance.G, Q.EmittedRadiance.B);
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
        R.FluxPower   = Luma * (4.0f * Q.HalfWidthMeters * Q.HalfHeightMeters) * kPiLocal;
        R.BoundRadius = std::sqrt(Q.HalfWidthMeters * Q.HalfWidthMeters + Q.HalfHeightMeters * Q.HalfHeightMeters);
        R.StableKey   = (2ull << 56u) | static_cast<uint64_t>(Qi);
        Records.push_back(R);
    }

    // 3. Photometric IES Luminaires (Category 1)
    for (uint32_t Ii = 0u; Ii < static_cast<uint32_t>(Scene.PhotometricRadiators.size()); ++Ii)
    {
        const auto& Ies = Scene.PhotometricRadiators[Ii];
        const float Luma = LumaRgb(Ies.PeakIntensityRgb.R, Ies.PeakIntensityRgb.G, Ies.PeakIntensityRgb.B);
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
        R.FluxPower   = Luma * 2.4f;
        R.BoundRadius = std::max(0.05f, Ies.RadiusMeters);
        R.StableKey   = (3ull << 56u) | static_cast<uint64_t>(Ii);
        Records.push_back(R);
    }

    // 4. Spherical Point Lights (Category 4)
    for (uint32_t Pi = 0u; Pi < static_cast<uint32_t>(Scene.PointLights.size()); ++Pi)
    {
        const auto& Pt = Scene.PointLights[Pi];
        const float Ir = Pt.Color.R * Pt.Intensity;
        const float Ig = Pt.Color.G * Pt.Intensity;
        const float Ib = Pt.Color.B * Pt.Intensity;
        const float Luma = LumaRgb(Ir, Ig, Ib);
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
        R.FluxPower   = Luma * 4.0f * kPiLocal;
        R.BoundRadius = std::max(0.05f, Pt.RadiusMeters);
        R.StableKey   = (4ull << 56u) | static_cast<uint64_t>(Pi);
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
        const auto  Emit = MaterialSpace::Scattering::EvaluatePlanckianBlackbodyRadiance(M.PorosityLight);
        const float Luma = LumaRgb(Emit.R, Emit.G, Emit.B);
        if (Luma > 0.15f)
        {
            EmissiveMatRad[MIdx]  = Emit;
            EmissiveMatLuma[MIdx] = Luma;
            AnyEmissiveMat        = true;
        }
    }

    auto IsColocatedWithActiveAreaLight = [&](float Wx, float Wy, float Wz) noexcept -> bool
    {
        for (const auto& Q : Scene.AreaLights)
        {
            const float QLuma = LumaRgb(Q.EmittedRadiance.R, Q.EmittedRadiance.G, Q.EmittedRadiance.B);
            if (QLuma <= 1.0e-5f || Q.HalfWidthMeters <= 1.0e-4f || Q.HalfHeightMeters <= 1.0e-4f) continue;

            const float Dx = Wx - Q.CenterWorld.X;
            const float Dy = Wy - Q.CenterWorld.Y;
            const float Dz = Wz - Q.CenterWorld.Z;
            const float Nx = Q.RightTangent.Y * Q.UpBitangent.Z - Q.RightTangent.Z * Q.UpBitangent.Y;
            const float Ny = Q.RightTangent.Z * Q.UpBitangent.X - Q.RightTangent.X * Q.UpBitangent.Z;
            const float Nz = Q.RightTangent.X * Q.UpBitangent.Y - Q.RightTangent.Y * Q.UpBitangent.X;
            const float Nl = std::max(1.0e-6f, std::sqrt(Nx * Nx + Ny * Ny + Nz * Nz));
            const float DistN = std::abs((Dx * Nx + Dy * Ny + Dz * Nz) / Nl);
            if (DistN > 0.28f) continue;

            const float DistU = std::abs(Dx * Q.RightTangent.X + Dy * Q.RightTangent.Y + Dz * Q.RightTangent.Z);
            const float DistV = std::abs(Dx * Q.UpBitangent.X  + Dy * Q.UpBitangent.Y  + Dz * Q.UpBitangent.Z);
            if (DistU <= Q.HalfWidthMeters + 0.12f && DistV <= Q.HalfHeightMeters + 0.12f)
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
        struct EmissiveMatGroup
        {
            uint16_t                       MatSlot = 0u;
            std::vector<EmissiveTriSample> Tris    {};
        };
        struct LampIsland
        {
            float               SumArea = 0.0f;
            float               Cx = 0.0f, Cy = 0.0f, Cz = 0.0f; // Local-space weighted centroid
            float               Nx = 0.0f, Ny = 0.0f, Nz = 0.0f; // Local-space area-weighted normal sum
            std::vector<size_t> TriIndices {};
        };

        for (uint32_t InstIdx = 0u; InstIdx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++InstIdx)
        {
            const auto& Inst = Scene.ClusterInstances[InstIdx];
            if (!Inst.VisibilityEnabled || Inst.UniformScale <= 1.0e-4f || Inst.PyramidAsset == nullptr) continue;

            const float Sx   = Inst.UniformScale * Inst.NonUniformScale.X;
            const float Sy   = Inst.UniformScale * Inst.NonUniformScale.Y;
            const float Sz   = Inst.UniformScale * Inst.NonUniformScale.Z;
            const float MaxS = std::max({ std::abs(Sx), std::abs(Sy), std::abs(Sz), 1.0e-4f });
            if (MaxS <= 1.0e-4f) continue;

            // Fast exact analytical sphere path (e.g. Dynamic Emissive Orb): true 360-deg PointLight
            if (Inst.AnalyticalShapeCode == 2u && Inst.MaterialSlot < MatSlotCount && EmissiveMatLuma[Inst.MaterialSlot] > 0.15f)
            {
                const float Wx = Inst.WorldTranslation.X;
                const float Wy = Inst.WorldTranslation.Y;
                const float Wz = Inst.WorldTranslation.Z;
                if (!IsColocatedWithActiveAreaLight(Wx, Wy, Wz))
                {
                    const auto  Emit     = EmissiveMatRad[Inst.MaterialSlot];
                    const float EmitLuma = EmissiveMatLuma[Inst.MaterialSlot];
                    const float Rad      = std::clamp(std::max(0.04f, Inst.LocalHalfExtents.X * MaxS), 0.04f, 1.2f);
                    const float Flux     = EmitLuma * (4.0f * kPiLocal * Rad * Rad) * 0.40f;
                    if (Flux >= 0.04f)
                    {
                        LumRecordInternal R {};
                        R.Gpu.CenterAndCategory[0] = Wx;
                        R.Gpu.CenterAndCategory[1] = Wy;
                        R.Gpu.CenterAndCategory[2] = Wz;
                        R.Gpu.CenterAndCategory[3] = static_cast<float>(kSurfelLumCategoryPoint);
                        R.Gpu.AxisUAndParamU[3]    = Rad;
                        R.Gpu.AxisVAndParamV[3]    = std::clamp(Rad * 26.0f + 4.0f, 5.0f, 18.0f);
                        R.Gpu.RadianceAndExtra[0]  = Emit.R * Rad * Rad * 0.55f;
                        R.Gpu.RadianceAndExtra[1]  = Emit.G * Rad * Rad * 0.55f;
                        R.Gpu.RadianceAndExtra[2]  = Emit.B * Rad * Rad * 0.55f;
                        R.Gpu.RadianceAndExtra[3]  = 1.0f;
                        R.FluxPower   = Flux;
                        R.BoundRadius = Rad;
                        R.StableKey   = (5ull << 56u) | (static_cast<uint64_t>(InstIdx) << 24u) | 0xFFFFFu;
                        EmissiveCands.push_back(R);
                    }
                }
                continue;
            }

            const auto& Pyr = *Inst.PyramidAsset;
            const uint32_t FinestCount = (Pyr.FinestClusterCount > 0u)
                ? std::min<uint32_t>(Pyr.FinestClusterCount, static_cast<uint32_t>(Pyr.Clusters.size()))
                : static_cast<uint32_t>(Pyr.Clusters.size());

            std::vector<EmissiveMatGroup> Groups {};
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
                    for (auto& G : Groups)
                    {
                        if (G.MatSlot == MatSlot) { Grp = &G; break; }
                    }
                    if (Grp == nullptr)
                    {
                        if (Groups.size() >= 8u) continue;
                        Groups.push_back(EmissiveMatGroup { MatSlot, {} });
                        Grp = &Groups.back();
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
            if (Groups.empty()) continue;

            const float YawRad = Inst.RotationZDegrees * (kPiLocal / 180.0f);
            const float Cy = std::cos(YawRad), Syaw = std::sin(YawRad);
            auto LocalToWorldPos = [&](float Lx, float Ly, float Lz, float& Wx, float& Wy, float& Wz) noexcept
            {
                Wx = Inst.WorldTranslation.X + Lx * Cy - Ly * Syaw;
                Wy = Inst.WorldTranslation.Y + Lx * Syaw + Ly * Cy;
                Wz = Inst.WorldTranslation.Z + Lz;
            };
            auto LocalToWorldDir = [&](float Lx, float Ly, float Lz, float& Wx, float& Wy, float& Wz) noexcept
            {
                Wx = Lx * Cy - Ly * Syaw;
                Wy = Lx * Syaw + Ly * Cy;
                Wz = Lz;
            };

            for (const auto& Grp : Groups)
            {
                // Split spatially separated sub-lamps (e.g. Left vs Right taillights / headlights) in local space
                // so a Left + Right lamp pair NEVER merges into a single midpoint buried inside the car trunk/hood!
                constexpr float kLampSplitRadiusSq = 0.55f * 0.55f;
                std::vector<LampIsland> Islands {};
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

                // Deterministic local-space island order (pose-invariant StableKey -> zero ReSTIR jitter during motion!)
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

                const auto  Emit     = EmissiveMatRad[Grp.MatSlot];
                const float EmitLuma = EmissiveMatLuma[Grp.MatSlot];

                for (uint32_t IslIdx = 0u; IslIdx < static_cast<uint32_t>(Islands.size()); ++IslIdx)
                {
                    const auto& Isl = Islands[IslIdx];
                    if (Isl.SumArea <= 1.0e-5f || Isl.TriIndices.empty()) continue;

                    const float InvA = 1.0f / Isl.SumArea;
                    const float LCx = Isl.Cx * InvA, LCy = Isl.Cy * InvA, LCz = Isl.Cz * InvA;
                    float WCx = 0.0f, WCy = 0.0f, WCz = 0.0f;
                    LocalToWorldPos(LCx, LCy, LCz, WCx, WCy, WCz);

                    if (IsColocatedWithActiveAreaLight(WCx, WCy, WCz)) continue;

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
                        const float Flux = EmitLuma * RadGain * (4.0f * HalfW * HalfH) * kPiLocal;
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
                        R.Gpu.RadianceAndExtra[0]  = Emit.R * RadGain;
                        R.Gpu.RadianceAndExtra[1]  = Emit.G * RadGain;
                        R.Gpu.RadianceAndExtra[2]  = Emit.B * RadGain;
                        R.Gpu.RadianceAndExtra[3]  = 0.0f; // STRICT ONE-SIDED: zero back-hemisphere bleed!
                        R.FluxPower   = Flux;
                        R.BoundRadius = std::max(0.05f, std::sqrt(HalfW * HalfW + HalfH * HalfH));
                        R.StableKey   = Key;
                        EmissiveCands.push_back(R);
                    }
                    else
                    {
                        // Omnidirectional 360-deg emissive mesh (non-analytical glowing bulb/orb)
                        float MaxR2 = 0.0f;
                        for (size_t Ti : Isl.TriIndices)
                        {
                            const auto& T = Grp.Tris[Ti];
                            const float Dx = T.Cx - LCx, Dy = T.Cy - LCy, Dz = T.Cz - LCz;
                            MaxR2 = std::max(MaxR2, Dx * Dx + Dy * Dy + Dz * Dz);
                        }
                        const float Rad  = std::clamp(std::sqrt(MaxR2) * 0.85f, 0.04f, 1.2f);
                        const float Flux = EmitLuma * (4.0f * kPiLocal * Rad * Rad) * 0.35f;
                        if (Flux < 0.05f) continue;

                        LumRecordInternal R {};
                        R.Gpu.CenterAndCategory[0] = WCx;
                        R.Gpu.CenterAndCategory[1] = WCy;
                        R.Gpu.CenterAndCategory[2] = WCz;
                        R.Gpu.CenterAndCategory[3] = static_cast<float>(kSurfelLumCategoryPoint);
                        R.Gpu.AxisUAndParamU[3]    = Rad;
                        R.Gpu.AxisVAndParamV[3]    = std::clamp(Rad * 26.0f + 4.0f, 5.0f, 18.0f);
                        R.Gpu.RadianceAndExtra[0]  = Emit.R * Rad * Rad * 0.55f;
                        R.Gpu.RadianceAndExtra[1]  = Emit.G * Rad * Rad * 0.55f;
                        R.Gpu.RadianceAndExtra[2]  = Emit.B * Rad * Rad * 0.55f;
                        R.Gpu.RadianceAndExtra[3]  = 1.0f;
                        R.FluxPower   = Flux;
                        R.BoundRadius = Rad;
                        R.StableKey   = Key;
                        EmissiveCands.push_back(R);
                    }
                }
            }
        }
    }

    if (EmissiveCands.size() > 32u)
    {
        std::partial_sort(
            EmissiveCands.begin(), EmissiveCands.begin() + 32u, EmissiveCands.end(),
            [](const LumRecordInternal& A, const LumRecordInternal& B)
            {
                if (A.FluxPower != B.FluxPower) return A.FluxPower > B.FluxPower;
                return A.StableKey < B.StableKey;
            });
        EmissiveCands.resize(32u);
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
        Empty.FluxLeftRightCone[1] = U32ToF32Bits(0xFFFFFFFFu);
        Empty.FluxLeftRightCone[2] = U32ToF32Bits(0xFFFFFFFFu);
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

    return Out;
}

} // namespace Frontier::GeometricRaster
