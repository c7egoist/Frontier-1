/*============================================================================================================================================
                                                        UNIFIEDLUMINAIREPACKER.H
============================================================================================================================================*/
// Packs Frontier WorldSceneSpecification lights across the 4-Tier Deterministic Direct Lighting Hierarchy:
//   Tier 0: Directional Sun (dedicated uniform + instant-reset SunVis)
//   Tier 1: Near-Field Hero Local Lights (LTC Area Quads, Photometric IES, PointLights, Emissive Clusters)
//   Tier 2: Mid/Far IES & Point Fixture Rigs (CubeGridPodAtlas baked RGBA32F octahedral pods, LOD 1..3)
//   Tier 3: Static Architectural Ambient Lights (StaticToroidalLightClipmap 2-cascade toroidal clipmap) + 3D Surfel Emissives

#pragma once

#include "Engine/GeometricRaster/DirectLighting/CubeGridPodAtlas.h"
#include "Engine/GeometricRaster/DirectLighting/UnifiedLightTypes.h"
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

struct alignas(16) GpuSurfelLightPod96
{
    float    CenterAndDiameter[4] {}; // xyz = FluxCentroidWorld (Z-up), w = BoundingDiameterM
    float    RadiusAndPromote[4]  {}; // x = InfluenceRadiusM, y = NearPromoteRadiusM, z = Lod2ApertureRadiusM, w = TotalFlux
    float    Pole0AnchorAndRad[4] {}; // xyz = BimodalPole0 Anchor (Z-up), w = Pole0ApertureRadM
    float    Pole1AnchorAndRad[4] {}; // xyz = BimodalPole1 Anchor (Z-up), w = Pole1ApertureRadM
    uint32_t TilePack0[4]         {}; // x = Lod2OriginX|(Lod2OriginY<<16), y = Lod2Res|(Lod3Res<<16), z = Lod3OriginX|(Lod3OriginY<<16), w = Flags (bit0=HasBimodal)
    uint32_t TilePack1[4]         {}; // x = Pole0OriginX|(Pole0OriginY<<16), y = Pole0Res, z = Pole1OriginX|(Pole1OriginY<<16), w = Pole1Res
};
static_assert(sizeof(GpuSurfelLightPod96) == 96u, "GpuSurfelLightPod96 must be 96 bytes.");

struct alignas(16) GpuSurfelLightTreeNode32
{
    float BoundsCenterAndRadius[4] {}; // xyz = Center, w = BoundRadius
    float FluxLeftRightCone[4]     {}; // x = FluxPower, y = asfloat(LeftOrLeaf), z = asfloat(Right), w = ConeCos
};
static_assert(sizeof(GpuSurfelLightTreeNode32) == 32u, "GpuSurfelLightTreeNode32 must be 32 bytes.");

struct PackedSurfelLuminaires
{
    std::vector<GpuSurfelLuminaire64>     Luminaires             {};
    std::vector<uint32_t>                 LuminaireTierMeta      {}; // bits0..7=PodIdx(0xFF=none), bit8=BakedStatic, bits16..31=NearPromoteCm
    std::vector<GpuSurfelLightPod96>      LightPods              {}; // Tier 2: Compiled CubeGridPodAtlas descriptors
    PackedPodAtlasSheet                   PodAtlasSheet          {}; // Tier 2: Bleed-free RGBA32F octahedral tile sheet
    std::vector<UnifiedLightSource>       StaticClipmapSourcesYUp{}; // Tier 3: Static sources swizzled Z-up->Y-up for StaticToroidalLightClipmap
    std::vector<GpuSurfelLightTreeNode32> TreeNodes              {};
    std::vector<float>                    IesProfiles            {}; // ProfileCount * 4096 floats (Phi*128 + Theta)
    uint32_t                              IesCount               = 0u;
    uint32_t                              EmissiveAdded          = 0u;
    uint32_t                              Tier2PodLightCount     = 0u;
    uint32_t                              Tier3StaticLightCount  = 0u;
    uint64_t                              TopologyHash           = 0ull; // Stable hash of (count + per-slot category & identity)
    float                                 TotalFluxPower         = 0.0f; // Aggregate flux across all active luminaires
};

[[nodiscard]] PackedSurfelLuminaires PackUnifiedSurfelLuminaires(const WorldSceneSpecification& Scene);

} // namespace Frontier::GeometricRaster
