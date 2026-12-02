/*============================================================================================================================================
                                                      COMPRESSEDBVH8ACCELERATOR.H
============================================================================================================================================*/
// 🧩 Two-level TLAS + per-asset 8-wide quantized CWBVH8 (tinybvh::BVH8_CWBVH + SBVH spatial splits) & split 48 B / 64 B triangle streams

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Mathematics/AxisCoordinates.h"
#include "Engine/SpatialAcceleration/ClusterPyramid.h"
#include "Engine/SpatialAcceleration/WideBoundingTree.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace Frontier::SpatialAcceleration
{

inline constexpr uint32_t kCompressedBvh8CacheMagic = 0x42574346u; // "FCWB"
inline constexpr uint32_t kCompressedBvh8CacheVer   = 1u;

//------------------------------------------------------------------------------------------------------------------------
//                                                    GPU-MIRRORED LAYOUTS
//------------------------------------------------------------------------------------------------------------------------

// Split shading-only triangle attribute record (64 B — NEVER read during AnyHit shadow traversal!).
struct alignas(16) GpuCwbvhTriShading64
{
    float    Normal0AndMeta[4]      {}; // xyz = Local smooth Normal0, w = bit_cast<float>(MetaWord)
    float    Normal1AndUvA[4]       {}; // xyz = Local smooth Normal1, w = bit_cast<float>(UvWordA)
    float    Normal2AndUvB[4]       {}; // xyz = Local smooth Normal2, w = bit_cast<float>(UvWordB)
    uint32_t MaterialClusterPack[4] {}; // x = MaterialSlot|(OpaqueBit<<16), y = LocalClusterOrd, z = PackedGeomN, w = bit_cast<float>(SelfErr)
};
static_assert(sizeof(GpuCwbvhTriShading64) == 64u, "GpuCwbvhTriShading64 must occupy 64 bytes.");

// Compact 2-level binary TLAS node (32 B — two nodes per GPU cache line).
struct alignas(16) GpuCwbvhTlasNode32
{
    float BoundsMinLeftFirst[4] {}; // xyz = World AABB min, w = bit_cast<float>(LeftChildOrFirstPrim)
    float BoundsMaxCount[4]     {}; // xyz = World AABB max, w = bit_cast<float>(PrimCount: 0 => internal, >0 => leaf)
};
static_assert(sizeof(GpuCwbvhTlasNode32) == 32u, "GpuCwbvhTlasNode32 must occupy 32 bytes.");

// Per-instance rigid transform + BLAS placement descriptor (128 B = 8 x float4).
struct alignas(16) GpuCwbvhTlasInstance128
{
    float    WorldToLocalRow0[4] {}; // xyz, w = inverse translation row 0
    float    WorldToLocalRow1[4] {}; // xyz, w = inverse translation row 1
    float    WorldToLocalRow2[4] {}; // xyz, w = inverse translation row 2
    float    LocalToWorldRow0[4] {}; // xyz, w = forward translation row 0
    float    LocalToWorldRow1[4] {}; // xyz, w = forward translation row 1
    float    LocalToWorldRow2[4] {}; // xyz, w = forward translation row 2
    uint32_t BlasOffsets[4]      {}; // x = NodeBaseIndex (in 80 B nodes), y = TriBaseFloat4 (in float4s), z = ShadingBaseIndex, w = ClusterBase
    uint32_t InstanceFlags[4]    {}; // x = Flags (bit0=Visible, bit1=CastShadows, bit2=OverrideMat), y = OverrideMatSlot, z = InstOrd, w = BlasNodeCount
};
static_assert(sizeof(GpuCwbvhTlasInstance128) == 128u, "GpuCwbvhTlasInstance128 must occupy 128 bytes.");

inline constexpr uint32_t kCwbvhInstanceFlagVisible          = 1u << 0u;
inline constexpr uint32_t kCwbvhInstanceFlagCastShadows      = 1u << 1u;
inline constexpr uint32_t kCwbvhInstanceFlagOverrideMaterial = 1u << 2u;
inline constexpr uint32_t kCwbvhInstanceThinGlassShadowBit   = 1u << 3u;
inline constexpr uint32_t kCwbvhOpaqueShadowBit              = 1u << 31u;

//------------------------------------------------------------------------------------------------------------------------
//                                                    BLAS & TLAS CONTAINERS
//------------------------------------------------------------------------------------------------------------------------

struct CompressedBvh8Blas
{
    std::vector<std::array<float, 4u>> NodesFloat4    {}; // [5 * NodeCount] 80 B per 8-wide quantized CWBVH8 node
    std::vector<std::array<float, 4u>> TrisFloat4     {}; // [3 * TriRefCount] 48 B per triangle (e1, e2, v0 with OpaqueBit|PrimId in v0.w)
    std::vector<GpuCwbvhTriShading64>  ShadingAttribs {}; // [UniqueTriCount] 64 B split shading attributes (normals/UVs/material)
    Mathematics::Axis3D                LocalBoundsMin { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D                LocalBoundsMax { 0.0f, 0.0f, 0.0f };
    uint32_t                           NodeCount      = 0u;
    uint32_t                           TriangleCount  = 0u;
    bool                               UsedSpatialSplits = false;
};

struct CwbvhInstancePlacementInput
{
    uint32_t            BlasIndex             = 0u;
    Mathematics::Axis3D WorldTranslation      { 0.0f, 0.0f, 0.0f };
    float               RotationXDegrees      = 0.0f;
    float               RotationYDegrees      = 0.0f;
    float               RotationZDegrees      = 0.0f;
    float               UniformScale          = 1.0f;
    Mathematics::Axis3D NonUniformScale       { 1.0f, 1.0f, 1.0f };
    uint32_t            ClusterBaseOrdinal    = 0u;
    uint32_t            OverrideMaterialSlot  = 0u;
    bool                OverrideMaterial      = false;
    bool                Visible               = true;
    bool                CastShadows           = true;
    bool                ThinGlassShadow       = false;
    uint32_t            InstanceOrdinal       = 0u;
};

struct CompressedBvh8TlasBuild
{
    std::vector<GpuCwbvhTlasNode32>      TlasNodes               {};
    std::vector<GpuCwbvhTlasInstance128> TlasInstances           {};
    std::vector<uint32_t>                TlasPrimIndices         {};
    std::vector<uint32_t>                TlasInstanceBlasIndices {}; // 1:1 BLAS index for each entry in TlasInstances (for Hardware RTX TLAS)
};

struct CwbvhCpuHitResult
{
    bool                Hit              = false;
    float               Distance         = 1.0e30f;
    float               BaryU            = 0.0f;
    float               BaryV            = 0.0f;
    uint32_t            InstanceIndex    = 0u;
    uint32_t            LocalTriangleIdx = 0u;
    uint32_t            MaterialSlot     = 0u;
    Mathematics::Axis3D WorldNormal      { 0.0f, 0.0f, 1.0f };
};

//------------------------------------------------------------------------------------------------------------------------
//                                                    BUILD & VERIFICATION API
//------------------------------------------------------------------------------------------------------------------------

// Extracts Level-0 non-degenerate triangle positions (9 floats per tri) + 64 B split shading attributes in 1:1 primitive order.
// Used directly by Hardware RTX BLAS builds (skipping CPU tinybvh SBVH) and internally by BuildCompressedBvh8BlasFromClusterPyramid.
[[nodiscard]] bool ExtractClusterPyramidLevel0ShadingAndPositions(
    const ClusterPyramid&       Pyramid,
    CompressedBvh8Blas&         OutShadingAndBoundsOnly,
    std::vector<float>*         OutFlatPositionsFloat3,
    bool*                       OutAllTrianglesOpaque = nullptr,
    const std::vector<uint8_t>* MaterialOpaqueFlags   = nullptr);

// Builds a single per-asset 8-wide quantized CWBVH8 BLAS (with SBVH spatial splits for meshes >= 16 triangles).
[[nodiscard]] bool BuildCompressedBvh8BlasFromClusterPyramid(
    const ClusterPyramid&  Pyramid,
    CompressedBvh8Blas&    OutBlas,
    bool                   EnableSpatialSplits = true,
    const std::vector<uint8_t>* MaterialOpaqueFlags = nullptr);

// Deterministic content hash & persistent binary codec ("FCWB" v1) for .cwbvh8 disk & sequential pack caching.
[[nodiscard]] uint64_t ComputeCompressedBvh8ContentHash(
    const ClusterPyramid&       Pyramid,
    bool                        EnableSpatialSplits,
    const std::vector<uint8_t>* MaterialOpaqueFlags = nullptr) noexcept;

[[nodiscard]] bool SerializeCompressedBvh8Blas(
    const CompressedBvh8Blas& Blas,
    uint64_t                  ContentHash,
    std::vector<uint8_t>&     OutBytes);

[[nodiscard]] bool DeserializeCompressedBvh8Blas(
    const uint8_t*      Data,
    std::size_t         ByteCount,
    uint64_t            ExpectedContentHash,
    CompressedBvh8Blas& OutBlas);

[[nodiscard]] bool SaveCompressedBvh8BlasToFile(
    const std::filesystem::path& FilePath,
    const CompressedBvh8Blas&    Blas,
    uint64_t                     ContentHash);

[[nodiscard]] bool LoadCompressedBvh8BlasFromFile(
    const std::filesystem::path& FilePath,
    uint64_t                     ExpectedContentHash,
    CompressedBvh8Blas&          OutBlas);

// Builds a single 8-wide quantized CWBVH8 BLAS directly from raw world-space RayTrianglePrimitive arrays.
[[nodiscard]] bool BuildCompressedBvh8BlasFromRawPrimitives(
    std::span<const RayTrianglePrimitive>  Primitives,
    std::span<const TriangleSmoothNormals> SmoothNormals,
    CompressedBvh8Blas&                    OutBlas,
    bool                                   EnableSpatialSplits = true);

// Builds the compact binary SAH TLAS + rigid instance transform table over existing resident BLAS bounds/offsets.
void BuildCompressedBvh8Tlas(
    std::span<const CwbvhInstancePlacementInput> Placements,
    std::span<const CompressedBvh8Blas*>         BlasTable,
    std::span<const uint32_t>                    BlasNodeBaseIndices,
    std::span<const uint32_t>                    BlasTriBaseFloat4s,
    std::span<const uint32_t>                    BlasShadingBaseIndices,
    CompressedBvh8TlasBuild&                     OutTlas);

// Deterministic CPU mirror traversal for automated bit-level parity verification against TinyBvh8Traversal.slang.
[[nodiscard]] CwbvhCpuHitResult TraceCompressedBvh8TwoLevelClosestCpu(
    std::span<const std::array<float, 4u>>   AllNodesFloat4,
    std::span<const std::array<float, 4u>>   AllTrisFloat4,
    std::span<const GpuCwbvhTriShading64>    AllShading,
    const CompressedBvh8TlasBuild&           Tlas,
    Mathematics::Axis3D                      Origin,
    Mathematics::Axis3D                      Direction,
    float                                    MinT,
    float                                    MaxT) noexcept;

[[nodiscard]] bool TraceCompressedBvh8TwoLevelAnyHitCpu(
    std::span<const std::array<float, 4u>>   AllNodesFloat4,
    std::span<const std::array<float, 4u>>   AllTrisFloat4,
    const CompressedBvh8TlasBuild&           Tlas,
    Mathematics::Axis3D                      Origin,
    Mathematics::Axis3D                      Direction,
    float                                    MinT,
    float                                    MaxT) noexcept;

} // namespace Frontier::SpatialAcceleration
