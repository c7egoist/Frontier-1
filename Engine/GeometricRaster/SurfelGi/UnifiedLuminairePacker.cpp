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

    // 5. Top-32 High-Flux Emissive Mesh Clusters (deterministic StableKey ordering -> zero ReSTIR index jitter!)
    const uint32_t MatSlotCount = Scene.MaterialRegister.QuerySlotCount();
    std::vector<LumRecordInternal> EmissiveCands {};
    for (uint32_t InstIdx = 0u; InstIdx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++InstIdx)
    {
        const auto& Inst = Scene.ClusterInstances[InstIdx];
        if (!Inst.VisibilityEnabled || Inst.PyramidAsset == nullptr) continue;
        const auto& Pyr = *Inst.PyramidAsset;
        const float Sx = Inst.UniformScale * Inst.NonUniformScale.X;
        const float Sy = Inst.UniformScale * Inst.NonUniformScale.Y;
        const float Sz = Inst.UniformScale * Inst.NonUniformScale.Z;
        const float MaxS = std::max({ std::abs(Sx), std::abs(Sy), std::abs(Sz), 1.0e-4f });
        const float YawRad = Inst.RotationZDegrees * (kPiLocal / 180.0f);
        const float Cy = std::cos(YawRad), Syaw = std::sin(YawRad);

        const uint32_t FinestCount = (Pyr.FinestClusterCount > 0u)
            ? std::min<uint32_t>(Pyr.FinestClusterCount, static_cast<uint32_t>(Pyr.Clusters.size()))
            : static_cast<uint32_t>(Pyr.Clusters.size());

        for (uint32_t C = 0u; C < FinestCount; ++C)
        {
            const auto& Cl = Pyr.Clusters[C];
            if (Cl.HierarchyLevel != 0u || Cl.TriangleCount == 0u) continue;
            const uint32_t T0 = Cl.TriangleStartOffset;
            if (T0 >= Pyr.Triangles.size()) continue;

            const uint16_t MatSlot = (Pyr.Triangles[T0].MaterialOrdinal != 0u) ? Pyr.Triangles[T0].MaterialOrdinal : Inst.MaterialSlot;
            if (MatSlot >= MatSlotCount) continue;
            const auto& M = Scene.MaterialRegister.InspectAuthoredMaterial(MatSlot);

            const auto Emit = MaterialSpace::Scattering::EvaluatePlanckianBlackbodyRadiance(M.PorosityLight);
            const float Er = Emit.R, Eg = Emit.G, Eb = Emit.B;
            const float EmitLuma = LumaRgb(Er, Eg, Eb);
            if (EmitLuma <= 0.15f) continue;

            const float Lx = Cl.SphereCenter.X * Sx;
            const float Ly = Cl.SphereCenter.Y * Sy;
            const float Lz = Cl.SphereCenter.Z * Sz;
            const float Wx = Inst.WorldTranslation.X + Lx * Cy - Ly * Syaw;
            const float Wy = Inst.WorldTranslation.Y + Lx * Syaw + Ly * Cy;
            const float Wz = Inst.WorldTranslation.Z + Lz;

            // Skip emissive diffuser meshes glued directly onto an ACTIVE AreaQuad (tight oriented slab test so
            // dragging an emissive orb beneath a ceiling softbox or near a disabled softbox NEVER deletes the orb!)
            bool ColocatedWithArea = false;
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
                    ColocatedWithArea = true;
                    break;
                }
            }
            if (ColocatedWithArea) continue;

            const float Rad = std::clamp(Cl.SphereRadiusMeters * MaxS * 0.45f, 0.04f, 1.2f);
            const float Flux = EmitLuma * (4.0f * kPiLocal * Rad * Rad) * 0.35f;
            if (Flux < 0.05f) continue;

            LumRecordInternal R {};
            R.Gpu.CenterAndCategory[0] = Wx;
            R.Gpu.CenterAndCategory[1] = Wy;
            R.Gpu.CenterAndCategory[2] = Wz;
            R.Gpu.CenterAndCategory[3] = static_cast<float>(kSurfelLumCategoryPoint);
            R.Gpu.AxisUAndParamU[3]    = Rad;
            R.Gpu.AxisVAndParamV[3]    = std::clamp(Rad * 26.0f + 4.0f, 5.0f, 18.0f);
            R.Gpu.RadianceAndExtra[0]  = Er * Rad * Rad * 0.55f;
            R.Gpu.RadianceAndExtra[1]  = Eg * Rad * Rad * 0.55f;
            R.Gpu.RadianceAndExtra[2]  = Eb * Rad * Rad * 0.55f;
            R.Gpu.RadianceAndExtra[3]  = 1.0f;
            R.FluxPower   = Flux;
            R.BoundRadius = Rad;
            R.StableKey   = (5ull << 56u) | (static_cast<uint64_t>(InstIdx) << 24u) | static_cast<uint64_t>(C);
            EmissiveCands.push_back(R);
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
    for (const auto& R : Records)
    {
        Out.Luminaires.push_back(R.Gpu);
        MixTopo(R.StableKey);
        MixTopo(static_cast<uint64_t>(static_cast<uint32_t>(R.Gpu.CenterAndCategory[3] + 0.5f)));
    }
    Out.TopologyHash = TopoHash;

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
