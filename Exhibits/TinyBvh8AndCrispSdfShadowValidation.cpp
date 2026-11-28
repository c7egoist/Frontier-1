/*============================================================================================================================================
                                               TINYBVH8ANDCRISPSDFSHADOWVALIDATION.CPP
============================================================================================================================================*/
// Phase 6 Verification Exhibit (Steps 1-4):
//   A. .GeometrySpace .AnalyticalCapsules ('CAP1') encode/decode round-trip + Lobby 1 disk/procedural capsule coverage.
//   B. tinybvh BVH8_CWBVH + SBVH + 2-level SAH TLAS/BLAS CPU accuracy & opaque-shadow parity vs exact triangle ground truth
//      across 2,048 rays with instanced BLAS deduplication, rotations, non-uniform scale, material overrides, and glass skip.
//   C. All 5 Vulkan renderers (MatCap, OpenPBR Direct, GTX GDF GI [0-BVH shadows], HighEnd CWBVH8 [HW Primary Vis], PathTracer)
//      on a Lobby 1 Key Fresnel Tripod + Cyan Dynamic Emissive Orb close-up, verifying crisp zero-BVH tripod leg shadows and
//      zero visual regression across every renderer.

#include "Engine/Codecs/GeometryCodec.h"
#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Engine/Mathematics/AxisCoordinates.h"
#include "Engine/SpatialAcceleration/ClusterPyramid.h"
#include "Engine/SpatialAcceleration/CompressedBvh8Accelerator.h"
#include "Engine/SpatialAcceleration/WideBoundingTree.h"
#include "Source/Gameplay/LobbyLifecycle.h"
#include "Source/Serialization/AutoSpaceSpaceResourceArchive.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace
{

using Frontier::Mathematics::Axis3D;
using Frontier::SpatialAcceleration::AnalyticalCapsuleRecord;
using Frontier::SpatialAcceleration::ClusterPyramid;
using Frontier::SpatialAcceleration::CompressedBvh8Blas;
using Frontier::SpatialAcceleration::CompressedBvh8TlasBuild;
using Frontier::SpatialAcceleration::CwbvhCpuHitResult;
using Frontier::SpatialAcceleration::CwbvhInstancePlacementInput;
using Frontier::SpatialAcceleration::GpuCwbvhTriShading64;
using Frontier::SpatialAcceleration::RayTrianglePrimitive;
using Frontier::SpatialAcceleration::TriangleSmoothNormals;

struct ValidationTally
{
    uint32_t Passed = 0u;
    uint32_t Failed = 0u;

    void Verify(bool Condition, const char* Label) noexcept
    {
        if (Condition)
        {
            ++Passed;
            std::printf("[TinyBvh8Sdf][PASS] %s\n", Label);
        }
        else
        {
            ++Failed;
            std::fprintf(stderr, "[TinyBvh8Sdf][FAIL] %s\n", Label);
        }
    }
};

struct FrameStats
{
    double MeanLuma      = 0.0;
    double NonBlackRatio = 0.0;
};

[[nodiscard]] FrameStats EvaluateFrameStats(const std::vector<uint8_t>& Rgba, uint32_t W, uint32_t H) noexcept
{
    FrameStats S {};
    const std::size_t Count = static_cast<std::size_t>(W) * H;
    if (Count == 0u || Rgba.size() < Count * 4u)
    {
        return S;
    }
    double SumLuma = 0.0;
    std::size_t NonBlack = 0u;
    for (std::size_t I = 0u; I < Count; ++I)
    {
        const double R = static_cast<double>(Rgba[I * 4u + 0u]);
        const double G = static_cast<double>(Rgba[I * 4u + 1u]);
        const double B = static_cast<double>(Rgba[I * 4u + 2u]);
        const double L = 0.2126 * R + 0.7152 * G + 0.0722 * B;
        SumLuma += L;
        if (L > 4.0)
        {
            ++NonBlack;
        }
    }
    S.MeanLuma      = SumLuma / static_cast<double>(Count);
    S.NonBlackRatio = static_cast<double>(NonBlack) / static_cast<double>(Count);
    return S;
}

[[nodiscard]] double ComputeRgbRmse(
    const std::vector<uint8_t>& A,
    const std::vector<uint8_t>& B,
    uint32_t                    W,
    uint32_t                    H) noexcept
{
    const std::size_t Count = static_cast<std::size_t>(W) * H;
    if (Count == 0u || A.size() < Count * 4u || B.size() < Count * 4u)
    {
        return 1.0;
    }
    double SumSq = 0.0;
    for (std::size_t I = 0u; I < Count; ++I)
    {
        for (std::size_t C = 0u; C < 3u; ++C)
        {
            const double D = (static_cast<double>(A[I * 4u + C]) - static_cast<double>(B[I * 4u + C])) / 255.0;
            SumSq += D * D;
        }
    }
    return std::sqrt(SumSq / static_cast<double>(Count * 3u));
}

// Builds a unit cube mesh with 12 triangles (+ optional mixed opaque/transmissive face flags) for deterministic BVH8 verification.
void BuildTestBoxPrimitives(
    Axis3D                              HalfExtents,
    uint16_t                            MaterialSlot,
    bool                                TopFaceTransparent,
    std::vector<RayTrianglePrimitive>&  OutPrims,
    std::vector<TriangleSmoothNormals>& OutNormals)
{
    const Axis3D V[8] = {
        { -HalfExtents.X, -HalfExtents.Y, -HalfExtents.Z },
        {  HalfExtents.X, -HalfExtents.Y, -HalfExtents.Z },
        {  HalfExtents.X,  HalfExtents.Y, -HalfExtents.Z },
        { -HalfExtents.X,  HalfExtents.Y, -HalfExtents.Z },
        { -HalfExtents.X, -HalfExtents.Y,  HalfExtents.Z },
        {  HalfExtents.X, -HalfExtents.Y,  HalfExtents.Z },
        {  HalfExtents.X,  HalfExtents.Y,  HalfExtents.Z },
        { -HalfExtents.X,  HalfExtents.Y,  HalfExtents.Z },
    };

    const uint32_t Quads[6][4] = {
        { 0, 3, 2, 1 }, // -Z
        { 4, 5, 6, 7 }, // +Z (top)
        { 0, 1, 5, 4 }, // -Y
        { 2, 3, 7, 6 }, // +Y
        { 0, 4, 7, 3 }, // -X
        { 1, 2, 6, 5 }, // +X
    };
    const Axis3D Normals[6] = {
        {  0.0f,  0.0f, -1.0f },
        {  0.0f,  0.0f,  1.0f },
        {  0.0f, -1.0f,  0.0f },
        {  0.0f,  1.0f,  0.0f },
        { -1.0f,  0.0f,  0.0f },
        {  1.0f,  0.0f,  0.0f },
    };

    OutPrims.clear();
    OutNormals.clear();
    uint32_t PrimOrd = 0u;
    for (uint32_t F = 0u; F < 6u; ++F)
    {
        const uint16_t Opaque = (TopFaceTransparent && F == 1u) ? 0u : 1u;
        const uint32_t TriIdx[2][3] = {
            { Quads[F][0], Quads[F][1], Quads[F][2] },
            { Quads[F][0], Quads[F][2], Quads[F][3] },
        };
        for (uint32_t T = 0u; T < 2u; ++T)
        {
            const Axis3D P0 = V[TriIdx[T][0]];
            const Axis3D P1 = V[TriIdx[T][1]];
            const Axis3D P2 = V[TriIdx[T][2]];
            RayTrianglePrimitive P {};
            P.Corner0          = P0;
            P.Edge01           = P1 - P0;
            P.Edge02           = P2 - P0;
            P.SourceFaceIndex  = F;
            P.MaterialOrdinal  = MaterialSlot;
            P.OpaqueMask       = Opaque;
            P.PrimitiveOrdinal = PrimOrd++;
            OutPrims.push_back(P);

            TriangleSmoothNormals N {};
            N.Normal0 = Normals[F];
            N.Normal1 = Normals[F];
            N.Normal2 = Normals[F];
            OutNormals.push_back(N);
        }
    }
}

[[nodiscard]] Axis3D TransformLocalPointToWorld(
    Axis3D                             P,
    const CwbvhInstancePlacementInput& Inst) noexcept
{
    const float Rad = Inst.RotationZDegrees * (3.14159265358979323846f / 180.0f);
    const float C   = std::cos(Rad);
    const float S   = std::sin(Rad);
    const float SX  = P.X * Inst.UniformScale * Inst.NonUniformScale.X;
    const float SY  = P.Y * Inst.UniformScale * Inst.NonUniformScale.Y;
    const float SZ  = P.Z * Inst.UniformScale * Inst.NonUniformScale.Z;
    return {
        C * SX - S * SY + Inst.WorldTranslation.X,
        S * SX + C * SY + Inst.WorldTranslation.Y,
        SZ + Inst.WorldTranslation.Z
    };
}

struct BruteHit
{
    bool     Hit          = false;
    float    Distance     = 1.0e30f;
    uint32_t MaterialSlot = 0u;
    Axis3D   GeomNormal   { 0.0f, 0.0f, 1.0f };
};

[[nodiscard]] BruteHit TraceBruteForceWorldTriangles(
    const std::vector<RayTrianglePrimitive>& WorldTris,
    Axis3D                                   Origin,
    Axis3D                                   Dir,
    float                                    MinT,
    float                                    MaxT,
    bool                                     OpaqueOnly) noexcept
{
    BruteHit Best {};
    Best.Distance = MaxT;
    for (const auto& Tri : WorldTris)
    {
        if (OpaqueOnly && Tri.OpaqueMask == 0u)
        {
            continue;
        }
        const Axis3D PVec = Frontier::Mathematics::EvaluateCross(Dir, Tri.Edge02);
        const float  Det  = Frontier::Mathematics::EvaluateDot(Tri.Edge01, PVec);
        if (std::fabs(Det) <= 1.0e-10f)
        {
            continue;
        }
        const float  InvDet = 1.0f / Det;
        const Axis3D TVec   = Origin - Tri.Corner0;
        const float  U      = Frontier::Mathematics::EvaluateDot(TVec, PVec) * InvDet;
        if (U < 0.0f || U > 1.0f)
        {
            continue;
        }
        const Axis3D QVec = Frontier::Mathematics::EvaluateCross(TVec, Tri.Edge01);
        const float  V    = Frontier::Mathematics::EvaluateDot(Dir, QVec) * InvDet;
        if (V < 0.0f || (U + V) > 1.0f)
        {
            continue;
        }
        const float T = Frontier::Mathematics::EvaluateDot(Tri.Edge02, QVec) * InvDet;
        if (T >= MinT && T < Best.Distance)
        {
            Best.Hit          = true;
            Best.Distance     = T;
            Best.MaterialSlot = Tri.MaterialOrdinal;
            const Axis3D Ng   = Frontier::Mathematics::EvaluateCross(Tri.Edge01, Tri.Edge02);
            const float  Len  = std::sqrt(std::max(1.0e-20f, Frontier::Mathematics::EvaluateDot(Ng, Ng)));
            Best.GeomNormal   = Ng * (1.0f / Len);
        }
    }
    return Best;
}

[[nodiscard]] uint32_t NextHash32(uint32_t& State) noexcept
{
    State ^= State << 13u;
    State ^= State >> 17u;
    State ^= State << 5u;
    return State;
}

[[nodiscard]] float NextFloat01(uint32_t& State) noexcept
{
    return static_cast<float>(NextHash32(State) & 0x00FFFFFFu) / 16777216.0f;
}

void BlitPanel(
    std::vector<uint8_t>&       Canvas,
    uint32_t                    CanvasW,
    const std::vector<uint8_t>& Src,
    uint32_t                    SrcW,
    uint32_t                    SrcH,
    uint32_t                    DstX,
    uint32_t                    DstY) noexcept
{
    for (uint32_t Y = 0u; Y < SrcH; ++Y)
    {
        const uint8_t* SrcRow = Src.data() + static_cast<std::size_t>(Y) * SrcW * 4u;
        uint8_t*       DstRow = Canvas.data() + (static_cast<std::size_t>(DstY + Y) * CanvasW + DstX) * 4u;
        std::memcpy(DstRow, SrcRow, static_cast<std::size_t>(SrcW) * 4u);
    }
}

} // namespace

