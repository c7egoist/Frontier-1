/*============================================================================================================================================
                                                        EMISSIVELIGHTBVHBUILDER.H
============================================================================================================================================*/
// 💡 Conty Estevez & Kulla (2018) Surface-Area-Orientation Heuristic (SAOH) Emissive Mesh Light-BVH Builder
// Builds a compact 64-byte-per-node GPU Light-BVH over arbitrary emissive mesh triangles (1..100,000+) for O(log N)
// importance sampling across ReSTIR-DI (Engines 1-3) and Path Tracer NEE (Engines 4-5).

#pragma once

#include <cstdint>
#include <vector>

namespace Frontier::GeometricRaster
{

//------------------------------------------------------------------------------------------------------------------------
//                                                    GPU DATA LAYOUTS
//------------------------------------------------------------------------------------------------------------------------

struct GpuEmissiveTriangle80
{
    float VertexAPad[4]     {}; // xyz = V0, w = bit_cast<float>(ClusterInstanceIdx)
    float VertexBPad[4]     {}; // xyz = V1, w = AreaM2
    float VertexCPad[4]     {}; // xyz = V2, w = Reserved (bit_cast<float>(Flags))
    float UnitNormalPad[4]  {}; // xyz = Outward Unit Normal, w = TwoSidedFlag (0=one-sided, 1=two-sided)
    float LinearRadiance[4] {}; // xyz = Linear Radiance RGB (HDR), w = RadiantFluxPhi (Lum * AreaM2 * Pi)
};
static_assert(sizeof(GpuEmissiveTriangle80) == 80u, "GpuEmissiveTriangle80 must equal 80 bytes.");

struct GpuEmissiveLightBvhNode64
{
    float    BoundsMinFlux[4]    {}; // xyz = AABB min [m], w = Total radiant flux Phi
    float    BoundsMaxConeCos[4] {}; // xyz = AABB max [m], w = cos(ThetaO) normal cone half-angle (-1 = isotropic/sphere)
    float    ConeAxisEmitCos[4]  {}; // xyz = Flux-weighted unit cone axis, w = cos(ThetaE) emission cone (0 = Lambertian pi/2)
    uint32_t ChildMeta[4]        {}; // Internal: x=LeftChild, y=RightChild, z=0, w=Flags | Leaf: x=FirstTri, y=0, z=TriCount, w=Flags
};
static_assert(sizeof(GpuEmissiveLightBvhNode64) == 64u, "GpuEmissiveLightBvhNode64 must equal 64 bytes.");

struct EmissiveLightBvhBuildStats
{
    uint32_t TriangleCount   = 0u;
    uint32_t NodeCount       = 0u;
    uint32_t LeafCount       = 0u;
    uint32_t MaxDepth        = 0u;
    float    TotalFluxPhi    = 0.0f;
};

//------------------------------------------------------------------------------------------------------------------------
//                                                  LIGHT-BVH BUILDER API
//------------------------------------------------------------------------------------------------------------------------

// Builds a binned SAOH + orientation-cone Light-BVH over `InOutTriangles`, reordering `InOutTriangles` into
// leaf-contiguous layout so GPU leaf nodes iterate `[FirstTri .. FirstTri + TriCount)` directly.
// Always produces at least 1 valid node in `OutNodes` when `InOutTriangles` is non-empty.
[[nodiscard]] EmissiveLightBvhBuildStats BuildEmissiveLightBvh(
    std::vector<GpuEmissiveTriangle80>&     InOutTriangles,
    std::vector<GpuEmissiveLightBvhNode64>& OutNodes);

} // namespace Frontier::GeometricRaster
