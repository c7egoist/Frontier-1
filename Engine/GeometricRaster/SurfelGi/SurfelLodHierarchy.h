/*============================================================================================================================================
                                                        SURFELLODHIERARCHY.H
============================================================================================================================================*/
// Nanite-style Bottom-Up Surfel Level-Of-Detail Hierarchy (1:1 port of AutoSpace HTML SurfelLodHierarchy.js).

#pragma once

#include "Engine/GeometricRaster/SurfelGi/SurfelLatticeSampler.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace Frontier::GeometricRaster
{

inline constexpr uint32_t kMaxSurfelLodLevels        = 8u;
inline constexpr uint32_t kSurfelLodBakedMagic       = 0x484C5346u; // "FSLH"
inline constexpr uint32_t kSurfelLodBakedFormatVer   = 1u;

struct SurfelLodForest
{
    uint32_t               NodeCount = 0u;
    uint32_t               LeafCount = 0u;
    std::vector<float>     Px {};
    std::vector<float>     Py {};
    std::vector<float>     Pz {};
    std::vector<float>     Nx {};
    std::vector<float>     Ny {};
    std::vector<float>     Nz {};
    std::vector<float>     Radius {};
    std::vector<float>     Error {};
    std::vector<float>     RayBiasError {}; // P2: Per-surfel surface plane-sag + curvature ray-origin bias (EA GIBS2)
    std::vector<float>     Bound {};
    std::vector<float>     Area {};
    std::vector<uint16_t>  MatSlot {};
    std::vector<uint8_t>   Level {};
    std::vector<uint16_t>  ObjIdx {};
    std::vector<int32_t>   Parent {};
    std::vector<int32_t>   FirstChild {};
    std::vector<uint16_t>  ChildCount {};
    std::vector<int32_t>   Roots {};
    std::array<uint32_t, kMaxSurfelLodLevels> LevelHistogram {};
};

struct SurfelLodBuildObject
{
    uint16_t                       ObjIdx        = 0u;
    std::vector<LatticeSurfelLeaf> Leaves        {};
    float                          FinestSpacing = 0.24f;
    float                          RadiusRatio   = 2.26f;
    uint32_t                       MaxPerVoxel   = 3u;
};

[[nodiscard]] SurfelLodForest BuildSurfelLodForest(
    const std::vector<SurfelLodBuildObject>& Objects,
    float                                    MaxSpacingM = 16.0f);

// P4: Baked Multi-LOD Surfel Hierarchy (LOD 0..7) Deterministic Binary Codec & Streaming Cache ("FSLH" v1)
[[nodiscard]] uint64_t ComputeSurfelLodContentHash(
    const SpatialAcceleration::ClusterPyramid& Pyramid,
    uint32_t                                   DefaultMatSlot,
    float                                      LocalSpacing,
    float                                      RadiusRatio,
    uint32_t                                   MaxPerVoxel,
    float                                      MaxSpacingM);

[[nodiscard]] bool SerializeSurfelLodForest(
    const SurfelLodForest& Forest,
    uint64_t               ContentHash,
    std::vector<uint8_t>&  OutBytes);

[[nodiscard]] bool DeserializeSurfelLodForest(
    const uint8_t*   Data,
    std::size_t      ByteCount,
    uint64_t         ExpectedContentHash,
    SurfelLodForest& OutForest);

[[nodiscard]] bool SaveSurfelLodForestToFile(
    const std::filesystem::path& FilePath,
    const SurfelLodForest&       Forest,
    uint64_t                     ContentHash);

[[nodiscard]] bool LoadSurfelLodForestFromFile(
    const std::filesystem::path& FilePath,
    uint64_t                     ExpectedContentHash,
    SurfelLodForest&             OutForest);

} // namespace Frontier::GeometricRaster
