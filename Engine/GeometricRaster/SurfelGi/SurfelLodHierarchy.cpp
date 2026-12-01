/*============================================================================================================================================
                                                        SURFELLODHIERARCHY.CPP
============================================================================================================================================*/
// Nanite-style Bottom-Up Surfel LOD Hierarchy for Adaptive 3D Surfel GI.

#include "Engine/GeometricRaster/SurfelGi/SurfelLodHierarchy.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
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

struct VoxelClusterSlots
{
    uint8_t                 SlotCount = 0u;
    std::array<int32_t, 6u> Indices   {};
};

void ClusterOneLevel(
    const std::vector<BuildNode>&    Entries,
    float                            EnclosingSpacing,
    uint32_t                         MaxPerVoxel,
    std::vector<ParentClusterAccum>& OutClusters,
    std::vector<int32_t>&            OutEnclosingOf)
{
    OutClusters.clear();
    OutEnclosingOf.assign(Entries.size(), -1);
    const float    InvH     = 1.0f / std::max(1.0e-4f, EnclosingSpacing);
    const uint32_t VoxelCap = std::clamp(MaxPerVoxel, 1u, 6u);
    std::unordered_map<uint64_t, VoxelClusterSlots> VoxelSlotLookup {};
    VoxelSlotLookup.reserve(Entries.size() / 2u + 16u);

    for (uint32_t I = 0u; I < static_cast<uint32_t>(Entries.size()); ++I)
    {
        const auto& C = Entries[I];
        const int32_t  Vx          = static_cast<int32_t>(std::floor(C.X * InvH));
        const int32_t  Vy          = static_cast<int32_t>(std::floor(C.Y * InvH));
        const int32_t  Vz          = static_cast<int32_t>(std::floor(C.Z * InvH));
        const uint64_t PackedCoord = PackSurfelVoxelCoord64(Vx, Vy, Vz);
        const uint32_t Nb          = SurfelNormalBucket6(C.Nx, C.Ny, C.Nz);

        auto& Span  = VoxelSlotLookup[PackedCoord];
        int32_t Match = -1;
        for (uint32_t Si = 0u; Si < Span.SlotCount; ++Si)
        {
            const int32_t Pid = Span.Indices[Si];
            if (OutClusters[static_cast<std::size_t>(Pid)].NormalBucket == Nb)
            {
                Match = Pid;
                break;
            }
        }
        if (Match < 0 && Span.SlotCount < VoxelCap)
        {
            Match = static_cast<int32_t>(OutClusters.size());
            ParentClusterAccum P {};
            P.NormalBucket = Nb;
            P.Slot         = C.Slot;
            OutClusters.push_back(std::move(P));
            Span.Indices[Span.SlotCount++] = Match;
        }
        else if (Match < 0)
        {
            float BestDot = -2.0f;
            Match = Span.Indices[0];
            for (uint32_t Si = 0u; Si < Span.SlotCount; ++Si)
            {
                const int32_t Pid = Span.Indices[Si];
                const auto&   P   = OutClusters[static_cast<std::size_t>(Pid)];
                const float   D   = P.Nx * C.Nx + P.Ny * C.Ny + P.Nz * C.Nz;
                if (D > BestDot)
                {
                    BestDot = D;
                    Match   = Pid;
                }
            }
        }

        auto& P = OutClusters[static_cast<std::size_t>(Match)];
        const float W = C.Area;
        P.WeightSum += W;
        P.X  += C.X * W;  P.Y  += C.Y * W;  P.Z  += C.Z * W;
        P.Nx += C.Nx * W; P.Ny += C.Ny * W; P.Nz += C.Nz * W;
        if (W > P.SlotArea) { P.SlotArea = W; P.Slot = C.Slot; }
        if (C.Err > P.ChildErr) P.ChildErr = C.Err;
        P.Children.push_back(I);
        OutEnclosingOf[I] = Match;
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

//------------------------------------------------------------------------------------------------------------------------
//                      P4: BAKED MULTI-LOD SURFEL HIERARCHY (LOD 0..7) BINARY CODEC ("FSLH" v1)
//------------------------------------------------------------------------------------------------------------------------

namespace
{

struct SurfelLodBakedHeader40
{
    uint32_t Magic           = kSurfelLodBakedMagic;
    uint32_t Version         = kSurfelLodBakedFormatVer;
    uint32_t NodeCount       = 0u;
    uint32_t LeafCount       = 0u;
    uint32_t RootCount       = 0u;
    uint32_t Reserved        = 0u;
    uint64_t ContentHash     = 0ull;
    uint64_t PayloadChecksum = 0ull;
};
static_assert(sizeof(SurfelLodBakedHeader40) == 40u);

uint64_t Fnv1aMix64(uint64_t H, uint64_t V)
{
    H ^= V;
    H *= 1099511628211ull;
    return H;
}

uint64_t Fnv1aBytes64(const uint8_t* Data, std::size_t Count)
{
    uint64_t H = 14695981039346656037ull;
    for (std::size_t I = 0u; I < Count; ++I)
    {
        H ^= static_cast<uint64_t>(Data[I]);
        H *= 1099511628211ull;
    }
    return H;
}

uint32_t FloatToU32Bits(float V)
{
    uint32_t Bits = 0u;
    std::memcpy(&Bits, &V, sizeof(Bits));
    return Bits;
}

template <typename T>
void AppendPodVector(std::vector<uint8_t>& Dst, const std::vector<T>& Vec)
{
    if (Vec.empty()) return;
    const std::size_t Bytes = Vec.size() * sizeof(T);
    const std::size_t Off   = Dst.size();
    Dst.resize(Off + Bytes);
    std::memcpy(Dst.data() + Off, Vec.data(), Bytes);
}

template <typename T>
bool ReadPodVector(const uint8_t* Src, std::size_t TotalBytes, std::size_t& Cursor, std::size_t Count, std::vector<T>& OutVec)
{
    const std::size_t Bytes = Count * sizeof(T);
    if (Count > (TotalBytes - Cursor) / sizeof(T)) return false;
    OutVec.resize(Count);
    if (Bytes > 0u)
    {
        std::memcpy(OutVec.data(), Src + Cursor, Bytes);
        Cursor += Bytes;
    }
    return true;
}

} // namespace

uint64_t ComputeSurfelLodContentHash(
    const SpatialAcceleration::ClusterPyramid& Pyramid,
    uint32_t                                   DefaultMatSlot,
    float                                      LocalSpacing,
    float                                      RadiusRatio,
    uint32_t                                   MaxPerVoxel,
    float                                      MaxSpacingM)
{
    uint64_t H = 14695981039346656037ull;
    H = Fnv1aMix64(H, static_cast<uint64_t>(kSurfelLodBakedFormatVer));
    H = Fnv1aMix64(H, static_cast<uint64_t>(Pyramid.Positions.size()));
    H = Fnv1aMix64(H, static_cast<uint64_t>(Pyramid.Triangles.size()));
    H = Fnv1aMix64(H, static_cast<uint64_t>(DefaultMatSlot));
    H = Fnv1aMix64(H, static_cast<uint64_t>(FloatToU32Bits(std::round(LocalSpacing * 1000.0f))));
    H = Fnv1aMix64(H, static_cast<uint64_t>(FloatToU32Bits(std::round(RadiusRatio * 1000.0f))));
    H = Fnv1aMix64(H, static_cast<uint64_t>(MaxPerVoxel));
    H = Fnv1aMix64(H, static_cast<uint64_t>(FloatToU32Bits(std::round(MaxSpacingM * 100.0f))));

    // Deterministically sample up to 64 evenly-spaced vertices and 64 triangles (O(1) sub-microsecond hash)
    const std::size_t VCount = Pyramid.Positions.size();
    const std::size_t VStep  = std::max<std::size_t>(1u, VCount / 64u);
    for (std::size_t I = 0u; I < VCount; I += VStep)
    {
        const auto& P = Pyramid.Positions[I];
        H = Fnv1aMix64(H, FloatToU32Bits(P.X));
        H = Fnv1aMix64(H, FloatToU32Bits(P.Y));
        H = Fnv1aMix64(H, FloatToU32Bits(P.Z));
    }

    const std::size_t TCount = Pyramid.Triangles.size();
    const std::size_t TStep  = std::max<std::size_t>(1u, TCount / 64u);
    for (std::size_t I = 0u; I < TCount; I += TStep)
    {
        const auto& T = Pyramid.Triangles[I];
        H = Fnv1aMix64(H, (static_cast<uint64_t>(T.VertexIndex0) << 32u) | static_cast<uint64_t>(T.VertexIndex1));
        H = Fnv1aMix64(H, (static_cast<uint64_t>(T.VertexIndex2) << 32u) | static_cast<uint64_t>(T.MaterialOrdinal));
    }
    return H;
}

bool SerializeSurfelLodForest(
    const SurfelLodForest& Forest,
    uint64_t               ContentHash,
    std::vector<uint8_t>&  OutBytes)
{
    const std::size_t N = static_cast<std::size_t>(Forest.NodeCount);
    if (Forest.Px.size() != N || Forest.Py.size() != N || Forest.Pz.size() != N ||
        Forest.Nx.size() != N || Forest.Ny.size() != N || Forest.Nz.size() != N ||
        Forest.Radius.size() != N || Forest.Error.size() != N || Forest.RayBiasError.size() != N ||
        Forest.Bound.size() != N || Forest.Area.size() != N ||
        Forest.MatSlot.size() != N || Forest.Level.size() != N || Forest.ObjIdx.size() != N ||
        Forest.Parent.size() != N || Forest.FirstChild.size() != N || Forest.ChildCount.size() != N)
    {
        return false;
    }

    const std::size_t EstimatedBytes =
        sizeof(SurfelLodBakedHeader40) +
        sizeof(uint32_t) * kMaxSurfelLodLevels +
        N * (11u * sizeof(float) + 3u * sizeof(uint16_t) + sizeof(uint8_t) + 2u * sizeof(int32_t)) +
        Forest.Roots.size() * sizeof(int32_t);

    OutBytes.clear();
    OutBytes.reserve(EstimatedBytes);
    OutBytes.resize(sizeof(SurfelLodBakedHeader40), 0u);

    // Payload starts immediately after the 40-byte header
    const std::size_t PayloadStart = OutBytes.size();
    OutBytes.resize(PayloadStart + sizeof(uint32_t) * kMaxSurfelLodLevels);
    std::memcpy(OutBytes.data() + PayloadStart, Forest.LevelHistogram.data(), sizeof(uint32_t) * kMaxSurfelLodLevels);

    AppendPodVector(OutBytes, Forest.Px);
    AppendPodVector(OutBytes, Forest.Py);
    AppendPodVector(OutBytes, Forest.Pz);
    AppendPodVector(OutBytes, Forest.Nx);
    AppendPodVector(OutBytes, Forest.Ny);
    AppendPodVector(OutBytes, Forest.Nz);
    AppendPodVector(OutBytes, Forest.Radius);
    AppendPodVector(OutBytes, Forest.Error);
    AppendPodVector(OutBytes, Forest.RayBiasError);
    AppendPodVector(OutBytes, Forest.Bound);
    AppendPodVector(OutBytes, Forest.Area);
    AppendPodVector(OutBytes, Forest.MatSlot);
    AppendPodVector(OutBytes, Forest.Level);
    AppendPodVector(OutBytes, Forest.ObjIdx);
    AppendPodVector(OutBytes, Forest.Parent);
    AppendPodVector(OutBytes, Forest.FirstChild);
    AppendPodVector(OutBytes, Forest.ChildCount);
    AppendPodVector(OutBytes, Forest.Roots);

    SurfelLodBakedHeader40 Header {};
    Header.Magic           = kSurfelLodBakedMagic;
    Header.Version         = kSurfelLodBakedFormatVer;
    Header.NodeCount       = Forest.NodeCount;
    Header.LeafCount       = Forest.LeafCount;
    Header.RootCount       = static_cast<uint32_t>(Forest.Roots.size());
    Header.Reserved        = 0u;
    Header.ContentHash     = ContentHash;
    Header.PayloadChecksum = Fnv1aBytes64(OutBytes.data() + PayloadStart, OutBytes.size() - PayloadStart);
    std::memcpy(OutBytes.data(), &Header, sizeof(Header));
    return true;
}

bool DeserializeSurfelLodForest(
    const uint8_t*   Data,
    std::size_t      ByteCount,
    uint64_t         ExpectedContentHash,
    SurfelLodForest& OutForest)
{
    if (Data == nullptr || ByteCount < sizeof(SurfelLodBakedHeader40) + sizeof(uint32_t) * kMaxSurfelLodLevels)
    {
        return false;
    }

    SurfelLodBakedHeader40 Header {};
    std::memcpy(&Header, Data, sizeof(Header));
    if (Header.Magic != kSurfelLodBakedMagic ||
        Header.Version != kSurfelLodBakedFormatVer ||
        Header.ContentHash != ExpectedContentHash ||
        Header.NodeCount > 4000000u ||
        Header.LeafCount > Header.NodeCount ||
        Header.RootCount > Header.NodeCount)
    {
        return false;
    }

    const std::size_t PayloadStart = sizeof(SurfelLodBakedHeader40);
    const uint64_t    ActualCsum   = Fnv1aBytes64(Data + PayloadStart, ByteCount - PayloadStart);
    if (ActualCsum != Header.PayloadChecksum)
    {
        return false;
    }

    SurfelLodForest Parsed {};
    Parsed.NodeCount = Header.NodeCount;
    Parsed.LeafCount = Header.LeafCount;

    std::size_t Cursor = PayloadStart;
    std::memcpy(Parsed.LevelHistogram.data(), Data + Cursor, sizeof(uint32_t) * kMaxSurfelLodLevels);
    Cursor += sizeof(uint32_t) * kMaxSurfelLodLevels;

    const std::size_t N = static_cast<std::size_t>(Header.NodeCount);
    const std::size_t R = static_cast<std::size_t>(Header.RootCount);

    if (!ReadPodVector(Data, ByteCount, Cursor, N, Parsed.Px) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.Py) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.Pz) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.Nx) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.Ny) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.Nz) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.Radius) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.Error) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.RayBiasError) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.Bound) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.Area) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.MatSlot) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.Level) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.ObjIdx) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.Parent) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.FirstChild) ||
        !ReadPodVector(Data, ByteCount, Cursor, N, Parsed.ChildCount) ||
        !ReadPodVector(Data, ByteCount, Cursor, R, Parsed.Roots))
    {
        return false;
    }

    if (Cursor != ByteCount)
    {
        return false;
    }

    OutForest = std::move(Parsed);
    return true;
}

