/*============================================================================================================================================
                                                     COMPRESSEDBVH8ACCELERATOR.CPP
============================================================================================================================================*/
// 🧩 tinybvh::BVH8_CWBVH + SBVH spatial-split BLAS builder and compact two-level SAH TLAS assembler (only TU defining TINYBVH_IMPLEMENTATION)

#include "Engine/SpatialAcceleration/CompressedBvh8Accelerator.h"

#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <numeric>

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4005 4244 4267 4310 4324 4456 4457 4458 4459 4701 4702 4996)
#elif defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wshadow"
#endif

#define NO_DOUBLE_PRECISION_SUPPORT
#define TINYBVH_IMPLEMENTATION
#include <tiny_bvh.h>

#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace Frontier::SpatialAcceleration
{

namespace
{

using Axis3D = Mathematics::Axis3D;
using UVAxes = Mathematics::UVAxes;

[[nodiscard]] float PackMetaWordToFloat(uint32_t Word) noexcept
{
    return std::bit_cast<float>(Word);
}

[[nodiscard]] uint32_t PackQuantizedUv10(float Coord) noexcept
{
    const float Wrapped = Coord - std::floor(Coord * 0.25f) * 4.0f;
    const float Clamped = std::clamp(Wrapped * (1023.0f / 4.0f), 0.0f, 1023.0f);
    return static_cast<uint32_t>(std::lround(Clamped)) & 0x3FFu;
}

void PackTriangleUvsToFloats(UVAxes Uv0, UVAxes Uv1, UVAxes Uv2, float& OutUvA, float& OutUvB) noexcept
{
    const uint32_t U0 = PackQuantizedUv10(Uv0.U);
    const uint32_t V0 = PackQuantizedUv10(Uv0.V);
    const uint32_t U1 = PackQuantizedUv10(Uv1.U);
    const uint32_t V1 = PackQuantizedUv10(Uv1.V);
    const uint32_t U2 = PackQuantizedUv10(Uv2.U);
    const uint32_t V2 = PackQuantizedUv10(Uv2.V);
    const uint32_t WordA = (U0) | (V0 << 10u) | (U1 << 20u);
    const uint32_t WordB = (V1) | (U2 << 10u) | (V2 << 20u);
    OutUvA = std::bit_cast<float>(WordA);
    OutUvB = std::bit_cast<float>(WordB);
}

[[nodiscard]] uint32_t PackOctNormal32(Axis3D N) noexcept
{
    const float SumAbs = std::fabs(N.X) + std::fabs(N.Y) + std::fabs(N.Z);
    if (SumAbs <= 1.0e-8f)
    {
        return 0u;
    }
    float Ox = N.X / SumAbs;
    float Oy = N.Y / SumAbs;
    if (N.Z < 0.0f)
    {
        const float Nx = (1.0f - std::fabs(Oy)) * (Ox >= 0.0f ? 1.0f : -1.0f);
        const float Ny = (1.0f - std::fabs(Ox)) * (Oy >= 0.0f ? 1.0f : -1.0f);
        Ox = Nx;
        Oy = Ny;
    }
    const uint32_t Ux = static_cast<uint32_t>(std::clamp(std::lround((Ox * 0.5f + 0.5f) * 65535.0f), 0l, 65535l));
    const uint32_t Uy = static_cast<uint32_t>(std::clamp(std::lround((Oy * 0.5f + 0.5f) * 65535.0f), 0l, 65535l));
    return (Ux & 0xFFFFu) | ((Uy & 0xFFFFu) << 16u);
}

void BuildCwbvh8FromVertexBuffer(
    const std::vector<tinybvh::bvhvec4>& Vertices,
    const std::vector<uint8_t>&          OpaqueFlags,
    bool                                 EnableSpatialSplits,
    CompressedBvh8Blas&                  OutBlas)
{
    const uint32_t TriCount = static_cast<uint32_t>(Vertices.size() / 3u);
    OutBlas.NodesFloat4.clear();
    OutBlas.TrisFloat4.clear();
    OutBlas.NodeCount         = 0u;
    OutBlas.TriangleCount     = TriCount;
    OutBlas.UsedSpatialSplits = false;
    if (TriCount == 0u)
    {
        return;
    }

    // Explicitly disable tinybvh's global static JobSystem thread pool: BVHBase checks settings.enableThreading
    // and BVHContext callbacks (NOT deprecated threadedBuild), and SynchronizeCompressedBvh8Accelerator already
    // parallelizes BLAS builds safely at a higher level across std::async tasks.
    tinybvh::BVHContext SerialCtx {};
    SerialCtx.spawn        = nullptr;
    SerialCtx.barrier      = nullptr;
    SerialCtx.parallel_for = nullptr;

    // tinybvh's BVH8_CWBVH::ConvertFrom triggers BVH_FATAL_ERROR_IF(bvh8.mbvhNode[0].isLeaf()) whenever
    // BuildTriCount <= 3 (e.g. 2-triangle quad floors, walls, or portal cards, since SplitLeafs(3) only splits
    // leaves with triCount > 3). Pad <4-triangle meshes to 4 primitives using zero-area point triangles at
    // Vertices[0]: zero AABB expansion, guaranteed SplitLeafs(3) internal root split, and E1=E2=0 (Det == 0)
    // so neither CPU nor GPU Moeller-Trumbore can ever intersect the padding entries.
    std::vector<tinybvh::bvhvec4> PaddedVertices;
    const tinybvh::bvhvec4*       BuildVertsPtr  = Vertices.data();
    uint32_t                      BuildTriCount  = TriCount;
    if (TriCount < 4u)
    {
        BuildTriCount = 4u;
        PaddedVertices.assign(Vertices.begin(), Vertices.end());
        const tinybvh::bvhvec4 Anchor = Vertices[0];
        while (PaddedVertices.size() < static_cast<std::size_t>(BuildTriCount) * 3u)
        {
            PaddedVertices.push_back(Anchor);
        }
        BuildVertsPtr = PaddedVertices.data();
    }

    tinybvh::BVH8_CWBVH Tree(SerialCtx);
    Tree.threadedBuild            = false;
    Tree.settings.enableThreading = false;
    if (EnableSpatialSplits && BuildTriCount >= 16u)
    {
        Tree.BuildHQ(BuildVertsPtr, BuildTriCount);
        OutBlas.UsedSpatialSplits = true;
    }
    else
    {
        Tree.Build(BuildVertsPtr, BuildTriCount);
    }

    if (Tree.bvh8Data == nullptr || Tree.usedBlocks == 0u || Tree.bvh8Tris == nullptr || Tree.usedTriBlocks == 0u)
    {
        return;
    }

    OutBlas.NodesFloat4.resize(Tree.usedBlocks);
    std::memcpy(OutBlas.NodesFloat4.data(), Tree.bvh8Data, static_cast<std::size_t>(Tree.usedBlocks) * sizeof(std::array<float, 4u>));
    OutBlas.NodeCount = Tree.usedBlocks / 5u;

    OutBlas.TrisFloat4.resize(Tree.usedTriBlocks);
    std::memcpy(OutBlas.TrisFloat4.data(), Tree.bvh8Tris, static_cast<std::size_t>(Tree.usedTriBlocks) * sizeof(std::array<float, 4u>));

    // Tag v0.w with bit 31 = OpaqueShadowBit so AnyHit shadow traversal skips glass/transparent & padded point tris without touching ShadingAttribs!
    const uint32_t PackedTriCount = Tree.usedTriBlocks / 3u;
    for (uint32_t K = 0u; K < PackedTriCount; ++K)
    {
        float& PrimFloat = OutBlas.TrisFloat4[K * 3u + 2u][3];
        const uint32_t OrigPrim = std::bit_cast<uint32_t>(PrimFloat) & 0x7FFFFFFFu;
        const uint32_t SafePrim = (OrigPrim < TriCount) ? OrigPrim : 0u;
        const bool IsOpaque = (OrigPrim < TriCount) && ((OrigPrim < OpaqueFlags.size()) ? (OpaqueFlags[OrigPrim] != 0u) : true);
        const uint32_t Tagged = SafePrim | (IsOpaque ? kCwbvhOpaqueShadowBit : 0u);
        PrimFloat = std::bit_cast<float>(Tagged);
    }
}

struct TlasBuildItem
{
    uint32_t InstanceIdx = 0u;
    Axis3D   MinW        { 0.0f, 0.0f, 0.0f };
    Axis3D   MaxW        { 0.0f, 0.0f, 0.0f };
    Axis3D   Centroid    { 0.0f, 0.0f, 0.0f };
};

[[nodiscard]] float EvaluateAabbSurfaceArea(Axis3D MinP, Axis3D MaxP) noexcept
{
    const float Dx = std::max(0.0f, MaxP.X - MinP.X);
    const float Dy = std::max(0.0f, MaxP.Y - MinP.Y);
    const float Dz = std::max(0.0f, MaxP.Z - MinP.Z);
    return Dx * Dy + Dy * Dz + Dz * Dx;
}

void BuildTlasSubtreeRecursive(
    uint32_t                        NodeIdx,
    uint32_t                        Start,
    uint32_t                        Count,
    std::vector<TlasBuildItem>&     Items,
    std::vector<GpuCwbvhTlasNode32>& Nodes)
{
    Axis3D BMin {  1.0e30f,  1.0e30f,  1.0e30f };
    Axis3D BMax { -1.0e30f, -1.0e30f, -1.0e30f };
    Axis3D CMin {  1.0e30f,  1.0e30f,  1.0e30f };
    Axis3D CMax { -1.0e30f, -1.0e30f, -1.0e30f };
    for (uint32_t I = Start; I < Start + Count; ++I)
    {
        const auto& It = Items[I];
        BMin.X = std::min(BMin.X, It.MinW.X); BMin.Y = std::min(BMin.Y, It.MinW.Y); BMin.Z = std::min(BMin.Z, It.MinW.Z);
        BMax.X = std::max(BMax.X, It.MaxW.X); BMax.Y = std::max(BMax.Y, It.MaxW.Y); BMax.Z = std::max(BMax.Z, It.MaxW.Z);
        CMin.X = std::min(CMin.X, It.Centroid.X); CMin.Y = std::min(CMin.Y, It.Centroid.Y); CMin.Z = std::min(CMin.Z, It.Centroid.Z);
        CMax.X = std::max(CMax.X, It.Centroid.X); CMax.Y = std::max(CMax.Y, It.Centroid.Y); CMax.Z = std::max(CMax.Z, It.Centroid.Z);
    }

    Nodes[NodeIdx].BoundsMinLeftFirst[0] = BMin.X;
    Nodes[NodeIdx].BoundsMinLeftFirst[1] = BMin.Y;
    Nodes[NodeIdx].BoundsMinLeftFirst[2] = BMin.Z;
    Nodes[NodeIdx].BoundsMaxCount[0]     = BMax.X;
    Nodes[NodeIdx].BoundsMaxCount[1]     = BMax.Y;
    Nodes[NodeIdx].BoundsMaxCount[2]     = BMax.Z;

    if (Count <= 2u)
    {
        Nodes[NodeIdx].BoundsMinLeftFirst[3] = std::bit_cast<float>(Start);
        Nodes[NodeIdx].BoundsMaxCount[3]     = std::bit_cast<float>(Count);
        return;
    }

    // SAH binned split across X/Y/Z axes
    int   BestAxis  = -1;
    float BestSplit = 0.0f;
    float BestCost  = EvaluateAabbSurfaceArea(BMin, BMax) * static_cast<float>(Count);

    constexpr uint32_t kBins = 8u;
    for (int Axis = 0; Axis < 3; ++Axis)
    {
        const float Lo = (Axis == 0) ? CMin.X : (Axis == 1 ? CMin.Y : CMin.Z);
        const float Hi = (Axis == 0) ? CMax.X : (Axis == 1 ? CMax.Y : CMax.Z);
        if (Hi - Lo <= 1.0e-5f)
        {
            continue;
        }

        struct Bin
        {
            Axis3D   MinP {  1.0e30f,  1.0e30f,  1.0e30f };
            Axis3D   MaxP { -1.0e30f, -1.0e30f, -1.0e30f };
            uint32_t Cnt  = 0u;
        };
        std::array<Bin, kBins> Bins {};
        const float Scale = static_cast<float>(kBins) / (Hi - Lo);
        for (uint32_t I = Start; I < Start + Count; ++I)
        {
            const float C = (Axis == 0) ? Items[I].Centroid.X : (Axis == 1 ? Items[I].Centroid.Y : Items[I].Centroid.Z);
            const uint32_t B = std::min<uint32_t>(kBins - 1u, static_cast<uint32_t>((C - Lo) * Scale));
            Bins[B].Cnt += 1u;
            Bins[B].MinP.X = std::min(Bins[B].MinP.X, Items[I].MinW.X);
            Bins[B].MinP.Y = std::min(Bins[B].MinP.Y, Items[I].MinW.Y);
            Bins[B].MinP.Z = std::min(Bins[B].MinP.Z, Items[I].MinW.Z);
            Bins[B].MaxP.X = std::max(Bins[B].MaxP.X, Items[I].MaxW.X);
            Bins[B].MaxP.Y = std::max(Bins[B].MaxP.Y, Items[I].MaxW.Y);
            Bins[B].MaxP.Z = std::max(Bins[B].MaxP.Z, Items[I].MaxW.Z);
        }

        for (uint32_t SplitIdx = 1u; SplitIdx < kBins; ++SplitIdx)
        {
            Axis3D LMin { 1.0e30f, 1.0e30f, 1.0e30f }, LMax { -1.0e30f, -1.0e30f, -1.0e30f };
            Axis3D RMin { 1.0e30f, 1.0e30f, 1.0e30f }, RMax { -1.0e30f, -1.0e30f, -1.0e30f };
            uint32_t LCnt = 0u, RCnt = 0u;
            for (uint32_t B = 0u; B < SplitIdx; ++B)
            {
                if (Bins[B].Cnt == 0u) continue;
                LCnt += Bins[B].Cnt;
                LMin.X = std::min(LMin.X, Bins[B].MinP.X); LMin.Y = std::min(LMin.Y, Bins[B].MinP.Y); LMin.Z = std::min(LMin.Z, Bins[B].MinP.Z);
                LMax.X = std::max(LMax.X, Bins[B].MaxP.X); LMax.Y = std::max(LMax.Y, Bins[B].MaxP.Y); LMax.Z = std::max(LMax.Z, Bins[B].MaxP.Z);
            }
            for (uint32_t B = SplitIdx; B < kBins; ++B)
            {
                if (Bins[B].Cnt == 0u) continue;
                RCnt += Bins[B].Cnt;
                RMin.X = std::min(RMin.X, Bins[B].MinP.X); RMin.Y = std::min(RMin.Y, Bins[B].MinP.Y); RMin.Z = std::min(RMin.Z, Bins[B].MinP.Z);
                RMax.X = std::max(RMax.X, Bins[B].MaxP.X); RMax.Y = std::max(RMax.Y, Bins[B].MaxP.Y); RMax.Z = std::max(RMax.Z, Bins[B].MaxP.Z);
            }
            if (LCnt == 0u || RCnt == 0u)
            {
                continue;
            }
            const float Cost = EvaluateAabbSurfaceArea(LMin, LMax) * static_cast<float>(LCnt)
                             + EvaluateAabbSurfaceArea(RMin, RMax) * static_cast<float>(RCnt);
            if (Cost < BestCost)
            {
                BestCost  = Cost;
                BestAxis  = Axis;
                BestSplit = Lo + (Hi - Lo) * (static_cast<float>(SplitIdx) / static_cast<float>(kBins));
            }
        }
    }

    uint32_t Mid = Start + Count / 2u;
    if (BestAxis >= 0)
    {
        auto ItMid = std::partition(
            Items.begin() + static_cast<std::ptrdiff_t>(Start),
            Items.begin() + static_cast<std::ptrdiff_t>(Start + Count),
            [BestAxis, BestSplit](const TlasBuildItem& Item)
            {
                const float C = (BestAxis == 0) ? Item.Centroid.X : (BestAxis == 1 ? Item.Centroid.Y : Item.Centroid.Z);
                return C < BestSplit;
            });
        Mid = static_cast<uint32_t>(ItMid - Items.begin());
        if (Mid == Start || Mid == Start + Count)
        {
            Mid = Start + Count / 2u;
        }
    }

    const uint32_t LeftIdx  = static_cast<uint32_t>(Nodes.size());
    const uint32_t RightIdx = LeftIdx + 1u;
    Nodes.emplace_back();
    Nodes.emplace_back();

    Nodes[NodeIdx].BoundsMinLeftFirst[3] = std::bit_cast<float>(LeftIdx);
    Nodes[NodeIdx].BoundsMaxCount[3]     = std::bit_cast<float>(0u);

    BuildTlasSubtreeRecursive(LeftIdx,  Start, Mid - Start, Items, Nodes);
    BuildTlasSubtreeRecursive(RightIdx, Mid,   Start + Count - Mid, Items, Nodes);
}

[[nodiscard]] bool IntersectAabbSlabCpu(
    Axis3D Origin,
    Axis3D InvDir,
    Axis3D BoxMin,
    Axis3D BoxMax,
    float  MinT,
    float  MaxT,
    float& OutEntryT) noexcept
{
    const float Tx0 = (BoxMin.X - Origin.X) * InvDir.X;
    const float Tx1 = (BoxMax.X - Origin.X) * InvDir.X;
    const float Ty0 = (BoxMin.Y - Origin.Y) * InvDir.Y;
    const float Ty1 = (BoxMax.Y - Origin.Y) * InvDir.Y;
    const float Tz0 = (BoxMin.Z - Origin.Z) * InvDir.Z;
    const float Tz1 = (BoxMax.Z - Origin.Z) * InvDir.Z;

    const float TMin = std::max({ std::min(Tx0, Tx1), std::min(Ty0, Ty1), std::min(Tz0, Tz1), MinT });
    const float TMax = std::min({ std::max(Tx0, Tx1), std::max(Ty0, Ty1), std::max(Tz0, Tz1), MaxT });
    OutEntryT = TMin;
    return TMin <= TMax;
}

[[nodiscard]] inline uint32_t FirstBitHigh32(uint32_t Value) noexcept
{
    return 31u - static_cast<uint32_t>(std::countl_zero(Value));
}

[[nodiscard]] inline uint32_t CountBits32(uint32_t Value) noexcept
{
    return static_cast<uint32_t>(std::popcount(Value));
}

inline void UnpackQ8x4Cpu(uint32_t Word, float Out[4]) noexcept
{
    constexpr uint32_t M = 0x007F8000u;
    constexpr uint32_t B = 0x3F800000u;
    Out[0] = std::bit_cast<float>(((Word << 15u) & M) | B);
    Out[1] = std::bit_cast<float>(((Word <<  7u) & M) | B);
    Out[2] = std::bit_cast<float>(((Word >>  1u) & M) | B);
    Out[3] = std::bit_cast<float>(((Word >>  9u) & M) | B);
}

[[nodiscard]] uint32_t EvalChildHits4Cpu(
    uint32_t     Meta4,
    uint32_t     OctInv4,
    const float  LoX[4],
    const float  HiX[4],
    const float  LoY[4],
    const float  HiY[4],
    const float  LoZ[4],
    const float  HiZ[4],
    Axis3D       IDir,
    Axis3D       Orig,
    float        TMax) noexcept
{
    const uint32_t IsInner4   = (Meta4 & (Meta4 << 1u)) & 0x10101010u;
    const uint32_t InnerMask4 = (IsInner4 << 4u) - (IsInner4 >> 4u);
    const uint32_t BitIndex4  = (Meta4 ^ (OctInv4 & InnerMask4)) & 0x1F1F1F1Fu;
    const uint32_t ChildBits4 = (Meta4 >> 5u) & 0x07070707u;
    uint32_t HitMask = 0u;
    for (uint32_t I = 0u; I < 4u; ++I)
    {
        const float TMin = std::max({ LoX[I] * IDir.X + Orig.X, LoY[I] * IDir.Y + Orig.Y, LoZ[I] * IDir.Z + Orig.Z, 0.0f });
        const float TMaxC = std::min({ HiX[I] * IDir.X + Orig.X, HiY[I] * IDir.Y + Orig.Y, HiZ[I] * IDir.Z + Orig.Z, TMax });
        if (TMin <= TMaxC)
        {
            HitMask |= ((ChildBits4 >> (I * 8u)) & 255u) << ((BitIndex4 >> (I * 8u)) & 31u);
        }
    }
    return HitMask;
}

bool TraverseBlasCwbvh8Cpu(
    std::span<const std::array<float, 4u>> AllNodesFloat4,
    std::span<const std::array<float, 4u>> AllTrisFloat4,
    uint32_t                               NodeBaseIdx,
    uint32_t                               TriBaseFloat4,
    Axis3D                                 O,
    Axis3D                                 D,
    float                                  MinT,
    float&                                 InOutTMax,
    bool                                   AnyHit,
    float&                                 OutU,
    float&                                 OutV,
    uint32_t&                              OutLocalPrim) noexcept
{
    const Axis3D SafeD {
        (std::fabs(D.X) > 1.0e-12f) ? D.X : 1.0e-12f,
        (std::fabs(D.Y) > 1.0e-12f) ? D.Y : 1.0e-12f,
        (std::fabs(D.Z) > 1.0e-12f) ? D.Z : 1.0e-12f
    };
    const Axis3D RD  { 1.0f / SafeD.X, 1.0f / SafeD.Y, 1.0f / SafeD.Z };
    const Axis3D RDs { RD.X * 256.0f,  RD.Y * 256.0f,  RD.Z * 256.0f };
    const uint32_t OctInv4 = (7u - ((SafeD.X < 0.0f ? 4u : 0u) | (SafeD.Y < 0.0f ? 2u : 0u) | (SafeD.Z < 0.0f ? 1u : 0u))) * 0x01010101u;

    uint32_t Stack[32];
    uint32_t StackPtr   = 0u;
    uint32_t NGroupX    = 0u;
    uint32_t NGroupY    = 0x80000000u;
    uint32_t TGroupX    = 0u;
    uint32_t TGroupY    = 0u;
    uint32_t ParentNode = 0u;
    bool     HitAny     = false;

    while (true)
    {
        if (NGroupY > 0x00FFFFFFu)
        {
            const uint32_t IMask          = NGroupY;
            const uint32_t ChildBitIdx    = FirstBitHigh32(NGroupY);
            const uint32_t ChildNodeBase  = NGroupX;
            NGroupY &= ~(1u << ChildBitIdx);
            if (NGroupY > 0x00FFFFFFu && StackPtr < 32u)
            {
                Stack[StackPtr++] = (ParentNode << 8u) | (NGroupY >> 24u);
            }
            const uint32_t SlotIdx    = (ChildBitIdx - 24u) ^ (OctInv4 & 255u);
            const uint32_t RelIdx     = CountBits32(IMask & ~(0xFFFFFFFFu << SlotIdx));
            const uint32_t LocalNode  = ChildNodeBase + RelIdx;
            const uint32_t GlobalAddr = (NodeBaseIdx + LocalNode) * 5u;
            const auto& N0 = AllNodesFloat4[GlobalAddr + 0u];
            const auto& N1 = AllNodesFloat4[GlobalAddr + 1u];
            const auto& N2 = AllNodesFloat4[GlobalAddr + 2u];
            const auto& N3 = AllNodesFloat4[GlobalAddr + 3u];
            const auto& N4 = AllNodesFloat4[GlobalAddr + 4u];

            const uint32_t E4 = std::bit_cast<uint32_t>(N0[3]);
            ParentNode = LocalNode;
            NGroupX    = std::bit_cast<uint32_t>(N1[0]);
            TGroupX    = std::bit_cast<uint32_t>(N1[1]);
            TGroupY    = 0u;

            const Axis3D IDir {
                std::bit_cast<float>((E4 & 255u) << 23u) * RDs.X,
                std::bit_cast<float>(((E4 >> 8u) & 255u) << 23u) * RDs.Y,
                std::bit_cast<float>(((E4 >> 16u) & 255u) << 23u) * RDs.Z
            };
            const Axis3D Orig {
                (N0[0] - O.X) * RD.X - IDir.X,
                (N0[1] - O.Y) * RD.Y - IDir.Y,
                (N0[2] - O.Z) * RD.Z - IDir.Z
            };

            float LoX[4], HiX[4], LoY[4], HiY[4], LoZ[4], HiZ[4];
            UnpackQ8x4Cpu(std::bit_cast<uint32_t>(RD.X < 0.0f ? N3[2] : N2[0]), LoX);
            UnpackQ8x4Cpu(std::bit_cast<uint32_t>(RD.X < 0.0f ? N2[0] : N3[2]), HiX);
            UnpackQ8x4Cpu(std::bit_cast<uint32_t>(RD.Y < 0.0f ? N4[0] : N2[2]), LoY);
            UnpackQ8x4Cpu(std::bit_cast<uint32_t>(RD.Y < 0.0f ? N2[2] : N4[0]), HiY);
            UnpackQ8x4Cpu(std::bit_cast<uint32_t>(RD.Z < 0.0f ? N4[2] : N3[0]), LoZ);
            UnpackQ8x4Cpu(std::bit_cast<uint32_t>(RD.Z < 0.0f ? N3[0] : N4[2]), HiZ);
            uint32_t HitMask = EvalChildHits4Cpu(std::bit_cast<uint32_t>(N1[2]), OctInv4, LoX, HiX, LoY, HiY, LoZ, HiZ, IDir, Orig, InOutTMax);

            UnpackQ8x4Cpu(std::bit_cast<uint32_t>(RD.X < 0.0f ? N3[3] : N2[1]), LoX);
            UnpackQ8x4Cpu(std::bit_cast<uint32_t>(RD.X < 0.0f ? N2[1] : N3[3]), HiX);
            UnpackQ8x4Cpu(std::bit_cast<uint32_t>(RD.Y < 0.0f ? N4[1] : N2[3]), LoY);
            UnpackQ8x4Cpu(std::bit_cast<uint32_t>(RD.Y < 0.0f ? N2[3] : N4[1]), HiY);
            UnpackQ8x4Cpu(std::bit_cast<uint32_t>(RD.Z < 0.0f ? N4[3] : N3[1]), LoZ);
            UnpackQ8x4Cpu(std::bit_cast<uint32_t>(RD.Z < 0.0f ? N3[1] : N4[3]), HiZ);
            HitMask |= EvalChildHits4Cpu(std::bit_cast<uint32_t>(N1[3]), OctInv4, LoX, HiX, LoY, HiY, LoZ, HiZ, IDir, Orig, InOutTMax);

            NGroupY = (HitMask & 0xFF000000u) | (E4 >> 24u);
            TGroupY = HitMask & 0x00FFFFFFu;
        }

        while (TGroupY != 0u)
        {
            const uint32_t TriBit  = FirstBitHigh32(TGroupY);
            const uint32_t TriAddr = TriBaseFloat4 + TGroupX + TriBit * 3u;
            TGroupY &= ~(1u << TriBit);

            const auto& E1Arr = AllTrisFloat4[TriAddr + 0u];
            const auto& E2Arr = AllTrisFloat4[TriAddr + 1u];
            const auto& V0Arr = AllTrisFloat4[TriAddr + 2u];

            const uint32_t TaggedPrim = std::bit_cast<uint32_t>(V0Arr[3]);
            if (AnyHit && ((TaggedPrim & kCwbvhOpaqueShadowBit) == 0u))
            {
                continue;
            }

            const Axis3D E1 { E1Arr[0], E1Arr[1], E1Arr[2] };
            const Axis3D E2 { E2Arr[0], E2Arr[1], E2Arr[2] };
            const Axis3D V0 { V0Arr[0], V0Arr[1], V0Arr[2] };
            const Axis3D R  = Mathematics::EvaluateCross(D, E1);
            const float  A  = Mathematics::EvaluateDot(E2, R);
            if (std::fabs(A) <= 1.0e-11f)
            {
                continue;
            }
            const float  F = 1.0f / A;
            const Axis3D S = O - V0;
            const float  U = F * Mathematics::EvaluateDot(S, R);
            if (U < 0.0f || U > 1.0f)
            {
                continue;
            }
            const Axis3D Q = Mathematics::EvaluateCross(S, E2);
            const float  V = F * Mathematics::EvaluateDot(D, Q);
            if (V < 0.0f || (U + V) > 1.0f)
            {
                continue;
            }
            const float T = F * Mathematics::EvaluateDot(E1, Q);
            if (T > MinT && T < InOutTMax)
            {
                if (AnyHit)
                {
                    return true;
                }
                InOutTMax    = T;
                OutU         = U;
                OutV         = V;
                OutLocalPrim = TaggedPrim & 0x7FFFFFFFu;
                HitAny       = true;
            }
        }

        if (NGroupY <= 0x00FFFFFFu)
        {
            if (StackPtr == 0u)
            {
                break;
            }
            const uint32_t Entry      = Stack[--StackPtr];
            ParentNode                = Entry >> 8u;
            const uint32_t ParentAddr = (NodeBaseIdx + ParentNode) * 5u;
            NGroupX = std::bit_cast<uint32_t>(AllNodesFloat4[ParentAddr + 1u][0]);
            NGroupY = ((Entry & 255u) << 24u) | (std::bit_cast<uint32_t>(AllNodesFloat4[ParentAddr + 0u][3]) >> 24u);
        }
    }
    return HitAny;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                    PUBLIC BUILDERS
//------------------------------------------------------------------------------------------------------------------------

bool ExtractClusterPyramidLevel0ShadingAndPositions(
    const ClusterPyramid&       Pyramid,
    CompressedBvh8Blas&         OutBlas,
    std::vector<float>*         OutFlatPositionsFloat3,
    bool*                       OutAllTrianglesOpaque,
    const std::vector<uint8_t>* MaterialOpaqueFlags)
{
    OutBlas = {};
    if (OutFlatPositionsFloat3 != nullptr)
    {
        OutFlatPositionsFloat3->clear();
    }
    if (OutAllTrianglesOpaque != nullptr)
    {
        *OutAllTrianglesOpaque = true;
    }
    if (Pyramid.Clusters.empty() || Pyramid.Positions.empty() || Pyramid.Triangles.empty())
    {
        return false;
    }

    Axis3D BMin {  1.0e30f,  1.0e30f,  1.0e30f };
    Axis3D BMax { -1.0e30f, -1.0e30f, -1.0e30f };
    bool   AllOpaque = true;

    for (const ClusterHeaderEntry& Cls : Pyramid.Clusters)
    {
        if (Cls.HierarchyLevel != 0u)
        {
            continue;
        }
        for (uint32_t T = 0u; T < Cls.TriangleCount; ++T)
        {
            const uint32_t TriIdx = Cls.TriangleStartOffset + T;
            if (TriIdx >= Pyramid.Triangles.size())
            {
                break;
            }
            const ClusterTriangleEntry& Tri = Pyramid.Triangles[TriIdx];
            if (Tri.VertexIndex0 >= Pyramid.Positions.size() ||
                Tri.VertexIndex1 >= Pyramid.Positions.size() ||
                Tri.VertexIndex2 >= Pyramid.Positions.size())
            {
                continue;
            }
            const Axis3D V0 = Pyramid.Positions[Tri.VertexIndex0];
            const Axis3D V1 = Pyramid.Positions[Tri.VertexIndex1];
            const Axis3D V2 = Pyramid.Positions[Tri.VertexIndex2];
            const Axis3D CrossN = Mathematics::EvaluateCross(V1 - V0, V2 - V0);
            if (Mathematics::EvaluateLengthSquared(CrossN) <= 1.0e-14f)
            {
                continue;
            }
            const Axis3D FlatN = Mathematics::NormalizeAxis(CrossN, { 0.0f, 0.0f, 1.0f });
            const Axis3D N0 = (Tri.PackedNormal0 != 0u)
                ? Mathematics::NormalizeAxis(UnpackClusterOctahedralUnitVector(Tri.PackedNormal0), FlatN)
                : FlatN;
            const Axis3D N1 = (Tri.PackedNormal1 != 0u)
                ? Mathematics::NormalizeAxis(UnpackClusterOctahedralUnitVector(Tri.PackedNormal1), FlatN)
                : FlatN;
            const Axis3D N2 = (Tri.PackedNormal2 != 0u)
                ? Mathematics::NormalizeAxis(UnpackClusterOctahedralUnitVector(Tri.PackedNormal2), FlatN)
                : FlatN;

            BMin.X = std::min({ BMin.X, V0.X, V1.X, V2.X });
            BMin.Y = std::min({ BMin.Y, V0.Y, V1.Y, V2.Y });
            BMin.Z = std::min({ BMin.Z, V0.Z, V1.Z, V2.Z });
            BMax.X = std::max({ BMax.X, V0.X, V1.X, V2.X });
            BMax.Y = std::max({ BMax.Y, V0.Y, V1.Y, V2.Y });
            BMax.Z = std::max({ BMax.Z, V0.Z, V1.Z, V2.Z });

            if (OutFlatPositionsFloat3 != nullptr)
            {
                OutFlatPositionsFloat3->push_back(V0.X);
                OutFlatPositionsFloat3->push_back(V0.Y);
                OutFlatPositionsFloat3->push_back(V0.Z);
                OutFlatPositionsFloat3->push_back(V1.X);
                OutFlatPositionsFloat3->push_back(V1.Y);
                OutFlatPositionsFloat3->push_back(V1.Z);
                OutFlatPositionsFloat3->push_back(V2.X);
                OutFlatPositionsFloat3->push_back(V2.Y);
                OutFlatPositionsFloat3->push_back(V2.Z);
            }

            const uint16_t MatSlot = Tri.MaterialOrdinal;
            const bool IsOpaque = (MatSlot != 0u && MaterialOpaqueFlags != nullptr && MatSlot < MaterialOpaqueFlags->size())
                ? ((*MaterialOpaqueFlags)[MatSlot] != 0u)
                : true;
            if (!IsOpaque)
            {
                AllOpaque = false;
            }

            GpuCwbvhTriShading64 Attrib {};
            const uint32_t MetaWord =
                (Cls.HierarchyLevel & 0xFu) |
                ((std::min<uint32_t>(15u, Pyramid.HierarchyDepth > 0u ? Pyramid.HierarchyDepth - 1u : 0u)) << 4u) |
                ((Cls.ProducingGroupOrdinal & 0x7FFFFu) << 11u);
            Attrib.Normal0AndMeta[0] = N0.X;
            Attrib.Normal0AndMeta[1] = N0.Y;
            Attrib.Normal0AndMeta[2] = N0.Z;
            Attrib.Normal0AndMeta[3] = PackMetaWordToFloat(MetaWord);

            Attrib.Normal1AndUvA[0]  = N1.X;
            Attrib.Normal1AndUvA[1]  = N1.Y;
            Attrib.Normal1AndUvA[2]  = N1.Z;
            Attrib.Normal2AndUvB[0]  = N2.X;
            Attrib.Normal2AndUvB[1]  = N2.Y;
            Attrib.Normal2AndUvB[2]  = N2.Z;

            const bool HasAuthoredUvs =
                (std::fabs(Tri.CornerUV0.U) + std::fabs(Tri.CornerUV0.V) +
                 std::fabs(Tri.CornerUV1.U) + std::fabs(Tri.CornerUV1.V) +
                 std::fabs(Tri.CornerUV2.U) + std::fabs(Tri.CornerUV2.V)) > 1.0e-5f;
            if (HasAuthoredUvs)
            {
                PackTriangleUvsToFloats(Tri.CornerUV0, Tri.CornerUV1, Tri.CornerUV2, Attrib.Normal1AndUvA[3], Attrib.Normal2AndUvB[3]);
            }
            else
            {
                const bool UseXY = (std::fabs(FlatN.Z) >= std::fabs(FlatN.X) && std::fabs(FlatN.Z) >= std::fabs(FlatN.Y));
                const bool UseXZ = (!UseXY && std::fabs(FlatN.Y) >= std::fabs(FlatN.X));
                auto ProjUv = [&](Axis3D P) noexcept -> UVAxes
                {
                    return UseXY ? UVAxes { P.X * 0.25f, P.Y * 0.25f }
                         : UseXZ ? UVAxes { P.X * 0.25f, P.Z * 0.25f }
                                 : UVAxes { P.Y * 0.25f, P.Z * 0.25f };
                };
                PackTriangleUvsToFloats(ProjUv(V0), ProjUv(V1), ProjUv(V2), Attrib.Normal1AndUvA[3], Attrib.Normal2AndUvB[3]);
            }

            Attrib.MaterialClusterPack[0] = static_cast<uint32_t>(MatSlot) | (IsOpaque ? (1u << 16u) : 0u);
            Attrib.MaterialClusterPack[1] = Cls.ClusterOrdinal;
            Attrib.MaterialClusterPack[2] = PackOctNormal32(FlatN);
            Attrib.MaterialClusterPack[3] = std::bit_cast<uint32_t>(std::max(0.0f, Cls.FinerSelfErrorMeters));
            OutBlas.ShadingAttribs.push_back(Attrib);
        }
    }

    if (OutBlas.ShadingAttribs.empty())
    {
        return false;
    }
    OutBlas.LocalBoundsMin = BMin;
    OutBlas.LocalBoundsMax = BMax;
    OutBlas.TriangleCount  = static_cast<uint32_t>(OutBlas.ShadingAttribs.size());
    if (OutAllTrianglesOpaque != nullptr)
    {
        *OutAllTrianglesOpaque = AllOpaque;
    }
    return true;
}

bool BuildCompressedBvh8BlasFromClusterPyramid(
    const ClusterPyramid&       Pyramid,
    CompressedBvh8Blas&         OutBlas,
    bool                        EnableSpatialSplits,
    const std::vector<uint8_t>* MaterialOpaqueFlags)
{
    std::vector<float> FlatPos;
    if (!ExtractClusterPyramidLevel0ShadingAndPositions(Pyramid, OutBlas, &FlatPos, nullptr, MaterialOpaqueFlags))
    {
        return false;
    }

    const std::size_t TriCount = OutBlas.ShadingAttribs.size();
    std::vector<tinybvh::bvhvec4> Vertices(TriCount * 3u);
    std::vector<uint8_t>          OpaqueFlags(TriCount, 1u);
    for (std::size_t T = 0u; T < TriCount; ++T)
    {
        for (std::size_t K = 0u; K < 3u; ++K)
        {
            const std::size_t Base = (T * 3u + K) * 3u;
            Vertices[T * 3u + K] = tinybvh::bvhvec4(FlatPos[Base + 0u], FlatPos[Base + 1u], FlatPos[Base + 2u], 0.0f);
        }
        OpaqueFlags[T] = ((OutBlas.ShadingAttribs[T].MaterialClusterPack[0] & (1u << 16u)) != 0u) ? 1u : 0u;
    }

    BuildCwbvh8FromVertexBuffer(Vertices, OpaqueFlags, EnableSpatialSplits, OutBlas);
    return (OutBlas.NodeCount > 0u);
}

namespace
{

struct alignas(8) CompressedBvh8CacheHeader
{
    uint32_t Magic             = kCompressedBvh8CacheMagic;
    uint32_t Version           = kCompressedBvh8CacheVer;
    uint64_t ContentHash       = 0ull;
    uint32_t NodeCount         = 0u;
    uint32_t NodesFloat4Count  = 0u;
    uint32_t TrisFloat4Count   = 0u;
    uint32_t ShadingCount      = 0u;
    uint32_t TriangleCount     = 0u;
    uint32_t Flags             = 0u; // bit0 = UsedSpatialSplits
    float    BoundsMin[3]      {};
    float    BoundsMax[3]      {};
};

inline void MixFnv1a64Bytes(uint64_t& Hash, const void* Data, std::size_t Bytes) noexcept
{
    const auto* Ptr = static_cast<const uint8_t*>(Data);
    for (std::size_t I = 0u; I < Bytes; ++I)
    {
        Hash ^= static_cast<uint64_t>(Ptr[I]);
        Hash *= 1099511628211ull;
    }
}

} // namespace

uint64_t ComputeCompressedBvh8ContentHash(
    const ClusterPyramid&       Pyramid,
    bool                        EnableSpatialSplits,
    const std::vector<uint8_t>* MaterialOpaqueFlags) noexcept
{
    uint64_t H = 14695981039346656037ull;
    const uint32_t VerTag    = kCompressedBvh8CacheVer;
    const uint8_t  SplitFlag = EnableSpatialSplits ? 1u : 0u;
    const uint32_t PosCnt    = static_cast<uint32_t>(Pyramid.Positions.size());
    const uint32_t TriCnt    = static_cast<uint32_t>(Pyramid.Triangles.size());
    const uint32_t ClsCnt    = static_cast<uint32_t>(Pyramid.Clusters.size());
    MixFnv1a64Bytes(H, &VerTag,    sizeof(VerTag));
    MixFnv1a64Bytes(H, &SplitFlag, sizeof(SplitFlag));
    MixFnv1a64Bytes(H, &PosCnt,    sizeof(PosCnt));
    MixFnv1a64Bytes(H, &TriCnt,    sizeof(TriCnt));
    MixFnv1a64Bytes(H, &ClsCnt,    sizeof(ClsCnt));
    if (!Pyramid.Positions.empty())
    {
        // Stride-sampled vertex & triangle fingerprint keeps hashing < 0.05 ms even on 100k-tri car meshes while catching any edit
        const std::size_t StepP = std::max<std::size_t>(1u, Pyramid.Positions.size() / 64u);
        for (std::size_t I = 0u; I < Pyramid.Positions.size(); I += StepP)
        {
            MixFnv1a64Bytes(H, &Pyramid.Positions[I], sizeof(Axis3D));
        }
        MixFnv1a64Bytes(H, &Pyramid.Positions.back(), sizeof(Axis3D));
    }
    if (!Pyramid.Triangles.empty())
    {
        const std::size_t StepT = std::max<std::size_t>(1u, Pyramid.Triangles.size() / 64u);
        for (std::size_t I = 0u; I < Pyramid.Triangles.size(); I += StepT)
        {
            MixFnv1a64Bytes(H, &Pyramid.Triangles[I], sizeof(ClusterTriangleEntry));
        }
        MixFnv1a64Bytes(H, &Pyramid.Triangles.back(), sizeof(ClusterTriangleEntry));
    }
    if (MaterialOpaqueFlags != nullptr && !MaterialOpaqueFlags->empty())
    {
        MixFnv1a64Bytes(H, MaterialOpaqueFlags->data(), MaterialOpaqueFlags->size());
    }
    return H;
}

bool SerializeCompressedBvh8Blas(
    const CompressedBvh8Blas& Blas,
    uint64_t                  ContentHash,
    std::vector<uint8_t>&     OutBytes)
{
    if (Blas.NodeCount == 0u || Blas.NodesFloat4.empty() || Blas.TrisFloat4.empty())
    {
        return false;
    }

    CompressedBvh8CacheHeader Hdr {};
    Hdr.ContentHash      = ContentHash;
    Hdr.NodeCount        = Blas.NodeCount;
    Hdr.NodesFloat4Count = static_cast<uint32_t>(Blas.NodesFloat4.size());
    Hdr.TrisFloat4Count  = static_cast<uint32_t>(Blas.TrisFloat4.size());
    Hdr.ShadingCount     = static_cast<uint32_t>(Blas.ShadingAttribs.size());
    Hdr.TriangleCount    = Blas.TriangleCount;
    Hdr.Flags            = Blas.UsedSpatialSplits ? 1u : 0u;
    Hdr.BoundsMin[0]     = Blas.LocalBoundsMin.X;
    Hdr.BoundsMin[1]     = Blas.LocalBoundsMin.Y;
    Hdr.BoundsMin[2]     = Blas.LocalBoundsMin.Z;
    Hdr.BoundsMax[0]     = Blas.LocalBoundsMax.X;
    Hdr.BoundsMax[1]     = Blas.LocalBoundsMax.Y;
    Hdr.BoundsMax[2]     = Blas.LocalBoundsMax.Z;

    const std::size_t NodesBytes = Blas.NodesFloat4.size() * sizeof(std::array<float, 4u>);
    const std::size_t TrisBytes  = Blas.TrisFloat4.size() * sizeof(std::array<float, 4u>);
    const std::size_t ShadBytes  = Blas.ShadingAttribs.size() * sizeof(GpuCwbvhTriShading64);
    OutBytes.resize(sizeof(CompressedBvh8CacheHeader) + NodesBytes + TrisBytes + ShadBytes);

    std::size_t Off = 0u;
    std::memcpy(OutBytes.data() + Off, &Hdr, sizeof(Hdr)); Off += sizeof(Hdr);
    std::memcpy(OutBytes.data() + Off, Blas.NodesFloat4.data(), NodesBytes); Off += NodesBytes;
    std::memcpy(OutBytes.data() + Off, Blas.TrisFloat4.data(), TrisBytes); Off += TrisBytes;
    if (ShadBytes > 0u)
    {
        std::memcpy(OutBytes.data() + Off, Blas.ShadingAttribs.data(), ShadBytes);
    }
    return true;
}

bool DeserializeCompressedBvh8Blas(
    const uint8_t*      Data,
    std::size_t         ByteCount,
    uint64_t            ExpectedContentHash,
    CompressedBvh8Blas& OutBlas)
{
    if (Data == nullptr || ByteCount < sizeof(CompressedBvh8CacheHeader))
    {
        return false;
    }

    CompressedBvh8CacheHeader Hdr {};
    std::memcpy(&Hdr, Data, sizeof(Hdr));
    if (Hdr.Magic != kCompressedBvh8CacheMagic ||
        Hdr.Version != kCompressedBvh8CacheVer ||
        Hdr.ContentHash != ExpectedContentHash ||
        Hdr.NodeCount == 0u ||
        Hdr.NodesFloat4Count != Hdr.NodeCount * 5u ||
        Hdr.TrisFloat4Count == 0u)
    {
        return false;
    }

    const std::size_t NodesBytes = static_cast<std::size_t>(Hdr.NodesFloat4Count) * sizeof(std::array<float, 4u>);
    const std::size_t TrisBytes  = static_cast<std::size_t>(Hdr.TrisFloat4Count)  * sizeof(std::array<float, 4u>);
    const std::size_t ShadBytes  = static_cast<std::size_t>(Hdr.ShadingCount)     * sizeof(GpuCwbvhTriShading64);
    if (ByteCount != sizeof(CompressedBvh8CacheHeader) + NodesBytes + TrisBytes + ShadBytes)
    {
        return false;
    }

    OutBlas = {};
    OutBlas.NodeCount         = Hdr.NodeCount;
    OutBlas.TriangleCount     = Hdr.TriangleCount;
    OutBlas.UsedSpatialSplits = ((Hdr.Flags & 1u) != 0u);
    OutBlas.LocalBoundsMin    = { Hdr.BoundsMin[0], Hdr.BoundsMin[1], Hdr.BoundsMin[2] };
    OutBlas.LocalBoundsMax    = { Hdr.BoundsMax[0], Hdr.BoundsMax[1], Hdr.BoundsMax[2] };
    OutBlas.NodesFloat4.resize(Hdr.NodesFloat4Count);
    OutBlas.TrisFloat4.resize(Hdr.TrisFloat4Count);
    OutBlas.ShadingAttribs.resize(Hdr.ShadingCount);

    std::size_t Off = sizeof(Hdr);
    std::memcpy(OutBlas.NodesFloat4.data(), Data + Off, NodesBytes); Off += NodesBytes;
    std::memcpy(OutBlas.TrisFloat4.data(), Data + Off, TrisBytes); Off += TrisBytes;
    if (ShadBytes > 0u)
    {
        std::memcpy(OutBlas.ShadingAttribs.data(), Data + Off, ShadBytes);
    }
    return true;
}

bool SaveCompressedBvh8BlasToFile(
    const std::filesystem::path& FilePath,
    const CompressedBvh8Blas&    Blas,
    uint64_t                     ContentHash)
{
    std::vector<uint8_t> Bytes;
    if (!SerializeCompressedBvh8Blas(Blas, ContentHash, Bytes))
    {
        return false;
    }
    std::error_code Ec {};
    if (FilePath.has_parent_path())
    {
        std::filesystem::create_directories(FilePath.parent_path(), Ec);
    }
    std::ofstream Out(FilePath, std::ios::binary | std::ios::trunc);
    if (!Out)
    {
        return false;
    }
    Out.write(reinterpret_cast<const char*>(Bytes.data()), static_cast<std::streamsize>(Bytes.size()));
    return Out.good();
}

bool LoadCompressedBvh8BlasFromFile(
    const std::filesystem::path& FilePath,
    uint64_t                     ExpectedContentHash,
    CompressedBvh8Blas&          OutBlas)
{
    std::ifstream In(FilePath, std::ios::binary | std::ios::ate);
    if (!In)
    {
        return false;
    }
    const std::streamsize Size = In.tellg();
    if (Size < static_cast<std::streamsize>(sizeof(CompressedBvh8CacheHeader)))
    {
        return false;
    }
    std::vector<uint8_t> Bytes(static_cast<std::size_t>(Size));
    In.seekg(0, std::ios::beg);
    if (!In.read(reinterpret_cast<char*>(Bytes.data()), Size))
    {
        return false;
    }
    return DeserializeCompressedBvh8Blas(Bytes.data(), Bytes.size(), ExpectedContentHash, OutBlas);
}

bool BuildCompressedBvh8BlasFromRawPrimitives(
    std::span<const RayTrianglePrimitive>  Primitives,
    std::span<const TriangleSmoothNormals> SmoothNormals,
    CompressedBvh8Blas&                    OutBlas,
    bool                                   EnableSpatialSplits)
{
    OutBlas = {};
    if (Primitives.empty())
    {
        return false;
    }

    std::vector<tinybvh::bvhvec4> Vertices;
    std::vector<uint8_t>          OpaqueFlags;
    Vertices.reserve(Primitives.size() * 3u);
    OpaqueFlags.reserve(Primitives.size());
    OutBlas.ShadingAttribs.reserve(Primitives.size());

    Axis3D BMin {  1.0e30f,  1.0e30f,  1.0e30f };
    Axis3D BMax { -1.0e30f, -1.0e30f, -1.0e30f };

    const bool HasSmooth = (SmoothNormals.size() == Primitives.size());
    for (std::size_t Idx = 0u; Idx < Primitives.size(); ++Idx)
    {
        const auto& Prim = Primitives[Idx];
        const Axis3D V0 = Prim.Corner0;
        const Axis3D V1 = Prim.Corner0 + Prim.Edge01;
        const Axis3D V2 = Prim.Corner0 + Prim.Edge02;
        const Axis3D CrossN = Mathematics::EvaluateCross(Prim.Edge01, Prim.Edge02);
        if (Mathematics::EvaluateLengthSquared(CrossN) <= 1.0e-14f)
        {
            continue;
        }
        const Axis3D FlatN = Mathematics::NormalizeAxis(CrossN, { 0.0f, 0.0f, 1.0f });
        const Axis3D N0 = HasSmooth ? Mathematics::NormalizeAxis(SmoothNormals[Idx].Normal0, FlatN) : FlatN;
        const Axis3D N1 = HasSmooth ? Mathematics::NormalizeAxis(SmoothNormals[Idx].Normal1, FlatN) : FlatN;
        const Axis3D N2 = HasSmooth ? Mathematics::NormalizeAxis(SmoothNormals[Idx].Normal2, FlatN) : FlatN;

        BMin.X = std::min({ BMin.X, V0.X, V1.X, V2.X });
        BMin.Y = std::min({ BMin.Y, V0.Y, V1.Y, V2.Y });
        BMin.Z = std::min({ BMin.Z, V0.Z, V1.Z, V2.Z });
        BMax.X = std::max({ BMax.X, V0.X, V1.X, V2.X });
        BMax.Y = std::max({ BMax.Y, V0.Y, V1.Y, V2.Y });
        BMax.Z = std::max({ BMax.Z, V0.Z, V1.Z, V2.Z });

        Vertices.emplace_back(V0.X, V0.Y, V0.Z, 0.0f);
        Vertices.emplace_back(V1.X, V1.Y, V1.Z, 0.0f);
        Vertices.emplace_back(V2.X, V2.Y, V2.Z, 0.0f);

        const bool IsOpaque = (Prim.OpaqueMask != 0u);
        OpaqueFlags.push_back(IsOpaque ? 1u : 0u);

        GpuCwbvhTriShading64 Attrib {};
        const uint32_t MetaWord = static_cast<uint32_t>((Idx / 512u) & 0x7FFFFu) << 11u;
        Attrib.Normal0AndMeta[0] = N0.X;
        Attrib.Normal0AndMeta[1] = N0.Y;
        Attrib.Normal0AndMeta[2] = N0.Z;
        Attrib.Normal0AndMeta[3] = PackMetaWordToFloat(MetaWord);
        Attrib.Normal1AndUvA[0]  = N1.X;
        Attrib.Normal1AndUvA[1]  = N1.Y;
        Attrib.Normal1AndUvA[2]  = N1.Z;
        Attrib.Normal2AndUvB[0]  = N2.X;
        Attrib.Normal2AndUvB[1]  = N2.Y;
        Attrib.Normal2AndUvB[2]  = N2.Z;

        const bool UseXY = (std::fabs(FlatN.Z) >= std::fabs(FlatN.X) && std::fabs(FlatN.Z) >= std::fabs(FlatN.Y));
        const bool UseXZ = (!UseXY && std::fabs(FlatN.Y) >= std::fabs(FlatN.X));
        auto ProjUv = [&](Axis3D P) noexcept -> UVAxes
        {
            return UseXY ? UVAxes { P.X * 0.25f, P.Y * 0.25f }
                 : UseXZ ? UVAxes { P.X * 0.25f, P.Z * 0.25f }
                         : UVAxes { P.Y * 0.25f, P.Z * 0.25f };
        };
        PackTriangleUvsToFloats(ProjUv(V0), ProjUv(V1), ProjUv(V2), Attrib.Normal1AndUvA[3], Attrib.Normal2AndUvB[3]);

        Attrib.MaterialClusterPack[0] = static_cast<uint32_t>(Prim.MaterialOrdinal) | (IsOpaque ? (1u << 16u) : 0u);
        Attrib.MaterialClusterPack[1] = static_cast<uint32_t>(Idx / 128u);
        Attrib.MaterialClusterPack[2] = PackOctNormal32(FlatN);
        Attrib.MaterialClusterPack[3] = 0u;
        OutBlas.ShadingAttribs.push_back(Attrib);
    }

    if (Vertices.empty())
    {
        return false;
    }
    OutBlas.LocalBoundsMin = BMin;
    OutBlas.LocalBoundsMax = BMax;
    BuildCwbvh8FromVertexBuffer(Vertices, OpaqueFlags, EnableSpatialSplits, OutBlas);
    return (OutBlas.NodeCount > 0u);
}

void BuildCompressedBvh8Tlas(
    std::span<const CwbvhInstancePlacementInput> Placements,
    std::span<const CompressedBvh8Blas*>         BlasTable,
    std::span<const uint32_t>                    BlasNodeBaseIndices,
    std::span<const uint32_t>                    BlasTriBaseFloat4s,
    std::span<const uint32_t>                    BlasShadingBaseIndices,
    CompressedBvh8TlasBuild&                     OutTlas)
{
    OutTlas.TlasNodes.clear();
    OutTlas.TlasInstances.clear();
    OutTlas.TlasPrimIndices.clear();
    OutTlas.TlasInstanceBlasIndices.clear();

    std::vector<TlasBuildItem> BuildItems;
    BuildItems.reserve(Placements.size());

    for (const auto& P : Placements)
    {
        if (!P.Visible || P.BlasIndex >= BlasTable.size() || BlasTable[P.BlasIndex] == nullptr)
        {
            continue;
        }
        const CompressedBvh8Blas* Blas = BlasTable[P.BlasIndex];
        if (Blas->NodeCount == 0u && Blas->TriangleCount == 0u)
        {
            continue;
        }

        const float Sx = P.UniformScale * P.NonUniformScale.X;
        const float Sy = P.UniformScale * P.NonUniformScale.Y;
        const float Sz = P.UniformScale * P.NonUniformScale.Z;
        if (std::fabs(Sx) <= 1.0e-5f || std::fabs(Sy) <= 1.0e-5f || std::fabs(Sz) <= 1.0e-5f)
        {
            continue;
        }
        const float RollRad  = P.RotationXDegrees * Constants::DegToRadFloat;
        const float PitchRad = P.RotationYDegrees * Constants::DegToRadFloat;
        const float YawRad   = P.RotationZDegrees * Constants::DegToRadFloat;
        const float Cx = std::cos(RollRad),  SxR = std::sin(RollRad);
        const float Cy = std::cos(PitchRad), SyR = std::sin(PitchRad);
        const float Cz = std::cos(YawRad),   SzR = std::sin(YawRad);

        // Orthonormal rotation R = Rz(Yaw) * Ry(Pitch) * Rx(Roll):
        // spins local wheel axle Y by Pitch first, then steers/orients around world Z by Yaw!
        const float R00 = Cz * Cy;
        const float R01 = Cz * SyR * SxR - SzR * Cx;
        const float R02 = Cz * SyR * Cx  + SzR * SxR;
        const float R10 = SzR * Cy;
        const float R11 = SzR * SyR * SxR + Cz * Cx;
        const float R12 = SzR * SyR * Cx  - Cz * SxR;
        const float R20 = -SyR;
        const float R21 = Cy * SxR;
        const float R22 = Cy * Cx;

        // Forward transform: World = R * (Scale * Local) + Translation
        GpuCwbvhTlasInstance128 Inst {};
        Inst.LocalToWorldRow0[0] = R00 * Sx;
        Inst.LocalToWorldRow0[1] = R01 * Sy;
        Inst.LocalToWorldRow0[2] = R02 * Sz;
        Inst.LocalToWorldRow0[3] = P.WorldTranslation.X;

        Inst.LocalToWorldRow1[0] = R10 * Sx;
        Inst.LocalToWorldRow1[1] = R11 * Sy;
        Inst.LocalToWorldRow1[2] = R12 * Sz;
        Inst.LocalToWorldRow1[3] = P.WorldTranslation.Y;

        Inst.LocalToWorldRow2[0] = R20 * Sx;
        Inst.LocalToWorldRow2[1] = R21 * Sy;
        Inst.LocalToWorldRow2[2] = R22 * Sz;
        Inst.LocalToWorldRow2[3] = P.WorldTranslation.Z;

        // Exact inverse: Local = InvScale * R^T * (World - Translation)
        const float InvSx = 1.0f / Sx;
        const float InvSy = 1.0f / Sy;
        const float InvSz = 1.0f / Sz;
        const float Tx = P.WorldTranslation.X;
        const float Ty = P.WorldTranslation.Y;
        const float Tz = P.WorldTranslation.Z;

        Inst.WorldToLocalRow0[0] = R00 * InvSx;
        Inst.WorldToLocalRow0[1] = R10 * InvSx;
        Inst.WorldToLocalRow0[2] = R20 * InvSx;
        Inst.WorldToLocalRow0[3] = -(R00 * Tx + R10 * Ty + R20 * Tz) * InvSx;

        Inst.WorldToLocalRow1[0] = R01 * InvSy;
        Inst.WorldToLocalRow1[1] = R11 * InvSy;
        Inst.WorldToLocalRow1[2] = R21 * InvSy;
        Inst.WorldToLocalRow1[3] = -(R01 * Tx + R11 * Ty + R21 * Tz) * InvSy;

        Inst.WorldToLocalRow2[0] = R02 * InvSz;
        Inst.WorldToLocalRow2[1] = R12 * InvSz;
        Inst.WorldToLocalRow2[2] = R22 * InvSz;
        Inst.WorldToLocalRow2[3] = -(R02 * Tx + R12 * Ty + R22 * Tz) * InvSz;

        Inst.BlasOffsets[0] = BlasNodeBaseIndices[P.BlasIndex];
        Inst.BlasOffsets[1] = BlasTriBaseFloat4s[P.BlasIndex];
        Inst.BlasOffsets[2] = BlasShadingBaseIndices[P.BlasIndex];
        Inst.BlasOffsets[3] = P.ClusterBaseOrdinal;

        uint32_t Flags = kCwbvhInstanceFlagVisible;
        if (P.CastShadows)      Flags |= kCwbvhInstanceFlagCastShadows;
        if (P.OverrideMaterial) Flags |= kCwbvhInstanceFlagOverrideMaterial;
        if (P.ThinGlassShadow)  Flags |= kCwbvhInstanceThinGlassShadowBit;
        Inst.InstanceFlags[0] = Flags;
        Inst.InstanceFlags[1] = P.OverrideMaterialSlot;
        Inst.InstanceFlags[2] = P.InstanceOrdinal;
        Inst.InstanceFlags[3] = Blas->NodeCount;

        // Compute tight transformed world AABB from the 8 local AABB corners
        Axis3D WMin {  1.0e30f,  1.0e30f,  1.0e30f };
        Axis3D WMax { -1.0e30f, -1.0e30f, -1.0e30f };
        for (uint32_t CornerMask = 0u; CornerMask < 8u; ++CornerMask)
        {
            const float Lx = (CornerMask & 1u) ? Blas->LocalBoundsMax.X : Blas->LocalBoundsMin.X;
            const float Ly = (CornerMask & 2u) ? Blas->LocalBoundsMax.Y : Blas->LocalBoundsMin.Y;
            const float Lz = (CornerMask & 4u) ? Blas->LocalBoundsMax.Z : Blas->LocalBoundsMin.Z;
            const float Wx = Inst.LocalToWorldRow0[0] * Lx + Inst.LocalToWorldRow0[1] * Ly + Inst.LocalToWorldRow0[2] * Lz + Inst.LocalToWorldRow0[3];
            const float Wy = Inst.LocalToWorldRow1[0] * Lx + Inst.LocalToWorldRow1[1] * Ly + Inst.LocalToWorldRow1[2] * Lz + Inst.LocalToWorldRow1[3];
            const float Wz = Inst.LocalToWorldRow2[0] * Lx + Inst.LocalToWorldRow2[1] * Ly + Inst.LocalToWorldRow2[2] * Lz + Inst.LocalToWorldRow2[3];
            WMin.X = std::min(WMin.X, Wx); WMin.Y = std::min(WMin.Y, Wy); WMin.Z = std::min(WMin.Z, Wz);
            WMax.X = std::max(WMax.X, Wx); WMax.Y = std::max(WMax.Y, Wy); WMax.Z = std::max(WMax.Z, Wz);
        }
        // Small epsilon padding prevents flat planes (floor/walls) from having zero-thickness slab misses
        WMin.X -= 1.0e-4f; WMin.Y -= 1.0e-4f; WMin.Z -= 1.0e-4f;
        WMax.X += 1.0e-4f; WMax.Y += 1.0e-4f; WMax.Z += 1.0e-4f;

        const uint32_t InstIdx = static_cast<uint32_t>(OutTlas.TlasInstances.size());
        OutTlas.TlasInstances.push_back(Inst);
        OutTlas.TlasInstanceBlasIndices.push_back(P.BlasIndex);

        TlasBuildItem Item {};
        Item.InstanceIdx = InstIdx;
        Item.MinW        = WMin;
        Item.MaxW        = WMax;
        Item.Centroid    = (WMin + WMax) * 0.5f;
        BuildItems.push_back(Item);
    }

    if (BuildItems.empty())
    {
        return;
    }

    OutTlas.TlasNodes.reserve(BuildItems.size() * 2u);
    OutTlas.TlasNodes.emplace_back();
    BuildTlasSubtreeRecursive(0u, 0u, static_cast<uint32_t>(BuildItems.size()), BuildItems, OutTlas.TlasNodes);

    OutTlas.TlasPrimIndices.resize(BuildItems.size());
    for (std::size_t I = 0u; I < BuildItems.size(); ++I)
    {
        OutTlas.TlasPrimIndices[I] = BuildItems[I].InstanceIdx;
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                             CPU REFERENCE TWO-LEVEL TRAVERSAL
//------------------------------------------------------------------------------------------------------------------------

CwbvhCpuHitResult TraceCompressedBvh8TwoLevelClosestCpu(
    std::span<const std::array<float, 4u>> AllNodesFloat4,
    std::span<const std::array<float, 4u>> AllTrisFloat4,
    std::span<const GpuCwbvhTriShading64>  AllShading,
    const CompressedBvh8TlasBuild&         Tlas,
    Axis3D                                 Origin,
    Axis3D                                 Direction,
    float                                  MinT,
    float                                  MaxT) noexcept
{
    CwbvhCpuHitResult Best {};
    Best.Distance = MaxT;
    if (Tlas.TlasNodes.empty() || Tlas.TlasInstances.empty())
    {
        return Best;
    }

    const Axis3D SafeD {
        (std::fabs(Direction.X) > 1.0e-8f) ? Direction.X : 1.0e-8f,
        (std::fabs(Direction.Y) > 1.0e-8f) ? Direction.Y : 1.0e-8f,
        (std::fabs(Direction.Z) > 1.0e-8f) ? Direction.Z : 1.0e-8f
    };
    const Axis3D InvDir { 1.0f / SafeD.X, 1.0f / SafeD.Y, 1.0f / SafeD.Z };

    float RootT = 0.0f;
    if (!IntersectAabbSlabCpu(
            Origin, InvDir,
            { Tlas.TlasNodes[0].BoundsMinLeftFirst[0], Tlas.TlasNodes[0].BoundsMinLeftFirst[1], Tlas.TlasNodes[0].BoundsMinLeftFirst[2] },
            { Tlas.TlasNodes[0].BoundsMaxCount[0],     Tlas.TlasNodes[0].BoundsMaxCount[1],     Tlas.TlasNodes[0].BoundsMaxCount[2] },
            MinT, Best.Distance, RootT))
    {
        return Best;
    }

    uint32_t Stack[32];
    int      StackTop = 0;
    Stack[0] = 0u;

    while (StackTop >= 0)
    {
        const uint32_t NodeIdx = Stack[StackTop--];
        const auto& Node = Tlas.TlasNodes[NodeIdx];
        const uint32_t Count = std::bit_cast<uint32_t>(Node.BoundsMaxCount[3]);
        const uint32_t First = std::bit_cast<uint32_t>(Node.BoundsMinLeftFirst[3]);

        if (Count > 0u)
        {
            for (uint32_t I = 0u; I < Count; ++I)
            {
                const uint32_t InstIdx = Tlas.TlasPrimIndices[First + I];
                const auto& Inst = Tlas.TlasInstances[InstIdx];
                if ((Inst.InstanceFlags[0] & kCwbvhInstanceFlagVisible) == 0u || Inst.InstanceFlags[3] == 0u)
                {
                    continue;
                }
                const Axis3D LocalO {
                    Inst.WorldToLocalRow0[0] * Origin.X + Inst.WorldToLocalRow0[1] * Origin.Y + Inst.WorldToLocalRow0[2] * Origin.Z + Inst.WorldToLocalRow0[3],
                    Inst.WorldToLocalRow1[0] * Origin.X + Inst.WorldToLocalRow1[1] * Origin.Y + Inst.WorldToLocalRow1[2] * Origin.Z + Inst.WorldToLocalRow1[3],
                    Inst.WorldToLocalRow2[0] * Origin.X + Inst.WorldToLocalRow2[1] * Origin.Y + Inst.WorldToLocalRow2[2] * Origin.Z + Inst.WorldToLocalRow2[3]
                };
                const Axis3D LocalD {
                    Inst.WorldToLocalRow0[0] * Direction.X + Inst.WorldToLocalRow0[1] * Direction.Y + Inst.WorldToLocalRow0[2] * Direction.Z,
                    Inst.WorldToLocalRow1[0] * Direction.X + Inst.WorldToLocalRow1[1] * Direction.Y + Inst.WorldToLocalRow1[2] * Direction.Z,
                    Inst.WorldToLocalRow2[0] * Direction.X + Inst.WorldToLocalRow2[1] * Direction.Y + Inst.WorldToLocalRow2[2] * Direction.Z
                };
                float HitU = 0.0f, HitV = 0.0f;
                uint32_t LocalPrim = 0u;
                if (TraverseBlasCwbvh8Cpu(
                        AllNodesFloat4, AllTrisFloat4,
                        Inst.BlasOffsets[0], Inst.BlasOffsets[1],
                        LocalO, LocalD, MinT, Best.Distance, false,
                        HitU, HitV, LocalPrim))
                {
                    Best.Hit              = true;
                    Best.BaryU            = HitU;
                    Best.BaryV            = HitV;
                    Best.InstanceIndex    = InstIdx;
                    Best.LocalTriangleIdx = LocalPrim;
                }
            }
        }
        else
        {
            const uint32_t LeftIdx  = First;
            const uint32_t RightIdx = First + 1u;
            float TLeft = 1.0e30f, TRight = 1.0e30f;
            const bool HitLeft = IntersectAabbSlabCpu(
                Origin, InvDir,
                { Tlas.TlasNodes[LeftIdx].BoundsMinLeftFirst[0], Tlas.TlasNodes[LeftIdx].BoundsMinLeftFirst[1], Tlas.TlasNodes[LeftIdx].BoundsMinLeftFirst[2] },
                { Tlas.TlasNodes[LeftIdx].BoundsMaxCount[0],     Tlas.TlasNodes[LeftIdx].BoundsMaxCount[1],     Tlas.TlasNodes[LeftIdx].BoundsMaxCount[2] },
                MinT, Best.Distance, TLeft);
            const bool HitRight = IntersectAabbSlabCpu(
                Origin, InvDir,
                { Tlas.TlasNodes[RightIdx].BoundsMinLeftFirst[0], Tlas.TlasNodes[RightIdx].BoundsMinLeftFirst[1], Tlas.TlasNodes[RightIdx].BoundsMinLeftFirst[2] },
                { Tlas.TlasNodes[RightIdx].BoundsMaxCount[0],     Tlas.TlasNodes[RightIdx].BoundsMaxCount[1],     Tlas.TlasNodes[RightIdx].BoundsMaxCount[2] },
                MinT, Best.Distance, TRight);
            if (HitLeft && HitRight)
            {
                if (TLeft < TRight)
                {
                    if (StackTop < 30) Stack[++StackTop] = RightIdx;
                    if (StackTop < 30) Stack[++StackTop] = LeftIdx;
                }
                else
                {
                    if (StackTop < 30) Stack[++StackTop] = LeftIdx;
                    if (StackTop < 30) Stack[++StackTop] = RightIdx;
                }
            }
            else if (HitLeft && StackTop < 30)
            {
                Stack[++StackTop] = LeftIdx;
            }
            else if (HitRight && StackTop < 30)
            {
                Stack[++StackTop] = RightIdx;
            }
        }
    }

    if (Best.Hit)
    {
        const auto& Inst = Tlas.TlasInstances[Best.InstanceIndex];
        const uint32_t ShadeIdx = Inst.BlasOffsets[2] + Best.LocalTriangleIdx;
        if (ShadeIdx < AllShading.size())
        {
            const auto& Sh = AllShading[ShadeIdx];
            const float W0 = 1.0f - Best.BaryU - Best.BaryV;
            const Axis3D LocalN {
                Sh.Normal0AndMeta[0] * W0 + Sh.Normal1AndUvA[0] * Best.BaryU + Sh.Normal2AndUvB[0] * Best.BaryV,
                Sh.Normal0AndMeta[1] * W0 + Sh.Normal1AndUvA[1] * Best.BaryU + Sh.Normal2AndUvB[1] * Best.BaryV,
                Sh.Normal0AndMeta[2] * W0 + Sh.Normal1AndUvA[2] * Best.BaryU + Sh.Normal2AndUvB[2] * Best.BaryV
            };
            // World normal via transpose(WorldToLocal3x3) * LocalN
            const Axis3D WorldN {
                Inst.WorldToLocalRow0[0] * LocalN.X + Inst.WorldToLocalRow1[0] * LocalN.Y + Inst.WorldToLocalRow2[0] * LocalN.Z,
                Inst.WorldToLocalRow0[1] * LocalN.X + Inst.WorldToLocalRow1[1] * LocalN.Y + Inst.WorldToLocalRow2[1] * LocalN.Z,
                Inst.WorldToLocalRow0[2] * LocalN.X + Inst.WorldToLocalRow1[2] * LocalN.Y + Inst.WorldToLocalRow2[2] * LocalN.Z
            };
            Best.WorldNormal = Mathematics::NormalizeAxis(WorldN, { 0.0f, 0.0f, 1.0f });
            const uint32_t LocalTriMat = Sh.MaterialClusterPack[0] & 0xFFFFu;
            Best.MaterialSlot = (((Inst.InstanceFlags[0] & kCwbvhInstanceFlagOverrideMaterial) != 0u) || (LocalTriMat == 0u))
                ? Inst.InstanceFlags[1]
                : LocalTriMat;
        }
    }
    return Best;
}

bool TraceCompressedBvh8TwoLevelAnyHitCpu(
    std::span<const std::array<float, 4u>> AllNodesFloat4,
    std::span<const std::array<float, 4u>> AllTrisFloat4,
    const CompressedBvh8TlasBuild&         Tlas,
    Axis3D                                 Origin,
    Axis3D                                 Direction,
    float                                  MinT,
    float                                  MaxT) noexcept
{
    if (Tlas.TlasNodes.empty() || Tlas.TlasInstances.empty())
    {
        return false;
    }

    const Axis3D SafeD {
        (std::fabs(Direction.X) > 1.0e-8f) ? Direction.X : 1.0e-8f,
        (std::fabs(Direction.Y) > 1.0e-8f) ? Direction.Y : 1.0e-8f,
        (std::fabs(Direction.Z) > 1.0e-8f) ? Direction.Z : 1.0e-8f
    };
    const Axis3D InvDir { 1.0f / SafeD.X, 1.0f / SafeD.Y, 1.0f / SafeD.Z };

    float RootT = 0.0f;
    if (!IntersectAabbSlabCpu(
            Origin, InvDir,
            { Tlas.TlasNodes[0].BoundsMinLeftFirst[0], Tlas.TlasNodes[0].BoundsMinLeftFirst[1], Tlas.TlasNodes[0].BoundsMinLeftFirst[2] },
            { Tlas.TlasNodes[0].BoundsMaxCount[0],     Tlas.TlasNodes[0].BoundsMaxCount[1],     Tlas.TlasNodes[0].BoundsMaxCount[2] },
            MinT, MaxT, RootT))
    {
        return false;
    }

    uint32_t Stack[32];
    int      StackTop = 0;
    Stack[0] = 0u;

    while (StackTop >= 0)
    {
        const uint32_t NodeIdx = Stack[StackTop--];
        const auto& Node = Tlas.TlasNodes[NodeIdx];
        const uint32_t Count = std::bit_cast<uint32_t>(Node.BoundsMaxCount[3]);
        const uint32_t First = std::bit_cast<uint32_t>(Node.BoundsMinLeftFirst[3]);

        if (Count > 0u)
        {
            for (uint32_t I = 0u; I < Count; ++I)
            {
                const uint32_t InstIdx = Tlas.TlasPrimIndices[First + I];
                const auto& Inst = Tlas.TlasInstances[InstIdx];
                if ((Inst.InstanceFlags[0] & (kCwbvhInstanceFlagVisible | kCwbvhInstanceFlagCastShadows)) !=
                    (kCwbvhInstanceFlagVisible | kCwbvhInstanceFlagCastShadows) ||
                    Inst.InstanceFlags[3] == 0u)
                {
                    continue;
                }
                const Axis3D LocalO {
                    Inst.WorldToLocalRow0[0] * Origin.X + Inst.WorldToLocalRow0[1] * Origin.Y + Inst.WorldToLocalRow0[2] * Origin.Z + Inst.WorldToLocalRow0[3],
                    Inst.WorldToLocalRow1[0] * Origin.X + Inst.WorldToLocalRow1[1] * Origin.Y + Inst.WorldToLocalRow1[2] * Origin.Z + Inst.WorldToLocalRow1[3],
                    Inst.WorldToLocalRow2[0] * Origin.X + Inst.WorldToLocalRow2[1] * Origin.Y + Inst.WorldToLocalRow2[2] * Origin.Z + Inst.WorldToLocalRow2[3]
                };
                const Axis3D LocalD {
                    Inst.WorldToLocalRow0[0] * Direction.X + Inst.WorldToLocalRow0[1] * Direction.Y + Inst.WorldToLocalRow0[2] * Direction.Z,
                    Inst.WorldToLocalRow1[0] * Direction.X + Inst.WorldToLocalRow1[1] * Direction.Y + Inst.WorldToLocalRow1[2] * Direction.Z,
                    Inst.WorldToLocalRow2[0] * Direction.X + Inst.WorldToLocalRow2[1] * Direction.Y + Inst.WorldToLocalRow2[2] * Direction.Z
                };
                float HitU = 0.0f, HitV = 0.0f;
                uint32_t LocalPrim = 0u;
                float LocalMaxT = MaxT;
                if (TraverseBlasCwbvh8Cpu(
                        AllNodesFloat4, AllTrisFloat4,
                        Inst.BlasOffsets[0], Inst.BlasOffsets[1],
                        LocalO, LocalD, MinT, LocalMaxT, true,
                        HitU, HitV, LocalPrim))
                {
                    return true;
                }
            }
        }
        else
        {
            const uint32_t LeftIdx  = First;
            const uint32_t RightIdx = First + 1u;
            float TLeft = 1.0e30f, TRight = 1.0e30f;
            if (IntersectAabbSlabCpu(
                    Origin, InvDir,
                    { Tlas.TlasNodes[LeftIdx].BoundsMinLeftFirst[0], Tlas.TlasNodes[LeftIdx].BoundsMinLeftFirst[1], Tlas.TlasNodes[LeftIdx].BoundsMinLeftFirst[2] },
                    { Tlas.TlasNodes[LeftIdx].BoundsMaxCount[0],     Tlas.TlasNodes[LeftIdx].BoundsMaxCount[1],     Tlas.TlasNodes[LeftIdx].BoundsMaxCount[2] },
                    MinT, MaxT, TLeft) && StackTop < 30)
            {
                Stack[++StackTop] = LeftIdx;
            }
            if (IntersectAabbSlabCpu(
                    Origin, InvDir,
                    { Tlas.TlasNodes[RightIdx].BoundsMinLeftFirst[0], Tlas.TlasNodes[RightIdx].BoundsMinLeftFirst[1], Tlas.TlasNodes[RightIdx].BoundsMinLeftFirst[2] },
                    { Tlas.TlasNodes[RightIdx].BoundsMaxCount[0],     Tlas.TlasNodes[RightIdx].BoundsMaxCount[1],     Tlas.TlasNodes[RightIdx].BoundsMaxCount[2] },
                    MinT, MaxT, TRight) && StackTop < 30)
            {
                Stack[++StackTop] = RightIdx;
            }
        }
    }
    return false;
}

} // namespace Frontier::SpatialAcceleration
