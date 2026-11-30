/*============================================================================================================================================
                                                        SURFELLODHIERARCHY.CPP
============================================================================================================================================*/
// Nanite-style Bottom-Up Surfel LOD Hierarchy (1:1 port of AutoSpace HTML SurfelLodHierarchy.js).

#include "Engine/GeometricRaster/SurfelGi/SurfelLodHierarchy.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace Frontier::GeometricRaster
{
namespace
{

constexpr float kCurvatureErrorGain = 2.0f;

struct BuildNode
{
    float                 X        = 0.0f;
    float                 Y        = 0.0f;
    float                 Z        = 0.0f;
    float                 Nx       = 0.0f;
    float                 Ny       = 0.0f;
    float                 Nz       = 1.0f;
    float                 Area     = 1.0e-6f;
    uint16_t              Slot     = 0u;
    float                 Spacing  = 0.24f;
    float                 Radius   = 0.54f;
    float                 Err      = 0.24f;
    float                 RayBias  = 0.012f; // P2: Per-surfel plane-offset + curvature ray-origin bias (meters)
    float                 Bound    = 0.54f;
    int32_t               Parent   = -1;
    std::vector<uint32_t> Children {};
};

struct ParentClusterAccum
{
    uint32_t              NormalBucket = 0u;
    float                 WeightSum    = 0.0f;
    float                 X            = 0.0f;
    float                 Y            = 0.0f;
    float                 Z            = 0.0f;
    float                 Nx           = 0.0f;
    float                 Ny           = 0.0f;
    float                 Nz           = 0.0f;
    uint16_t              Slot         = 0u;
    float                 SlotArea     = -1.0f;
    float                 ChildErr     = 0.0f;
    std::vector<uint32_t> Children     {};
};

[[nodiscard]] inline uint64_t PackLodVoxelKey(int32_t Vx, int32_t Vy, int32_t Vz) noexcept
{
    const uint64_t Ux = static_cast<uint64_t>(Vx + 1048576) & 0x1FFFFFull;
    const uint64_t Uy = static_cast<uint64_t>(Vy + 1048576) & 0x1FFFFFull;
    const uint64_t Uz = static_cast<uint64_t>(Vz + 1048576) & 0x1FFFFFull;
    return (Ux << 42u) | (Uy << 21u) | Uz;
}

void ClusterOneLevel(
    const std::vector<BuildNode>&   Nodes,
    float                           ParentSpacing,
    uint32_t                        MaxPerVoxel,
    std::vector<ParentClusterAccum>& OutParents,
    std::vector<int32_t>&           OutParentOf)
{
    OutParents.clear();
    OutParentOf.assign(Nodes.size(), -1);
    const float InvH = 1.0f / std::max(1.0e-4f, ParentSpacing);
    std::unordered_map<uint64_t, std::vector<int32_t>> VoxelMap {};
    VoxelMap.reserve(Nodes.size() / 2u + 16u);

    for (uint32_t I = 0u; I < static_cast<uint32_t>(Nodes.size()); ++I)
    {
        const auto& C = Nodes[I];
        const int32_t Vx = static_cast<int32_t>(std::floor(C.X * InvH));
        const int32_t Vy = static_cast<int32_t>(std::floor(C.Y * InvH));
        const int32_t Vz = static_cast<int32_t>(std::floor(C.Z * InvH));
        const uint64_t Key = PackLodVoxelKey(Vx, Vy, Vz);
        const uint32_t Nb  = SurfelNormalBucket6(C.Nx, C.Ny, C.Nz);

        auto& List = VoxelMap[Key];
        int32_t Match = -1;
        for (int32_t Pid : List)
        {
            if (OutParents[static_cast<std::size_t>(Pid)].NormalBucket == Nb)
            {
                Match = Pid;
                break;
            }
        }
        if (Match < 0 && List.size() < MaxPerVoxel)
        {
            Match = static_cast<int32_t>(OutParents.size());
            ParentClusterAccum P {};
            P.NormalBucket = Nb;
            P.Slot         = C.Slot;
            OutParents.push_back(std::move(P));
            List.push_back(Match);
        }
        else if (Match < 0)
        {
            float BestDot = -2.0f;
            Match = List[0];
            for (int32_t Pid : List)
            {
                const auto& P = OutParents[static_cast<std::size_t>(Pid)];
                const float D = P.Nx * C.Nx + P.Ny * C.Ny + P.Nz * C.Nz;
                if (D > BestDot)
                {
                    BestDot = D;
                    Match   = Pid;
                }
            }
        }

        auto& P = OutParents[static_cast<std::size_t>(Match)];
        const float W = C.Area;
        P.WeightSum += W;
        P.X  += C.X * W;  P.Y  += C.Y * W;  P.Z  += C.Z * W;
        P.Nx += C.Nx * W; P.Ny += C.Ny * W; P.Nz += C.Nz * W;
        if (W > P.SlotArea) { P.SlotArea = W; P.Slot = C.Slot; }
        if (C.Err > P.ChildErr) P.ChildErr = C.Err;
        P.Children.push_back(I);
        OutParentOf[I] = Match;
    }
}

std::vector<std::vector<BuildNode>> BuildObjectLevels(
    const std::vector<LatticeSurfelLeaf>& Leaves,
    float                                 FinestSpacing,
    float                                 RadiusRatio,
    uint32_t                              MaxPerVoxel,
    float                                 MaxSpacingM)
{
    std::vector<std::vector<BuildNode>> Levels {};
    std::vector<BuildNode> Current {};
    Current.reserve(Leaves.size());
    for (const auto& S : Leaves)
    {
        BuildNode N {};
        N.X       = S.LocalX;
        N.Y       = S.LocalY;
        N.Z       = S.LocalZ;
        N.Nx      = S.NormalX;
        N.Ny      = S.NormalY;
        N.Nz      = S.NormalZ;
        N.Area    = std::max(1.0e-6f, S.AreaSqM);
        N.Slot    = S.RawMatSlot;
        N.Spacing = FinestSpacing;
        N.Radius  = FinestSpacing * RadiusRatio;
        N.Err     = FinestSpacing;
        N.RayBias = std::clamp(0.005f + FinestSpacing * 0.035f, 0.006f, 0.025f);
        N.Bound   = FinestSpacing * RadiusRatio;
        Current.push_back(N);
    }
    Levels.push_back(std::move(Current));

    float Spacing = FinestSpacing;
    std::vector<ParentClusterAccum> Parents {};
    std::vector<int32_t>            ParentOf {};

    while (Levels.size() < kMaxSurfelLodLevels && Levels.back().size() > 1u && Spacing * 2.0f <= MaxSpacingM)
    {
        const float ParentSpacing = Spacing * 2.0f;
        auto& PrevLevel = Levels.back();
        ClusterOneLevel(PrevLevel, ParentSpacing, MaxPerVoxel, Parents, ParentOf);
        if (Parents.size() >= PrevLevel.size())
        {
            break;
        }

        std::vector<BuildNode> Next {};
        Next.reserve(Parents.size());
        for (auto& P : Parents)
        {
            const float InvW      = 1.0f / std::max(1.0e-12f, P.WeightSum);
            const float NLen      = std::sqrt(P.Nx * P.Nx + P.Ny * P.Ny + P.Nz * P.Nz);
            const float ConeAlign = std::min(1.0f, NLen * InvW);
            const float Nl        = (NLen > 1.0e-9f) ? NLen : 1.0f;
            const float Fill      = std::clamp(std::sqrt(P.WeightSum) / ParentSpacing, 0.5f, 1.0f);
            const float OwnErr    = ParentSpacing * (1.0f + kCurvatureErrorGain * (1.0f - ConeAlign));

            BuildNode N {};
            N.X        = P.X * InvW;
            N.Y        = P.Y * InvW;
            N.Z        = P.Z * InvW;
            N.Nx       = P.Nx / Nl;
            N.Ny       = P.Ny / Nl;
            N.Nz       = P.Nz / Nl;
            N.Area     = P.WeightSum;
            N.Slot     = P.Slot;
            N.Spacing  = ParentSpacing;
            N.Radius   = ParentSpacing * RadiusRatio * Fill;
            N.Err      = std::max(OwnErr, P.ChildErr * 1.0001f);
            N.Children = std::move(P.Children);
            Next.push_back(std::move(N));
        }

        for (std::size_t I = 0u; I < PrevLevel.size(); ++I)
        {
            PrevLevel[I].Parent = ParentOf[I];
        }
        for (auto& N : Next)
        {
            float B           = N.Radius;
            float MaxPlaneSag = 0.0f;
            float MaxChildB   = 0.006f;
            float MinDot      = 1.0f;
            for (uint32_t Ci : N.Children)
            {
                const auto& C = PrevLevel[Ci];
                const float Dx = C.X - N.X, Dy = C.Y - N.Y, Dz = C.Z - N.Z;
                B = std::max(B, std::sqrt(Dx * Dx + Dy * Dy + Dz * Dz) + C.Bound);
                const float PlaneOff = std::abs(Dx * N.Nx + Dy * N.Ny + Dz * N.Nz);
                MaxPlaneSag = std::max(MaxPlaneSag, PlaneOff);
                MaxChildB   = std::max(MaxChildB, C.RayBias);
                MinDot      = std::min(MinDot, std::max(0.0f, C.Nx * N.Nx + C.Ny * N.Ny + C.Nz * N.Nz));
            }
            const float CurvSag = N.Radius * 0.04f * (1.0f - MinDot);
            N.RayBias = std::clamp(MaxChildB + MaxPlaneSag * 0.50f + CurvSag,
                                   0.006f,
                                   std::min(0.095f, N.Radius * 0.30f + 0.015f));
            N.Bound = B;
        }
        Levels.push_back(std::move(Next));
        Spacing = ParentSpacing;
    }

    return Levels;
}

} // namespace

SurfelLodForest BuildSurfelLodForest(
    const std::vector<SurfelLodBuildObject>& Objects,
    float                                    MaxSpacingM)
{
    std::vector<std::vector<std::vector<BuildNode>>> PerObject {};
    PerObject.reserve(Objects.size());
    uint32_t Total = 0u;
    for (const auto& Obj : Objects)
    {
        if (Obj.Leaves.empty())
        {
            PerObject.emplace_back();
            continue;
        }
        auto Levels = BuildObjectLevels(Obj.Leaves, Obj.FinestSpacing, Obj.RadiusRatio, Obj.MaxPerVoxel, MaxSpacingM);
        for (const auto& L : Levels)
        {
            Total += static_cast<uint32_t>(L.size());
        }
        PerObject.push_back(std::move(Levels));
    }

    SurfelLodForest Forest {};
    Forest.NodeCount = Total;
    Forest.Px.resize(Total);
    Forest.Py.resize(Total);
    Forest.Pz.resize(Total);
    Forest.Nx.resize(Total);
    Forest.Ny.resize(Total);
    Forest.Nz.resize(Total);
    Forest.Radius.resize(Total);
    Forest.Error.resize(Total);
    Forest.RayBiasError.resize(Total);
    Forest.Bound.resize(Total);
    Forest.Area.resize(Total);
    Forest.MatSlot.resize(Total);
    Forest.Level.resize(Total);
    Forest.ObjIdx.resize(Total);
    Forest.Parent.assign(Total, -1);
    Forest.FirstChild.assign(Total, -1);
    Forest.ChildCount.assign(Total, 0u);

    uint32_t Cursor = 0u;
    for (std::size_t O = 0u; O < Objects.size(); ++O)
    {
        const auto& Levels = PerObject[O];
        if (Levels.empty()) continue;

        const uint16_t ObjIdx = Objects[O].ObjIdx;
        const int32_t  Top    = static_cast<int32_t>(Levels.size()) - 1;

        std::vector<std::vector<int32_t>> FinalIdx(Levels.size());
        const std::vector<int32_t>* ParentFinal = nullptr;

        for (int32_t Lv = Top; Lv >= 0; --Lv)
        {
            const auto& Nodes = Levels[static_cast<std::size_t>(Lv)];
            const std::size_t NCount = Nodes.size();
            std::vector<uint32_t> Order(NCount, 0u);
            if (Lv == Top)
            {
                for (uint32_t I = 0u; I < static_cast<uint32_t>(NCount); ++I) Order[I] = I;
            }
            else
            {
                const std::size_t ParentsLen = Levels[static_cast<std::size_t>(Lv + 1)].size();
                std::vector<uint32_t> Counts(ParentsLen + 1u, 0u);
                for (const auto& N : Nodes) ++Counts[static_cast<std::size_t>(N.Parent + 1)];
                for (std::size_t P = 1u; P <= ParentsLen; ++P) Counts[P] += Counts[P - 1u];
                for (uint32_t I = 0u; I < static_cast<uint32_t>(NCount); ++I)
                {
                    Order[Counts[static_cast<std::size_t>(Nodes[I].Parent)]++] = I;
                }
            }

            std::vector<int32_t> Fin(NCount, -1);
            const uint32_t Base = Cursor;
            for (std::size_t R = 0u; R < NCount; ++R)
            {
                const uint32_t I = Order[R];
                const auto&    N = Nodes[I];
                const uint32_t G = Base + static_cast<uint32_t>(R);
                Fin[I] = static_cast<int32_t>(G);

                Forest.Px[G]      = N.X;
                Forest.Py[G]      = N.Y;
                Forest.Pz[G]      = N.Z;
                Forest.Nx[G]      = N.Nx;
                Forest.Ny[G]      = N.Ny;
                Forest.Nz[G]      = N.Nz;
                Forest.Radius[G]       = N.Radius;
                Forest.Error[G]        = N.Err;
                Forest.RayBiasError[G] = N.RayBias;
                Forest.Bound[G]        = N.Bound;
                Forest.Area[G]    = N.Area;
                Forest.MatSlot[G] = N.Slot;
                Forest.Level[G]   = static_cast<uint8_t>(Lv);
                Forest.ObjIdx[G]  = ObjIdx;
                Forest.Parent[G]  = (Lv == Top) ? -1 : (*ParentFinal)[static_cast<std::size_t>(N.Parent)];
                if (Lv == Top)
                {
                    Forest.Roots.push_back(static_cast<int32_t>(G));
                }
                ++Forest.LevelHistogram[static_cast<std::size_t>(std::min<int32_t>(Lv, static_cast<int32_t>(kMaxSurfelLodLevels - 1u)))];
            }
            Cursor += static_cast<uint32_t>(NCount);
            FinalIdx[static_cast<std::size_t>(Lv)] = std::move(Fin);
            ParentFinal = &FinalIdx[static_cast<std::size_t>(Lv)];
        }

        for (int32_t Lv = 0; Lv < Top; ++Lv)
        {
            const auto& Fin = FinalIdx[static_cast<std::size_t>(Lv)];
            for (int32_t G : Fin)
            {
                const int32_t P = Forest.Parent[static_cast<std::size_t>(G)];
                if (P >= 0)
                {
                    if (Forest.FirstChild[static_cast<std::size_t>(P)] < 0 || G < Forest.FirstChild[static_cast<std::size_t>(P)])
                    {
                        Forest.FirstChild[static_cast<std::size_t>(P)] = G;
                    }
                    ++Forest.ChildCount[static_cast<std::size_t>(P)];
                }
            }
        }
        Forest.LeafCount += static_cast<uint32_t>(Levels[0].size());
    }

    return Forest;
}

} // namespace Frontier::GeometricRaster