bool SaveSurfelLodForestToFile(
    const std::filesystem::path& FilePath,
    const SurfelLodForest&       Forest,
    uint64_t                     ContentHash)
{
    std::vector<uint8_t> Bytes {};
    if (!SerializeSurfelLodForest(Forest, ContentHash, Bytes))
    {
        return false;
    }

    std::error_code Ec {};
    if (FilePath.has_parent_path())
    {
        std::filesystem::create_directories(FilePath.parent_path(), Ec);
        if (Ec) return false;
    }

    const std::filesystem::path TmpPath = FilePath.string() + ".tmp";
    {
        std::ofstream Out(TmpPath, std::ios::binary | std::ios::trunc);
        if (!Out.is_open()) return false;
        Out.write(reinterpret_cast<const char*>(Bytes.data()), static_cast<std::streamsize>(Bytes.size()));
        if (!Out.good())
        {
            Out.close();
            std::filesystem::remove(TmpPath, Ec);
            return false;
        }
    }
    std::filesystem::rename(TmpPath, FilePath, Ec);
    if (Ec)
    {
        std::filesystem::remove(TmpPath, Ec);
        return false;
    }
    return true;
}

bool LoadSurfelLodForestFromFile(
    const std::filesystem::path& FilePath,
    uint64_t                     ExpectedContentHash,
    SurfelLodForest&             OutForest)
{
    std::error_code Ec {};
    if (!std::filesystem::exists(FilePath, Ec) || Ec)
    {
        return false;
    }
    const auto FileSize = std::filesystem::file_size(FilePath, Ec);
    if (Ec || FileSize < sizeof(SurfelLodBakedHeader40) || FileSize > 128ull * 1024ull * 1024ull)
    {
        return false;
    }

    std::ifstream In(FilePath, std::ios::binary);
    if (!In.is_open()) return false;
    std::vector<uint8_t> Bytes(static_cast<std::size_t>(FileSize));
    In.read(reinterpret_cast<char*>(Bytes.data()), static_cast<std::streamsize>(Bytes.size()));
    if (!In.good()) return false;

    return DeserializeSurfelLodForest(Bytes.data(), Bytes.size(), ExpectedContentHash, OutForest);
}

} // namespace Frontier::GeometricRaster
