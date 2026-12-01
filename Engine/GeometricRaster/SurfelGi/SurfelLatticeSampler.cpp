/*============================================================================================================================================
                                                        SURFELLATTICESAMPLER.CPP
============================================================================================================================================*/
// Surface-Complete 3D Voxel-Normal Lattice Surfel Sampler for Adaptive 3D Surfel GI.

#include "Engine/GeometricRaster/SurfelGi/SurfelLatticeSampler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace Frontier::GeometricRaster
{
namespace
{

constexpr uint32_t kMaxTriangleSubdivision = 220u;

[[nodiscard]] inline Frontier::Mathematics::Axis3D UnpackClusterOctNormal(uint32_t Packed) noexcept
{
    const int16_t Qx = static_cast<int16_t>(Packed & 0xFFFFu);
    const int16_t Qy = static_cast<int16_t>((Packed >> 16u) & 0xFFFFu);
    float Ox = std::clamp(static_cast<float>(Qx) / 32767.0f, -1.0f, 1.0f);
    float Oy = std::clamp(static_cast<float>(Qy) / 32767.0f, -1.0f, 1.0f);
    float Oz = 1.0f - std::abs(Ox) - std::abs(Oy);
    if (Oz < 0.0f)
    {
        const float Nx = (1.0f - std::abs(Oy)) * ((Ox >= 0.0f) ? 1.0f : -1.0f);
        const float Ny = (1.0f - std::abs(Ox)) * ((Oy >= 0.0f) ? 1.0f : -1.0f);
        Ox = Nx;
        Oy = Ny;
    }
    const float Len = std::sqrt(Ox * Ox + Oy * Oy + Oz * Oz);
    if (Len > 1.0e-6f)
    {
        return { Ox / Len, Oy / Len, Oz / Len };
    }
    return { 0.0f, 0.0f, 1.0f };
}

struct VoxelNormalBin
{
    uint32_t NormalBucket = 0u;
    float    WeightSum    = 0.0f;
    float    Px           = 0.0f;
    float    Py           = 0.0f;
    float    Pz           = 0.0f;
    float    Nx           = 0.0f;
    float    Ny           = 0.0f;
    float    Nz           = 0.0f;
    uint16_t BestSlot     = 0u;
    float    BestSlotArea = -1.0f;
    uint32_t SlotCount    = 0u;
    uint16_t SlotIds[4]   = { 0u, 0u, 0u, 0u };
    float    SlotAreas[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
};

struct VoxelBinSpan
{
    uint8_t                  BinCount   = 0u;
    std::array<uint32_t, 6u> BinIndices {};
};

} // namespace

SurfelLatticeParams SelectAdaptiveLatticeParamsForBounds(
    const SpatialAcceleration::ClusterPyramid& Pyramid,
    float                                      WorldScale,
    float                                      BaseSpacingOverrideM) noexcept
{
    const float BaseScale = std::clamp(BaseSpacingOverrideM / 0.24f, 0.40f, 2.50f);
    if (Pyramid.Positions.empty())
    {
        return { 0.24f * BaseScale, 2.26f, 3u };
    }

    float MinX =  1.0e30f, MinY =  1.0e30f, MinZ =  1.0e30f;
    float MaxX = -1.0e30f, MaxY = -1.0e30f, MaxZ = -1.0e30f;
    for (const auto& P : Pyramid.Positions)
    {
        MinX = std::min(MinX, P.X); MinY = std::min(MinY, P.Y); MinZ = std::min(MinZ, P.Z);
        MaxX = std::max(MaxX, P.X); MaxY = std::max(MaxY, P.Y); MaxZ = std::max(MaxZ, P.Z);
    }
    const float S  = std::max(1.0e-4f, std::abs(WorldScale));
    const float Dx = (MaxX - MinX) * S;
    const float Dy = (MaxY - MinY) * S;
    const float Dz = (MaxZ - MinZ) * S;
    const float MaxSpan = std::max({ Dx, Dy, Dz });

    // 1:1 with HTML WorldSurfelCompiler.js categories:
    // - Exterior circuit / distant stage (> 45 m): 1.20 m spacing, maxPerVoxel = 2
    // - Large studio architecture (10..45 m):      0.34 m .. 0.24 m spacing, maxPerVoxel = 3
    // - Vehicles (3..7 m, high triangle count):    0.16 m spacing, radiusRatio = 1.92, maxPerVoxel = 4
    // - Props / luminaires / thin fixtures (<3 m): 0.18 m spacing, radiusRatio = 2.48, maxPerVoxel = 4
    if (MaxSpan > 45.0f)
    {
        return { 1.20f * BaseScale, 2.33f, 2u };
    }
    if (MaxSpan > 18.0f)
    {
        return { 0.36f * BaseScale, 2.32f, 3u };
    }
    if (MaxSpan > 7.5f)
    {
        return { 0.24f * BaseScale, 2.26f, 3u };
    }
    if (MaxSpan >= 2.8f && Pyramid.Triangles.size() >= 1500u)
    {
        return { 0.16f * BaseScale, 1.92f, 4u };
    }
    return { 0.18f * BaseScale, 2.48f, 4u };
}

std::vector<LatticeSurfelLeaf> GenerateLatticeSurfelsForPyramid(
    const SpatialAcceleration::ClusterPyramid&    Pyramid,
    const MaterialSpace::CompactMaterialRegister& Materials,
    uint16_t                                      InstanceDefaultMaterialSlot,
    float                                         LocalSpacingM,
    uint32_t                                      MaxPerVoxel)
{
    std::vector<LatticeSurfelLeaf> Result {};
    if (Pyramid.Positions.empty() || Pyramid.Triangles.empty() || Pyramid.Clusters.empty())
    {
        return Result;
    }

    const float    H            = std::max(0.02f, LocalSpacingM);
    const float    InvH         = 1.0f / H;
    const float    SubStep      = H * 0.68f;
    const uint32_t VoxelCap     = std::clamp(MaxPerVoxel, 1u, 6u);
    const uint32_t MatSlotCount = Materials.QuerySlotCount();

    std::vector<VoxelNormalBin>                ContiguousBins {};
    std::unordered_map<uint64_t, VoxelBinSpan> VoxelBinLookup {};
    ContiguousBins.reserve(8192u);
    VoxelBinLookup.reserve(4096u);

    const uint32_t FinestCount = (Pyramid.FinestClusterCount > 0u)
        ? std::min<uint32_t>(Pyramid.FinestClusterCount, static_cast<uint32_t>(Pyramid.Clusters.size()))
        : static_cast<uint32_t>(Pyramid.Clusters.size());

    for (uint32_t C = 0u; C < FinestCount; ++C)
    {
        const auto& Header = Pyramid.Clusters[C];
        if (Header.HierarchyLevel != 0u)
        {
            continue;
        }
        const uint32_t TriEnd = std::min<uint32_t>(
            Header.TriangleStartOffset + Header.TriangleCount,
            static_cast<uint32_t>(Pyramid.Triangles.size()));

        for (uint32_t T = Header.TriangleStartOffset; T < TriEnd; ++T)
        {
            const auto& Tri = Pyramid.Triangles[T];
            if (Tri.VertexIndex0 >= Pyramid.Positions.size() ||
                Tri.VertexIndex1 >= Pyramid.Positions.size() ||
                Tri.VertexIndex2 >= Pyramid.Positions.size())
            {
                continue;
            }

            const uint16_t Slot = (Tri.MaterialOrdinal != 0u) ? Tri.MaterialOrdinal : InstanceDefaultMaterialSlot;
            if (Slot < MatSlotCount)
            {
                const auto& M = Materials.InspectAuthoredMaterial(Slot);
                if (M.Transmission.TransmissionWeight > 0.35f && M.Transmission.ThinWalledSlab)
                {
                    continue; // Skip thin automotive glass panes (same as HTML MaterialFlag.ThinDielectric)
                }
            }

            const auto& A = Pyramid.Positions[Tri.VertexIndex0];
            const auto& B = Pyramid.Positions[Tri.VertexIndex1];
            const auto& Cv = Pyramid.Positions[Tri.VertexIndex2];

            const float E1x = B.X - A.X,  E1y = B.Y - A.Y,  E1z = B.Z - A.Z;
            const float E2x = Cv.X - A.X, E2y = Cv.Y - A.Y, E2z = Cv.Z - A.Z;
            const float E3x = Cv.X - B.X, E3y = Cv.Y - B.Y, E3z = Cv.Z - B.Z;

            const float Gx = E1y * E2z - E1z * E2y;
            const float Gy = E1z * E2x - E1x * E2z;
            const float Gz = E1x * E2y - E1y * E2x;
            const float TwoArea = std::sqrt(Gx * Gx + Gy * Gy + Gz * Gz);
            const float TriArea = 0.5f * TwoArea;
            if (TriArea <= 1.0e-7f)
            {
                continue;
            }

            const float InvG = 1.0f / std::max(1.0e-9f, TwoArea);
            const float Fnx = Gx * InvG, Fny = Gy * InvG, Fnz = Gz * InvG;

            const float MaxEdge = std::max({
                std::sqrt(E1x * E1x + E1y * E1y + E1z * E1z),
                std::sqrt(E2x * E2x + E2y * E2y + E2z * E2z),
                std::sqrt(E3x * E3x + E3y * E3y + E3z * E3z),
            });
            const uint32_t NSub = std::min<uint32_t>(
                kMaxTriangleSubdivision,
                std::max<uint32_t>(1u, static_cast<uint32_t>(std::ceil(MaxEdge / SubStep))));
            const float SampleWeight = TriArea / static_cast<float>(NSub * NSub);
            const float InvNSub      = 1.0f / static_cast<float>(NSub);

            const auto Na = UnpackClusterOctNormal(Tri.PackedNormal0);
            const auto Nb = UnpackClusterOctNormal(Tri.PackedNormal1);
            const auto Nc = UnpackClusterOctNormal(Tri.PackedNormal2);

            for (uint32_t I = 0u; I < NSub; ++I)
            {
                for (uint32_t J = 0u; J < NSub - I; ++J)
                {
                    const uint32_t SubTriCount = (I + J < NSub - 1u) ? 2u : 1u;
                    for (uint32_t SubTriOrdinal = 0u; SubTriOrdinal < SubTriCount; ++SubTriOrdinal)
                    {
                        const float Off = (SubTriOrdinal == 0u) ? (1.0f / 3.0f) : (2.0f / 3.0f);
                        const float U = (static_cast<float>(I) + Off) * InvNSub;
                        const float V = (static_cast<float>(J) + Off) * InvNSub;
                        const float W = 1.0f - U - V;

                        const float Sx = W * A.X + U * B.X + V * Cv.X;
                        const float Sy = W * A.Y + U * B.Y + V * Cv.Y;
                        const float Sz = W * A.Z + U * B.Z + V * Cv.Z;

                        float Snx = W * Na.X + U * Nb.X + V * Nc.X;
                        float Sny = W * Na.Y + U * Nb.Y + V * Nc.Y;
                        float Snz = W * Na.Z + U * Nb.Z + V * Nc.Z;
                        const float SnLen = std::sqrt(Snx * Snx + Sny * Sny + Snz * Snz);
                        if (SnLen > 1.0e-5f)
                        {
                            Snx /= SnLen; Sny /= SnLen; Snz /= SnLen;
                        }
                        else
                        {
                            Snx = Fnx; Sny = Fny; Snz = Fnz;
                        }

                        const int32_t  Vx          = static_cast<int32_t>(std::floor(Sx * InvH));
                        const int32_t  Vy          = static_cast<int32_t>(std::floor(Sy * InvH));
                        const int32_t  Vz          = static_cast<int32_t>(std::floor(Sz * InvH));
                        const uint64_t PackedCoord = PackSurfelVoxelCoord64(Vx, Vy, Vz);
                        const uint32_t Nb6         = SurfelNormalBucket6(Snx, Sny, Snz);

                        auto& Span  = VoxelBinLookup[PackedCoord];
                        int32_t MatchIdx = -1;
                        for (uint32_t Bi = 0u; Bi < Span.BinCount; ++Bi)
                        {
                            const uint32_t CandIdx = Span.BinIndices[Bi];
                            if (ContiguousBins[CandIdx].NormalBucket == Nb6)
                            {
                                MatchIdx = static_cast<int32_t>(CandIdx);
                                break;
                            }
                        }
                        if (MatchIdx < 0 && Span.BinCount < VoxelCap)
                        {
                            const uint32_t NewIdx = static_cast<uint32_t>(ContiguousBins.size());
                            VoxelNormalBin NewBin {};
                            NewBin.NormalBucket = Nb6;
                            NewBin.BestSlot     = Slot;
                            ContiguousBins.push_back(NewBin);
                            Span.BinIndices[Span.BinCount++] = NewIdx;
                            MatchIdx = static_cast<int32_t>(NewIdx);
                        }
                        else if (MatchIdx < 0)
                        {
                            float BestDot = -2.0f;
                            MatchIdx = static_cast<int32_t>(Span.BinIndices[0]);
                            for (uint32_t Bi = 0u; Bi < Span.BinCount; ++Bi)
                            {
                                const uint32_t CandIdx = Span.BinIndices[Bi];
                                const auto&    Cand    = ContiguousBins[CandIdx];
                                const float    D       = Cand.Nx * Snx + Cand.Ny * Sny + Cand.Nz * Snz;
                                if (D > BestDot)
                                {
                                    BestDot  = D;
                                    MatchIdx = static_cast<int32_t>(CandIdx);
                                }
                            }
                        }

                        VoxelNormalBin* Match = &ContiguousBins[static_cast<std::size_t>(MatchIdx)];
                        Match->WeightSum += SampleWeight;
                        Match->Px += Sx * SampleWeight;
                        Match->Py += Sy * SampleWeight;
                        Match->Pz += Sz * SampleWeight;
                        Match->Nx += Snx * SampleWeight;
                        Match->Ny += Sny * SampleWeight;
                        Match->Nz += Snz * SampleWeight;

                        // Track cumulative per-material area inside each voxel-normal bin so a tiny emissive
                        // taillight/headlight strip can NEVER hijack a car-body paint voxel!
                        float UpdatedSlotArea = SampleWeight;
                        bool  FoundSlot       = false;
                        for (uint32_t Si = 0u; Si < Match->SlotCount; ++Si)
                        {
                            if (Match->SlotIds[Si] == Slot)
                            {
                                Match->SlotAreas[Si] += SampleWeight;
                                UpdatedSlotArea       = Match->SlotAreas[Si];
                                FoundSlot             = true;
                                break;
                            }
                        }
                        if (!FoundSlot && Match->SlotCount < 4u)
                        {
                            Match->SlotIds[Match->SlotCount]   = Slot;
                            Match->SlotAreas[Match->SlotCount] = SampleWeight;
                            ++Match->SlotCount;
                        }
                        if (UpdatedSlotArea > Match->BestSlotArea)
                        {
                            Match->BestSlotArea = UpdatedSlotArea;
                            Match->BestSlot     = Slot;
                        }
                    }
                }
            }
        }
    }

    Result.reserve(ContiguousBins.size());
    for (const auto& Bin : ContiguousBins)
    {
        const float InvW = 1.0f / std::max(1.0e-12f, Bin.WeightSum);
        float Nl = std::sqrt(Bin.Nx * Bin.Nx + Bin.Ny * Bin.Ny + Bin.Nz * Bin.Nz);
        if (Nl <= 1.0e-9f) Nl = 1.0f;
        Result.push_back(LatticeSurfelLeaf {
            Bin.Px * InvW,
            Bin.Py * InvW,
            Bin.Pz * InvW,
            Bin.Nx / Nl,
            Bin.Ny / Nl,
            Bin.Nz / Nl,
            Bin.WeightSum,
            Bin.BestSlot,
        });
    }
    return Result;
}

} // namespace Frontier::GeometricRaster
