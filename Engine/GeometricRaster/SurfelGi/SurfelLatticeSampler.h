/*============================================================================================================================================
                                                        SURFELLATTICESAMPLER.H
============================================================================================================================================*/
// Surface-Complete 3D Voxel-Normal Lattice Surfel Sampler (finest LOD level of the adaptive surfel hierarchy).
// 1:1 C++ port of AutoSpace HTML/WebGPU SurfelLatticeSampler.js + WorldSurfelCompiler.js adaptive spacing rules.

#pragma once

#include "Engine/MaterialSpace/CompactMaterialRegister.h"
#include "Engine/SpatialAcceleration/ClusterPyramid.h"

#include <cstdint>
#include <vector>

namespace Frontier::GeometricRaster
{

struct LatticeSurfelLeaf
{
    float    LocalX      = 0.0f; // [m]
    float    LocalY      = 0.0f; // [m]
    float    LocalZ      = 0.0f; // [m]
    float    NormalX     = 0.0f; // [-]
    float    NormalY     = 0.0f; // [-]
    float    NormalZ     = 1.0f; // [-]
    float    AreaSqM     = 0.0f; // [m^2] - Covered surface area (LOD merge weight)
    uint16_t RawMatSlot  = 0u;   // [idx] - Material slot on triangle
};

struct SurfelLatticeParams
{
    float    FinestSpacingM = 0.24f; // [m] - Finest voxel-normal lattice pitch
    float    RadiusRatio    = 2.26f; // [-] - Overlap disc radius / spacing ratio
    uint32_t MaxPerVoxel    = 3u;    // [-] - Max distinct normal bins per voxel
};

[[nodiscard]] inline uint32_t SurfelNormalBucket6(float Nx, float Ny, float Nz) noexcept
{
    const float Ax = (Nx < 0.0f) ? -Nx : Nx;
    const float Ay = (Ny < 0.0f) ? -Ny : Ny;
    const float Az = (Nz < 0.0f) ? -Nz : Nz;
    if (Ax >= Ay && Ax >= Az) return (Nx >= 0.0f) ? 0u : 1u;
    if (Ay >= Ax && Ay >= Az) return (Ny >= 0.0f) ? 2u : 3u;
    return (Nz >= 0.0f) ? 4u : 5u;
}

[[nodiscard]] inline uint64_t PackSurfelVoxelCoord64(int32_t Vx, int32_t Vy, int32_t Vz) noexcept
{
    const uint64_t Ux = static_cast<uint64_t>(Vx + 1048576) & 0x1FFFFFull;
    const uint64_t Uy = static_cast<uint64_t>(Vy + 1048576) & 0x1FFFFFull;
    const uint64_t Uz = static_cast<uint64_t>(Vz + 1048576) & 0x1FFFFFull;
    return (Ux << 42u) | (Uy << 21u) | Uz;
}

// Selects adaptive lattice parameters matching HTML WorldSurfelCompiler.js categories based on asset physical extent & triangle density.
[[nodiscard]] SurfelLatticeParams SelectAdaptiveLatticeParamsForBounds(
    const SpatialAcceleration::ClusterPyramid& Pyramid,
    float                                      WorldScale,
    float                                      BaseSpacingOverrideM = 0.24f) noexcept;

// Generates surface-complete area-weighted lattice surfels from all finest (Level 0) clusters of a ClusterPyramid.
[[nodiscard]] std::vector<LatticeSurfelLeaf> GenerateLatticeSurfelsForPyramid(
    const SpatialAcceleration::ClusterPyramid&    Pyramid,
    const MaterialSpace::CompactMaterialRegister& Materials,
    uint16_t                                      InstanceDefaultMaterialSlot,
    float                                         LocalSpacingM,
    uint32_t                                      MaxPerVoxel = 4u);

} // namespace Frontier::GeometricRaster
