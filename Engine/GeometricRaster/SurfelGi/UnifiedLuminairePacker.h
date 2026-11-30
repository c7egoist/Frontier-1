/*============================================================================================================================================
                                                        UNIFIEDLUMINAIREPACKER.H
============================================================================================================================================*/
// Packs Frontier WorldSceneSpecification lights (AreaQuads, Photometric IES, PointLights, Directional Sun, Emissive Clusters)
// + Conty Estevez & Kulla (2018) binary importance light tree for the 6-Pass HTML 3D Surfel GI shaders.

#pragma once

#include "Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.h"

#include <cstdint>
#include <vector>

namespace Frontier::GeometricRaster
{

inline constexpr uint32_t kSurfelLumCategoryAreaQuad = 0u;
inline constexpr uint32_t kSurfelLumCategoryIes      = 1u;
inline constexpr uint32_t kSurfelLumCategoryTube     = 2u;
inline constexpr uint32_t kSurfelLumCategorySun      = 3u;
inline constexpr uint32_t kSurfelLumCategoryPoint    = 4u;

struct alignas(16) GpuSurfelLuminaire64
{
    float CenterAndCategory[4] {}; // xyz = Center (or DirToSun for Sun), w = Category (0..4)
    float AxisUAndParamU[4]    {}; // xyz = AxisU (Right*HalfW / ZeroAzimuth / HalfSeg), w = ParamU (HalfW / LensR / TubeR / SunAngRad)
    float AxisVAndParamV[4]    {}; // xyz = AxisV (Up*HalfH / BeamAxis / EmitNormal), w = ParamV (HalfH / Range)
    float RadianceAndExtra[4]  {}; // xyz = Radiance/Intensity/Irradiance, w = TwoSided / ProfileId / Extra
};
static_assert(sizeof(GpuSurfelLuminaire64) == 64u, "GpuSurfelLuminaire64 must be 64 bytes.");

struct alignas(16) GpuSurfelLightTreeNode32
{
    float BoundsCenterAndRadius[4] {}; // xyz = Center, w = BoundRadius
    float FluxLeftRightCone[4]     {}; // x = FluxPower, y = asfloat(LeftOrLeaf), z = asfloat(Right), w = ConeCos
};
static_assert(sizeof(GpuSurfelLightTreeNode32) == 32u, "GpuSurfelLightTreeNode32 must be 32 bytes.");

struct PackedSurfelLuminaires
{
    std::vector<GpuSurfelLuminaire64>     Luminaires    {};
    std::vector<GpuSurfelLightTreeNode32> TreeNodes     {};
    std::vector<float>                    IesProfiles   {}; // ProfileCount * 4096 floats (Phi*128 + Theta)
    uint32_t                              IesCount       = 0u;
    uint32_t                              EmissiveAdded  = 0u;
    uint64_t                              TopologyHash   = 0ull; // Stable hash of (count + per-slot category & identity)
    float                                 TotalFluxPower = 0.0f; // Aggregate flux across all active luminaires
};

[[nodiscard]] PackedSurfelLuminaires PackUnifiedSurfelLuminaires(const WorldSceneSpecification& Scene);

} // namespace Frontier::GeometricRaster
