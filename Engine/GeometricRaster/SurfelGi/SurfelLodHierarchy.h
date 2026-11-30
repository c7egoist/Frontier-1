/*============================================================================================================================================
                                                        SURFELLODHIERARCHY.H
============================================================================================================================================*/
// Nanite-style Bottom-Up Surfel Level-Of-Detail Hierarchy (1:1 port of AutoSpace HTML SurfelLodHierarchy.js).

#pragma once

#include "Engine/GeometricRaster/SurfelGi/SurfelLatticeSampler.h"

#include <array>
#include <cstdint>
#include <vector>

namespace Frontier::GeometricRaster
{

inline constexpr uint32_t kMaxSurfelLodLevels = 8u;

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

} // namespace Frontier::GeometricRaster