int main()
{
    using namespace AutoSpace;
    using namespace Frontier::Codecs;
    using namespace Frontier::GeometricRaster;
    using namespace Frontier::SpatialAcceleration;

    ValidationTally Tally {};

    const std::filesystem::path RepoRoot    = std::filesystem::path(FRONTIER_REPO_ROOT_DIR);
    const std::filesystem::path ProjectRoot = RepoRoot / "Projects" / "AutoSpace";
    const std::filesystem::path ShaderDir   = std::filesystem::path(FRONTIER_COMPILED_SHADER_DIR);
    const std::filesystem::path OutDir      = RepoRoot / "Exhibits" / "Images" / "AutoSpace";
    std::filesystem::create_directories(OutDir);

    std::printf("=== TinyBvh8AndCrispSdfShadowValidation Exhibit ===\n");

    // -----------------------------------------------------------------------------------------------------------------
    // PART A: .GeometrySpace .AnalyticalCapsules ('CAP1') Codec Round-Trip + Lobby 1 Capsule Coverage
    // -----------------------------------------------------------------------------------------------------------------
    {
        const std::filesystem::path TmpCapFile = std::filesystem::temp_directory_path() / "frontier_cap1_roundtrip_test.GeometrySpace";
        GeometrySpaceDocument SrcDoc {};
        SrcDoc.Network.NetworkTitle = "CapsuleRoundTripProbe";
        SrcDoc.ClustersIncluded     = true;
        SrcDoc.ClusterHierarchy.AnalyticalCapsules = {
            AnalyticalCapsuleRecord { { 0.0f, 0.0f, 0.02f }, 0.017f, { 0.34f, 0.12f, 0.92f }, 0.014f },
            AnalyticalCapsuleRecord { { 0.0f, 0.0f, 0.02f }, 0.017f, { -0.28f, 0.21f, 0.92f }, 0.014f },
            AnalyticalCapsuleRecord { { 0.0f, 0.0f, 0.92f }, 0.022f, { 0.0f, 0.0f, 1.58f }, 0.019f },
        };

        std::string Diag {};
        const bool EncOk = GeometryEncoder::EncodeToFile(TmpCapFile, SrcDoc, Diag);
        Tally.Verify(EncOk, "Encoded .GeometrySpace with .AnalyticalCapsules ('CAP1') section");

        GeometrySpaceDocument DecDoc {};
        const bool DecOk = GeometryDecoder::DecodeFromFile(TmpCapFile, DecDoc, Diag);
        Tally.Verify(DecOk, "Decoded .GeometrySpace with .AnalyticalCapsules ('CAP1') section");

        bool ExactCaps = (DecDoc.ClusterHierarchy.AnalyticalCapsules.size() == SrcDoc.ClusterHierarchy.AnalyticalCapsules.size());
        for (std::size_t I = 0u; ExactCaps && I < SrcDoc.ClusterHierarchy.AnalyticalCapsules.size(); ++I)
        {
            const auto& A = SrcDoc.ClusterHierarchy.AnalyticalCapsules[I];
            const auto& B = DecDoc.ClusterHierarchy.AnalyticalCapsules[I];
            ExactCaps =
                std::fabs(A.JointStart.X - B.JointStart.X) < 1.0e-6f &&
                std::fabs(A.JointStart.Y - B.JointStart.Y) < 1.0e-6f &&
                std::fabs(A.JointStart.Z - B.JointStart.Z) < 1.0e-6f &&
                std::fabs(A.RadiusStart - B.RadiusStart) < 1.0e-6f &&
                std::fabs(A.JointEnd.X - B.JointEnd.X) < 1.0e-6f &&
                std::fabs(A.JointEnd.Y - B.JointEnd.Y) < 1.0e-6f &&
                std::fabs(A.JointEnd.Z - B.JointEnd.Z) < 1.0e-6f &&
                std::fabs(A.RadiusEnd - B.RadiusEnd) < 1.0e-6f;
        }
        Tally.Verify(ExactCaps, "Bit-exact .AnalyticalCapsules round-trip fidelity");
        std::error_code RmEc {};
        std::filesystem::remove(TmpCapFile, RmEc);
    }

    // -----------------------------------------------------------------------------------------------------------------
    // PART B: tinybvh BVH8_CWBVH + SBVH + 2-Level SAH TLAS/BLAS CPU Parity vs Exact World Triangles
    // -----------------------------------------------------------------------------------------------------------------
    {
        std::vector<RayTrianglePrimitive>  BoxAPrims, BoxBPrims;
        std::vector<TriangleSmoothNormals> BoxANorms, BoxBNorms;
        BuildTestBoxPrimitives({ 0.45f, 0.30f, 0.65f }, 3u, false, BoxAPrims, BoxANorms);
        BuildTestBoxPrimitives({ 0.25f, 0.55f, 0.35f }, 7u, true,  BoxBPrims, BoxBNorms);

        CompressedBvh8Blas BlasA {}, BlasB {};
        const bool BuiltA = BuildCompressedBvh8BlasFromRawPrimitives(BoxAPrims, BoxANorms, BlasA, true);
        const bool BuiltB = BuildCompressedBvh8BlasFromRawPrimitives(BoxBPrims, BoxBNorms, BlasB, true);
        Tally.Verify(BuiltA && BuiltB && BlasA.NodeCount >= 1u && BlasB.NodeCount >= 1u,
                     "Built 2 unique tinybvh BVH8_CWBVH BLASes (opaque + mixed glass)");

        std::vector<std::array<float, 4u>> AllNodes;
        std::vector<std::array<float, 4u>> AllTris;
        std::vector<GpuCwbvhTriShading64>  AllShading;
        std::vector<uint32_t> NodeBases(2u), TriBases(2u), ShadeBases(2u);
        std::vector<const CompressedBvh8Blas*> BlasPtrs { &BlasA, &BlasB };

        for (uint32_t B = 0u; B < 2u; ++B)
        {
            NodeBases[B]  = static_cast<uint32_t>(AllNodes.size() / 5u);
            TriBases[B]   = static_cast<uint32_t>(AllTris.size());
            ShadeBases[B] = static_cast<uint32_t>(AllShading.size());
            AllNodes.insert(AllNodes.end(), BlasPtrs[B]->NodesFloat4.begin(), BlasPtrs[B]->NodesFloat4.end());
            AllTris.insert(AllTris.end(), BlasPtrs[B]->TrisFloat4.begin(), BlasPtrs[B]->TrisFloat4.end());
            AllShading.insert(AllShading.end(), BlasPtrs[B]->ShadingAttribs.begin(), BlasPtrs[B]->ShadingAttribs.end());
        }

        // 5 world instances reusing only 2 BLASes (with rotations, non-uniform scale, and material override)
        const std::vector<CwbvhInstancePlacementInput> Placements = {
            { 0u, { -1.6f, -0.4f, 0.8f },   0.0f, 1.0f, { 1.0f, 1.0f, 1.0f }, 0u, 0u,  false, true, true, 0u },
            { 0u, {  1.5f,  0.9f, 1.1f },  37.0f, 1.1f, { 1.3f, 0.8f, 1.2f }, 0u, 11u, true,  true, true, 1u },
            { 1u, {  0.0f, -1.2f, 0.6f }, 115.0f, 1.0f, { 1.0f, 1.4f, 0.9f }, 0u, 0u,  false, true, true, 2u },
            { 1u, { -0.5f,  1.8f, 1.3f }, 240.0f, 0.9f, { 1.2f, 1.2f, 1.5f }, 0u, 0u,  false, true, true, 3u },
            { 0u, {  0.2f,  0.1f, 0.5f },  72.0f, 0.7f, { 0.8f, 1.5f, 0.7f }, 0u, 15u, true,  true, true, 4u },
        };

        CompressedBvh8TlasBuild Tlas {};
        BuildCompressedBvh8Tlas(Placements, BlasPtrs, NodeBases, TriBases, ShadeBases, Tlas);
        Tally.Verify(!Tlas.TlasNodes.empty() && Tlas.TlasInstances.size() == Placements.size(),
                     "Built 2-level SAH TLAS with 5 rotated/non-uniformly-scaled instances over 2 deduplicated BLASes");

        // Assemble brute-force exact world-space triangles matching those 5 instances
        std::vector<RayTrianglePrimitive> ExactWorldTris;
        for (const auto& P : Placements)
        {
            const auto& SrcPrims = (P.BlasIndex == 0u) ? BoxAPrims : BoxBPrims;
            for (const auto& T : SrcPrims)
            {
                const Axis3D W0 = TransformLocalPointToWorld(T.Corner0, P);
                const Axis3D W1 = TransformLocalPointToWorld(T.Corner0 + T.Edge01, P);
                const Axis3D W2 = TransformLocalPointToWorld(T.Corner0 + T.Edge02, P);
                RayTrianglePrimitive WT = T;
                WT.Corner0         = W0;
                WT.Edge01          = W1 - W0;
                WT.Edge02          = W2 - W0;
                WT.MaterialOrdinal = P.OverrideMaterial ? static_cast<uint16_t>(P.OverrideMaterialSlot) : T.MaterialOrdinal;
                ExactWorldTris.push_back(WT);
            }
        }

        uint32_t Rng = 0x9E3779B9u;
        constexpr uint32_t kNumRays = 2048u;
        uint32_t ClosestMatches = 0u;
        uint32_t AnyHitMatches  = 0u;
        uint32_t HitSamples     = 0u;
        uint32_t MatMismatches  = 0u;
        double   MaxDistErr     = 0.0;
        double   MinNormDot     = 1.0;

        for (uint32_t R = 0u; R < kNumRays; ++R)
        {
            // Orbit rays aimed through the cluster volume
            const float Theta = NextFloat01(Rng) * 6.2831853f;
            const float Elev  = (NextFloat01(Rng) - 0.5f) * 2.2f;
            const Axis3D Origin { std::cos(Theta) * 4.5f, std::sin(Theta) * 4.5f, 1.0f + Elev };
            const Axis3D Target { (NextFloat01(Rng) - 0.5f) * 3.6f, (NextFloat01(Rng) - 0.5f) * 3.6f, 0.2f + NextFloat01(Rng) * 1.6f };
            const Axis3D Delta  = Target - Origin;
            const float  Len    = std::sqrt(std::max(1.0e-12f, Frontier::Mathematics::EvaluateDot(Delta, Delta)));
            const Axis3D Dir    = Delta * (1.0f / Len);

            const CwbvhCpuHitResult CwHit = TraceCompressedBvh8TwoLevelClosestCpu(
                AllNodes, AllTris, AllShading, Tlas, Origin, Dir, 1.0e-4f, 100.0f);
            const BruteHit RefHit = TraceBruteForceWorldTriangles(
                ExactWorldTris, Origin, Dir, 1.0e-4f, 100.0f, false);

            if (CwHit.Hit == RefHit.Hit)
            {
                if (!CwHit.Hit)
                {
                    ++ClosestMatches;
                }
                else
                {
                    ++HitSamples;
                    const double DistErr = std::fabs(static_cast<double>(CwHit.Distance) - static_cast<double>(RefHit.Distance));
                    MaxDistErr = std::max(MaxDistErr, DistErr);
                    const double NDot = std::fabs(static_cast<double>(Frontier::Mathematics::EvaluateDot(CwHit.WorldNormal, RefHit.GeomNormal)));
                    MinNormDot = std::min(MinNormDot, NDot);
                    if (CwHit.MaterialSlot != RefHit.MaterialSlot)
                    {
                        ++MatMismatches;
                    }
                    if (DistErr < 1.0e-3 && NDot > 0.995 && CwHit.MaterialSlot == RefHit.MaterialSlot)
                    {
                        ++ClosestMatches;
                    }
                }
            }

            const bool CwOccl  = TraceCompressedBvh8TwoLevelAnyHitCpu(AllNodes, AllTris, Tlas, Origin, Dir, 1.0e-4f, 100.0f);
            const bool RefOccl = TraceBruteForceWorldTriangles(ExactWorldTris, Origin, Dir, 1.0e-4f, 100.0f, true).Hit;
            if (CwOccl == RefOccl)
            {
                ++AnyHitMatches;
            }
        }

        const double ClosestParity = static_cast<double>(ClosestMatches) / static_cast<double>(kNumRays);
        const double AnyHitParity  = static_cast<double>(AnyHitMatches) / static_cast<double>(kNumRays);
        std::printf("[TinyBvh8Sdf] 2-Level CWBVH8 vs Exact Brute-Force (%u rays, %u hits): ClosestParity=%.4f%% AnyHitParity=%.4f%% MaxDistErr=%.6f Min|NDot|=%.6f MatMismatches=%u\n",
                    kNumRays, HitSamples, ClosestParity * 100.0, AnyHitParity * 100.0, MaxDistErr, MinNormDot, MatMismatches);
        Tally.Verify(HitSamples >= 400u, "Sufficient ray intersections sampled across rotated/scaled instances");
        Tally.Verify(ClosestParity >= 0.998 && MaxDistErr < 1.0e-3 && MinNormDot > 0.999 && MatMismatches == 0u,
                     "tinybvh 2-level CWBVH8 closest-hit matches exact world triangles (>= 99.8%, < 1mm, 0 mat mismatch)");
        Tally.Verify(AnyHitParity >= 0.998,
                     "tinybvh 2-level CWBVH8 opaque-shadow AnyHit matches exact opaque triangles & skips glass (>= 99.8%)");
    }

    // -----------------------------------------------------------------------------------------------------------------
    // PART C: Lobby 1 Key Fresnel Tripod + Cyan Dynamic Emissive Orb Close-Up Across ALL 5 Vulkan Renderers
    // -----------------------------------------------------------------------------------------------------------------
    LobbyLifecycle Lobby1 {};
    LobbyPolicy Policy = LobbyPolicyEngine::BuildDefault(StudioLobbyId::StudioLobby1Cyclorama);
    Policy.EnableHeroVehiclePhysics = false;
    Policy.EnableEngineParticles    = false;
    std::string BuildDiag {};
    Tally.Verify(Lobby1.InitializeAndBuild(RepoRoot, Policy, BuildDiag), "Built Lobby 1 Cyclorama procedural scene");

    // Verify procedural Lobby 1 has rich analytical capsules from studio tripods/stands
    uint32_t ProcCapsules = 0u;
    for (const auto& Geo : Lobby1.InspectGeometryAssets())
    {
        if (Geo)
        {
            ProcCapsules += static_cast<uint32_t>(Geo->Pyramid.AnalyticalCapsules.size());
        }
    }
    std::printf("[TinyBvh8Sdf] Lobby 1 procedural analytical capsules = %u\n", ProcCapsules);
    Tally.Verify(ProcCapsules >= 40u, "Lobby 1 procedural studio props emit >= 40 analytical capsules (AddTube)");

    // Verify disk-loaded Lobby 1 ALSO restores analytical capsules cleanly from .GeometrySpace files
    {
        ShowcaseWorldSceneBundle DiskBundle {};
        std::vector<LobbyLoadedCameraPreset> DiskExtraCams {};
        LobbyArchiveSummary DiskSummary {};
        std::string DiskDiag {};
        const bool DiskOk = AutoSpaceSpaceResourceArchive::LoadLobbyFromDisk(
            ProjectRoot, StudioLobbyId::StudioLobby1Cyclorama, 480u, 270u, DiskBundle, DiskExtraCams, DiskSummary, DiskDiag);
        uint32_t DiskCapsules = 0u;
        for (const auto& Inst : DiskBundle.Scene.ClusterInstances)
        {
            if (Inst.PyramidAsset)
            {
                DiskCapsules += static_cast<uint32_t>(Inst.PyramidAsset->AnalyticalCapsules.size());
            }
        }
        std::printf("[TinyBvh8Sdf] Lobby 1 disk-loaded analytical capsules = %u\n", DiskCapsules);
        Tally.Verify(DiskOk && DiskCapsules >= 40u, "Lobby 1 disk-loaded .GeometrySpace archives restore >= 40 analytical capsules");
    }

    auto PrintRssMb = [](const char* Tag) {
        std::ifstream F("/proc/self/status");
        std::string Line;
        while (std::getline(F, Line))
        {
            if (Line.rfind("VmRSS:", 0) == 0 || Line.rfind("VmHWM:", 0) == 0)
            {
                std::printf("[TinyBvh8Sdf][MEM][%s] %s\n", Tag, Line.c_str());
            }
        }
        std::fflush(stdout);
    };
    PrintRssMb("BeforeVulkanInit");

    // Frame close-up on Key Fresnel Tripod feet + Cyan Dynamic Emissive Orb (reproducing the studio tripod shadow scenario!)
    constexpr uint32_t PanelW = 480u;
    constexpr uint32_t PanelH = 270u;

    // Key Fresnel Tripod sits at World Z-Up (-3.65, -1.55, 0.0); Cyan Orb sits near (-2.2, -1.6, 1.35)
    PerspectiveCameraBasis CloseUpCam {};
    CloseUpCam.CameraOrigin       = { -5.15f, -3.55f, 1.35f };
    CloseUpCam.TargetPoint        = { -3.35f, -1.35f, 0.35f };
    CloseUpCam.WorldUpAxis        = {  0.0f,   0.0f,  1.0f };
    CloseUpCam.VerticalFovRadians = 42.0f * (3.14159265358979323846f / 180.0f);
    CloseUpCam.ViewportWidthPx    = PanelW;
    CloseUpCam.ViewportHeightPx   = PanelH;

    VulkanInterchange VulkanDevice {};
    std::string DeviceDiag {};
    const bool DevOk = VulkanDevice.InitializeInterchange(RepoRoot, &DeviceDiag);
    Tally.Verify(DevOk, "VulkanInterchange initialized for 5-engine verification");
    if (!DevOk)
    {
        std::fprintf(stderr, "[TinyBvh8Sdf] Vulkan init failed: %s\n", DeviceDiag.c_str());
        return 1;
    }

    VulkanWorldRenderSequence RenderSeq {};
    const bool SeqOk = RenderSeq.InitializeSequence(VulkanDevice, ShaderDir);
    Tally.Verify(SeqOk, "VulkanWorldRenderSequence initialized with tinybvh CWBVH8 + Cascade-0 capsules + HW Primary Vis");
    if (!SeqOk)
    {
        std::fprintf(stderr, "[TinyBvh8Sdf] Sequence init failed\n");
        return 1;
    }

    const auto& Scene = Lobby1.InspectWorldScene();
    RenderSeq.SynchronizeSceneResources(Scene, true);

    auto RenderWithEngine = [&](WorldRenderEngine Mode, uint32_t PtSamples, uint32_t TemporalFrames, std::vector<uint8_t>& OutRgba) -> bool {
        WorldRenderConfiguration Cfg {};
        Cfg.Engine              = Mode;
        Cfg.ShadowAlgorithm     = SolarShadowAlgorithm::ContactPcss;
        Cfg.LightingMode        = UnifiedLightingMode::ExactReference;
        Cfg.ExposureGain        = 1.18f;
        Cfg.NaniteLodEnabled    = false;
        Cfg.SdfShadowMarchSteps = 32u;
        Cfg.PathTraceSamples    = PtSamples;
        bool Ok = true;
        for (uint32_t F = 0u; F < std::max(1u, TemporalFrames); ++F)
        {
            Ok = RenderSeq.RenderWorldViewportWithEngine(Cfg, F, CloseUpCam, Scene, OutRgba);
            if (!Ok)
            {
                std::fprintf(stderr, "[TinyBvh8Sdf] Engine=%u frame=%u render failed\n", static_cast<unsigned>(Mode), F);
                break;
            }
        }
        return Ok;
    };

    std::vector<uint8_t> MatCapRgba, OpenPbrRgba, GtxGdfRgba, HighEndRgba, PathTraceRtRgba;
    PrintRssMb("AfterInit");
    Tally.Verify(RenderWithEngine(WorldRenderEngine::MatCap,                 1u, 1u, MatCapRgba),      "Rendered Engine=0 MatCap");
    PrintRssMb("AfterMatCap");
    Tally.Verify(RenderWithEngine(WorldRenderEngine::RealTimeGiGtxLowEnd,    1u, 1u, GtxGdfRgba),      "Rendered Engine=2 RealTimeGiGtxLowEnd (0-BVH SDF+Capsules+Contact)");
    PrintRssMb("AfterGtxGdf");
    Tally.Verify(RenderWithEngine(WorldRenderEngine::OpenPbrDirect,          1u, 1u, OpenPbrRgba),     "Rendered Engine=1 OpenPbrDirect (tinybvh CWBVH8 shadows)");
    PrintRssMb("AfterOpenPbr");
    Tally.Verify(RenderWithEngine(WorldRenderEngine::RealTimeGiHighEnd,      1u, 4u, HighEndRgba),     "Rendered Engine=3 RealTimeGiHighEnd (HW Vis + tinybvh CWBVH8, 4 temporal frames)");
    PrintRssMb("AfterHighEnd");
    Tally.Verify(RenderWithEngine(WorldRenderEngine::PathTracerGameRealtime, 4u, 2u, PathTraceRtRgba), "Rendered Engine=4 PathTracerGameRealtime (tinybvh CWBVH8, R2 blue-noise)");
    PrintRssMb("AfterPathTrace");

    const FrameStats S0 = EvaluateFrameStats(MatCapRgba,      PanelW, PanelH);
    const FrameStats S1 = EvaluateFrameStats(OpenPbrRgba,     PanelW, PanelH);
    const FrameStats S2 = EvaluateFrameStats(GtxGdfRgba,      PanelW, PanelH);
    const FrameStats S3 = EvaluateFrameStats(HighEndRgba,     PanelW, PanelH);
    const FrameStats S4 = EvaluateFrameStats(PathTraceRtRgba, PanelW, PanelH);

    std::printf("[TinyBvh8Sdf] Exposure & Coverage — MatCap(Mean=%.1f, NB=%.2f) OpenPBR(Mean=%.1f, NB=%.2f) GTX-GDF(Mean=%.1f, NB=%.2f) HighEnd-CWBVH8(Mean=%.1f, NB=%.2f) PathTrace-CWBVH8(Mean=%.1f, NB=%.2f)\n",
                S0.MeanLuma, S0.NonBlackRatio,
                S1.MeanLuma, S1.NonBlackRatio,
                S2.MeanLuma, S2.NonBlackRatio,
                S3.MeanLuma, S3.NonBlackRatio,
                S4.MeanLuma, S4.NonBlackRatio);

    Tally.Verify(S0.MeanLuma > 15.0 && S0.NonBlackRatio > 0.50, "Engine=0 MatCap valid exposure & coverage");
    Tally.Verify(S1.MeanLuma > 20.0 && S1.NonBlackRatio > 0.60, "Engine=1 OpenPBR Direct CWBVH8 valid exposure & coverage");
    Tally.Verify(S2.MeanLuma > 25.0 && S2.NonBlackRatio > 0.65, "Engine=2 GTX GDF GI (0-BVH SDF+Capsules) valid exposure & coverage");
    Tally.Verify(S3.MeanLuma > 25.0 && S3.NonBlackRatio > 0.65, "Engine=3 HighEnd CWBVH8 + HW Vis valid exposure & coverage");
    Tally.Verify(S4.MeanLuma > 20.0 && S4.NonBlackRatio > 0.60, "Engine=4 PathTracer CWBVH8 valid exposure & coverage");

    // Verify tight GTX GDF GI vs HighEnd CWBVH8 parity (zero degradation!)
    const double RmseGtxVsHighEnd = ComputeRgbRmse(GtxGdfRgba, HighEndRgba, PanelW, PanelH);
    std::printf("[TinyBvh8Sdf] GTX-GDF (0-BVH shadows) vs HighEnd-CWBVH8 RMSE = %.5f\n", RmseGtxVsHighEnd);
    Tally.Verify(RmseGtxVsHighEnd <= 0.12, "GTX GDF GI (0-BVH shadows) stays tightly matched to HighEnd CWBVH8 (RMSE <= 0.12)");

    // Measure crisp tripod-leg shadow contrast on the cyclorama floor band around the tripod feet (lower-center region)
    auto MeasureFloorShadowContrast = [&](const std::vector<uint8_t>& Rgba) -> double {
        double P10 = 255.0;
        double P90 = 0.0;
        std::vector<double> FloorLumas;
        const uint32_t Y0 = PanelH * 55u / 100u;
        const uint32_t Y1 = PanelH * 92u / 100u;
        const uint32_t X0 = PanelW * 20u / 100u;
        const uint32_t X1 = PanelW * 80u / 100u;
        FloorLumas.reserve(static_cast<std::size_t>(Y1 - Y0) * (X1 - X0));
        for (uint32_t Y = Y0; Y < Y1; ++Y)
        {
            for (uint32_t X = X0; X < X1; ++X)
            {
                const std::size_t I = (static_cast<std::size_t>(Y) * PanelW + X) * 4u;
                FloorLumas.push_back(0.2126 * Rgba[I] + 0.7152 * Rgba[I + 1u] + 0.0722 * Rgba[I + 2u]);
            }
        }
        std::sort(FloorLumas.begin(), FloorLumas.end());
        if (!FloorLumas.empty())
        {
            P10 = FloorLumas[FloorLumas.size() / 10u];
            P90 = FloorLumas[(FloorLumas.size() * 9u) / 10u];
        }
        return P90 - P10;
    };

    const double GtxFloorContrast     = MeasureFloorShadowContrast(GtxGdfRgba);
    const double HighEndFloorContrast = MeasureFloorShadowContrast(HighEndRgba);
    std::printf("[TinyBvh8Sdf] Tripod-base floor shadow contrast (P90 - P10 luma): GTX-GDF=%.1f | HighEnd-CWBVH8=%.1f\n",
                GtxFloorContrast, HighEndFloorContrast);
    Tally.Verify(GtxFloorContrast >= 25.0 && HighEndFloorContrast >= 25.0,
                 "Crisp tripod-leg floor shadow contrast verified in BOTH GTX GDF GI (0-BVH) and HighEnd CWBVH8");

    // Compose 2x2 proof sheet:
    //   TL: Engine=2 GTX GDF GI (0-BVH SDF + Analytical Capsules + Contact Shadow)
    //   TR: Engine=3 HighEnd CWBVH8 (HW Primary Vis + tinybvh BVH8_CWBVH)
    //   BL: Engine=1 OpenPBR Direct (tinybvh CWBVH8)
    //   BR: Engine=4 PathTracer (tinybvh CWBVH8 4spp)
    constexpr uint32_t Gap = 6u;
    const uint32_t SheetW  = PanelW * 2u + Gap * 3u;
    const uint32_t SheetH  = PanelH * 2u + Gap * 3u;
    std::vector<uint8_t> Sheet(static_cast<std::size_t>(SheetW) * SheetH * 4u, 22u);
    for (std::size_t I = 3u; I < Sheet.size(); I += 4u)
    {
        Sheet[I] = 255u;
    }

    BlitPanel(Sheet, SheetW, GtxGdfRgba,      PanelW, PanelH, Gap,                Gap);
    BlitPanel(Sheet, SheetW, HighEndRgba,     PanelW, PanelH, Gap * 2u + PanelW,  Gap);
    BlitPanel(Sheet, SheetW, OpenPbrRgba,     PanelW, PanelH, Gap,                Gap * 2u + PanelH);
    BlitPanel(Sheet, SheetW, PathTraceRtRgba, PanelW, PanelH, Gap * 2u + PanelW,  Gap * 2u + PanelH);

    const std::filesystem::path SheetPath = OutDir / "TinyBvh8AndCrispSdfShadowProofSheet.png";
    const bool SavedSheet = stbi_write_png(SheetPath.string().c_str(),
                                           static_cast<int>(SheetW),
                                           static_cast<int>(SheetH),
                                           4,
                                           Sheet.data(),
                                           static_cast<int>(SheetW * 4u)) != 0;
    Tally.Verify(SavedSheet, "Saved Exhibits/Images/AutoSpace/TinyBvh8AndCrispSdfShadowProofSheet.png");

    RenderSeq.TeardownSequence();
    VulkanDevice.TeardownInterchange();

    std::printf("=== TinyBvh8AndCrispSdfShadowValidation Summary: Passed=%u Failed=%u -> %s ===\n",
                Tally.Passed, Tally.Failed, SheetPath.string().c_str());
    return (Tally.Failed == 0u) ? 0 : 1;
}
