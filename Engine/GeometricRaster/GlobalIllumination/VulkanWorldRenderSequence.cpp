/*============================================================================================================================================
                                                        VULKANWORLDRENDERSEQUENCE.CPP
============================================================================================================================================*/
// 🧩 Implementation of VulkanWorldRenderSequence executing WorldViewportRadiometricCompute.comp.spv on hardware Vulkan GPUs

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/GeometricRaster/SurfelGi/SurfelGiRenderPass.h"
#include "Engine/Lifecycle/ThoughtLog.h"
#include "Engine/GeometricRaster/Atmosphere/CloudNoiseVolume.h"
#include "Engine/GeometricRaster/Atmosphere/J2000BrightStarRepository.h"
#include "Engine/GeometricRaster/Atmosphere/LensFlareSequence.h"
#include "Engine/GeometrySpace/Analysis/CurvatureAnalysis.h"
#include "Engine/MaterialSpace/Scattering/BlackbodyEmission.h"
#include "Engine/Constants/EngineConstants.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_map>

namespace Frontier::GeometricRaster
{

namespace
{

struct GpuAreaQuadLightStd140
{
    float CenterHalfWidth[4] {};
    float RightHalfHeight[4] {};
    float UpTwoSided[4]      {};
    float RadiancePacked[4]  {};
};

struct GpuGlassSphereStd140
{
    float CenterRadiusPacked[4] {};
    float OpticsSlotPacked[4]   {};
};

struct GpuLocalCloudVolumeStd140
{
    float CenterShape[4]          {};
    float HalfExtentYaw[4]        {};
    float DensityCovScaleSides[4]  {};
    float WindVelCurl[4]           {};
    float FormErosionAnisoSteps[4] {};
};

static_assert(sizeof(GpuLocalCloudVolumeStd140) == 80u, "GpuLocalCloudVolumeStd140 must equal 80 bytes.");

struct VolumetricCloudUniformStd140
{
    float                         OriginTimeVector[4]       {};
    float                         SunAxisToggle[4]          {};
    float                         SolarIrradianceExt[4]     {};
    float                         DeckGeometry[4]           {};
    float                         FormationOptics[4]        {};
    float                         WindVectorOcclude[4]      {};
    float                         CloudPassControl[4]       {};
    float                         WindForceMeta[4]          {};
    float                         CloudAtmoStrengths[4]     {};
    float                         CloudAirScalesCyclone[4]  {};
    float                         CloudPhaseAbsorbPowder[4] {};
    float                         CloudAlbedoErosion[4]     {};
    float                         CloudSkyAmbient[4]        {};
    GpuLocalCloudVolumeStd140     LocalClouds[8]            {};
};
static_assert(sizeof(VolumetricCloudUniformStd140) == 848u, "VolumetricCloudUniformStd140 must equal 848 bytes.");

struct GpuLocalFogVolumeStd140
{
    float CenterShape[4]          {};
    float HalfExtentYaw[4]        {};
    float DensityCovScaleSides[4] {};
    float WindVelCurl[4]          {};
    float TintAniso[4]            {};
    float AbsorbShadowFalloffSteps[4]     {};
};

static_assert(sizeof(GpuLocalFogVolumeStd140) == 96u, "GpuLocalFogVolumeStd140 must equal 96 bytes.");

struct VolumetricFogUniformStd140
{
    float                         HeightParams0[4] {};
    float                         HeightParams1[4] {};
    float                         AerialParams[4]  {};
    float                         FogWindClock[4]  {};
    float                         FogMeta[4]       {};
    float                         GodRayParams0[4] {};
    float                         GodRayParams1[4] {};
    float                         GodRayTint[4]    {};
    float                         AerialTintPad[4] {};
    GpuLocalFogVolumeStd140       LocalFogs[8]     {};
};

static_assert(sizeof(VolumetricFogUniformStd140) == 912u, "VolumetricFogUniformStd140 must equal 912 bytes.");

struct GpuMoonDescriptorStd140
{
    float DirectionRadiusRad[4] {};
    float TintSynodicPhase[4]   {};
    float OpticsOrientation[4]  {};
    float MetaMask[4]           {};
};

struct CelestialFieldUniformStd140
{
    float SunAxisRadius[4]         {};
    float SunTintIntensity[4]      {};
    float StarParams[4]            {};
    float StarScintillationRot[4]  {};
    float ClockViewportDims[4]     {};
    float AtmoMediumPack[4]        {};
    float SolarOpticsParams[4]     {};
    GpuMoonDescriptorStd140 Moons[6] {};
};

static_assert(sizeof(CelestialFieldUniformStd140) == 496u, "CelestialFieldUniformStd140 must equal 496 bytes.");

struct LensFlareUniformStd140
{
    float SourceScreenGain[4]  {};
    float OpticsStyleHalo[4]   {};
    float GhostRotationTint[4] {};
    float SourceTintAspect[4]  {};
};

static_assert(sizeof(LensFlareUniformStd140) == 64u, "LensFlareUniformStd140 must equal 64 bytes.");

struct AtmosphericSkyUniformStd140
{
    float    SunDirectionIntensity[4] {};
    float    ScatteringStrengths[4]   {};
    float    PlanetDimensions[4]      {};
    float    SkyTintBrightness[4]     {};
    float    GroundAlbedoLimbGlow[4]  {};
    uint32_t LutDimensions[4]         {};
    float    ObserverParams[4]        {};
};

static_assert(sizeof(AtmosphericSkyUniformStd140) == 112u, "AtmosphericSkyUniformStd140 must equal 112 bytes.");

struct StellarCullUniformBlockStd140
{
    float CameraForward[4]   {};
    float CameraRightTanX[4] {};
    float CameraUpTanY[4]    {};
    float ViewportCatalog[4] {};
    float SkyFlags[4]        {};
};

static_assert(sizeof(StellarCullUniformBlockStd140) == 80u, "StellarCullUniformBlockStd140 must equal 80 bytes.");

struct GpuRawStarSpecStd140
{
    float EqDirMag[4]  {};
    float ColorSeed[4] {};
};

static_assert(sizeof(GpuRawStarSpecStd140) == 32u, "GpuRawStarSpecStd140 must equal 32 bytes.");

struct GpuCockpitDisplaySurfaceStd140
{
    float    OriginGain[4]   {}; // xyz = World bottom-left corner, w = LuminanceGain
    float    RightWidth[4]   {}; // xyz = Unit U-axis, w = WidthMeters
    float    UpHeight[4]     {}; // xyz = Unit V-axis, w = HeightMeters
    uint32_t AtlasMeta[4]    {}; // x = WidthPx, y = HeightPx, z = TexelOffset, w = Flags (bit0=Enabled, bit1=AdditiveOptical)
};

static_assert(sizeof(GpuCockpitDisplaySurfaceStd140) == 64u, "GpuCockpitDisplaySurfaceStd140 must equal 64 bytes.");

struct WorldViewportUniformBlockStd140
{
    float                        CameraOriginTanX[4]        {};
    float                        CameraRightTanY[4]         {};
    float                        CameraUpWidth[4]           {};
    float                        CameraForwardHeight[4]     {};
    float                        SunDirConeTan[4]           {};
    float                        SolarIrradiancePad[4]      {};
    float                        SkyRadianceBvhCount[4]     {};
    uint32_t                     LightGlassMaterialDebug[4] {}; // x=AreaLights, y=GlassSpheres, z=Materials, w=DebugChannel
    uint32_t                     EngineShadowReflPad[4]     {}; // x=EngineMode(0..1), y=ShadowAlg(0..4), z=ReflSource(0..1), w=FrameIdx
    float                        SunCascadeCenterSpan[4]    {};
    float                        SunCascadeRightRes[4]      {};
    float                        SunCascadeUpDepth[4]       {};
    float                        SunCascadeForwardPad[4]    {};
    float                        FineCascadeCenterSpan[4]   {};
    float                        FineCascadeParams[4]       {};
    uint32_t                     DenoiseStepParams[4]       {};
    GpuAreaQuadLightStd140       AreaLights[4]              {};
    GpuGlassSphereStd140         GlassSpheres[4]            {};
    uint32_t                     AtmosphereMaskPad[4]       {};
    VolumetricCloudUniformStd140 CloudParams                {};
    VolumetricFogUniformStd140   FogParams                        {};
    CelestialFieldUniformStd140  CelestialParams                  {};
    LensFlareUniformStd140       LensFlareParams                  {};
    uint32_t                     GiControlParams[4]               {}; // x=Reserved, y=ShadowCascadeIdx, z=SurfelGiTier, w=HiZGtao(bit0=en, 8..15=strength)
    float                        SurfelGiParams[4]                {}; // x=SurfelGiIntensity, y=SurfelMaxTraceDistanceM, z=HiZGtaoSearchRadiusM, w=bit_cast<float>(Slices|(Steps<<8))
    uint32_t                     SelectionOutlineSpan[4]          {}; // x=FirstClusterOrd, y=ClusterCount, z=EmissiveShadowRayBudget, w=Reserved
    float                        SelectionOutlineColorWidth[4]    {}; // xyz=LinearOutlineRGB, w=WidthPx
    float                        PostProcessParams[4]             {}; // x=ExposureGain, y=Saturation, z=Contrast, w=Vignette
    float                        MotionBlurParams0[4]             {}; // x=Enabled(0/1), y=ShutterScale*Intensity, z=SampleCount, w=MaxBlurRadiusPx
    float                        MotionBlurParams1[4]             {}; // x=VelocityOverrideU, y=VelocityOverrideV, z=Style, w=DirAngleOrSpin
    float                        PrevCameraOriginTanX[4]          {}; // xyz=PrevOrigin, w=PrevTanHalfFovX
    float                        PrevCameraForwardValid[4]        {}; // xyz=PrevForward, w=PrevValid
    float                        PrevCameraRightTanY[4]           {}; // xyz=PrevRight, w=PrevTanHalfFovY
    float                        PrevCameraUpPad[4]               {}; // xyz=PrevUp, w=TemporalHistoryValid
    GpuCockpitDisplaySurfaceStd140 CockpitDisplays[4]             {}; // [0]=HMI, [1]=Cluster, [2]=WindshieldHUD, [3]=OnScreenHUD
    uint32_t                     GiPortalCounts[4]                {}; // x=EmissiveClusters, y=Reserved, z=Surfels, w=Portals|(ClipRanges<<8)
    uint32_t                     SurfelStepControl[4]             {}; // x=SurfelPhase, y=EmissiveTris, z=Flags, w=CwbvhTlasNodeCount
    float                        PostProcessBloomChromatic[4]     {}; // x=BloomIntensity, y=ChromaticAmount, z=ChromaticRadialFalloff, w=SpatialPostPassActive
    float                        PostProcessGrainParams[4]        {}; // x=GrainAmount, y=GrainSize, z=GrainColor, w=GrainLumaWeight
    float                        PostProcessLensScanParams[4]     {}; // x=LensDistortionK1, y=LensDistortionScale, z=ScanlinesAmount, w=ScanlinesDensity
    float                        PostProcessSharpenTime[4]        {}; // x=SharpenAmount, y=SharpenRadius, z=SharpenThreshold, w=EffectTimeSeconds
    float                        PostProcessShimmerParams[4]      {}; // x=HeatShimmerAmount, y=HeatShimmerSpeed, z=HeatShimmerScale, w=Reserved
    float                        PostProcessGlitchParams[4]       {}; // x=GlitchAmount, y=GlitchBlockSize, z=GlitchColorSplit, w=Reserved
    float                        PostProcessRainbowParams[4]      {}; // x=RainbowIntensity, y=RainbowPrimaryRadiusDeg, z=RainbowSecondaryStrength, w=Reserved
};
static_assert(sizeof(WorldViewportUniformBlockStd140) == 3552u, "WorldViewportUniformBlockStd140 must equal 3552 bytes.");

struct GpuClusterTriAttrib32
{
    uint32_t PackedNormal0   = 0u;
    uint32_t PackedNormal1   = 0u;
    uint32_t PackedNormal2   = 0u;
    uint32_t PackedMetaMat   = 0u; // bits 0..15 = MaterialSlot (0 = inherit instance), bits 16..23 = SeamEdgeMask
    uint32_t PackedUv0       = 0u;
    uint32_t PackedUv1       = 0u;
    uint32_t PackedUv2       = 0u;
    uint32_t SourceFaceIndex = 0u;
};
static_assert(sizeof(GpuClusterTriAttrib32) == 32u, "GpuClusterTriAttrib32 must equal 32 bytes.");

struct GpuClusterHeader128
{
    float    SphereCenterRadius[4]  {}; // xyz = local sphere center, w = radius
    float    BoundsMinTriStart[4]   {}; // xyz = local AABB min, w = bit_cast<float>(GlobalTriStart)
    float    BoundsMaxMeta[4]       {}; // xyz = local AABB max, w = bit_cast<float>(TriCount | (Lod<<16) | (DomMat<<24))
    float    NormalConeSinCutoff[4] {}; // xyz = cone axis, w = sin(cutoff)
    float    SelfLodSphere[4]       {}; // xyz = self LOD sphere center, w = radius
    float    CoarserLodSphere[4]    {}; // xyz = coarser LOD sphere center, w = radius
    float    ErrorsAndGroups[4]     {}; // x = SelfErr, y = CoarserErr, z = bit_cast<float>(ProdGroup), w = bit_cast<float>(EnclGroup)
    uint32_t PoolOffsets[4]         {}; // x = MeshVertexBase, y = MaxHierLvl, z = ClusterOrdInAsset, w = ClusterMatCoarsestAllowed
};
static_assert(sizeof(GpuClusterHeader128) == 128u, "GpuClusterHeader128 must equal 128 bytes.");

struct GpuClusterInstance128
{
    float    LocalToWorldRow0[4]   {};
    float    LocalToWorldRow1[4]   {};
    float    LocalToWorldRow2[4]   {};
    float    NormalToWorldRow0[4]  {}; // xyz = row 0, w = MaxAxisScale
    float    NormalToWorldRow1[4]  {}; // xyz = row 1, w = MinAxisScale
    float    NormalToWorldRow2[4]  {}; // xyz = row 2, w = bit_cast<float>(DefaultMaterialSlot)
    uint32_t ClusterSpanMeta[4]    {}; // x = AssetClusterBase, y = AssetClusterCount, z = GlobalClusterPrefixStart, w = Flags
    float    PrevTranslationPad[4] {}; // xyz = PrevTranslation, w = bit_cast<float>(InstanceOrdinal)
};
static_assert(sizeof(GpuClusterInstance128) == 128u, "GpuClusterInstance128 must equal 128 bytes.");

struct GpuClusterCullUniforms256
{
    float    CamOriginTanX[4]        {};
    float    CamRightTanY[4]         {};
    float    CamUpNearZ[4]           {};
    float    CamForwardFarZ[4]       {};
    float    PrevCamOriginTanX[4]    {};
    float    PrevCamRightTanY[4]     {};
    float    PrevCamUpNearZ[4]       {};
    float    PrevCamForwardFarZ[4]   {};
    float    LodAndViewportParams[4] {};
    uint32_t CountsAndFlags[4]       {};
    uint32_t ControlMask[4]          {};
    uint32_t ReservedPad[4]          {};
};
static_assert(sizeof(GpuClusterCullUniforms256) == 192u, "GpuClusterCullUniforms256 must equal 192 bytes.");

struct GpuHiZBuildUniforms16
{
    uint32_t SrcDstDims[4] {};
};
static_assert(sizeof(GpuHiZBuildUniforms16) == 16u, "GpuHiZBuildUniforms16 must equal 16 bytes.");

struct GpuDrawIndirectCmd16
{
    uint32_t VertexCount   = 0u;
    uint32_t InstanceCount = 0u;
    uint32_t FirstVertex   = 0u;
    uint32_t FirstInstance = 0u;
};
static_assert(sizeof(GpuDrawIndirectCmd16) == 16u, "GpuDrawIndirectCmd16 must equal 16 bytes.");

[[nodiscard]] inline uint16_t PackIeeeFloat16(float Val) noexcept
{
    uint32_t Bits = 0u;
    std::memcpy(&Bits, &Val, sizeof(Bits));
    const uint32_t Sign = (Bits >> 16u) & 0x8000u;
    const int32_t  Exp  = static_cast<int32_t>((Bits >> 23u) & 0xFFu) - 127;
    const uint32_t Mant = Bits & 0x007FFFFFu;
    if (Exp > 15)
    {
        return static_cast<uint16_t>(Sign | 0x7BFFu); // clamp finite max half
    }
    if (Exp < -14)
    {
        if (Exp < -24)
        {
            return static_cast<uint16_t>(Sign);
        }
        const uint32_t SubMant = (Mant | 0x00800000u) >> static_cast<uint32_t>(-14 - Exp + 13);
        return static_cast<uint16_t>(Sign | SubMant);
    }
    const uint32_t HalfExp  = static_cast<uint32_t>(Exp + 15) << 10u;
    const uint32_t HalfMant = (Mant + 0x00001000u) >> 13u;
    return static_cast<uint16_t>(Sign | (HalfExp + HalfMant));
}

[[nodiscard]] inline uint32_t PackClusterUvHalf2(float U, float V) noexcept
{
    const float SafeU = std::isfinite(U) ? std::clamp(U, -65000.0f, 65000.0f) : 0.0f;
    const float SafeV = std::isfinite(V) ? std::clamp(V, -65000.0f, 65000.0f) : 0.0f;
    return static_cast<uint32_t>(PackIeeeFloat16(SafeU)) |
           (static_cast<uint32_t>(PackIeeeFloat16(SafeV)) << 16u);
}

[[nodiscard]] inline float BitCastU32ToF32(uint32_t Bits) noexcept
{
    float Out = 0.0f;
    std::memcpy(&Out, &Bits, sizeof(Out));
    return Out;
}

[[nodiscard]] std::array<VkDescriptorType, 53u> MakeWorldComputeSlotTypes(bool UseHardwareRt = false) noexcept
{
    std::array<VkDescriptorType, 53u> SlotTypes {};
    SlotTypes.fill(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    SlotTypes[0]  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    SlotTypes[27] = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;          // PrimaryVisImg2D
    SlotTypes[36] = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; // PrimaryVisDepthTex2D (Reversed-Z D32 for Hi-Z GTAO & SSR)
    if (UseHardwareRt)
    {
        SlotTypes[37] = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR; // SceneHardwareTlas
    }
    return SlotTypes;
}

[[nodiscard]] inline ComputeSlotDescriptor MakeWorldAccelSlot37(
    bool                       UseHwRt,
    VkAccelerationStructureKHR TlasHandle,
    VkBuffer                   CwbvhNodesBuf) noexcept
{
    ComputeSlotDescriptor Desc {};
    Desc.SlotIndex = 37u;
    if (UseHwRt && TlasHandle != VK_NULL_HANDLE)
    {
        Desc.SlotCategory                = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        Desc.AccelerationStructureHandle = TlasHandle;
    }
    else
    {
        Desc.SlotCategory = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        Desc.BufferHandle = CwbvhNodesBuf;
        Desc.ByteRange    = VK_WHOLE_SIZE;
    }
    return Desc;
}

[[nodiscard]] std::mutex& AccessGlobalCwbvhBlasMutex() noexcept
{
    static std::mutex Mtx {};
    return Mtx;
}

[[nodiscard]] std::unordered_map<uint64_t, std::shared_ptr<const SpatialAcceleration::CompressedBvh8Blas>>&
AccessGlobalCwbvhBlasCache() noexcept
{
    static std::unordered_map<uint64_t, std::shared_ptr<const SpatialAcceleration::CompressedBvh8Blas>> Map {};
    return Map;
}

constexpr uint32_t kCwbvhPackMagic   = 0x50425743u; // "CWBP"
constexpr uint32_t kCwbvhPackVersion = 1u;

void TryLoadCwbvhPackIntoGlobalCache(const std::filesystem::path& PackPath)
{
    std::error_code Ec {};
    if (!std::filesystem::exists(PackPath, Ec))
    {
        return;
    }
    std::ifstream In(PackPath, std::ios::binary);
    if (!In.is_open())
    {
        return;
    }
    uint32_t Header[3] {};
    if (!In.read(reinterpret_cast<char*>(Header), sizeof(Header)))
    {
        return;
    }
    if (Header[0] != kCwbvhPackMagic || Header[1] != kCwbvhPackVersion || Header[2] > 16384u)
    {
        return;
    }
    const uint32_t EntryCount = Header[2];
    std::vector<uint8_t> BlobBuf {};
    for (uint32_t I = 0u; I < EntryCount; ++I)
    {
        uint64_t Hash = 0ull;
        uint64_t BlobBytes = 0ull;
        if (!In.read(reinterpret_cast<char*>(&Hash), sizeof(Hash)) ||
            !In.read(reinterpret_cast<char*>(&BlobBytes), sizeof(BlobBytes)) ||
            BlobBytes == 0ull || BlobBytes > (512ull * 1024ull * 1024ull))
        {
            return;
        }
        bool AlreadyCached = false;
        {
            std::lock_guard<std::mutex> Lock(AccessGlobalCwbvhBlasMutex());
            AlreadyCached = (AccessGlobalCwbvhBlasCache().find(Hash) != AccessGlobalCwbvhBlasCache().end());
        }
        if (AlreadyCached)
        {
            In.seekg(static_cast<std::streamoff>(BlobBytes), std::ios::cur);
            continue;
        }
        BlobBuf.resize(static_cast<std::size_t>(BlobBytes));
        if (!In.read(reinterpret_cast<char*>(BlobBuf.data()), static_cast<std::streamsize>(BlobBytes)))
        {
            return;
        }
        auto Decoded = std::make_shared<SpatialAcceleration::CompressedBvh8Blas>();
        if (SpatialAcceleration::DeserializeCompressedBvh8Blas(BlobBuf.data(), BlobBuf.size(), Hash, *Decoded) && Decoded->NodeCount > 0u)
        {
            std::lock_guard<std::mutex> Lock(AccessGlobalCwbvhBlasMutex());
            AccessGlobalCwbvhBlasCache().emplace(Hash, std::move(Decoded));
        }
    }
}

void SaveCwbvhPackFromHashes(
    const std::filesystem::path& PackPath,
    const std::vector<uint64_t>& UniqueHashes)
{
    if (UniqueHashes.empty())
    {
        return;
    }
    std::error_code Ec {};
    std::filesystem::create_directories(PackPath.parent_path(), Ec);
    std::ofstream Out(PackPath, std::ios::binary | std::ios::trunc);
    if (!Out.is_open())
    {
        return;
    }
    std::vector<std::pair<uint64_t, std::shared_ptr<const SpatialAcceleration::CompressedBvh8Blas>>> Snapshot {};
    Snapshot.reserve(UniqueHashes.size());
    {
        std::lock_guard<std::mutex> Lock(AccessGlobalCwbvhBlasMutex());
        const auto& Map = AccessGlobalCwbvhBlasCache();
        for (uint64_t Hash : UniqueHashes)
        {
            auto It = Map.find(Hash);
            if (It != Map.end() && It->second && It->second->NodeCount > 0u)
            {
                Snapshot.emplace_back(Hash, It->second);
            }
        }
    }
    const uint32_t Header[3] { kCwbvhPackMagic, kCwbvhPackVersion, static_cast<uint32_t>(Snapshot.size()) };
    Out.write(reinterpret_cast<const char*>(Header), sizeof(Header));
    std::vector<uint8_t> BlobBuf {};
    for (const auto& [Hash, BlasPtr] : Snapshot)
    {
        if (!SpatialAcceleration::SerializeCompressedBvh8Blas(*BlasPtr, Hash, BlobBuf))
        {
            continue;
        }
        const uint64_t BlobBytes = static_cast<uint64_t>(BlobBuf.size());
        Out.write(reinterpret_cast<const char*>(&Hash), sizeof(Hash));
        Out.write(reinterpret_cast<const char*>(&BlobBytes), sizeof(BlobBytes));
        Out.write(reinterpret_cast<const char*>(BlobBuf.data()), static_cast<std::streamsize>(BlobBytes));
    }
}

struct GpuEmissiveTriangle80
{
    float VertexAPad[4]     {}; // xyz = V0, w = float(ClusterOrdinal)
    float VertexBPad[4]     {}; // xyz = V1, w = AreaM2
    float VertexCPad[4]     {}; // xyz = V2, w = Reserved
    float UnitNormalPad[4]  {}; // xyz = Outward Unit Normal, w = Reserved
    float LinearRadiance[4] {}; // xyz = Linear Radiance RGB, w = LumWeight
};
static_assert(sizeof(GpuEmissiveTriangle80) == 80u, "GpuEmissiveTriangle80 must equal 80 bytes.");

struct GpuEmissiveCluster64
{
    float    CenterRadius[4]     {}; // xyz = Flux-weighted Center, w = BoundRadiusMeters
    float    MeanNormalSphere[4] {}; // xyz = Mean Normal, w = AnalyticalSphereRadius (>0 => spherical luminaire)
    float    MeanRadianceArea[4] {}; // xyz = Mean Linear Radiance, w = TotalAreaM2
    uint32_t TriRangeMask[4]    {}; // x = FirstTri, y = TriCount, z = Flags (bit0=Spherical), w = ClusterInstanceIdx
};
static_assert(sizeof(GpuEmissiveCluster64) == 64u, "GpuEmissiveCluster64 must equal 64 bytes.");

struct GpuSurfel96
{
    float PositionRadius[4]   {}; // xyz = World Pos, w = DiskRadiusMeters
    float NormalArea[4]       {}; // xyz = Unit Normal, w = DiskAreaM2
    float DiffuseAlbedoPad[4] {}; // xyz = Matte Albedo, w = Metalness
    float DirectExitance[4]   {}; // xyz = Pass 0 Direct Exitance (Albedo * DirectIrr / Pi), w = Valid
    float BounceExitance[4]   {}; // xyz = Pass 1 Total Exitance (Direct + Bounce), w = InstanceOrdinal
    float EmissiveSelfPad[4]  {}; // xyz = Self Emissive Radiance, w = Flags
};
static_assert(sizeof(GpuSurfel96) == 96u, "GpuSurfel96 must equal 96 bytes.");

struct GpuPortalPair544
{
    float EntryCenterHalfW[4]    {};
    float EntryRightHalfH[4]     {};
    float EntryUpRimThick[4]     {};
    float EntryNormalRegion[4]   {};
    float EntryRimColorShape[4]  {};

    float ExitCenterPolySides[4] {};
    float ExitRightVertCount[4]  {};
    float ExitUpMask[4]         {};
    float ExitNormalRegion[4]    {};
    float ExitRimColorPad[4]     {};

    float EntrySkyUpper[4]      {};
    float EntrySkyLower[4]     {};
    float EntrySunDirPad[4]      {};
    float EntrySunRadPad[4]      {};
    float ExitSkyUpper[4]       {};
    float ExitSkyLower[4]      {};
    float ExitSunDirPad[4]       {};
    float ExitSunRadPad[4]       {};

    float CustomPolyVerts[16][4] {};
};
static_assert(sizeof(GpuPortalPair544) == 544u, "GpuPortalPair544 must equal 544 bytes.");

struct GpuClipPlaneRange32
{
    uint32_t ClusterRangePad[4] {}; // x = FirstGlobalCluster, y = LastGlobalClusterExcl, z = Enabled, w = Reserved
    float    ClipPlaneWorld[4]  {}; // xyz = Unit Normal, w = Offset D (keep dot(P, N) + D >= 0)
};
static_assert(sizeof(GpuClipPlaneRange32) == 32u, "GpuClipPlaneRange32 must equal 32 bytes.");

struct GpuShadedTriangle96
{
    float Corner0Pad[4]  {};
    float Edge01Pad[4]   {};
    float Edge02Pad[4]   {};
    float Normal0Pad[4]  {};
    float Normal1Pad[4]  {};
    float Normal2Slot[4] {};
};

static_assert(sizeof(GpuShadedTriangle96) == 96u, "GpuShadedTriangle96 must equal 96 bytes.");

struct GpuWorldMaterial80
{
    float DiffuseAlbedoRoughness[4] {};
    float SpecParams[4]             {};
    float EdgeTintCoatWeight[4]     {};
    float CoatRoughnessOptics[4]    {};
    float EmissiveRadiancePad[4]    {};
};

static_assert(sizeof(GpuWorldMaterial80) == 80u, "GpuWorldMaterial80 must equal 80 bytes.");

struct GpuPhotometricLamp64
{
    float PositionRange[4]      {}; // xyz = PositionWorld, w = RangeMeters
    float BeamAxisRadius[4]     {}; // xyz = BeamAxis,      w = RadiusMeters
    float ZeroAzimuthProfile[4] {}; // xyz = ZeroAzimuth,   w = float(ProfileOrdinal)
    float PeakIntensityPad[4]   {}; // xyz = PeakIntensity, w = Reserved
};

static_assert(sizeof(GpuPhotometricLamp64) == 64u, "GpuPhotometricLamp64 must equal 64 bytes.");

struct QuantizedPositionKey
{
    int32_t  QX          = 0;
    int32_t  QY          = 0;
    int32_t  QZ          = 0;
    uint16_t MaterialOrd = 0u;

    [[nodiscard]] bool operator==(const QuantizedPositionKey& Rhs) const noexcept
    {
        return QX == Rhs.QX && QY == Rhs.QY && QZ == Rhs.QZ && MaterialOrd == Rhs.MaterialOrd;
    }

    [[nodiscard]] bool operator<(const QuantizedPositionKey& Rhs) const noexcept
    {
        if (QX != Rhs.QX) return QX < Rhs.QX;
        if (QY != Rhs.QY) return QY < Rhs.QY;
        if (QZ != Rhs.QZ) return QZ < Rhs.QZ;
        return MaterialOrd < Rhs.MaterialOrd;
    }
};

struct QuantizedCornerTriangleEntry
{
    QuantizedPositionKey Key      {};
    uint32_t             TriIndex = 0u;

    [[nodiscard]] bool operator<(const QuantizedCornerTriangleEntry& Rhs) const noexcept
    {
        if (Key == Rhs.Key)
        {
            return TriIndex < Rhs.TriIndex;
        }
        return Key < Rhs.Key;
    }
};

[[nodiscard]] QuantizedPositionKey QuantizeVertexPosition(Mathematics::Axis3D Pos, uint16_t MatOrd) noexcept
{
    return {
        static_cast<int32_t>(std::lround(Pos.X * 2048.0f)),
        static_cast<int32_t>(std::lround(Pos.Y * 2048.0f)),
        static_cast<int32_t>(std::lround(Pos.Z * 2048.0f)),
        MatOrd,
    };
}

[[nodiscard]] float ComputePyramidLocalHalfExtent(const SpatialAcceleration::ClusterPyramid* Pyramid) noexcept
{
    if (Pyramid == nullptr || Pyramid->Positions.empty())
    {
        return 0.40f;
    }
    float MaxRadius = 0.05f;
    for (const Mathematics::Axis3D& Pos : Pyramid->Positions)
    {
        const float Len = std::sqrt(Pos.X * Pos.X + Pos.Y * Pos.Y + Pos.Z * Pos.Z);
        MaxRadius       = std::max(MaxRadius, Len);
    }
    return MaxRadius;
}

//------------------------------------------------------------------------------------------------------------------------
//                                           BILATERAL DENOISE CONSTANTS
//------------------------------------------------------------------------------------------------------------------------

constexpr float    FallbackLocalHalfExtentMeters = 0.40f;                  // [m]     - Default half-extent when pyramid empty
constexpr float    MinimumValidScaleFloor        = 1.0e-4f;                // [-]     - Minimum positive world scale threshold
constexpr uint32_t DebugChannelShadedLit         = 0u;                     // [id]    - Full shaded radiometric viewport output
constexpr uint32_t DebugChannelSunShadow         = 8u;                     // [id]    - Direct solar shadow diagnostic view
constexpr uint32_t DebugChannelFilteredAo        = 9u;                     // [id]    - Bilaterally denoised ambient occlusion
constexpr uint32_t DebugChannelSpecular          = 11u;                    // [id]    - Specular indirect lighting diagnostic view
constexpr uint32_t EnableFinalToneStackBit       = 1u << 0u;               // [mask]  - Final step tone-stack & display output bit
constexpr uint32_t EnableSpatialAoDenoiseBit     = 1u << 1u;               // [mask]  - Joint-bilateral AO spatial filter bit
constexpr uint32_t EnableSpatialSunDenoiseBit    = 1u << 2u;               // [mask]  - Joint-bilateral solar shadow filter bit
constexpr uint32_t EnableTemporalSvgfBit         = 1u << 4u;               // [mask]  - SVGF Step 0 temporal reprojection + moment accumulation bit
constexpr uint32_t BilateralDenoiseStepCount     = 5u;                     // [count] - 5-step SVGF (Step 0 temporal+upsample, Steps 1..4 À-Trous 1/2/4/8)
constexpr std::array<uint32_t, BilateralDenoiseStepCount> BilateralDenoiseStrides {{
    1u, 1u, 2u, 4u, 8u
}};

[[nodiscard]] bool ComputePyramidLocalBounds(
    const SpatialAcceleration::ClusterPyramid* PyramidAsset,
    Mathematics::Axis3D&                       OutMinimum,
    Mathematics::Axis3D&                       OutMaximum) noexcept
{
    if (PyramidAsset == nullptr || PyramidAsset->Positions.empty())
    {
        OutMinimum = { -FallbackLocalHalfExtentMeters, -FallbackLocalHalfExtentMeters, -FallbackLocalHalfExtentMeters };
        OutMaximum = {  FallbackLocalHalfExtentMeters,  FallbackLocalHalfExtentMeters,  FallbackLocalHalfExtentMeters };
        return false;
    }
    OutMinimum = PyramidAsset->Positions.front();
    OutMaximum = PyramidAsset->Positions.front();
    for (const Mathematics::Axis3D& Position : PyramidAsset->Positions)
    {
        OutMinimum.X = std::min(OutMinimum.X, Position.X);
        OutMinimum.Y = std::min(OutMinimum.Y, Position.Y);
        OutMinimum.Z = std::min(OutMinimum.Z, Position.Z);
        OutMaximum.X = std::max(OutMaximum.X, Position.X);
        OutMaximum.Y = std::max(OutMaximum.Y, Position.Y);
        OutMaximum.Z = std::max(OutMaximum.Z, Position.Z);
    }
    return true;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                      LIFECYCLE
//------------------------------------------------------------------------------------------------------------------------

VulkanWorldRenderSequence::VulkanWorldRenderSequence() = default;

VulkanWorldRenderSequence::~VulkanWorldRenderSequence()
{
    TeardownSequence();
}

bool VulkanWorldRenderSequence::InitializeSequence(
    VulkanInterchange&           TargetDevice,
    const std::filesystem::path& CompiledShaderDirectory,
    std::function<void()>        EventPumpCallback)
{
    TeardownSequence();
    if (!TargetDevice.Ready())
    {
        return false;
    }

    ActiveEventPump = std::move(EventPumpCallback);
    auto PumpEvents = [&]()
    {
        if (ActiveEventPump)
        {
            ActiveEventPump();
        }
    };

    BoundDevice = &TargetDevice;
    ActiveHardwareProfile    = Configuration::QueryActiveSystemHardwareProfile(&TargetDevice);
    HardwareRayTracingActive = ActiveHardwareProfile.TrueHardwareRtCores && TargetDevice.QueryHardwareRayQuerySupported();
    LowVramBudgetAdapter     = ActiveHardwareProfile.StrictVramPoolEviction;
    CachedCompiledShaderDir  = CompiledShaderDirectory;
    if (!DispatchEncoder.InitializeEncoder(BoundDevice, 128u))
    {
        BoundDevice = nullptr;
        return false;
    }
    PumpEvents();

    const std::filesystem::path ShaderBinaryPath = CompiledShaderDirectory / "WorldViewportRadiometricCompute.comp.spv";
    const std::filesystem::path DenoiseShaderPath = CompiledShaderDirectory / "WorldViewportDenoiseCompute.comp.spv";
    if (!std::filesystem::exists(ShaderBinaryPath) || !std::filesystem::exists(DenoiseShaderPath))
    {
        const std::string PathText = ShaderBinaryPath.generic_string();
        std::fprintf(
            stderr,
            "[FrontierWorld] WARNING: Missing GPU compute shader %s — falling back to CPU renderer.\n",
            PathText.c_str());
        TeardownSequence();
        return false;
    }

    // Defer ALL heavy viewport compute shaders (Radiometric 400KB, HalfResIndirect 102KB, Denoise 83KB,
    // ShadowCascade, HighEnd, PathTracer, Clouds, SkyLUTs, InstanceTransform) to lazy first-use compilation
    // backed by the single device-wide persistent VkPipelineCache so default 3D Surfel GI startup is instant.
    RadiometricProgramHandle          = UINT32_MAX;
    HalfResIndirectProgramHandle      = UINT32_MAX;
    DenoiseProgramHandle              = UINT32_MAX;
    CloudLayerProgramHandle           = UINT32_MAX;
    BackgroundSkyProgramHandle        = UINT32_MAX;
    VolumetricMediaProgramHandle      = UINT32_MAX;
    MotionBlurProgramHandle           = UINT32_MAX;
    TransmittanceLutProgramHandle     = UINT32_MAX;
    MultiScatterLutProgramHandle      = UINT32_MAX;
    SkyViewLutProgramHandle           = UINT32_MAX;
    StellarClearProgramHandle         = UINT32_MAX;
    StellarCullProgramHandle          = UINT32_MAX;
    HighEndBvhProgramHandle           = UINT32_MAX;
    HighEndFastCwbvhProgramHandle     = UINT32_MAX;
    HalfResHighEndGiProgramHandle     = UINT32_MAX;
    ViewportPathTraceProgramHandle    = UINT32_MAX;
    ShadowCascadeProgramHandle        = UINT32_MAX;
    RadiometricRtxProgramHandle       = UINT32_MAX;
    HalfResIndirectRtxProgramHandle   = UINT32_MAX;
    HalfResHighEndGiRtxProgramHandle  = UINT32_MAX;
    ShadowCascadeRtxProgramHandle     = UINT32_MAX;
    HighEndBvhRtxProgramHandle        = UINT32_MAX;
    HighEndFastCwbvhRtxProgramHandle  = UINT32_MAX;
    ViewportPathTraceRtxProgramHandle = UINT32_MAX;
    InstanceTransformBvhProgramHandle = UINT32_MAX;
    InstanceTransformTriProgramHandle = UINT32_MAX;
    PumpEvents();

    if (TargetDevice.QueryTimestampValidBits() > 0u)
    {
        VkQueryPoolCreateInfo PoolInfo {};
        PoolInfo.sType      = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        PoolInfo.queryType  = VK_QUERY_TYPE_TIMESTAMP;
        PoolInfo.queryCount = 16u;
        if (vkCreateQueryPool(TargetDevice.AccessDevice(), &PoolInfo, nullptr, &TimestampQueryPool) != VK_SUCCESS)
        {
            TimestampQueryPool = VK_NULL_HANDLE;
        }
        for (AsyncLiveFrameSlot& Slot : LiveFrameSlots)
        {
            if (vkCreateQueryPool(TargetDevice.AccessDevice(), &PoolInfo, nullptr, &Slot.TimestampQueryPool) != VK_SUCCESS)
            {
                Slot.TimestampQueryPool = VK_NULL_HANDLE;
            }
        }
    }

    EnsureBufferCapacity(UniformBuffer, 8192ull * 16ull, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    EnsureBufferCapacity(PrecomputeUniformBuffer, 8192ull * 24ull, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    EnsureBufferCapacity(InstanceTransformUniformBuffer, 256ull * 64ull, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    EnsureBufferCapacity(TopNodeStagingBuffer, 64ull * sizeof(SpatialAcceleration::WideTreeEntry), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    for (AsyncLiveFrameSlot& Slot : LiveFrameSlots)
    {
        EnsureBufferCapacity(Slot.UniformBuffer, 8192ull * 16ull, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    }
    if (!EnsureSamplerResources())
    {
        TeardownSequence();
        return false;
    }
    EnsureBufferCapacity(SkyViewUniformBuffer, sizeof(AtmosphericSkyUniformStd140), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    EnsureBufferCapacity(StellarCullUniformBuffer, sizeof(StellarCullUniformBlockStd140), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    {
        std::vector<GpuRawStarSpecStd140> RawStars;
        RawStars.reserve(std::size(J2000BrightStars));
        for (std::size_t I = 0u; I < std::size(J2000BrightStars); ++I)
        {
            const auto& Src  = J2000BrightStars[I];
            const float RaR  = Src.RightAscensionHours * (Constants::TauFloat / 24.0f);
            const float DecR = Src.DeclinationDegrees * Constants::DegToRadFloat;
            const float CosD = std::cos(DecR);
            const auto  Tint = LunarStarfieldSequence::EvaluateStarColorFromBv(Src.ColorBv);
            GpuRawStarSpecStd140 Dst {};
            Dst.EqDirMag[0]  = CosD * std::cos(RaR);
            Dst.EqDirMag[1]  = CosD * std::sin(RaR);
            Dst.EqDirMag[2]  = std::sin(DecR);
            Dst.EqDirMag[3]  = Src.VisualMagnitude;
            Dst.ColorSeed[0] = Tint.R;
            Dst.ColorSeed[1] = Tint.G;
            Dst.ColorSeed[2] = Tint.B;
            Dst.ColorSeed[3] = std::fmod(static_cast<float>(I) * 0.61803398875f, 1.0f);
            RawStars.push_back(Dst);
        }
        std::sort(RawStars.begin(), RawStars.end(), [](const GpuRawStarSpecStd140& A, const GpuRawStarSpecStd140& B)
        {
            return A.EqDirMag[3] < B.EqDirMag[3];
        });
        UploadedCatalogStarCount = static_cast<uint32_t>(RawStars.size());
        const uint64_t RawBytes  = std::max<uint64_t>(32ull, static_cast<uint64_t>(RawStars.size()) * sizeof(GpuRawStarSpecStd140));
        if (!RawStars.empty())
        {
            UploadToDeviceBuffer(RawCatalogStarBuffer, RawStars.data(), RawBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        }
        else
        {
            const GpuRawStarSpecStd140 ZeroStar {};
            UploadToDeviceBuffer(RawCatalogStarBuffer, &ZeroStar, sizeof(ZeroStar), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        }
        EnsureDeviceBufferCapacity(ProjectedCatalogStarBuffer, RawBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        EnsureDeviceBufferCapacity(StellarTileBinsBuffer, 4096ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    }
    {
        const auto& NoiseTexels = CondensateNoise::QueryTexels();
        const uint64_t NoiseBytes = std::max<uint64_t>(4ull, static_cast<uint64_t>(NoiseTexels.size()) * sizeof(uint32_t));
        if (!NoiseTexels.empty())
        {
            UploadToDeviceBuffer(PlanetaryCloudNoiseBuffer, NoiseTexels.data(), NoiseBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        }
        else
        {
            const uint32_t Zero = 0u;
            UploadToDeviceBuffer(PlanetaryCloudNoiseBuffer, &Zero, sizeof(Zero), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        }
    }
    constexpr uint64_t SkyLutBytes = static_cast<uint64_t>(AtmosphericSkySequence::TotalPackedLutTexels) * sizeof(float) * 4ull;
    EnsureDeviceBufferCapacity(AtmosphericSkyViewLutBuffer, SkyLutBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    {
        const std::vector<uint8_t> ZeroLut(static_cast<std::size_t>(SkyLutBytes), 0u);
        UploadToDeviceBuffer(AtmosphericSkyViewLutBuffer, ZeroLut.data(), SkyLutBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    }
    {
        const auto& MoonAtlasRgba = LunarStarfieldSequence::QueryLunarSurfaceAtlasRgba8();
        const uint64_t MoonAtlasBytes = std::max<uint64_t>(4ull, static_cast<uint64_t>(MoonAtlasRgba.size()));
        if (!MoonAtlasRgba.empty())
        {
            UploadToDeviceBuffer(LunarSurfaceAtlasBuffer, MoonAtlasRgba.data(), MoonAtlasBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        }
        else
        {
            const uint32_t Zero = 0u;
            UploadToDeviceBuffer(LunarSurfaceAtlasBuffer, &Zero, sizeof(Zero), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        }
    }
    {
        std::vector<uint8_t> FlareAtlasRgba {};
        if (!LensFlareSequence::BakeOpticalAtlasOnGpu(TargetDevice, CompiledShaderDirectory, FlareAtlasRgba))
        {
            FlareAtlasRgba = LensFlareSequence::QueryBakedLensFlareAtlasRgba8();
        }
        const uint64_t FlareAtlasBytes = std::max<uint64_t>(4ull, static_cast<uint64_t>(FlareAtlasRgba.size()));
        if (!FlareAtlasRgba.empty())
        {
            UploadToDeviceBuffer(BakedLensFlareAtlasBuffer, FlareAtlasRgba.data(), FlareAtlasBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        }
        else
        {
            const uint32_t Zero = 0u;
            UploadToDeviceBuffer(BakedLensFlareAtlasBuffer, &Zero, sizeof(Zero), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        }
    }
    {
        const float ZeroFloat = 0.0f;
        UploadToDeviceBuffer(PhotometricProfileTableBuffer, &ZeroFloat, sizeof(ZeroFloat), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        const GpuPhotometricLamp64 ZeroLamp {};
        UploadToDeviceBuffer(PhotometricLampEntryBuffer, &ZeroLamp, sizeof(ZeroLamp), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        const uint32_t ZeroAtlasTexel = 0u;
        UploadHostVisibleBuffer(CockpitDisplayAtlasBuffer, &ZeroAtlasTexel, sizeof(ZeroAtlasTexel), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        CachedCockpitDisplayAtlasGen = 0ull;
        const GpuEmissiveTriangle80 ZeroEmTri {};
        UploadHostVisibleBuffer(EmissiveTriangleBuffer, &ZeroEmTri, sizeof(ZeroEmTri), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        const GpuEmissiveCluster64 ZeroEmCluster {};
        UploadHostVisibleBuffer(EmissiveClusterBuffer, &ZeroEmCluster, sizeof(ZeroEmCluster), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        const GpuSurfel96 ZeroSurfel {};
        UploadHostVisibleBuffer(SurfelRadiosityBuffer, &ZeroSurfel, sizeof(ZeroSurfel), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        const GpuPortalPair544 ZeroPortal {};
        UploadHostVisibleBuffer(PortalPairBuffer, &ZeroPortal, sizeof(ZeroPortal), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        const GpuClipPlaneRange32 ZeroClip {};
        UploadHostVisibleBuffer(ClipInstanceRangeBuffer, &ZeroClip, sizeof(ZeroClip), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        {
            const std::array<float, 4u> ZeroFloat4 { 0.0f, 0.0f, 0.0f, 0.0f };
            UploadToDeviceBuffer(CwbvhNodeBuffer, &ZeroFloat4, sizeof(ZeroFloat4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            UploadToDeviceBuffer(CwbvhTriBuffer, &ZeroFloat4, sizeof(ZeroFloat4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            const SpatialAcceleration::GpuCwbvhTriShading64 ZeroShade {};
            UploadToDeviceBuffer(CwbvhTriShadingBuffer, &ZeroShade, sizeof(ZeroShade), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            const SpatialAcceleration::GpuCwbvhTlasNode32 ZeroTlasNode {};
            UploadToDeviceBuffer(CwbvhTlasNodeBuffer, &ZeroTlasNode, sizeof(ZeroTlasNode), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            const SpatialAcceleration::GpuCwbvhTlasInstance128 ZeroTlasInst {};
            UploadToDeviceBuffer(CwbvhTlasInstanceBuffer, &ZeroTlasInst, sizeof(ZeroTlasInst), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            const uint32_t ZeroPrimIdx = 0u;
            UploadToDeviceBuffer(CwbvhTlasPrimIndexBuffer, &ZeroPrimIdx, sizeof(ZeroPrimIdx), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            // Seed 1-element dummy instanced cluster buffers so compute bindings 43..48 are always valid
            UploadToDeviceBuffer(ClusterVertexPoolBuffer, &ZeroFloat4, sizeof(ZeroFloat4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            const std::array<uint32_t, 3u> ZeroTriIdx { 0u, 0u, 0u };
            UploadToDeviceBuffer(ClusterIndexPoolBuffer, ZeroTriIdx.data(), sizeof(ZeroTriIdx), VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            const GpuClusterTriAttrib32 ZeroTriAttr {};
            UploadToDeviceBuffer(ClusterTriAttribPoolBuffer, &ZeroTriAttr, sizeof(ZeroTriAttr), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            const GpuClusterHeader128 ZeroClHeader {};
            UploadToDeviceBuffer(ClusterHeaderPoolBuffer, &ZeroClHeader, sizeof(ZeroClHeader), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            const GpuClusterInstance128 ZeroClInst {};
            UploadToDeviceBuffer(ClusterInstanceTableBuffer, &ZeroClInst, sizeof(ZeroClInst), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            const std::array<uint32_t, 2u> ZeroPrefix { 0u, 0u };
            UploadToDeviceBuffer(InstanceClusterPrefixBuffer, ZeroPrefix.data(), sizeof(ZeroPrefix), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            const std::array<uint32_t, 4u> ZeroDrawRec { 0u, 0u, 0u, 0u };
            UploadToDeviceBuffer(VisibleClusterDrawBuffer, ZeroDrawRec.data(), sizeof(ZeroDrawRec), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            UploadToDeviceBuffer(Phase2CandidateBuffer, ZeroDrawRec.data(), sizeof(ZeroDrawRec), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            const GpuDrawIndirectCmd16 ZeroIndCmd {};
            UploadToDeviceBuffer(Phase1IndirectCmdBuffer, &ZeroIndCmd, sizeof(ZeroIndCmd), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
            UploadToDeviceBuffer(Phase2IndirectCmdBuffer, &ZeroIndCmd, sizeof(ZeroIndCmd), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
            const std::array<uint32_t, 8u> ZeroCounters {};
            UploadHostVisibleBuffer(
                IndirectCountersBuffer,
                ZeroCounters.data(),
                sizeof(ZeroCounters),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
            const std::array<uint32_t, 4u> ZeroDisp { 0u, 1u, 1u, 0u };
            UploadToDeviceBuffer(
                Phase2DispatchIndirectBuffer,
                ZeroDisp.data(),
                sizeof(ZeroDisp),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
            EnsureBufferCapacity(ClusterCullUniformBuffer, 256ull * kLiveFrameSlots, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
            EnsureBufferCapacity(HiZBuildUniformBuffer, 256ull * 16ull * kLiveFrameSlots, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
            InstancedClusterMaxDraws    = 1u;
            CachedClusterPoolAssetSig   = 0ull;
            CachedClusterInstanceSig    = 0ull;
            ClusterVisStats             = {};
            PrevHiZValid                = false;
            UploadedCwbvhNodeCount       = 0u;
            UploadedCwbvhTriCount        = 0u;
            UploadedCwbvhTlasNodeCount   = 0u;
            UploadedCwbvhInstanceCount   = 0u;
            UploadedCwbvhUniqueBlasCount = 0u;
            CachedCwbvhBlasTableSig      = 0ull;
            CachedCwbvhTlasTransformSig  = 0ull;
        }
        UploadedEmissiveTriCount      = 0u;
        UploadedEmissiveClusterCount  = 0u;
        UploadedSurfelCount           = 0u;
        UploadedPortalPairCount       = 0u;
        UploadedClipRangeCount        = 0u;
        CachedSurfelGeometrySignature = 0ull;
        CachedDynamicMoveSignature    = 0ull;
        CachedPhotometricSignature    = 0ull;
        CachedEmissiveBufferSignature = 0ull;
        CachedPortalBufferSignature   = 0ull;
        CachedClipBufferSignature     = 0ull;
        CachedSurfelLightSignature    = 0ull;
        LastEmissiveInputSignature    = 0ull;
        const SpatialAcceleration::WideTreeEntry ZeroBvhEntry {};
        UploadToDeviceBuffer(BvhEntryBuffer, &ZeroBvhEntry, sizeof(ZeroBvhEntry), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        const GpuShadedTriangle96 ZeroShadedTri {};
        UploadToDeviceBuffer(ShadedTriangleBuffer, &ZeroShadedTri, sizeof(ZeroShadedTri), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        const GpuWorldMaterial80 ZeroMaterial {};
        UploadHostVisibleBuffer(MaterialEntryBuffer, &ZeroMaterial, sizeof(ZeroMaterial), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        const std::array<float, 4u> ZeroSolarDepth { 60.0f, 60.0f, 60.0f, 60.0f };
        UploadToDeviceBuffer(SolarShadowDepthBuffer, ZeroSolarDepth.data(), sizeof(ZeroSolarDepth), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        MaskSliceOffsetBytes = 256ull;
        EnsureBufferCapacity(ActiveClusterMaskBuffer, MaskSliceOffsetBytes * 2ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        if (ActiveClusterMaskBuffer.HostAddress != nullptr)
        {
            std::memset(ActiveClusterMaskBuffer.HostAddress, 0xFF, static_cast<std::size_t>(MaskSliceOffsetBytes * 2ull));
        }
        UploadedBvhCount              = 0u;
        UploadedTriangleCount         = 0u;
        UploadedMaterialCount         = 0u;
        UploadedPhotometricProfiles   = 0u;
        UploadedPhotometricLamps      = 0u;
    }
    (void)InitializePrimaryVisRasterPipeline();
    (void)EnsurePrimaryVisTargets(1u, 1u);
    PumpEvents();
    (void)InitializeInstancedClusterPipelines();
    PumpEvents();
    if (UniformBuffer.BufferHandle != VK_NULL_HANDLE)
    {
        SequenceInitialized = true;
        const std::string HwSummary = ActiveHardwareProfile.FormatSummaryLine();
        std::fprintf(
            stdout,
            "[FrontierHardware] %s\n"
            "[FrontierWorld] VulkanWorldRenderSequence active on %.*s (Hardware GPU: %s, RayBackend: %s, Lazy Compute Shaders: YES, HW VisBuffer: %s, InstancedClusterVis: %s)\n",
            HwSummary.c_str(),
            static_cast<int>(TargetDevice.QueryAdapterName().size()),
            TargetDevice.QueryAdapterName().data(),
            TargetDevice.QueryHardwareAccelerated() ? "YES" : "NO (Software ICD)",
            HardwareRayTracingActive ? "Hardware RTX (VK_KHR_ray_query)" : "Software CWBVH8",
            PrimaryVisPipeline != VK_NULL_HANDLE ? "YES" : "NO",
            InstancedClusterVisReady
                ? (TargetDevice.QueryDrawIndirectCountSupported() ? "YES (vkCmdDrawIndirectCount)" : "YES (vkCmdDrawIndirect)")
                : "NO");
        std::fflush(stdout);
        Diagnostics::ThoughtLog::RecordSample(
            HardwareRayTracingActive ? "HardwareProfile.RayBackend.RTX" : "HardwareProfile.RayBackend.CWBVH8",
            0ull);

        SurfelGiPass = std::make_unique<SurfelGiRenderPass>();
        if (!SurfelGiPass->Initialize(BoundDevice, CompiledShaderDirectory, ActiveEventPump))
        {
            std::fprintf(stderr, "[VulkanWorldRenderSequence] WARNING: SurfelGiRenderPass failed to initialize (falling back to legacy SurfelGI path)\n");
            SurfelGiPass.reset();
        }
        DispatchEncoder.PersistProgramCache();
        LaunchBackgroundIsaPrewarm();
        return true;
    }
    return false;
}

void VulkanWorldRenderSequence::LaunchBackgroundIsaPrewarm()
{
    HarvestBackgroundIsaPrewarm(true);
    if (BoundDevice == nullptr || !BoundDevice->Ready() || !BoundDevice->QueryHardwareAccelerated())
    {
        return;
    }

    // Skip background SPIR-V->SASS compilation when:
    //  1. Shared disk pipeline cache was already loaded warm on startup (2nd+ launch — ISA is already resident!), OR
    //  2. Host has <= 4 logical CPU threads or low VRAM / <= 8 GiB system RAM (2C/4T + HDD systems where background
    //     driver compiler threads starve scene load & disk I/O; lazy on-demand registration compiles in <80 ms instead).
    if (BoundDevice->QueryWarmPipelineCacheLoaded() ||
        ActiveHardwareProfile.LogicalThreadCount <= 4u ||
        ActiveHardwareProfile.PreferSequentialBakePack ||
        LowVramBudgetAdapter)
    {
        return;
    }

    std::vector<uint8_t> SeedBlob = BoundDevice->ExportSharedIsaRepositoryBytes();
    const VkDevice       Dev      = BoundDevice->AccessDevice();
    const std::filesystem::path ShaderDir = CachedCompiledShaderDir;

    BackgroundIsaCancelRequested.store(false, std::memory_order_relaxed);
    BackgroundIsaReady.store(false, std::memory_order_relaxed);
    BackgroundIsaRepository = VK_NULL_HANDLE;

    BackgroundIsaPrewarmThread = std::thread(
        [this, Dev, ShaderDir, Seed = std::move(SeedBlob)]()
        {
            VkPipelineCacheCreateInfo RepoSpec {};
            RepoSpec.sType           = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
            RepoSpec.initialDataSize = Seed.size();
            RepoSpec.pInitialData    = Seed.empty() ? nullptr : Seed.data();

            VkPipelineCache LocalRepo = VK_NULL_HANDLE;
            if (vkCreatePipelineCache(Dev, &RepoSpec, nullptr, &LocalRepo) != VK_SUCCESS || LocalRepo == VK_NULL_HANDLE)
            {
                BackgroundIsaReady.store(true, std::memory_order_release);
                return;
            }

            const auto SlotTypes = MakeWorldComputeSlotTypes();
            std::array<VkDescriptorSetLayoutBinding, 53u> LayoutEntries {};
            for (uint32_t B = 0u; B < 53u; ++B)
            {
                LayoutEntries[B].binding         = B;
                LayoutEntries[B].descriptorType  = SlotTypes[B];
                LayoutEntries[B].descriptorCount = 1u;
                LayoutEntries[B].stageFlags      = VK_SHADER_STAGE_COMPUTE_BIT;
            }
            VkDescriptorSetLayoutCreateInfo SetSpec {};
            SetSpec.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
            SetSpec.bindingCount = static_cast<uint32_t>(LayoutEntries.size());
            SetSpec.pBindings    = LayoutEntries.data();

            VkDescriptorSetLayout SetLayout = VK_NULL_HANDLE;
            if (vkCreateDescriptorSetLayout(Dev, &SetSpec, nullptr, &SetLayout) != VK_SUCCESS)
            {
                vkDestroyPipelineCache(Dev, LocalRepo, nullptr);
                BackgroundIsaReady.store(true, std::memory_order_release);
                return;
            }

            VkPipelineLayoutCreateInfo PipeLayoutSpec {};
            PipeLayoutSpec.sType          = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            PipeLayoutSpec.setLayoutCount = 1u;
            PipeLayoutSpec.pSetLayouts    = &SetLayout;

            VkPipelineLayout PipeLayout = VK_NULL_HANDLE;
            if (vkCreatePipelineLayout(Dev, &PipeLayoutSpec, nullptr, &PipeLayout) != VK_SUCCESS)
            {
                vkDestroyDescriptorSetLayout(Dev, SetLayout, nullptr);
                vkDestroyPipelineCache(Dev, LocalRepo, nullptr);
                BackgroundIsaReady.store(true, std::memory_order_release);
                return;
            }

            struct DeferredComputeTarget
            {
                const char* SpirvFilename;
                const char* EntryName;
            };
            constexpr std::array<DeferredComputeTarget, 9u> Targets {{
                { "WorldViewportDenoiseCompute.comp.spv",          "DenoiseCompositeEntry"         },
                { "WorldViewportHalfResHighEndGiCompute.comp.spv", "HalfResHighEndGiEntry"         },
                { "WorldViewportHighEndFastCompute.comp.spv",      "HighEndFastCwbvhEntry"         },
                { "WorldViewportHighEndCompute.comp.spv",          "HighEndBvhComputeEntry"        },
                { "WorldViewportPathTraceCompute.comp.spv",        "ViewportPathTraceEntry"        },
                { "WorldViewportHalfResIndirectCompute.comp.spv",  "HalfResIndirectEntry"          },
                { "WorldViewportRadiometricCompute.comp.spv",      "ComputeEntry"                  },
                { "WorldViewportBackgroundSkyCompute.comp.spv",    "BackgroundSkyCompositeEntry"   },
                { "WorldViewportVolumetricMediaCompute.comp.spv",  "VolumetricMediaCompositeEntry" },
            }};

            for (const DeferredComputeTarget& Target : Targets)
            {
                if (BackgroundIsaCancelRequested.load(std::memory_order_relaxed) || BoundDevice->QueryDeviceLost())
                {
                    break;
                }
                const std::filesystem::path SpvPath = ShaderDir / Target.SpirvFilename;
                if (!std::filesystem::exists(SpvPath))
                {
                    continue;
                }
                VkShaderModule ShaderMod = BoundDevice->LoadShaderBinary(SpvPath);
                if (ShaderMod == VK_NULL_HANDLE)
                {
                    continue;
                }
                VkComputePipelineCreateInfo ComputeSpec {};
                ComputeSpec.sType              = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
                ComputeSpec.stage.sType        = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
                ComputeSpec.stage.stage        = VK_SHADER_STAGE_COMPUTE_BIT;
                ComputeSpec.stage.module       = ShaderMod;
                ComputeSpec.stage.pName        = Target.EntryName;
                ComputeSpec.layout             = PipeLayout;

                VkPipeline WarmProgram = VK_NULL_HANDLE;
                if (vkCreateComputePipelines(Dev, LocalRepo, 1u, &ComputeSpec, nullptr, &WarmProgram) == VK_SUCCESS &&
                    WarmProgram != VK_NULL_HANDLE)
                {
                    vkDestroyPipeline(Dev, WarmProgram, nullptr);
                }
                vkDestroyShaderModule(Dev, ShaderMod, nullptr);
            }

            vkDestroyPipelineLayout(Dev, PipeLayout, nullptr);
            vkDestroyDescriptorSetLayout(Dev, SetLayout, nullptr);
            BackgroundIsaRepository = LocalRepo;
            BackgroundIsaReady.store(true, std::memory_order_release);
        });
}

void VulkanWorldRenderSequence::HarvestBackgroundIsaPrewarm(bool BlockUntilFinished) noexcept
{
    if (!BackgroundIsaPrewarmThread.joinable())
    {
        if (BackgroundIsaRepository != VK_NULL_HANDLE && BoundDevice != nullptr && BoundDevice->Ready())
        {
            BoundDevice->MergeExternalIsaRepository(BackgroundIsaRepository);
            vkDestroyPipelineCache(BoundDevice->AccessDevice(), BackgroundIsaRepository, nullptr);
            BackgroundIsaRepository = VK_NULL_HANDLE;
        }
        return;
    }
    if (!BlockUntilFinished && !BackgroundIsaReady.load(std::memory_order_acquire))
    {
        return;
    }
    if (BlockUntilFinished)
    {
        BackgroundIsaCancelRequested.store(true, std::memory_order_relaxed);
    }
    BackgroundIsaPrewarmThread.join();
    if (BackgroundIsaRepository != VK_NULL_HANDLE)
    {
        if (BoundDevice != nullptr && BoundDevice->Ready())
        {
            BoundDevice->MergeExternalIsaRepository(BackgroundIsaRepository);
            vkDestroyPipelineCache(BoundDevice->AccessDevice(), BackgroundIsaRepository, nullptr);
        }
        BackgroundIsaRepository = VK_NULL_HANDLE;
    }
}

void VulkanWorldRenderSequence::TeardownSequence() noexcept
{
    HarvestBackgroundIsaPrewarm(true);
    if (SurfelGiPass)
    {
        SurfelGiPass->Teardown();
        SurfelGiPass.reset();
    }
    if (BoundDevice != nullptr && BoundDevice->Ready())
    {
        if (!BoundDevice->QueryDeviceLost())
        {
            FlushAllAsyncDispatches();
            vkDeviceWaitIdle(BoundDevice->AccessDevice());
            // The device is idle, so anything still parked by a mid-frame growth path is provably unused.
            BoundDevice->ReclaimRetiredBuffers(true);
        }
        ReapRetiredDisplayImages(true);
        ReapRetiredPrimaryVisTargets(true);
        ReleasePrimaryVisResources();
        ReleaseSamplerResources();
        if (TimestampQueryPool != VK_NULL_HANDLE)
        {
            vkDestroyQueryPool(BoundDevice->AccessDevice(), TimestampQueryPool, nullptr);
            TimestampQueryPool = VK_NULL_HANDLE;
        }
        for (AsyncLiveFrameSlot& Slot : LiveFrameSlots)
        {
            if (Slot.TimestampQueryPool != VK_NULL_HANDLE)
            {
                vkDestroyQueryPool(BoundDevice->AccessDevice(), Slot.TimestampQueryPool, nullptr);
                Slot.TimestampQueryPool = VK_NULL_HANDLE;
            }
            BoundDevice->ReleaseBuffer(Slot.UniformBuffer);
            Slot.CommandBuffer    = VK_NULL_HANDLE;
            Slot.TimelineSignal   = 0ull;
            Slot.HasGpuTimestamps = false;
        }
        BoundDevice->ReleaseBuffer(UniformBuffer);
        BoundDevice->ReleaseBuffer(PrecomputeUniformBuffer);
        BoundDevice->ReleaseBuffer(InstanceTransformUniformBuffer);
        BoundDevice->ReleaseBuffer(TopNodeStagingBuffer);
        BoundDevice->ReleaseBuffer(ResidentLocalBvhBuffer);
        BoundDevice->ReleaseBuffer(ResidentLocalTriBuffer);
        BoundDevice->ReleaseBuffer(SkyViewUniformBuffer);
        BoundDevice->ReleaseBuffer(StellarCullUniformBuffer);
        BoundDevice->ReleaseBuffer(UploadStagingBuffer);
        BoundDevice->ReleaseBuffer(OutputReadbackStagingBuffer);
        BoundDevice->ReleaseBuffer(BvhEntryBuffer);
        BoundDevice->ReleaseBuffer(ShadedTriangleBuffer);
        BoundDevice->ReleaseBuffer(MaterialEntryBuffer);
        BoundDevice->ReleaseBuffer(OutputPixelBuffer);
        BoundDevice->ReleaseBuffer(SolarShadowDepthBuffer);
        BoundDevice->ReleaseBuffer(AccumulationHdrBuffer);
        BoundDevice->ReleaseBuffer(AtmosphericSkyViewLutBuffer);
        BoundDevice->ReleaseBuffer(LunarSurfaceAtlasBuffer);
        BoundDevice->ReleaseBuffer(BakedLensFlareAtlasBuffer);
        BoundDevice->ReleaseBuffer(CockpitDisplayAtlasBuffer);
        BoundDevice->ReleaseBuffer(EmissiveTriangleBuffer);
        BoundDevice->ReleaseBuffer(EmissiveClusterBuffer);
        BoundDevice->ReleaseBuffer(SurfelRadiosityBuffer);
        BoundDevice->ReleaseBuffer(PortalPairBuffer);
        BoundDevice->ReleaseBuffer(ClipInstanceRangeBuffer);
        CachedCockpitDisplayAtlasGen = 0ull;
        BoundDevice->ReleaseBuffer(GBufPosMaskBuffer);
        BoundDevice->ReleaseBuffer(GBufNormAoBuffer);
        BoundDevice->ReleaseBuffer(GBufDirectBaseBuffer);
        BoundDevice->ReleaseBuffer(PickReadbackBuffer);
        BoundDevice->ReleaseBuffer(GBufSunContribBuffer);
        BoundDevice->ReleaseBuffer(GBufAlbedoBuffer);
        BoundDevice->ReleaseBuffer(PingShadowAoBuffer);
        BoundDevice->ReleaseBuffer(PongShadowAoBuffer);
        BoundDevice->ReleaseBuffer(CloudRadiometricBuffer);
        BoundDevice->ReleaseBuffer(PlanetaryCloudNoiseBuffer);
        BoundDevice->ReleaseBuffer(RawCatalogStarBuffer);
        BoundDevice->ReleaseBuffer(ProjectedCatalogStarBuffer);
        BoundDevice->ReleaseBuffer(StellarTileBinsBuffer);
        BoundDevice->ReleaseBuffer(PhotometricProfileTableBuffer);
        BoundDevice->ReleaseBuffer(PhotometricLampEntryBuffer);
        BoundDevice->ReleaseBuffer(PingIndirectIrradianceBuffer);
        BoundDevice->ReleaseBuffer(PongIndirectIrradianceBuffer);
        BoundDevice->ReleaseBuffer(PingDirectDiffuseBuffer);
        BoundDevice->ReleaseBuffer(PongDirectDiffuseBuffer);
        BoundDevice->ReleaseBuffer(ActiveClusterMaskBuffer);
        BoundDevice->ReleaseBuffer(CwbvhNodeBuffer);
        BoundDevice->ReleaseBuffer(CwbvhTriBuffer);
        BoundDevice->ReleaseBuffer(CwbvhTriShadingBuffer);
        BoundDevice->ReleaseBuffer(CwbvhTlasNodeBuffer);
        BoundDevice->ReleaseBuffer(CwbvhTlasInstanceBuffer);
        BoundDevice->ReleaseBuffer(CwbvhTlasPrimIndexBuffer);
        for (DeviceBufferResource& Stage : CwbvhTlasStagingRing)
        {
            BoundDevice->ReleaseBuffer(Stage);
        }
        PendingTlasGpuCopy = false;
        BoundDevice->ReleaseBuffer(TemporalIndirectBufferA);
        BoundDevice->ReleaseBuffer(TemporalIndirectBufferB);
        BoundDevice->ReleaseBuffer(TemporalMomentsBufferA);
        BoundDevice->ReleaseBuffer(TemporalMomentsBufferB);
        ReleaseInstancedClusterResources();
        BoundDevice->ReleaseImage2D(DisplayOutputImage2D);
    }
    HardwareRtAccel.ReleaseResources();
    HardwareRayTracingActive = false;
    CwbvhBlasCache.clear();
    ActiveCwbvhBlasTable.clear();
    ActiveCwbvhNodeBases.clear();
    ActiveCwbvhTriBasesFloat4.clear();
    ActiveCwbvhShadingBases.clear();
    UploadedCwbvhNodeCount       = 0u;
    UploadedCwbvhTriCount        = 0u;
    UploadedCwbvhTlasNodeCount   = 0u;
    UploadedCwbvhInstanceCount   = 0u;
    UploadedCwbvhUniqueBlasCount = 0u;
    CachedCwbvhBlasTableSig      = 0ull;
    CachedCwbvhTlasTransformSig  = 0ull;
    RetiredDisplayImages.clear();
    AssetClusterTreeCache.clear();
    ResidentClusterInstances.clear();
    LastRenderedPickWidthPx     = 0u;
    LastRenderedPickHeightPx    = 0u;
    LastRenderedUsedSurfelGi    = false;
    HasValidRadiometricPickGBuf = false;
    TopBranchGateRules.clear();
    FinestClusterMaskWords.clear();
    ViewportClusterMaskWords.clear();
    DispatchEncoder.TeardownEncoder();
    SequenceInitialized               = false;
    RadiometricProgramHandle          = UINT32_MAX;
    CloudLayerProgramHandle           = UINT32_MAX;
    HalfResIndirectProgramHandle      = UINT32_MAX;
    HalfResHighEndGiProgramHandle     = UINT32_MAX;
    DenoiseProgramHandle              = UINT32_MAX;
    BackgroundSkyProgramHandle        = UINT32_MAX;
    VolumetricMediaProgramHandle      = UINT32_MAX;
    MotionBlurProgramHandle           = UINT32_MAX;
    TransmittanceLutProgramHandle     = UINT32_MAX;
    MultiScatterLutProgramHandle      = UINT32_MAX;
    SkyViewLutProgramHandle           = UINT32_MAX;
    StellarClearProgramHandle         = UINT32_MAX;
    StellarCullProgramHandle          = UINT32_MAX;
    ShadowCascadeProgramHandle        = UINT32_MAX;
    HighEndBvhProgramHandle           = UINT32_MAX;
    HighEndFastCwbvhProgramHandle     = UINT32_MAX;
    ViewportPathTraceProgramHandle    = UINT32_MAX;
    RadiometricRtxProgramHandle       = UINT32_MAX;
    HalfResIndirectRtxProgramHandle   = UINT32_MAX;
    HalfResHighEndGiRtxProgramHandle  = UINT32_MAX;
    ShadowCascadeRtxProgramHandle     = UINT32_MAX;
    HighEndBvhRtxProgramHandle        = UINT32_MAX;
    HighEndFastCwbvhRtxProgramHandle  = UINT32_MAX;
    ViewportPathTraceRtxProgramHandle = UINT32_MAX;
    InstanceTransformBvhProgramHandle = UINT32_MAX;
    InstanceTransformTriProgramHandle = UINT32_MAX;
    LiveFrameCursor                   = 0u;
    PendingPrecomputeCmd              = VK_NULL_HANDLE;
    PendingPrecomputeSignal           = 0ull;
    PendingTransformCmd               = VK_NULL_HANDLE;
    PendingTransformSignal            = 0ull;
    ReservedTopNodeCount              = 0u;
    CachedResidentTopologySig         = 0ull;
    UploadedCatalogStarCount        = 0u;
    UploadedPhotometricProfiles     = 0u;
    UploadedPhotometricLamps        = 0u;
    ActiveEventPump                 = nullptr;
    ActiveClipFocusWorld            = { 0.0f, 0.0f, 0.0f };
    LastFineShadowFocusWorld        = { 0.0f, 0.0f, 0.0f };
    LastCoarseShadowFocusWorld      = { 0.0f, 0.0f, 0.0f };
    ActiveClipFocusInitialized      = false;
    CascadeFocusInitialized         = false;
    CachedSurfelGeometrySignature   = 0ull;
    CachedDynamicMoveSignature      = 0ull;
    CachedPhotometricSignature      = 0ull;
    CachedEmissiveBufferSignature   = 0ull;
    CachedPortalBufferSignature     = 0ull;
    CachedClipBufferSignature       = 0ull;
    CachedSurfelLightSignature      = 0ull;
    MaskSliceOffsetBytes            = 256ull;
    CachedNaniteCutSignature        = 0u;
    CachedResidentTransformSig      = 0u;
    ResidentFinestTriangleCount     = 0u;
    ResidentClusterBvhActive        = false;
    ViewportMaskHoldsFinestOnly     = true;
    FrameSequenceIndex              = 0u;
    BoundDevice                     = nullptr;
    SceneUploadedOnce               = false;
    SkyViewLutValid                 = false;
    LastSkyViewUniformSnapshot.fill(0u);
    LastEmissiveInputSignature      = 0ull;
    HasPrevMotionBlurCameraBasis    = false;
    TemporalHistoryFlip             = false;
    TemporalHistoryValid            = false;
    TemporalHistoryWidthPx          = 0u;
    TemporalHistoryHeightPx         = 0u;
    TemporalHistoryEngineIndex      = UINT32_MAX;
    UploadedBvhCount                = 0u;
    UploadedTriangleCount           = 0u;
    UploadedClusterSlotCount        = 0u;
    UploadedMaterialCount           = 0u;
}

bool VulkanWorldRenderSequence::QueryReady() const noexcept
{
    return BoundDevice != nullptr && BoundDevice->Ready() && SequenceInitialized;
}

bool VulkanWorldRenderSequence::EnsureShadowCascadeProgram()
{
    if (!QueryReady())
    {
        return false;
    }
    if (HardwareRayTracingActive && ShadowCascadeRtxProgramHandle == UINT32_MAX)
    {
        const auto RtxPath = CachedCompiledShaderDir / "WorldViewportShadowCascadeCompute_RTX.comp.spv";
        if (std::filesystem::exists(RtxPath))
        {
            HarvestBackgroundIsaPrewarm(true);
            const auto RtxSlotTypes = MakeWorldComputeSlotTypes(true);
            ShadowCascadeRtxProgramHandle = DispatchEncoder.RegisterProgram(
                RtxPath,
                RtxSlotTypes,
                "ShadowCascadeComputeEntry");
            if (ActiveEventPump) ActiveEventPump();
        }
    }
    if (ShadowCascadeProgramHandle != UINT32_MAX)
    {
        return true;
    }
    HarvestBackgroundIsaPrewarm(true);
    const auto SlotTypes = MakeWorldComputeSlotTypes(false);
    ShadowCascadeProgramHandle = DispatchEncoder.RegisterProgram(
        CachedCompiledShaderDir / "WorldViewportShadowCascadeCompute.comp.spv",
        SlotTypes,
        "ShadowCascadeComputeEntry");
    if (ActiveEventPump) ActiveEventPump();
    return ShadowCascadeProgramHandle != UINT32_MAX || ShadowCascadeRtxProgramHandle != UINT32_MAX;
}

bool VulkanWorldRenderSequence::EnsureInstanceTransformPrograms()
{
    if (InstanceTransformBvhProgramHandle != UINT32_MAX && InstanceTransformTriProgramHandle != UINT32_MAX)
    {
        return true;
    }
    if (!QueryReady())
    {
        return false;
    }
    constexpr std::array<VkDescriptorType, 5u> TransformSlotTypes {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, // 0: InstanceTransform
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, // 1: LocalBvhEntries
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, // 2: WorldBvhEntries
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, // 3: LocalTriangles
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, // 4: WorldTriangles
    }};
    const auto XformBvhPath = CachedCompiledShaderDir / "WorldInstanceTransformBvh.comp.spv";
    const auto XformTriPath = CachedCompiledShaderDir / "WorldInstanceTransformTri.comp.spv";
    if (!std::filesystem::exists(XformBvhPath) || !std::filesystem::exists(XformTriPath))
    {
        return false;
    }
    InstanceTransformBvhProgramHandle = DispatchEncoder.RegisterProgram(XformBvhPath, TransformSlotTypes, "TransformBvhNodesEntry");
    if (ActiveEventPump) ActiveEventPump();
    InstanceTransformTriProgramHandle = DispatchEncoder.RegisterProgram(XformTriPath, TransformSlotTypes, "TransformTrianglesEntry");
    if (ActiveEventPump) ActiveEventPump();
    if (InstanceTransformBvhProgramHandle != UINT32_MAX && InstanceTransformTriProgramHandle != UINT32_MAX)
    {
        DispatchEncoder.PersistProgramCache();
        return true;
    }
    return false;
}

bool VulkanWorldRenderSequence::QueryHardwareGpuActive() const noexcept
{
    return BoundDevice != nullptr && BoundDevice->QueryHardwareAccelerated();
}

bool VulkanWorldRenderSequence::QueryNeedsTemporalSettleFrame() const noexcept
{
    if (LastRenderedUsedSurfelGi && SurfelGiPass != nullptr && SurfelGiPass->Ready())
    {
        return SurfelGiPass->QueryHasPendingSettleFrames();
    }
    return HighEndSvgfSettleFramesRemaining > 0u;
}

std::string_view VulkanWorldRenderSequence::QueryAdapterTitle() const noexcept
{
    return BoundDevice != nullptr ? BoundDevice->QueryAdapterName() : std::string_view{};
}

void VulkanWorldRenderSequence::EnsureBufferCapacity(
    DeviceBufferResource& TargetBuffer,
    uint64_t              MinimumBytes,
    VkBufferUsageFlags    UsageMask)
{
    const uint64_t SafeBytes = std::max<uint64_t>(64ull, MinimumBytes);
    if (TargetBuffer.BufferHandle != VK_NULL_HANDLE && TargetBuffer.ByteCapacity >= SafeBytes)
    {
        return;
    }
    if (BoundDevice == nullptr)
    {
        return;
    }
    if (TargetBuffer.BufferHandle != VK_NULL_HANDLE)
    {
        FlushAllAsyncDispatches();
    }
    // Park, never destroy: this growth path can run while the current frame's command buffer is still
    // being recorded (engine switch, level load, resize), and freeing the old VkBuffer here is what
    // latched VK_ERROR_DEVICE_LOST at present time on 4 GiB cards.
    BoundDevice->RetireBuffer(TargetBuffer);
    const uint64_t PaddedBytes = std::max<uint64_t>(SafeBytes, (SafeBytes * 5ull) / 4ull);
    TargetBuffer               = DispatchEncoder.AllocateHostWritableBuffer(PaddedBytes, UsageMask);
}

void VulkanWorldRenderSequence::EnsureDeviceBufferCapacity(
    DeviceBufferResource& TargetBuffer,
    uint64_t              MinimumBytes,
    VkBufferUsageFlags    UsageMask)
{
    const uint64_t SafeBytes = std::max<uint64_t>(64ull, MinimumBytes);
    if (TargetBuffer.BufferHandle != VK_NULL_HANDLE && TargetBuffer.ByteCapacity >= SafeBytes)
    {
        return;
    }
    if (BoundDevice == nullptr)
    {
        return;
    }
    if (TargetBuffer.BufferHandle != VK_NULL_HANDLE)
    {
        FlushAllAsyncDispatches();
    }
    // Park, never destroy: this growth path can run while the current frame's command buffer is still
    // being recorded (engine switch, level load, resize), and freeing the old VkBuffer here is what
    // latched VK_ERROR_DEVICE_LOST at present time on 4 GiB cards.
    BoundDevice->RetireBuffer(TargetBuffer);
    const uint64_t PaddedBytes = std::max<uint64_t>(SafeBytes, (SafeBytes * 5ull) / 4ull);
    TargetBuffer               = DispatchEncoder.AllocateDeviceLocalBuffer(
        PaddedBytes, UsageMask | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
}

void VulkanWorldRenderSequence::EnsureReadbackBufferCapacity(
    DeviceBufferResource& TargetBuffer,
    uint64_t              MinimumBytes)
{
    const uint64_t SafeBytes = std::max<uint64_t>(64ull, MinimumBytes);
    if (TargetBuffer.BufferHandle != VK_NULL_HANDLE && TargetBuffer.ByteCapacity >= SafeBytes)
    {
        return;
    }
    if (BoundDevice == nullptr)
    {
        return;
    }
    if (TargetBuffer.BufferHandle != VK_NULL_HANDLE)
    {
        FlushAllAsyncDispatches();
    }
    // Park, never destroy: this growth path can run while the current frame's command buffer is still
    // being recorded (engine switch, level load, resize), and freeing the old VkBuffer here is what
    // latched VK_ERROR_DEVICE_LOST at present time on 4 GiB cards.
    BoundDevice->RetireBuffer(TargetBuffer);
    const uint64_t PaddedBytes = std::max<uint64_t>(SafeBytes, (SafeBytes * 5ull) / 4ull);
    TargetBuffer               = DispatchEncoder.AllocateReadbackStagingBuffer(PaddedBytes);
}

uint64_t VulkanWorldRenderSequence::QueryLatestSubmittedTimelineSignal() const noexcept
{
    uint64_t Latest = std::max(PendingPrecomputeSignal, PendingTransformSignal);
    for (const AsyncLiveFrameSlot& Slot : LiveFrameSlots)
    {
        if (Slot.TimelineSignal > Latest)
        {
            Latest = Slot.TimelineSignal;
        }
    }
    return Latest;
}

void VulkanWorldRenderSequence::RetireLiveFrameSlot(uint32_t SlotIndex, bool BlockIfBusy) noexcept
{
    if (BoundDevice == nullptr || !BoundDevice->Ready() || SlotIndex >= kLiveFrameSlots)
    {
        return;
    }
    AsyncLiveFrameSlot& Slot = LiveFrameSlots[SlotIndex];
    if (Slot.CommandBuffer == VK_NULL_HANDLE)
    {
        return;
    }
    if (Slot.TimelineSignal != 0ull && !BoundDevice->QueryTimelineReached(Slot.TimelineSignal))
    {
        if (!BlockIfBusy)
        {
            return;
        }
        (void)BoundDevice->AwaitTimelineTick(Slot.TimelineSignal, 60000000000ull);
    }

    if (Slot.HasGpuTimestamps && Slot.TimestampQueryPool != VK_NULL_HANDLE)
    {
        uint64_t Stamps[10u]{};
        const uint32_t QueryCount = Slot.UsedSurfelGi ? 9u : 10u;
        if (vkGetQueryPoolResults(
                BoundDevice->AccessDevice(),
                Slot.TimestampQueryPool,
                0u,
                QueryCount,
                sizeof(uint64_t) * QueryCount,
                Stamps,
                sizeof(uint64_t),
                VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
        {
            const uint32_t Bits     = BoundDevice->QueryTimestampValidBits();
            const uint64_t Mask     = (Bits >= 64u) ? ~0ull : ((1ull << Bits) - 1ull);
            const double   PeriodMs = static_cast<double>(BoundDevice->QueryTimestampPeriodNs()) * 1.0e-6;
            auto DeltaMs = [&](uint32_t A, uint32_t B) -> float
            {
                const uint64_t DA = Stamps[A] & Mask;
                const uint64_t DB = Stamps[B] & Mask;
                return (DB >= DA) ? static_cast<float>(static_cast<double>(DB - DA) * PeriodMs) : 0.0f;
            };
            if (Slot.UsedSurfelGi && SurfelGiPass)
            {
                uint64_t MaskedStamps[9u]{};
                for (uint32_t K = 0u; K < 9u; ++K)
                {
                    MaskedStamps[K] = Stamps[K] & Mask;
                }
                SurfelGiPass->PopulateTimingFromTimestamps(
                    MaskedStamps, 8u, BoundDevice->QueryTimestampPeriodNs(), LastViewportTiming);
                LastViewportTiming.GpuReadbackCopyMs  = DeltaMs(7u, 8u);
                LastViewportTiming.GpuTotalPassMs     = DeltaMs(0u, 8u);
                LastViewportTiming.GpuTimestampsValid = true;
            }
            else
            {
                LastViewportTiming.GpuSkyLutMs        = DeltaMs(0u, 1u);
                LastViewportTiming.GpuCloudsMs        = DeltaMs(2u, 3u);
                LastViewportTiming.GpuPrimaryTraceMs  = DeltaMs(4u, 5u);
                LastViewportTiming.GpuDenoiseMs       = DeltaMs(6u, 7u);
                LastViewportTiming.GpuReadbackCopyMs  = DeltaMs(8u, 9u);
                LastViewportTiming.GpuTotalPassMs     = DeltaMs(0u, 9u);
                LastViewportTiming.GpuTimestampsValid = true;
            }
        }
    }

    for (VkCommandBuffer ExtraCmd : Slot.ExtraChunkCmds)
    {
        if (ExtraCmd != VK_NULL_HANDLE)
        {
            BoundDevice->FreeCommandBuffer(ExtraCmd);
        }
    }
    Slot.ExtraChunkCmds.clear();
    BoundDevice->FreeCommandBuffer(Slot.CommandBuffer);
    Slot.CommandBuffer    = VK_NULL_HANDLE;
    Slot.TimelineSignal   = 0ull;
    Slot.HasGpuTimestamps = false;
    Slot.UsedSurfelGi     = false;
}

void VulkanWorldRenderSequence::RetirePendingPrecompute(bool BlockIfBusy) noexcept
{
    if (BoundDevice == nullptr || !BoundDevice->Ready() || PendingPrecomputeCmd == VK_NULL_HANDLE)
    {
        return;
    }
    if (PendingPrecomputeSignal != 0ull && !BoundDevice->QueryTimelineReached(PendingPrecomputeSignal))
    {
        if (!BlockIfBusy)
        {
            return;
        }
        (void)BoundDevice->AwaitTimelineTick(PendingPrecomputeSignal, 60000000000ull);
    }
    BoundDevice->FreeCommandBuffer(PendingPrecomputeCmd);
    PendingPrecomputeCmd    = VK_NULL_HANDLE;
    PendingPrecomputeSignal = 0ull;
}

void VulkanWorldRenderSequence::RetirePendingTransform(bool BlockIfBusy) noexcept
{
    if (BoundDevice == nullptr || !BoundDevice->Ready() || PendingTransformCmd == VK_NULL_HANDLE)
    {
        return;
    }
    if (PendingTransformSignal != 0ull && !BoundDevice->QueryTimelineReached(PendingTransformSignal))
    {
        if (!BlockIfBusy)
        {
            return;
        }
        (void)BoundDevice->AwaitTimelineTick(PendingTransformSignal, 60000000000ull);
    }
    BoundDevice->FreeCommandBuffer(PendingTransformCmd);
    PendingTransformCmd    = VK_NULL_HANDLE;
    PendingTransformSignal = 0ull;
}

void VulkanWorldRenderSequence::FlushAllAsyncDispatches() noexcept
{
    for (uint32_t Idx = 0u; Idx < kLiveFrameSlots; ++Idx)
    {
        RetireLiveFrameSlot(Idx, true);
    }
    RetirePendingPrecompute(true);
    RetirePendingTransform(true);
    if (BoundDevice != nullptr && BoundDevice->Ready())
    {
        // Every submission has been drained above, so any buffer parked by a growth path that ran
        // mid-frame can now be destroyed for real.
        BoundDevice->ReclaimRetiredBuffers(false);
    }
}

void VulkanWorldRenderSequence::ReleaseScreenIntermediateBuffers() noexcept
{
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return;
    }
    BoundDevice->ReleaseBuffer(OutputPixelBuffer);
    BoundDevice->ReleaseBuffer(AccumulationHdrBuffer);
    BoundDevice->ReleaseBuffer(GBufPosMaskBuffer);
    BoundDevice->ReleaseBuffer(GBufNormAoBuffer);
    BoundDevice->ReleaseBuffer(GBufDirectBaseBuffer);
    BoundDevice->ReleaseBuffer(GBufSunContribBuffer);
    BoundDevice->ReleaseBuffer(GBufAlbedoBuffer);
    BoundDevice->ReleaseBuffer(PingShadowAoBuffer);
    BoundDevice->ReleaseBuffer(PongShadowAoBuffer);
    BoundDevice->ReleaseBuffer(PingIndirectIrradianceBuffer);
    BoundDevice->ReleaseBuffer(PongIndirectIrradianceBuffer);
    BoundDevice->ReleaseBuffer(PingDirectDiffuseBuffer);
    BoundDevice->ReleaseBuffer(PongDirectDiffuseBuffer);
    BoundDevice->ReleaseBuffer(TemporalIndirectBufferA);
    BoundDevice->ReleaseBuffer(TemporalIndirectBufferB);
    BoundDevice->ReleaseBuffer(TemporalMomentsBufferA);
    BoundDevice->ReleaseBuffer(TemporalMomentsBufferB);
    BoundDevice->ReleaseBuffer(CloudRadiometricBuffer);
    TemporalHistoryValid    = false;
    HasValidRadiometricPickGBuf = false;
}

void VulkanWorldRenderSequence::ReleaseSceneReferences() noexcept
{
    // 1) Drain every in-flight submission. This runs from the editor's level-switch handler, never from
    //    inside frame recording, so a wait here is legal and keeps the ShowcaseWorldSceneBundle teardown
    //    from pulling memory out from under a live GPU frame.
    FlushAllAsyncDispatches();
    if (BoundDevice != nullptr && BoundDevice->Ready() && !BoundDevice->QueryDeviceLost())
    {
        (void)vkDeviceWaitIdle(BoundDevice->AccessDevice());
        BoundDevice->ReclaimRetiredBuffers(true);
    }

    // 2) Caches keyed by raw ClusterPyramid pointers owned by the outgoing scene. Hashing or sizing from
    //    these after the bundle is destroyed is the ProjectBrowser level-switch crash.
    AssetClusterTreeCache.clear();
    ResidentClusterInstances.clear();
    CwbvhBlasCache.clear();
    ActiveCwbvhBlasTable.clear();
    ActiveCwbvhNodeBases.clear();
    ActiveCwbvhTriBasesFloat4.clear();
    ActiveCwbvhShadingBases.clear();

    // 3) Scene-derived upload/state signatures: force a full rebuild for the incoming level.
    CachedClusterPoolAssetSig       = 0ull;
    CachedClusterInstanceSig        = 0ull;
    CachedCwbvhBlasTableSig         = 0ull;
    CachedCwbvhTlasTransformSig     = 0ull;
    CachedResidentTransformSig      = 0u;
    CachedResidentTopologySig       = 0u;
    CachedSurfelGeometrySignature   = 0ull;
    CachedDynamicMoveSignature      = 0ull;
    CachedPhotometricSignature      = 0ull;
    CachedEmissiveBufferSignature   = 0ull;
    CachedPortalBufferSignature     = 0ull;
    CachedClipBufferSignature       = 0ull;
    CachedSurfelLightSignature      = 0ull;
    CachedMaterialEntriesSignature  = 0ull;
    CachedNaniteCutSignature        = 0u;
    UploadedBvhCount                = 0u;
    UploadedTriangleCount           = 0u;
    UploadedMaterialCount           = 0u;
    UploadedCwbvhTlasNodeCount      = 0u;
    UploadedSurfelCount             = 0u;
    UploadedPhotometricProfiles     = 0u;
    UploadedPhotometricLamps        = 0u;
    UploadedClipRangeCount          = 0u;
    ResidentClusterBvhActive        = false;

    // 4) Cascade tables: the incoming level re-bakes them; a stale resolution over the 64 B placeholder
    //    would be an out-of-range shader read.
    CachedFineSunCascade.ResolutionTexels  = 0u;
    CachedFineSunCascade.HalfSpanMeters    = 0.0f;
    CachedFineSunCascade.DepthExtentMeters = 0.0f;
    CachedSunCascade.ResolutionTexels      = 0u;
    CachedSunCascade.HalfSpanMeters        = 0.0f;
    CachedSunCascade.DepthExtentMeters     = 0.0f;
    CoarseShadowOffsetTexels               = 0u;
    CascadeFocusInitialized                = false;
    ActiveClipFocusInitialized             = false;

    // 5) Temporal history belongs to the old camera/scene pair.
    TemporalHistoryValid        = false;
    PrevHiZValid                = false;
    HasValidRadiometricPickGBuf = false;
    ProgressiveSampleCount      = 0u;
    HighEndSvgfSettleFramesRemaining = 0u;
    SceneUploadedOnce           = false;
    LastRenderedUsedSurfelGi    = false;

    if (SurfelGiPass)
    {
        SurfelGiPass->ReleaseSceneReferences();
    }
}

void VulkanWorldRenderSequence::ReapRetiredDisplayImages(bool ForceDrainAll) noexcept
{
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return;
    }
    if (!RetiredStagingBuffers.empty())
    {
        std::size_t WriteBufIdx = 0u;
        for (std::size_t ReadBufIdx = 0u; ReadBufIdx < RetiredStagingBuffers.size(); ++ReadBufIdx)
        {
            RetiredStagingBufferEntry& Entry = RetiredStagingBuffers[ReadBufIdx];
            const bool TimelineDone =
                ForceDrainAll ||
                (Entry.TimelineSignal == 0ull) ||
                BoundDevice->QueryTimelineReached(Entry.TimelineSignal);
            if (TimelineDone)
            {
                BoundDevice->ReleaseBuffer(Entry.Buffer);
            }
            else
            {
                if (WriteBufIdx != ReadBufIdx)
                {
                    RetiredStagingBuffers[WriteBufIdx] = Entry;
                }
                ++WriteBufIdx;
            }
        }
        RetiredStagingBuffers.resize(WriteBufIdx);
    }
    if (RetiredDisplayImages.empty())
    {
        return;
    }
    std::size_t WriteIdx = 0u;
    for (std::size_t ReadIdx = 0u; ReadIdx < RetiredDisplayImages.size(); ++ReadIdx)
    {
        RetiredDisplayImageEntry& Entry = RetiredDisplayImages[ReadIdx];
        const bool TimelineDone =
            (Entry.TimelineSignal == 0ull) ||
            BoundDevice->QueryTimelineReached(Entry.TimelineSignal);
        const bool GracePassed = (FrameSequenceIndex >= Entry.RetireAfterFrame);
        if (ForceDrainAll || (TimelineDone && GracePassed))
        {
            BoundDevice->ReleaseImage2D(Entry.Image);
        }
        else
        {
            if (WriteIdx != ReadIdx)
            {
                RetiredDisplayImages[WriteIdx] = Entry;
            }
            ++WriteIdx;
        }
    }
    RetiredDisplayImages.resize(WriteIdx);
}

void VulkanWorldRenderSequence::ReapRetiredPrimaryVisTargets(bool ForceDrainAll) noexcept
{
    if (BoundDevice == nullptr || !BoundDevice->Ready() || RetiredPrimaryVisList.empty())
    {
        return;
    }
    VkDevice Dev = BoundDevice->AccessDevice();
    std::size_t WriteIdx = 0u;
    for (std::size_t ReadIdx = 0u; ReadIdx < RetiredPrimaryVisList.size(); ++ReadIdx)
    {
        RetiredPrimaryVisTargets& Entry = RetiredPrimaryVisList[ReadIdx];
        const bool TimelineDone =
            (Entry.TimelineSignal == 0ull) ||
            BoundDevice->QueryTimelineReached(Entry.TimelineSignal);
        const bool GracePassed = (FrameSequenceIndex >= Entry.RetireAfterFrame);
        if (ForceDrainAll || (TimelineDone && GracePassed))
        {
            if (Entry.Framebuffer != VK_NULL_HANDLE)
            {
                vkDestroyFramebuffer(Dev, Entry.Framebuffer, nullptr);
            }
            for (VkImageView View : Entry.HiZMipViews)
            {
                if (View != VK_NULL_HANDLE)
                {
                    vkDestroyImageView(Dev, View, nullptr);
                }
            }
            BoundDevice->ReleaseImage2D(Entry.HiZImage);
            BoundDevice->ReleaseImage2D(Entry.VisImage);
            BoundDevice->ReleaseImage2D(Entry.DepthImage);
            BoundDevice->ReleasePooledMemoryPool(Entry.MemoryPool);
        }
        else
        {
            if (WriteIdx != ReadIdx)
            {
                RetiredPrimaryVisList[WriteIdx] = std::move(Entry);
            }
            ++WriteIdx;
        }
    }
    RetiredPrimaryVisList.resize(WriteIdx);
}

void VulkanWorldRenderSequence::RecordPrimaryVisLayoutInitIfNeeded(VkCommandBuffer Cmd) noexcept
{
    if (Cmd == VK_NULL_HANDLE || (!PrimaryVisNeedsLayoutInit && !HiZNeedsLayoutInit))
    {
        return;
    }
    std::array<VkImageMemoryBarrier, 3u> Barriers {};
    uint32_t BarrierCount = 0u;
    if (PrimaryVisNeedsLayoutInit)
    {
        if (PrimaryVisImage2D.ImageHandle != VK_NULL_HANDLE)
        {
            VkImageMemoryBarrier& B = Barriers[BarrierCount++];
            B.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            B.oldLayout           = VK_IMAGE_LAYOUT_UNDEFINED;
            B.newLayout           = VK_IMAGE_LAYOUT_GENERAL;
            B.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            B.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            B.image               = PrimaryVisImage2D.ImageHandle;
            B.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
            B.srcAccessMask       = 0u;
            B.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        }
        if (PrimaryVisDepthImage2D.ImageHandle != VK_NULL_HANDLE)
        {
            VkImageMemoryBarrier& B = Barriers[BarrierCount++];
            B.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            B.oldLayout           = VK_IMAGE_LAYOUT_UNDEFINED;
            B.newLayout           = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
            B.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            B.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            B.image               = PrimaryVisDepthImage2D.ImageHandle;
            B.subresourceRange    = { VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 1u, 0u, 1u };
            B.srcAccessMask       = 0u;
            B.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        }
        PrimaryVisNeedsLayoutInit = false;
    }
    if (HiZNeedsLayoutInit)
    {
        if (HiZPyramidImage2D.ImageHandle != VK_NULL_HANDLE && HiZPyramidMipCount > 0u)
        {
            VkImageMemoryBarrier& B = Barriers[BarrierCount++];
            B.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            B.oldLayout           = VK_IMAGE_LAYOUT_UNDEFINED;
            B.newLayout           = VK_IMAGE_LAYOUT_GENERAL;
            B.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            B.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            B.image               = HiZPyramidImage2D.ImageHandle;
            B.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, HiZPyramidMipCount, 0u, 1u };
            B.srcAccessMask       = 0u;
            B.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        }
        HiZNeedsLayoutInit = false;
    }
    if (BarrierCount > 0u)
    {
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
            0u, 0u, nullptr, 0u, nullptr, BarrierCount, Barriers.data());
    }
}

void VulkanWorldRenderSequence::ReleaseSamplerResources() noexcept
{
    if (BoundDevice != nullptr && BoundDevice->Ready())
    {
        VkDevice DeviceHandle = BoundDevice->AccessDevice();
        if (NearestClampSampler2D != VK_NULL_HANDLE)
        {
            vkDestroySampler(DeviceHandle, NearestClampSampler2D, nullptr);
            NearestClampSampler2D = VK_NULL_HANDLE;
        }
    }
}

bool VulkanWorldRenderSequence::EnsureSamplerResources()
{
    if (NearestClampSampler2D != VK_NULL_HANDLE)
    {
        return true;
    }
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return false;
    }

    VkSamplerCreateInfo SampSpec {};
    SampSpec.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    SampSpec.magFilter    = VK_FILTER_NEAREST;
    SampSpec.minFilter    = VK_FILTER_NEAREST;
    SampSpec.mipmapMode   = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    SampSpec.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    SampSpec.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    SampSpec.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    SampSpec.minLod       = 0.0f;
    SampSpec.maxLod       = 0.0f;
    if (vkCreateSampler(BoundDevice->AccessDevice(), &SampSpec, nullptr, &NearestClampSampler2D) != VK_SUCCESS)
    {
        ReleaseSamplerResources();
        return false;
    }
    return true;
}

void VulkanWorldRenderSequence::EnsureDisplayOutputImage(uint32_t WidthPx, uint32_t HeightPx)
{
    const uint32_t SafeW = std::max(1u, WidthPx);
    const uint32_t SafeH = std::max(1u, HeightPx);
    ReapRetiredDisplayImages(false);
    if (DisplayOutputImage2D.ImageHandle != VK_NULL_HANDLE &&
        DisplayOutputImage2D.WidthPx == SafeW &&
        DisplayOutputImage2D.HeightPx == SafeH)
    {
        return;
    }
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return;
    }
    // Defer releasing previous DisplayOutputImage2D until in-flight GPU work & ImGui finish (zero vkDeviceWaitIdle!)
    if (DisplayOutputImage2D.ImageHandle != VK_NULL_HANDLE)
    {
        RetiredDisplayImageEntry Retired {};
        Retired.Image            = DisplayOutputImage2D;
        Retired.TimelineSignal   = QueryLatestSubmittedTimelineSignal();
        Retired.RetireAfterFrame = FrameSequenceIndex + 4u;
        RetiredDisplayImages.push_back(Retired);
        DisplayOutputImage2D = {};
    }
    DisplayOutputImage2D = BoundDevice->AllocateImage2D(
        SafeW,
        SafeH,
        VK_FORMAT_R8G8B8A8_UNORM,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT);
    ++DisplayOutputGeneration;
}

void VulkanWorldRenderSequence::ReleasePrimaryVisFramebuffer() noexcept
{
    ReleaseHiZPyramidResources();
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return;
    }
    VkDevice Dev = BoundDevice->AccessDevice();
    if (PrimaryVisFramebuffer != VK_NULL_HANDLE)
    {
        vkDestroyFramebuffer(Dev, PrimaryVisFramebuffer, nullptr);
        PrimaryVisFramebuffer = VK_NULL_HANDLE;
    }
    BoundDevice->ReleaseImage2D(PrimaryVisImage2D);
    BoundDevice->ReleaseImage2D(PrimaryVisDepthImage2D);
    BoundDevice->ReleasePooledMemoryPool(PrimaryVisMemoryPool);
    PrimaryVisNeedsLayoutInit = false;
}

void VulkanWorldRenderSequence::ReleasePrimaryVisResources() noexcept
{
    ReleasePrimaryVisFramebuffer();
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return;
    }
    VkDevice Dev = BoundDevice->AccessDevice();
    if (PrimaryVisPipeline != VK_NULL_HANDLE)
    {
        vkDestroyPipeline(Dev, PrimaryVisPipeline, nullptr);
        PrimaryVisPipeline = VK_NULL_HANDLE;
    }
    if (PrimaryVisPipelineLayout != VK_NULL_HANDLE)
    {
        vkDestroyPipelineLayout(Dev, PrimaryVisPipelineLayout, nullptr);
        PrimaryVisPipelineLayout = VK_NULL_HANDLE;
    }
    if (PrimaryVisPhase2RenderPass != VK_NULL_HANDLE)
    {
        vkDestroyRenderPass(Dev, PrimaryVisPhase2RenderPass, nullptr);
        PrimaryVisPhase2RenderPass = VK_NULL_HANDLE;
    }
    if (PrimaryVisRenderPass != VK_NULL_HANDLE)
    {
        vkDestroyRenderPass(Dev, PrimaryVisRenderPass, nullptr);
        PrimaryVisRenderPass = VK_NULL_HANDLE;
    }
    if (PrimaryVisDescPool != VK_NULL_HANDLE)
    {
        vkDestroyDescriptorPool(Dev, PrimaryVisDescPool, nullptr);
        PrimaryVisDescPool = VK_NULL_HANDLE;
    }
    PrimaryVisDescSets.fill(VK_NULL_HANDLE);
    if (PrimaryVisDescLayout != VK_NULL_HANDLE)
    {
        vkDestroyDescriptorSetLayout(Dev, PrimaryVisDescLayout, nullptr);
        PrimaryVisDescLayout = VK_NULL_HANDLE;
    }
}

bool VulkanWorldRenderSequence::EnsurePrimaryVisTargets(uint32_t WidthPx, uint32_t HeightPx)
{
    const uint32_t SafeW = std::max(1u, WidthPx);
    const uint32_t SafeH = std::max(1u, HeightPx);
    ReapRetiredPrimaryVisTargets(false);
    if (PrimaryVisImage2D.ImageHandle != VK_NULL_HANDLE &&
        PrimaryVisImage2D.WidthPx == SafeW &&
        PrimaryVisImage2D.HeightPx == SafeH &&
        PrimaryVisFramebuffer != VK_NULL_HANDLE &&
        HiZPyramidImage2D.ImageHandle != VK_NULL_HANDLE &&
        HiZPyramidImage2D.WidthPx == SafeW &&
        HiZPyramidImage2D.HeightPx == SafeH &&
        HiZPyramidMipCount > 0u)
    {
        return true;
    }
    if (BoundDevice == nullptr || !BoundDevice->Ready() || PrimaryVisRenderPass == VK_NULL_HANDLE)
    {
        return false;
    }

    // Timeline-deferred retirement of previous PrimaryVis + Hi-Z targets (zero FlushAllAsyncDispatches on resize!)
    if (PrimaryVisImage2D.ImageHandle != VK_NULL_HANDLE ||
        PrimaryVisDepthImage2D.ImageHandle != VK_NULL_HANDLE ||
        HiZPyramidImage2D.ImageHandle != VK_NULL_HANDLE ||
        PrimaryVisFramebuffer != VK_NULL_HANDLE ||
        !PrimaryVisMemoryPool.MemoryBlocks.empty())
    {
        RetiredPrimaryVisTargets Retired {};
        Retired.Framebuffer      = PrimaryVisFramebuffer;
        Retired.VisImage         = PrimaryVisImage2D;
        Retired.DepthImage       = PrimaryVisDepthImage2D;
        Retired.HiZImage         = HiZPyramidImage2D;
        Retired.HiZMipViews      = std::move(HiZPyramidMipViews);
        Retired.MemoryPool       = std::move(PrimaryVisMemoryPool);
        Retired.TimelineSignal   = QueryLatestSubmittedTimelineSignal();
        Retired.RetireAfterFrame = FrameSequenceIndex + 3u;
        RetiredPrimaryVisList.push_back(std::move(Retired));

        PrimaryVisFramebuffer  = VK_NULL_HANDLE;
        PrimaryVisImage2D      = {};
        PrimaryVisDepthImage2D = {};
        HiZPyramidImage2D      = {};
        HiZPyramidMipViews.clear();
        HiZPyramidMipCount     = 0u;
        PrevHiZValid           = false;
        PrimaryVisMemoryPool   = {};
    }

    uint32_t Mips = 1u;
    uint32_t Dim  = std::max(SafeW, SafeH);
    while (Dim > 1u && Mips < 15u)
    {
        Dim >>= 1u;
        ++Mips;
    }

    // Pool PrimaryVis + Depth + Hi-Z pyramid into a single DEVICE_LOCAL slab (cuts 3 WDDM vkAllocateMemory calls -> 1!)
    const std::array<PooledImage2DRequest, 3u> VisReqs {{
        {
            &PrimaryVisImage2D,
            SafeW,
            SafeH,
            VK_FORMAT_R32_UINT,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT,
            1u,
        },
        {
            &PrimaryVisDepthImage2D,
            SafeW,
            SafeH,
            VK_FORMAT_D32_SFLOAT,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT,
            1u,
        },
        {
            &HiZPyramidImage2D,
            SafeW,
            SafeH,
            VK_FORMAT_R32_SFLOAT,
            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT,
            Mips,
        },
    }};
    if (!BoundDevice->AllocateImage2DGroupPooled(VisReqs, PrimaryVisMemoryPool) ||
        PrimaryVisImage2D.ViewHandle == VK_NULL_HANDLE ||
        PrimaryVisDepthImage2D.ViewHandle == VK_NULL_HANDLE ||
        HiZPyramidImage2D.ViewHandle == VK_NULL_HANDLE)
    {
        ReleasePrimaryVisFramebuffer();
        return false;
    }

    HiZPyramidMipViews.resize(Mips, VK_NULL_HANDLE);
    for (uint32_t M = 0u; M < Mips; ++M)
    {
        HiZPyramidMipViews[M] = BoundDevice->CreateImageView2DMip(
            HiZPyramidImage2D.ImageHandle,
            VK_FORMAT_R32_SFLOAT,
            M,
            1u,
            VK_IMAGE_ASPECT_COLOR_BIT);
        if (HiZPyramidMipViews[M] == VK_NULL_HANDLE)
        {
            ReleasePrimaryVisFramebuffer();
            return false;
        }
    }
    HiZPyramidMipCount = Mips;
    PrevHiZValid       = false;

    const std::array<VkImageView, 2u> Attachments {{
        PrimaryVisImage2D.ViewHandle,
        PrimaryVisDepthImage2D.ViewHandle,
    }};
    VkFramebufferCreateInfo FbInfo {};
    FbInfo.sType           = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    FbInfo.renderPass      = PrimaryVisRenderPass;
    FbInfo.attachmentCount = static_cast<uint32_t>(Attachments.size());
    FbInfo.pAttachments    = Attachments.data();
    FbInfo.width           = SafeW;
    FbInfo.height          = SafeH;
    FbInfo.layers          = 1u;
    if (vkCreateFramebuffer(BoundDevice->AccessDevice(), &FbInfo, nullptr, &PrimaryVisFramebuffer) != VK_SUCCESS)
    {
        ReleasePrimaryVisFramebuffer();
        return false;
    }

    // Inline layout transition recorded at the start of the active frame's Cmd (zero extra submit / zero AwaitTimelineTick!)
    PrimaryVisNeedsLayoutInit = true;
    HiZNeedsLayoutInit        = true;
    return true;
}

bool VulkanWorldRenderSequence::InitializePrimaryVisRasterPipeline()
{
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return false;
    }
    VkDevice Dev = BoundDevice->AccessDevice();

    const std::filesystem::path VertPath = CachedCompiledShaderDir / "WorldPrimaryVisRaster.vert.spv";
    const std::filesystem::path FragPath = CachedCompiledShaderDir / "WorldPrimaryVisRaster.frag.spv";
    VkShaderModule VertMod = BoundDevice->LoadShaderBinary(VertPath);
    VkShaderModule FragMod = BoundDevice->LoadShaderBinary(FragPath);
    if (VertMod == VK_NULL_HANDLE || FragMod == VK_NULL_HANDLE)
    {
        if (VertMod != VK_NULL_HANDLE) vkDestroyShaderModule(Dev, VertMod, nullptr);
        if (FragMod != VK_NULL_HANDLE) vkDestroyShaderModule(Dev, FragMod, nullptr);
        return false;
    }

    // 1. RenderPass: R32_UINT TriIdPlus1 color (UNDEFINED -> GENERAL) + D32_SFLOAT Reversed-Z depth
    VkAttachmentDescription ColorAtt {};
    ColorAtt.format         = VK_FORMAT_R32_UINT;
    ColorAtt.samples        = VK_SAMPLE_COUNT_1_BIT;
    ColorAtt.loadOp         = VK_ATTACHMENT_LOAD_OP_CLEAR;
    ColorAtt.storeOp        = VK_ATTACHMENT_STORE_OP_STORE;
    ColorAtt.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    ColorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    ColorAtt.initialLayout  = VK_IMAGE_LAYOUT_UNDEFINED;
    ColorAtt.finalLayout    = VK_IMAGE_LAYOUT_GENERAL;

    VkAttachmentDescription DepthAtt {};
    DepthAtt.format         = VK_FORMAT_D32_SFLOAT;
    DepthAtt.samples        = VK_SAMPLE_COUNT_1_BIT;
    DepthAtt.loadOp         = VK_ATTACHMENT_LOAD_OP_CLEAR;
    DepthAtt.storeOp        = VK_ATTACHMENT_STORE_OP_STORE;
    DepthAtt.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    DepthAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    DepthAtt.initialLayout  = VK_IMAGE_LAYOUT_UNDEFINED;
    DepthAtt.finalLayout    = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

    VkAttachmentReference ColorRef { 0u, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkAttachmentReference DepthRef { 1u, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };

    VkSubpassDescription Subpass {};
    Subpass.pipelineBindPoint       = VK_PIPELINE_BIND_POINT_GRAPHICS;
    Subpass.colorAttachmentCount    = 1u;
    Subpass.pColorAttachments       = &ColorRef;
    Subpass.pDepthStencilAttachment = &DepthRef;

    std::array<VkSubpassDependency, 2u> Deps {};
    Deps[0].srcSubpass    = VK_SUBPASS_EXTERNAL;
    Deps[0].dstSubpass    = 0u;
    Deps[0].srcStageMask  = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    Deps[0].dstStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    Deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    Deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    Deps[1].srcSubpass    = 0u;
    Deps[1].dstSubpass    = VK_SUBPASS_EXTERNAL;
    Deps[1].srcStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    Deps[1].dstStageMask  = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    Deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    Deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    const std::array<VkAttachmentDescription, 2u> Atts {{ ColorAtt, DepthAtt }};
    VkRenderPassCreateInfo RpInfo {};
    RpInfo.sType           = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    RpInfo.attachmentCount = static_cast<uint32_t>(Atts.size());
    RpInfo.pAttachments    = Atts.data();
    RpInfo.subpassCount    = 1u;
    RpInfo.pSubpasses      = &Subpass;
    RpInfo.dependencyCount = static_cast<uint32_t>(Deps.size());
    RpInfo.pDependencies   = Deps.data();

    if (vkCreateRenderPass(Dev, &RpInfo, nullptr, &PrimaryVisRenderPass) != VK_SUCCESS)
    {
        vkDestroyShaderModule(Dev, VertMod, nullptr);
        vkDestroyShaderModule(Dev, FragMod, nullptr);
        return false;
    }

    // Compatible Phase-2 RenderPass (LOAD_OP_LOAD) for two-phase GPU Hi-Z disocclusion rasterization
    VkAttachmentDescription ColorAtt2 = ColorAtt;
    ColorAtt2.loadOp        = VK_ATTACHMENT_LOAD_OP_LOAD;
    ColorAtt2.initialLayout = VK_IMAGE_LAYOUT_GENERAL;
    ColorAtt2.finalLayout   = VK_IMAGE_LAYOUT_GENERAL;

    VkAttachmentDescription DepthAtt2 = DepthAtt;
    DepthAtt2.loadOp        = VK_ATTACHMENT_LOAD_OP_LOAD;
    DepthAtt2.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    DepthAtt2.finalLayout   = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

    std::array<VkSubpassDependency, 2u> Deps2 = Deps;
    Deps2[0].srcStageMask  = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    Deps2[0].dstStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    Deps2[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    Deps2[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                             VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    const std::array<VkAttachmentDescription, 2u> Atts2 {{ ColorAtt2, DepthAtt2 }};
    VkRenderPassCreateInfo RpInfo2 = RpInfo;
    RpInfo2.pAttachments           = Atts2.data();
    RpInfo2.pDependencies          = Deps2.data();
    (void)vkCreateRenderPass(Dev, &RpInfo2, nullptr, &PrimaryVisPhase2RenderPass);

    // 2. Descriptor set layout & per-slot ring descriptor sets (bindings 0: SceneTriangles, 1: ActiveClusterBitmask)
    std::array<VkDescriptorSetLayoutBinding, 2u> Bindings {};
    Bindings[0].binding         = 0u;
    Bindings[0].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    Bindings[0].descriptorCount = 1u;
    Bindings[0].stageFlags      = VK_SHADER_STAGE_VERTEX_BIT;
    Bindings[1].binding         = 1u;
    Bindings[1].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    Bindings[1].descriptorCount = 1u;
    Bindings[1].stageFlags      = VK_SHADER_STAGE_VERTEX_BIT;

    VkDescriptorSetLayoutCreateInfo DslInfo {};
    DslInfo.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    DslInfo.bindingCount = static_cast<uint32_t>(Bindings.size());
    DslInfo.pBindings    = Bindings.data();
    if (vkCreateDescriptorSetLayout(Dev, &DslInfo, nullptr, &PrimaryVisDescLayout) != VK_SUCCESS)
    {
        vkDestroyShaderModule(Dev, VertMod, nullptr);
        vkDestroyShaderModule(Dev, FragMod, nullptr);
        ReleasePrimaryVisResources();
        return false;
    }

    VkDescriptorPoolSize PoolSize { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kLiveFrameSlots * 2u };
    VkDescriptorPoolCreateInfo PoolInfo {};
    PoolInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    PoolInfo.maxSets       = kLiveFrameSlots;
    PoolInfo.poolSizeCount = 1u;
    PoolInfo.pPoolSizes    = &PoolSize;
    if (vkCreateDescriptorPool(Dev, &PoolInfo, nullptr, &PrimaryVisDescPool) != VK_SUCCESS)
    {
        vkDestroyShaderModule(Dev, VertMod, nullptr);
        vkDestroyShaderModule(Dev, FragMod, nullptr);
        ReleasePrimaryVisResources();
        return false;
    }

    std::array<VkDescriptorSetLayout, kLiveFrameSlots> Layouts {};
    Layouts.fill(PrimaryVisDescLayout);
    VkDescriptorSetAllocateInfo AllocInfo {};
    AllocInfo.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    AllocInfo.descriptorPool     = PrimaryVisDescPool;
    AllocInfo.descriptorSetCount = kLiveFrameSlots;
    AllocInfo.pSetLayouts        = Layouts.data();
    if (vkAllocateDescriptorSets(Dev, &AllocInfo, PrimaryVisDescSets.data()) != VK_SUCCESS)
    {
        vkDestroyShaderModule(Dev, VertMod, nullptr);
        vkDestroyShaderModule(Dev, FragMod, nullptr);
        ReleasePrimaryVisResources();
        return false;
    }

    // 3. Pipeline layout with 80-byte VisRasterPushConstants
    VkPushConstantRange PushRange {};
    PushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    PushRange.offset     = 0u;
    PushRange.size       = 80u;

    VkPipelineLayoutCreateInfo PlInfo {};
    PlInfo.sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    PlInfo.setLayoutCount         = 1u;
    PlInfo.pSetLayouts            = &PrimaryVisDescLayout;
    PlInfo.pushConstantRangeCount = 1u;
    PlInfo.pPushConstantRanges    = &PushRange;
    if (vkCreatePipelineLayout(Dev, &PlInfo, nullptr, &PrimaryVisPipelineLayout) != VK_SUCCESS)
    {
        vkDestroyShaderModule(Dev, VertMod, nullptr);
        vkDestroyShaderModule(Dev, FragMod, nullptr);
        ReleasePrimaryVisResources();
        return false;
    }

    // 4. Graphics pipeline: vertex-pulling (no vertex buffers), two-sided (CULL_MODE_NONE), Reversed-Z (COMPARE_OP_GREATER)
    std::array<VkPipelineShaderStageCreateInfo, 2u> Stages {};
    Stages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    Stages[0].stage  = VK_SHADER_STAGE_VERTEX_BIT;
    Stages[0].module = VertMod;
    Stages[0].pName  = "PrimaryVisVertexEntry";
    Stages[1].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    Stages[1].stage  = VK_SHADER_STAGE_FRAGMENT_BIT;
    Stages[1].module = FragMod;
    Stages[1].pName  = "PrimaryVisFragmentEntry";

    VkPipelineVertexInputStateCreateInfo ViState {};
    ViState.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo IaState {};
    IaState.sType    = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    IaState.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo VpState {};
    VpState.sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    VpState.viewportCount = 1u;
    VpState.scissorCount  = 1u;

    const std::array<VkDynamicState, 2u> DynStates {{ VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR }};
    VkPipelineDynamicStateCreateInfo DynState {};
    DynState.sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    DynState.dynamicStateCount = static_cast<uint32_t>(DynStates.size());
    DynState.pDynamicStates    = DynStates.data();

    VkPipelineRasterizationStateCreateInfo RastState {};
    RastState.sType       = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    RastState.polygonMode = VK_POLYGON_MODE_FILL;
    RastState.cullMode    = VK_CULL_MODE_NONE;
    RastState.frontFace   = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    RastState.lineWidth   = 1.0f;

    VkPipelineMultisampleStateCreateInfo MsState {};
    MsState.sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    MsState.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo DsState {};
    DsState.sType            = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    DsState.depthTestEnable  = VK_TRUE;
    DsState.depthWriteEnable = VK_TRUE;
    DsState.depthCompareOp   = VK_COMPARE_OP_GREATER; // Reversed-Z [1 at ZNear, 0 at ZFar]

    VkPipelineColorBlendAttachmentState BlendAtt {};
    BlendAtt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT;
    VkPipelineColorBlendStateCreateInfo BlendState {};
    BlendState.sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    BlendState.attachmentCount = 1u;
    BlendState.pAttachments    = &BlendAtt;

    VkGraphicsPipelineCreateInfo PipeInfo {};
    PipeInfo.sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    PipeInfo.stageCount          = static_cast<uint32_t>(Stages.size());
    PipeInfo.pStages             = Stages.data();
    PipeInfo.pVertexInputState   = &ViState;
    PipeInfo.pInputAssemblyState = &IaState;
    PipeInfo.pViewportState      = &VpState;
    PipeInfo.pRasterizationState = &RastState;
    PipeInfo.pMultisampleState   = &MsState;
    PipeInfo.pDepthStencilState  = &DsState;
    PipeInfo.pColorBlendState    = &BlendState;
    PipeInfo.pDynamicState       = &DynState;
    PipeInfo.layout              = PrimaryVisPipelineLayout;
    PipeInfo.renderPass          = PrimaryVisRenderPass;
    PipeInfo.subpass             = 0u;

    const VkResult PipeRes = vkCreateGraphicsPipelines(Dev, BoundDevice->AccessSharedPipelineCache(), 1u, &PipeInfo, nullptr, &PrimaryVisPipeline);
    vkDestroyShaderModule(Dev, VertMod, nullptr);
    vkDestroyShaderModule(Dev, FragMod, nullptr);
    if (PipeRes != VK_SUCCESS)
    {
        ReleasePrimaryVisResources();
        return false;
    }

    // Allocate initial 1x1 dummy target in VK_IMAGE_LAYOUT_GENERAL so descriptor slot 38 is always valid
    return EnsurePrimaryVisTargets(1u, 1u);
}

void VulkanWorldRenderSequence::RecordPrimaryVisRasterPass(
    VkCommandBuffer Cmd,
    uint32_t        SlotIdx,
    uint32_t        WidthPx,
    uint32_t        HeightPx,
    const float     CamOriginTanX[4],
    const float     CamRightTanY[4],
    const float     CamUpNearZ[4],
    const float     CamForwardFarZ[4])
{
    if (PrimaryVisPipeline == VK_NULL_HANDLE || PrimaryVisFramebuffer == VK_NULL_HANDLE || UploadedTriangleCount == 0u)
    {
        return;
    }
    VkDescriptorSet DescSet = PrimaryVisDescSets[SlotIdx % kLiveFrameSlots];

    VkDescriptorBufferInfo TriInfo {};
    TriInfo.buffer = ShadedTriangleBuffer.BufferHandle;
    TriInfo.offset = 0ull;
    TriInfo.range  = VK_WHOLE_SIZE;

    VkDescriptorBufferInfo MaskInfo {};
    MaskInfo.buffer = ActiveClusterMaskBuffer.BufferHandle;
    MaskInfo.offset = MaskSliceOffsetBytes;
    MaskInfo.range  = MaskSliceOffsetBytes;

    std::array<VkWriteDescriptorSet, 2u> Writes {};
    Writes[0].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    Writes[0].dstSet          = DescSet;
    Writes[0].dstBinding      = 0u;
    Writes[0].descriptorCount = 1u;
    Writes[0].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    Writes[0].pBufferInfo     = &TriInfo;

    Writes[1].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    Writes[1].dstSet          = DescSet;
    Writes[1].dstBinding      = 1u;
    Writes[1].descriptorCount = 1u;
    Writes[1].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    Writes[1].pBufferInfo     = &MaskInfo;

    vkUpdateDescriptorSets(BoundDevice->AccessDevice(), static_cast<uint32_t>(Writes.size()), Writes.data(), 0u, nullptr);

    std::array<VkClearValue, 2u> Clears {};
    Clears[0].color.uint32[0] = 0u;
    Clears[0].color.uint32[1] = 0u;
    Clears[0].color.uint32[2] = 0u;
    Clears[0].color.uint32[3] = 0u;
    Clears[1].depthStencil    = { 0.0f, 0u }; // Reversed-Z far plane clear

    VkRenderPassBeginInfo RpBegin {};
    RpBegin.sType             = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    RpBegin.renderPass        = PrimaryVisRenderPass;
    RpBegin.framebuffer       = PrimaryVisFramebuffer;
    RpBegin.renderArea.offset = { 0, 0 };
    RpBegin.renderArea.extent = { WidthPx, HeightPx };
    RpBegin.clearValueCount   = static_cast<uint32_t>(Clears.size());
    RpBegin.pClearValues      = Clears.data();

    vkCmdBeginRenderPass(Cmd, &RpBegin, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(Cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, PrimaryVisPipeline);
    vkCmdBindDescriptorSets(Cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, PrimaryVisPipelineLayout, 0u, 1u, &DescSet, 0u, nullptr);

    VkViewport Vp {};
    Vp.x        = 0.0f;
    Vp.y        = 0.0f;
    Vp.width    = static_cast<float>(WidthPx);
    Vp.height   = static_cast<float>(HeightPx);
    Vp.minDepth = 0.0f;
    Vp.maxDepth = 1.0f;
    vkCmdSetViewport(Cmd, 0u, 1u, &Vp);

    VkRect2D Scissor { { 0, 0 }, { WidthPx, HeightPx } };
    vkCmdSetScissor(Cmd, 0u, 1u, &Scissor);

    struct alignas(16) VisPushConstants80
    {
        float    CamOriginTanX[4];
        float    CamRightTanY[4];
        float    CamUpNearZ[4];
        float    CamForwardFarZ[4];
        uint32_t TriangleMeta[4];
    };
    static_assert(sizeof(VisPushConstants80) == 80u);
    VisPushConstants80 Push {};
    std::memcpy(Push.CamOriginTanX,  CamOriginTanX,  sizeof(Push.CamOriginTanX));
    std::memcpy(Push.CamRightTanY,   CamRightTanY,   sizeof(Push.CamRightTanY));
    std::memcpy(Push.CamUpNearZ,     CamUpNearZ,     sizeof(Push.CamUpNearZ));
    std::memcpy(Push.CamForwardFarZ, CamForwardFarZ, sizeof(Push.CamForwardFarZ));
    Push.TriangleMeta[0] = UploadedTriangleCount;
    Push.TriangleMeta[1] = UploadedClusterSlotCount;
    Push.TriangleMeta[2] = 0u;
    Push.TriangleMeta[3] = 0u;

    vkCmdPushConstants(Cmd, PrimaryVisPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0u, sizeof(Push), &Push);
    vkCmdDraw(Cmd, UploadedTriangleCount * 3u, 1u, 0u, 0u);
    vkCmdEndRenderPass(Cmd);
}

//------------------------------------------------------------------------------------------------------------------------
//                      PHASE 7A: INSTANCED COMPACT CLUSTER POOLS + HI-Z + TWO-PHASE GPU INDIRECT CULL
//------------------------------------------------------------------------------------------------------------------------

void VulkanWorldRenderSequence::ReleaseHiZPyramidResources() noexcept
{
    if (BoundDevice != nullptr && BoundDevice->Ready())
    {
        VkDevice Dev = BoundDevice->AccessDevice();
        for (VkImageView View : HiZPyramidMipViews)
        {
            if (View != VK_NULL_HANDLE)
            {
                vkDestroyImageView(Dev, View, nullptr);
            }
        }
        BoundDevice->ReleaseImage2D(HiZPyramidImage2D);
    }
    HiZPyramidMipViews.clear();
    HiZPyramidMipCount = 0u;
    PrevHiZValid       = false;
}

bool VulkanWorldRenderSequence::EnsureHiZPyramidTargets(uint32_t WidthPx, uint32_t HeightPx)
{
    const uint32_t SafeW = std::max(1u, WidthPx);
    const uint32_t SafeH = std::max(1u, HeightPx);
    if (HiZPyramidImage2D.ImageHandle != VK_NULL_HANDLE &&
        HiZPyramidImage2D.WidthPx == SafeW &&
        HiZPyramidImage2D.HeightPx == SafeH &&
        HiZPyramidMipCount > 0u)
    {
        return true;
    }
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return false;
    }
    ReleaseHiZPyramidResources();

    uint32_t Mips = 1u;
    uint32_t Dim  = std::max(SafeW, SafeH);
    while (Dim > 1u && Mips < 15u)
    {
        Dim >>= 1u;
        ++Mips;
    }

    HiZPyramidImage2D = BoundDevice->AllocateImage2D(
        SafeW,
        SafeH,
        VK_FORMAT_R32_SFLOAT,
        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT,
        Mips);
    if (HiZPyramidImage2D.ImageHandle == VK_NULL_HANDLE || HiZPyramidImage2D.ViewHandle == VK_NULL_HANDLE)
    {
        ReleaseHiZPyramidResources();
        return false;
    }

    HiZPyramidMipViews.resize(Mips, VK_NULL_HANDLE);
    for (uint32_t M = 0u; M < Mips; ++M)
    {
        HiZPyramidMipViews[M] = BoundDevice->CreateImageView2DMip(
            HiZPyramidImage2D.ImageHandle,
            VK_FORMAT_R32_SFLOAT,
            M,
            1u,
            VK_IMAGE_ASPECT_COLOR_BIT);
        if (HiZPyramidMipViews[M] == VK_NULL_HANDLE)
        {
            ReleaseHiZPyramidResources();
            return false;
        }
    }
    HiZPyramidMipCount = Mips;
    PrevHiZValid       = false;
    HiZNeedsLayoutInit = true;
    return true;
}

void VulkanWorldRenderSequence::ReleaseInstancedClusterResources() noexcept
{
    ReleaseHiZPyramidResources();
    if (BoundDevice != nullptr && BoundDevice->Ready())
    {
        VkDevice Dev = BoundDevice->AccessDevice();
        if (ClusterVisPipeline != VK_NULL_HANDLE)
        {
            vkDestroyPipeline(Dev, ClusterVisPipeline, nullptr);
            ClusterVisPipeline = VK_NULL_HANDLE;
        }
        if (ClusterVisPipelineLayout != VK_NULL_HANDLE)
        {
            vkDestroyPipelineLayout(Dev, ClusterVisPipelineLayout, nullptr);
            ClusterVisPipelineLayout = VK_NULL_HANDLE;
        }
        if (ClusterVisDescPool != VK_NULL_HANDLE)
        {
            vkDestroyDescriptorPool(Dev, ClusterVisDescPool, nullptr);
            ClusterVisDescPool = VK_NULL_HANDLE;
        }
        ClusterVisDescSets.fill(VK_NULL_HANDLE);
        if (ClusterVisDescLayout != VK_NULL_HANDLE)
        {
            vkDestroyDescriptorSetLayout(Dev, ClusterVisDescLayout, nullptr);
            ClusterVisDescLayout = VK_NULL_HANDLE;
        }
        BoundDevice->ReleaseBuffer(ClusterVertexPoolBuffer);
        BoundDevice->ReleaseBuffer(ClusterIndexPoolBuffer);
        BoundDevice->ReleaseBuffer(ClusterTriAttribPoolBuffer);
        BoundDevice->ReleaseBuffer(ClusterHeaderPoolBuffer);
        BoundDevice->ReleaseBuffer(ClusterInstanceTableBuffer);
        BoundDevice->ReleaseBuffer(InstanceClusterPrefixBuffer);
        for (auto& Stage : ClusterInstStagingRing)
        {
            BoundDevice->ReleaseBuffer(Stage);
        }
        PendingClusterInstanceBytes.clear();
        PendingClusterPrefixSums.clear();
        PendingClusterInstGpuCopy = false;
        BoundDevice->ReleaseBuffer(ClusterCullUniformBuffer);
        BoundDevice->ReleaseBuffer(HiZBuildUniformBuffer);
        BoundDevice->ReleaseBuffer(Phase1IndirectCmdBuffer);
        BoundDevice->ReleaseBuffer(Phase2IndirectCmdBuffer);
        BoundDevice->ReleaseBuffer(VisibleClusterDrawBuffer);
        BoundDevice->ReleaseBuffer(Phase2CandidateBuffer);
        BoundDevice->ReleaseBuffer(IndirectCountersBuffer);
        BoundDevice->ReleaseBuffer(Phase2DispatchIndirectBuffer);
    }
    HiZCopyMip0ProgramHandle         = UINT32_MAX;
    HiZDownsampleProgramHandle       = UINT32_MAX;
    ClusterCullPhase1ProgramHandle   = UINT32_MAX;
    ClusterCullFinalizeProgramHandle = UINT32_MAX;
    ClusterCullPhase2ProgramHandle   = UINT32_MAX;
    InstancedClusterVisReady         = false;
    InstancedClusterMaxDraws         = 0u;
    CachedClusterPoolAssetSig        = 0ull;
    CachedClusterInstanceSig         = 0ull;
    ClusterVisStats                  = {};
}

bool VulkanWorldRenderSequence::InitializeInstancedClusterPipelines()
{
    InstancedClusterVisReady = false;
    if (BoundDevice == nullptr || !BoundDevice->Ready() ||
        PrimaryVisRenderPass == VK_NULL_HANDLE || PrimaryVisPhase2RenderPass == VK_NULL_HANDLE)
    {
        return false;
    }
    if (!BoundDevice->QueryMultiDrawIndirectSupported())
    {
        return false;
    }

    // 1. Register Hi-Z pyramid compute programs
    const std::array<VkDescriptorType, 3u> HiZSlots {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
    }};
    HiZCopyMip0ProgramHandle = DispatchEncoder.RegisterProgram(
        CachedCompiledShaderDir / "HiZCopyMip0Compute.comp.spv",
        HiZSlots,
        "HiZCopyMip0Entry");
    HiZDownsampleProgramHandle = DispatchEncoder.RegisterProgram(
        CachedCompiledShaderDir / "HiZDownsampleCompute.comp.spv",
        HiZSlots,
        "HiZDownsampleEntry");

    // 2. Register Two-Phase GPU Cluster Cull compute programs
    const std::array<VkDescriptorType, 11u> CullSlots {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,         // 0: CullUni
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         // 1: ClusterHeaders
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         // 2: InstanceTable
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         // 3: InstanceClusterPrefix
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, // 4: HiZPyramidTex
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         // 5: Phase1IndirectCmds
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         // 6: Phase2IndirectCmds
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         // 7: VisibleDrawTable
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         // 8: Phase2CandidateTable
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         // 9: IndirectCounters
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         // 10: Phase2DispatchIndirect
    }};
    ClusterCullPhase1ProgramHandle = DispatchEncoder.RegisterProgram(
        CachedCompiledShaderDir / "WorldClusterCullPhase1.comp.spv",
        CullSlots,
        "ClusterCullPhase1Entry");
    ClusterCullFinalizeProgramHandle = DispatchEncoder.RegisterProgram(
        CachedCompiledShaderDir / "WorldClusterCullFinalize.comp.spv",
        CullSlots,
        "FinalizePhase2DispatchEntry");
    ClusterCullPhase2ProgramHandle = DispatchEncoder.RegisterProgram(
        CachedCompiledShaderDir / "WorldClusterCullPhase2.comp.spv",
        CullSlots,
        "ClusterCullPhase2Entry");

    if (HiZCopyMip0ProgramHandle == UINT32_MAX ||
        HiZDownsampleProgramHandle == UINT32_MAX ||
        ClusterCullPhase1ProgramHandle == UINT32_MAX ||
        ClusterCullFinalizeProgramHandle == UINT32_MAX ||
        ClusterCullPhase2ProgramHandle == UINT32_MAX)
    {
        return false;
    }

    // 3. Build Indexed-Indirect Instanced Cluster VisBuffer Graphics Pipeline
    VkDevice Dev = BoundDevice->AccessDevice();
    VkShaderModule VertMod = BoundDevice->LoadShaderBinary(CachedCompiledShaderDir / "WorldClusterVisRaster.vert.spv");
    VkShaderModule FragMod = BoundDevice->LoadShaderBinary(CachedCompiledShaderDir / "WorldClusterVisRaster.frag.spv");
    if (VertMod == VK_NULL_HANDLE || FragMod == VK_NULL_HANDLE)
    {
        if (VertMod != VK_NULL_HANDLE) vkDestroyShaderModule(Dev, VertMod, nullptr);
        if (FragMod != VK_NULL_HANDLE) vkDestroyShaderModule(Dev, FragMod, nullptr);
        return false;
    }

    std::array<VkDescriptorSetLayoutBinding, 5u> Bindings {};
    for (uint32_t B = 0u; B < 5u; ++B)
    {
        Bindings[B].binding         = B;
        Bindings[B].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        Bindings[B].descriptorCount = 1u;
        Bindings[B].stageFlags      = VK_SHADER_STAGE_VERTEX_BIT;
    }
    VkDescriptorSetLayoutCreateInfo DslInfo {};
    DslInfo.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    DslInfo.bindingCount = static_cast<uint32_t>(Bindings.size());
    DslInfo.pBindings    = Bindings.data();
    if (vkCreateDescriptorSetLayout(Dev, &DslInfo, nullptr, &ClusterVisDescLayout) != VK_SUCCESS)
    {
        vkDestroyShaderModule(Dev, VertMod, nullptr);
        vkDestroyShaderModule(Dev, FragMod, nullptr);
        return false;
    }

    VkDescriptorPoolSize PoolSize { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kLiveFrameSlots * 5u };
    VkDescriptorPoolCreateInfo PoolInfo {};
    PoolInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    PoolInfo.maxSets       = kLiveFrameSlots;
    PoolInfo.poolSizeCount = 1u;
    PoolInfo.pPoolSizes    = &PoolSize;
    if (vkCreateDescriptorPool(Dev, &PoolInfo, nullptr, &ClusterVisDescPool) != VK_SUCCESS)
    {
        vkDestroyShaderModule(Dev, VertMod, nullptr);
        vkDestroyShaderModule(Dev, FragMod, nullptr);
        return false;
    }

    std::array<VkDescriptorSetLayout, kLiveFrameSlots> SetLayouts {};
    SetLayouts.fill(ClusterVisDescLayout);
    VkDescriptorSetAllocateInfo AllocInfo {};
    AllocInfo.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    AllocInfo.descriptorPool     = ClusterVisDescPool;
    AllocInfo.descriptorSetCount = kLiveFrameSlots;
    AllocInfo.pSetLayouts        = SetLayouts.data();
    if (vkAllocateDescriptorSets(Dev, &AllocInfo, ClusterVisDescSets.data()) != VK_SUCCESS)
    {
        vkDestroyShaderModule(Dev, VertMod, nullptr);
        vkDestroyShaderModule(Dev, FragMod, nullptr);
        return false;
    }

    VkPushConstantRange PushRange {};
    PushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    PushRange.offset     = 0u;
    PushRange.size       = 64u;

    VkPipelineLayoutCreateInfo PlInfo {};
    PlInfo.sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    PlInfo.setLayoutCount         = 1u;
    PlInfo.pSetLayouts            = &ClusterVisDescLayout;
    PlInfo.pushConstantRangeCount = 1u;
    PlInfo.pPushConstantRanges    = &PushRange;
    if (vkCreatePipelineLayout(Dev, &PlInfo, nullptr, &ClusterVisPipelineLayout) != VK_SUCCESS)
    {
        vkDestroyShaderModule(Dev, VertMod, nullptr);
        vkDestroyShaderModule(Dev, FragMod, nullptr);
        return false;
    }

    std::array<VkPipelineShaderStageCreateInfo, 2u> Stages {};
    Stages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    Stages[0].stage  = VK_SHADER_STAGE_VERTEX_BIT;
    Stages[0].module = VertMod;
    Stages[0].pName  = "ClusterVisVertexEntry";
    Stages[1].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    Stages[1].stage  = VK_SHADER_STAGE_FRAGMENT_BIT;
    Stages[1].module = FragMod;
    Stages[1].pName  = "ClusterVisFragmentEntry";

    VkPipelineVertexInputStateCreateInfo ViState {};
    ViState.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo IaState {};
    IaState.sType    = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    IaState.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo VpState {};
    VpState.sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    VpState.viewportCount = 1u;
    VpState.scissorCount  = 1u;

    const std::array<VkDynamicState, 2u> DynStates {{ VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR }};
    VkPipelineDynamicStateCreateInfo DynState {};
    DynState.sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    DynState.dynamicStateCount = static_cast<uint32_t>(DynStates.size());
    DynState.pDynamicStates    = DynStates.data();

    VkPipelineRasterizationStateCreateInfo RastState {};
    RastState.sType       = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    RastState.polygonMode = VK_POLYGON_MODE_FILL;
    RastState.cullMode    = VK_CULL_MODE_NONE;
    RastState.frontFace   = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    RastState.lineWidth   = 1.0f;

    VkPipelineMultisampleStateCreateInfo MsState {};
    MsState.sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    MsState.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo DsState {};
    DsState.sType            = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    DsState.depthTestEnable  = VK_TRUE;
    DsState.depthWriteEnable = VK_TRUE;
    DsState.depthCompareOp   = VK_COMPARE_OP_GREATER; // Reversed-Z

    VkPipelineColorBlendAttachmentState BlendAtt {};
    BlendAtt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT;
    VkPipelineColorBlendStateCreateInfo BlendState {};
    BlendState.sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    BlendState.attachmentCount = 1u;
    BlendState.pAttachments    = &BlendAtt;

    VkGraphicsPipelineCreateInfo PipeInfo {};
    PipeInfo.sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    PipeInfo.stageCount          = static_cast<uint32_t>(Stages.size());
    PipeInfo.pStages             = Stages.data();
    PipeInfo.pVertexInputState   = &ViState;
    PipeInfo.pInputAssemblyState = &IaState;
    PipeInfo.pViewportState      = &VpState;
    PipeInfo.pRasterizationState = &RastState;
    PipeInfo.pMultisampleState   = &MsState;
    PipeInfo.pDepthStencilState  = &DsState;
    PipeInfo.pColorBlendState    = &BlendState;
    PipeInfo.pDynamicState       = &DynState;
    PipeInfo.layout              = ClusterVisPipelineLayout;
    PipeInfo.renderPass          = PrimaryVisRenderPass; // Compatible with PrimaryVisPhase2RenderPass
    PipeInfo.subpass             = 0u;

    const VkResult PipeRes = vkCreateGraphicsPipelines(Dev, BoundDevice->AccessSharedPipelineCache(), 1u, &PipeInfo, nullptr, &ClusterVisPipeline);
    vkDestroyShaderModule(Dev, VertMod, nullptr);
    vkDestroyShaderModule(Dev, FragMod, nullptr);
    if (PipeRes != VK_SUCCESS)
    {
        return false;
    }

    (void)EnsureHiZPyramidTargets(std::max(1u, PrimaryVisImage2D.WidthPx), std::max(1u, PrimaryVisImage2D.HeightPx));
    InstancedClusterVisReady = true;
    return true;
}

void VulkanWorldRenderSequence::SynchronizeInstancedClusterPools(const WorldSceneSpecification& Scene, bool DeferUpload)
{
    if (!InstancedClusterVisReady || BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return;
    }

    auto MixU64 = [](uint64_t& H, uint64_t V) noexcept
    {
        H ^= V + 0x9E3779B97F4A7C15ull + (H << 6u) + (H >> 2u);
    };
    auto MixF32 = [&](uint64_t& H, float V) noexcept
    {
        uint32_t B = 0u;
        std::memcpy(&B, &V, sizeof(B));
        MixU64(H, B);
    };

    // 1. Collect deduplicated unique ClusterPyramid assets in deterministic scene order
    struct UniqueAssetPoolSpan
    {
        const SpatialAcceleration::ClusterPyramid* Asset             = nullptr;
        uint32_t                                   VertexBase        = 0u;
        uint32_t                                   TriangleBase      = 0u;
        uint32_t                                   ClusterBase       = 0u;
        uint32_t                                   ClusterCount      = 0u;
        uint32_t                                   Level0TriCount    = 0u;
    };
    std::unordered_map<const SpatialAcceleration::ClusterPyramid*, uint32_t> AssetToIndex {};
    std::vector<UniqueAssetPoolSpan> UniqueAssets {};
    UniqueAssets.reserve(Scene.ClusterInstances.size());

    uint64_t AssetTableSig = Frontier::Constants::Fnv1a64OffsetBasis;
    for (const RigidClusterInstance& Inst : Scene.ClusterInstances)
    {
        if (Inst.PyramidAsset == nullptr ||
            Inst.PyramidAsset->Positions.empty() ||
            Inst.PyramidAsset->Triangles.empty() ||
            Inst.PyramidAsset->Clusters.empty())
        {
            continue;
        }
        auto [It, Inserted] = AssetToIndex.emplace(Inst.PyramidAsset, static_cast<uint32_t>(UniqueAssets.size()));
        if (Inserted)
        {
            const auto& P = *Inst.PyramidAsset;
            UniqueAssetPoolSpan Span {};
            Span.Asset        = Inst.PyramidAsset;
            Span.ClusterCount = static_cast<uint32_t>(P.Clusters.size());
            for (const auto& Cl : P.Clusters)
            {
                if (Cl.HierarchyLevel == 0u)
                {
                    Span.Level0TriCount += static_cast<uint32_t>(Cl.TriangleCount);
                }
            }
            UniqueAssets.push_back(Span);

            MixU64(AssetTableSig, reinterpret_cast<uintptr_t>(Inst.PyramidAsset));
            MixU64(AssetTableSig, static_cast<uint64_t>(P.Positions.size()));
            MixU64(AssetTableSig, static_cast<uint64_t>(P.Triangles.size()));
            MixU64(AssetTableSig, static_cast<uint64_t>(P.Clusters.size()));
            MixU64(AssetTableSig, static_cast<uint64_t>(P.HierarchyDepth));
            MixU64(AssetTableSig, static_cast<uint64_t>(P.CoarsestAllowedLevel));
        }
    }

    if (UniqueAssets.empty())
    {
        ClusterVisStats = {};
        CachedClusterPoolAssetSig = 0ull;
        CachedClusterInstanceSig  = 0ull;
        PrevHiZValid              = false;
        return;
    }

    // Compute exact deterministic spans even when skipping static buffer re-upload
    uint32_t RunningVerts    = 0u;
    uint32_t RunningTris     = 0u;
    uint32_t RunningClusters = 0u;
    for (UniqueAssetPoolSpan& Span : UniqueAssets)
    {
        Span.VertexBase   = RunningVerts;
        Span.TriangleBase = RunningTris;
        Span.ClusterBase  = RunningClusters;
        RunningVerts     += static_cast<uint32_t>(Span.Asset->Positions.size());
        RunningTris      += static_cast<uint32_t>(Span.Asset->Triangles.size());
        RunningClusters  += static_cast<uint32_t>(Span.Asset->Clusters.size());
    }

    // 2. Upload deduplicated static pools ONLY when unique asset table changes
    if (AssetTableSig != CachedClusterPoolAssetSig)
    {
        std::vector<std::array<float, 4u>>  VertexPool;
        std::vector<uint32_t>               IndexPool;
        std::vector<GpuClusterTriAttrib32>  TriAttribPool;
        std::vector<GpuClusterHeader128>    HeaderPool;

        VertexPool.reserve(RunningVerts);
        IndexPool.reserve(static_cast<std::size_t>(RunningTris) * 3u);
        TriAttribPool.reserve(RunningTris);
        HeaderPool.reserve(RunningClusters);

        for (const UniqueAssetPoolSpan& Span : UniqueAssets)
        {
            const auto& P = *Span.Asset;
            for (const Mathematics::Axis3D& Pos : P.Positions)
            {
                VertexPool.push_back({ Pos.X, Pos.Y, Pos.Z, 1.0f });
            }

            // Compute UV/material seam flags per asset once (matching AssembleResidentClusterSceneBvh)
            struct AssetEdgeInfo { uint32_t Count = 0u; uint16_t Mat = 0u; float Ua = 0.0f; float Va = 0.0f; float Ub = 0.0f; float Vb = 0.0f; bool Seam = false; };
            std::unordered_map<uint64_t, AssetEdgeInfo> EdgeMap;
            EdgeMap.reserve(P.Triangles.size() * 2u);
            auto EdgeKey = [](uint32_t A, uint32_t B) noexcept -> uint64_t
            {
                return (A < B) ? ((static_cast<uint64_t>(A) << 32u) | B) : ((static_cast<uint64_t>(B) << 32u) | A);
            };
            for (const auto& Tri : P.Triangles)
            {
                const uint32_t VIdx[3] = { Tri.VertexIndex0, Tri.VertexIndex1, Tri.VertexIndex2 };
                const Mathematics::UVAxes UVs[3] = { Tri.CornerUV0, Tri.CornerUV1, Tri.CornerUV2 };
                for (uint32_t E = 0u; E < 3u; ++E)
                {
                    const uint32_t A = VIdx[E];
                    const uint32_t B = VIdx[(E + 1u) % 3u];
                    const bool     Swap = (A > B);
                    const auto     UvLo = Swap ? UVs[(E + 1u) % 3u] : UVs[E];
                    const auto     UvHi = Swap ? UVs[E] : UVs[(E + 1u) % 3u];
                    auto& Rec = EdgeMap[EdgeKey(A, B)];
                    if (Rec.Count == 0u)
                    {
                        Rec.Mat = Tri.MaterialOrdinal;
                        Rec.Ua  = UvLo.U; Rec.Va = UvLo.V;
                        Rec.Ub  = UvHi.U; Rec.Vb = UvHi.V;
                    }
                    else
                    {
                        const float JumpLo = std::fabs(Rec.Ua - UvLo.U) + std::fabs(Rec.Va - UvLo.V);
                        const float JumpHi = std::fabs(Rec.Ub - UvHi.U) + std::fabs(Rec.Vb - UvHi.V);
                        if (Rec.Mat != Tri.MaterialOrdinal || std::max(JumpLo, JumpHi) > 2.0e-3f)
                        {
                            Rec.Seam = true;
                        }
                    }
                    ++Rec.Count;
                }
            }

            const uint32_t PosCount = static_cast<uint32_t>(P.Positions.size());
            for (const auto& Tri : P.Triangles)
            {
                const uint32_t V0 = std::min(Tri.VertexIndex0, PosCount - 1u);
                const uint32_t V1 = std::min(Tri.VertexIndex1, PosCount - 1u);
                const uint32_t V2 = std::min(Tri.VertexIndex2, PosCount - 1u);
                IndexPool.push_back(V0);
                IndexPool.push_back(V1);
                IndexPool.push_back(V2);

                uint32_t SeamMask = 0u;
                const uint32_t VIdx[3] = { V0, V1, V2 };
                for (uint32_t E = 0u; E < 3u; ++E)
                {
                    auto ItE = EdgeMap.find(EdgeKey(VIdx[E], VIdx[(E + 1u) % 3u]));
                    if (ItE == EdgeMap.end() || ItE->second.Count != 2u || ItE->second.Seam)
                    {
                        SeamMask |= (1u << E);
                    }
                }

                GpuClusterTriAttrib32 Attr {};
                Attr.PackedNormal0   = Tri.PackedNormal0;
                Attr.PackedNormal1   = Tri.PackedNormal1;
                Attr.PackedNormal2   = Tri.PackedNormal2;
                Attr.PackedMetaMat   = (static_cast<uint32_t>(Tri.MaterialOrdinal) & 0xFFFFu) | ((SeamMask & 0x7u) << 16u);
                Attr.PackedUv0       = PackClusterUvHalf2(Tri.CornerUV0.U, Tri.CornerUV0.V);
                Attr.PackedUv1       = PackClusterUvHalf2(Tri.CornerUV1.U, Tri.CornerUV1.V);
                Attr.PackedUv2       = PackClusterUvHalf2(Tri.CornerUV2.U, Tri.CornerUV2.V);
                Attr.SourceFaceIndex = Tri.SourceFaceIndex;
                TriAttribPool.push_back(Attr);
            }

            const uint32_t DepthCap = (P.HierarchyDepth > 0u) ? (P.HierarchyDepth - 1u) : 0u;
            const uint32_t AssetCap = std::min(P.CoarsestAllowedLevel, DepthCap);

            for (uint32_t ClIdx = 0u; ClIdx < static_cast<uint32_t>(P.Clusters.size()); ++ClIdx)
            {
                const auto& Cl = P.Clusters[ClIdx];
                const uint32_t MatCap = std::min(
                    AssetCap,
                    static_cast<uint32_t>(P.MaterialCoarsestAllowedLevels[Cl.DominantMaterialOrdinal]));

                const uint32_t GlobalTriStart = Span.TriangleBase + Cl.TriangleStartOffset;
                const uint32_t MetaWord =
                    (static_cast<uint32_t>(Cl.TriangleCount) & 0xFFFFu) |
                    ((static_cast<uint32_t>(Cl.HierarchyLevel) & 0xFFu) << 16u) |
                    ((static_cast<uint32_t>(Cl.DominantMaterialOrdinal) & 0xFFu) << 24u);

                const Mathematics::Axis3D SelfCenter = (Cl.SelfLodSphereRadiusMeters > 0.0f) ? Cl.SelfLodSphereCenter : Cl.SphereCenter;
                const float               SelfRadius = (Cl.SelfLodSphereRadiusMeters > 0.0f) ? Cl.SelfLodSphereRadiusMeters : Cl.SphereRadiusMeters;
                const Mathematics::Axis3D CoarserCenter = (Cl.CoarserGroupSphereRadiusMeters > 0.0f) ? Cl.CoarserGroupSphereCenter : Cl.SphereCenter;
                const float               CoarserRadius = (Cl.CoarserGroupSphereRadiusMeters > 0.0f) ? Cl.CoarserGroupSphereRadiusMeters : Cl.SphereRadiusMeters;

                GpuClusterHeader128 Hdr {};
                Hdr.SphereCenterRadius[0]  = Cl.SphereCenter.X;
                Hdr.SphereCenterRadius[1]  = Cl.SphereCenter.Y;
                Hdr.SphereCenterRadius[2]  = Cl.SphereCenter.Z;
                Hdr.SphereCenterRadius[3]  = Cl.SphereRadiusMeters;
                Hdr.BoundsMinTriStart[0]   = Cl.BoundsMinimum.X;
                Hdr.BoundsMinTriStart[1]   = Cl.BoundsMinimum.Y;
                Hdr.BoundsMinTriStart[2]   = Cl.BoundsMinimum.Z;
                Hdr.BoundsMinTriStart[3]   = BitCastU32ToF32(GlobalTriStart);
                Hdr.BoundsMaxMeta[0]       = Cl.BoundsMaximum.X;
                Hdr.BoundsMaxMeta[1]       = Cl.BoundsMaximum.Y;
                Hdr.BoundsMaxMeta[2]       = Cl.BoundsMaximum.Z;
                Hdr.BoundsMaxMeta[3]       = BitCastU32ToF32(MetaWord);
                Hdr.NormalConeSinCutoff[0] = Cl.NormalConeDirection.X;
                Hdr.NormalConeSinCutoff[1] = Cl.NormalConeDirection.Y;
                Hdr.NormalConeSinCutoff[2] = Cl.NormalConeDirection.Z;
                Hdr.NormalConeSinCutoff[3] = Cl.NormalConeSinCutoff;
                Hdr.SelfLodSphere[0]       = SelfCenter.X;
                Hdr.SelfLodSphere[1]       = SelfCenter.Y;
                Hdr.SelfLodSphere[2]       = SelfCenter.Z;
                Hdr.SelfLodSphere[3]       = SelfRadius;
                Hdr.CoarserLodSphere[0]    = CoarserCenter.X;
                Hdr.CoarserLodSphere[1]    = CoarserCenter.Y;
                Hdr.CoarserLodSphere[2]    = CoarserCenter.Z;
                Hdr.CoarserLodSphere[3]    = CoarserRadius;
                Hdr.ErrorsAndGroups[0]     = Cl.FinerSelfErrorMeters;
                Hdr.ErrorsAndGroups[1]     = Cl.CoarserThresholdErrorMeters;
                Hdr.ErrorsAndGroups[2]     = BitCastU32ToF32(Cl.ProducingGroupOrdinal);
                Hdr.ErrorsAndGroups[3]     = BitCastU32ToF32(Cl.EnclosingGroupOrdinal);
                Hdr.PoolOffsets[0]         = Span.VertexBase;
                Hdr.PoolOffsets[1]         = DepthCap;
                Hdr.PoolOffsets[2]         = ClIdx;
                Hdr.PoolOffsets[3]         = MatCap;
                HeaderPool.push_back(Hdr);
            }
        }

        UploadToDeviceBuffer(
            ClusterVertexPoolBuffer,
            VertexPool.data(),
            VertexPool.size() * sizeof(VertexPool[0]),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        UploadToDeviceBuffer(
            ClusterIndexPoolBuffer,
            IndexPool.data(),
            IndexPool.size() * sizeof(uint32_t),
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        UploadToDeviceBuffer(
            ClusterTriAttribPoolBuffer,
            TriAttribPool.data(),
            TriAttribPool.size() * sizeof(GpuClusterTriAttrib32),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        UploadToDeviceBuffer(
            ClusterHeaderPoolBuffer,
            HeaderPool.data(),
            HeaderPool.size() * sizeof(GpuClusterHeader128),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);

        CachedClusterPoolAssetSig = AssetTableSig;
        CachedClusterInstanceSig  = 0ull; // Force instance table refresh
        PrevHiZValid              = false;
    }

    // 3. Build & upload lightweight 128 B per-instance table + O(log N) prefix sum
    if (CachedClusterInstanceSig != 0ull &&
        ClusterInstanceTableBuffer.BufferHandle != VK_NULL_HANDLE &&
        InstanceClusterPrefixBuffer.BufferHandle != VK_NULL_HANDLE)
    {
        uint64_t FastInstSig = Frontier::Constants::Fnv1a64OffsetBasis;
        for (uint32_t InstOrd = 0u; InstOrd < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++InstOrd)
        {
            const RigidClusterInstance& Inst = Scene.ClusterInstances[InstOrd];
            auto ItA = AssetToIndex.find(Inst.PyramidAsset);
            if (ItA == AssetToIndex.end())
            {
                continue;
            }
            const float ScaleX = std::max(1.0e-4f, Inst.UniformScale * std::max(1.0e-4f, Inst.NonUniformScale.X));
            const float ScaleY = std::max(1.0e-4f, Inst.UniformScale * std::max(1.0e-4f, Inst.NonUniformScale.Y));
            const float ScaleZ = std::max(1.0e-4f, Inst.UniformScale * std::max(1.0e-4f, Inst.NonUniformScale.Z));
            const uint32_t PackedMask =
                (Inst.VisibilityEnabled ? 1u : 0u) |
                (Inst.CastShadows ? 2u : 0u) |
                (Inst.TransparentGlass ? 4u : 0u) |
                (0xFFu << 8u);
            MixU64(FastInstSig, ItA->second);
            MixF32(FastInstSig, Inst.WorldTranslation.X);
            MixF32(FastInstSig, Inst.WorldTranslation.Y);
            MixF32(FastInstSig, Inst.WorldTranslation.Z);
            MixF32(FastInstSig, Inst.RotationXDegrees);
            MixF32(FastInstSig, Inst.RotationYDegrees);
            MixF32(FastInstSig, Inst.RotationZDegrees);
            MixF32(FastInstSig, ScaleX);
            MixF32(FastInstSig, ScaleY);
            MixF32(FastInstSig, ScaleZ);
            MixU64(FastInstSig, PackedMask);
            MixU64(FastInstSig, Inst.MaterialSlot);
        }
        if (FastInstSig == CachedClusterInstanceSig)
        {
            InstancedClusterVisReady = true;
            return;
        }
    }

    std::vector<GpuClusterInstance128> GpuInstances;
    std::vector<uint32_t>              PrefixSums;
    GpuInstances.reserve(Scene.ClusterInstances.size());
    PrefixSums.reserve(Scene.ClusterInstances.size() + 1u);

    uint64_t InstSig                = Frontier::Constants::Fnv1a64OffsetBasis;
    uint32_t RunningWorkItems       = 0u;
    uint32_t RunningGlobalClustOrd  = 0u;
    uint64_t TotalInstLevel0Tris    = 0ull;

    for (uint32_t InstOrd = 0u; InstOrd < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++InstOrd)
    {
        const RigidClusterInstance& Inst = Scene.ClusterInstances[InstOrd];
        auto ItA = AssetToIndex.find(Inst.PyramidAsset);
        if (ItA == AssetToIndex.end())
        {
            continue;
        }
        const UniqueAssetPoolSpan& AssetSpan = UniqueAssets[ItA->second];
        const float ScaleX = std::max(1.0e-4f, Inst.UniformScale * std::max(1.0e-4f, Inst.NonUniformScale.X));
        const float ScaleY = std::max(1.0e-4f, Inst.UniformScale * std::max(1.0e-4f, Inst.NonUniformScale.Y));
        const float ScaleZ = std::max(1.0e-4f, Inst.UniformScale * std::max(1.0e-4f, Inst.NonUniformScale.Z));
        const float MaxS     = std::max({ ScaleX, ScaleY, ScaleZ });
        const float MinS     = std::min({ ScaleX, ScaleY, ScaleZ });
        constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
        const float RollRad  = Inst.RotationXDegrees * kDegToRad;
        const float PitchRad = Inst.RotationYDegrees * kDegToRad;
        const float YawRad   = Inst.RotationZDegrees * kDegToRad;
        const float Cx = std::cos(RollRad),  SxR = std::sin(RollRad);
        const float Cy = std::cos(PitchRad), SyR = std::sin(PitchRad);
        const float Cz = std::cos(YawRad),   SzR = std::sin(YawRad);

        const float R00 = Cz * Cy;
        const float R01 = Cz * SyR * SxR - SzR * Cx;
        const float R02 = Cz * SyR * Cx  + SzR * SxR;
        const float R10 = SzR * Cy;
        const float R11 = SzR * SyR * SxR + Cz * Cx;
        const float R12 = SzR * SyR * Cx  - Cz * SxR;
        const float R20 = -SyR;
        const float R21 = Cy * SxR;
        const float R22 = Cy * Cx;

        const uint32_t Flags =
            (Inst.VisibilityEnabled ? 1u : 0u) |
            (Inst.CastShadows ? 2u : 0u) |
            (Inst.TransparentGlass ? 4u : 0u) |
            (0xFFu << 8u);

        GpuClusterInstance128 Dst {};
        Dst.LocalToWorldRow0[0]   = R00 * ScaleX;
        Dst.LocalToWorldRow0[1]   = R01 * ScaleY;
        Dst.LocalToWorldRow0[2]   = R02 * ScaleZ;
        Dst.LocalToWorldRow0[3]   = Inst.WorldTranslation.X;
        Dst.LocalToWorldRow1[0]   = R10 * ScaleX;
        Dst.LocalToWorldRow1[1]   = R11 * ScaleY;
        Dst.LocalToWorldRow1[2]   = R12 * ScaleZ;
        Dst.LocalToWorldRow1[3]   = Inst.WorldTranslation.Y;
        Dst.LocalToWorldRow2[0]   = R20 * ScaleX;
        Dst.LocalToWorldRow2[1]   = R21 * ScaleY;
        Dst.LocalToWorldRow2[2]   = R22 * ScaleZ;
        Dst.LocalToWorldRow2[3]   = Inst.WorldTranslation.Z;

        Dst.NormalToWorldRow0[0]  = R00 / ScaleX;
        Dst.NormalToWorldRow0[1]  = R01 / ScaleY;
        Dst.NormalToWorldRow0[2]  = R02 / ScaleZ;
        Dst.NormalToWorldRow0[3]  = MaxS;
        Dst.NormalToWorldRow1[0]  = R10 / ScaleX;
        Dst.NormalToWorldRow1[1]  = R11 / ScaleY;
        Dst.NormalToWorldRow1[2]  = R12 / ScaleZ;
        Dst.NormalToWorldRow1[3]  = MinS;
        Dst.NormalToWorldRow2[0]  = R20 / ScaleX;
        Dst.NormalToWorldRow2[1]  = R21 / ScaleY;
        Dst.NormalToWorldRow2[2]  = R22 / ScaleZ;
        Dst.NormalToWorldRow2[3]  = BitCastU32ToF32(static_cast<uint32_t>(Inst.MaterialSlot));

        Dst.ClusterSpanMeta[0]    = AssetSpan.ClusterBase;
        Dst.ClusterSpanMeta[1]    = AssetSpan.ClusterCount;
        Dst.ClusterSpanMeta[2]    = RunningGlobalClustOrd;
        Dst.ClusterSpanMeta[3]    = Flags;
        Dst.PrevTranslationPad[0] = Inst.WorldTranslation.X;
        Dst.PrevTranslationPad[1] = Inst.WorldTranslation.Y;
        Dst.PrevTranslationPad[2] = Inst.WorldTranslation.Z;
        Dst.PrevTranslationPad[3] = BitCastU32ToF32(InstOrd);

        PrefixSums.push_back(RunningWorkItems);
        GpuInstances.push_back(Dst);

        RunningWorkItems      += AssetSpan.ClusterCount;
        RunningGlobalClustOrd += AssetSpan.ClusterCount;
        if (Inst.VisibilityEnabled)
        {
            TotalInstLevel0Tris += AssetSpan.Level0TriCount;
        }

        MixU64(InstSig, ItA->second);
        MixF32(InstSig, Inst.WorldTranslation.X);
        MixF32(InstSig, Inst.WorldTranslation.Y);
        MixF32(InstSig, Inst.WorldTranslation.Z);
        MixF32(InstSig, Inst.RotationXDegrees);
        MixF32(InstSig, Inst.RotationYDegrees);
        MixF32(InstSig, Inst.RotationZDegrees);
        MixF32(InstSig, ScaleX);
        MixF32(InstSig, ScaleY);
        MixF32(InstSig, ScaleZ);
        MixU64(InstSig, Flags);
        MixU64(InstSig, Inst.MaterialSlot);
    }
    PrefixSums.push_back(RunningWorkItems);

    if (InstSig != CachedClusterInstanceSig && !GpuInstances.empty())
    {
        const bool CountChanged = (ClusterVisStats.InstanceCount != static_cast<uint32_t>(GpuInstances.size()));
        if (DeferUpload)
        {
            const std::size_t InstBytes = GpuInstances.size() * sizeof(GpuClusterInstance128);
            PendingClusterInstanceBytes.resize(InstBytes);
            std::memcpy(PendingClusterInstanceBytes.data(), GpuInstances.data(), InstBytes);
            PendingClusterPrefixSums  = std::move(PrefixSums);
            PendingClusterInstGpuCopy = true;
        }
        else
        {
            UploadToDeviceBuffer(
                ClusterInstanceTableBuffer,
                GpuInstances.data(),
                GpuInstances.size() * sizeof(GpuClusterInstance128),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            UploadToDeviceBuffer(
                InstanceClusterPrefixBuffer,
                PrefixSums.data(),
                PrefixSums.size() * sizeof(uint32_t),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            PendingClusterInstGpuCopy = false;
        }

        const uint32_t RequiredMaxDraws = std::clamp(RunningWorkItems, 256u, 262144u);
        if (RequiredMaxDraws > InstancedClusterMaxDraws)
        {
            EnsureDeviceBufferCapacity(
                Phase1IndirectCmdBuffer,
                static_cast<uint64_t>(RequiredMaxDraws) * sizeof(GpuDrawIndirectCmd16),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
            EnsureDeviceBufferCapacity(
                Phase2IndirectCmdBuffer,
                static_cast<uint64_t>(RequiredMaxDraws) * sizeof(GpuDrawIndirectCmd16),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
            EnsureDeviceBufferCapacity(
                VisibleClusterDrawBuffer,
                static_cast<uint64_t>(RequiredMaxDraws) * sizeof(uint32_t) * 4ull,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            EnsureDeviceBufferCapacity(
                Phase2CandidateBuffer,
                static_cast<uint64_t>(RequiredMaxDraws) * sizeof(uint32_t) * 4ull,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            InstancedClusterMaxDraws = RequiredMaxDraws;
        }
        CachedClusterInstanceSig = InstSig;
        if (CountChanged)
        {
            PrevHiZValid = false;
        }
    }

    ClusterVisStats.UniqueAssetCount              = static_cast<uint32_t>(UniqueAssets.size());
    ClusterVisStats.InstanceCount                 = static_cast<uint32_t>(GpuInstances.size());
    ClusterVisStats.UniqueVertexCount             = RunningVerts;
    ClusterVisStats.UniqueTriangleCount           = RunningTris;
    ClusterVisStats.UniqueClusterCount            = RunningClusters;
    ClusterVisStats.TotalCandidateWorkItems       = RunningWorkItems;
    ClusterVisStats.TotalInstancedLevel0Triangles = TotalInstLevel0Tris;
    ClusterVisStats.StaticPoolVramBytes =
        static_cast<uint64_t>(RunningVerts) * 16ull +
        static_cast<uint64_t>(RunningTris) * 12ull +
        static_cast<uint64_t>(RunningTris) * sizeof(GpuClusterTriAttrib32) +
        static_cast<uint64_t>(RunningClusters) * sizeof(GpuClusterHeader128) +
        static_cast<uint64_t>(GpuInstances.size()) * sizeof(GpuClusterInstance128) +
        static_cast<uint64_t>(PrefixSums.size()) * sizeof(uint32_t);
}

void VulkanWorldRenderSequence::RecordHiZPyramidBuild(
    VkCommandBuffer Cmd,
    uint32_t        SlotIdx,
    uint32_t        WidthPx,
    uint32_t        HeightPx)
{
    if (HiZCopyMip0ProgramHandle == UINT32_MAX ||
        HiZDownsampleProgramHandle == UINT32_MAX ||
        HiZPyramidMipCount == 0u ||
        HiZBuildUniformBuffer.HostAddress == nullptr)
    {
        return;
    }

    const uint64_t SlotBaseOff = static_cast<uint64_t>(SlotIdx % kLiveFrameSlots) * 16ull * 256ull;
    auto* UniBase = static_cast<uint8_t*>(HiZBuildUniformBuffer.HostAddress) + SlotBaseOff;

    // Mip 0: copy PrimaryVisDepthImage2D (D32_SFLOAT) -> HiZPyramidMipViews[0] (R32_SFLOAT)
    {
        GpuHiZBuildUniforms16 U0 {};
        U0.SrcDstDims[0] = WidthPx;
        U0.SrcDstDims[1] = HeightPx;
        U0.SrcDstDims[2] = WidthPx;
        U0.SrcDstDims[3] = HeightPx;
        std::memcpy(UniBase, &U0, sizeof(U0));

        const std::array<ComputeSlotDescriptor, 3u> Mip0Slots {{
            { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,         HiZBuildUniformBuffer.BufferHandle, sizeof(GpuHiZBuildUniforms16), SlotBaseOff },
            { 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_NULL_HANDLE, 0ull, 0ull, PrimaryVisDepthImage2D.ViewHandle, NearestClampSampler2D, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL },
            { 2u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,          VK_NULL_HANDLE, 0ull, 0ull, HiZPyramidMipViews[0],             VK_NULL_HANDLE,        VK_IMAGE_LAYOUT_GENERAL },
        }};
        (void)DispatchEncoder.EncodeComputeDispatch(
            Cmd,
            HiZCopyMip0ProgramHandle,
            Mip0Slots,
            (WidthPx + 7u) / 8u,
            (HeightPx + 7u) / 8u,
            1u);
    }

    // Mip 1..N-1: conservative MIN reduction (Reversed-Z farthest occluder depth)
    uint32_t SrcW = WidthPx;
    uint32_t SrcH = HeightPx;
    for (uint32_t Mip = 1u; Mip < HiZPyramidMipCount && Mip < 16u; ++Mip)
    {
        VkMemoryBarrier MipBar {};
        MipBar.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        MipBar.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        MipBar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u, 1u, &MipBar, 0u, nullptr, 0u, nullptr);

        const uint32_t DstW = std::max(1u, SrcW >> 1u);
        const uint32_t DstH = std::max(1u, SrcH >> 1u);
        const uint64_t LocalOff = static_cast<uint64_t>(Mip) * 256ull;

        GpuHiZBuildUniforms16 UM {};
        UM.SrcDstDims[0] = SrcW;
        UM.SrcDstDims[1] = SrcH;
        UM.SrcDstDims[2] = DstW;
        UM.SrcDstDims[3] = DstH;
        std::memcpy(UniBase + LocalOff, &UM, sizeof(UM));

        const std::array<ComputeSlotDescriptor, 3u> MipSlots {{
            { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,         HiZBuildUniformBuffer.BufferHandle, sizeof(GpuHiZBuildUniforms16), SlotBaseOff + LocalOff },
            { 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_NULL_HANDLE, 0ull, 0ull, HiZPyramidMipViews[Mip - 1u], NearestClampSampler2D, VK_IMAGE_LAYOUT_GENERAL },
            { 2u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,          VK_NULL_HANDLE, 0ull, 0ull, HiZPyramidMipViews[Mip],      VK_NULL_HANDLE,        VK_IMAGE_LAYOUT_GENERAL },
        }};
        (void)DispatchEncoder.EncodeComputeDispatch(
            Cmd,
            HiZDownsampleProgramHandle,
            MipSlots,
            (DstW + 7u) / 8u,
            (DstH + 7u) / 8u,
            1u);

        SrcW = DstW;
        SrcH = DstH;
    }

    VkMemoryBarrier FinalBar {};
    FinalBar.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    FinalBar.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    FinalBar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0u, 1u, &FinalBar, 0u, nullptr, 0u, nullptr);
}

void VulkanWorldRenderSequence::RecordInstancedClusterVisTwoPhasePass(
    VkCommandBuffer Cmd,
    uint32_t        SlotIdx,
    uint32_t        WidthPx,
    uint32_t        HeightPx,
    const float     CamOriginTanX[4],
    const float     CamRightTanY[4],
    const float     CamUpNearZ[4],
    const float     CamForwardFarZ[4],
    int32_t         ForcedLodLevel,
    float           MaxLodErrorPx)
{
    if (!InstancedClusterVisReady ||
        ClusterVisPipeline == VK_NULL_HANDLE ||
        PrimaryVisFramebuffer == VK_NULL_HANDLE ||
        ClusterVisStats.TotalCandidateWorkItems == 0u ||
        ClusterCullUniformBuffer.HostAddress == nullptr)
    {
        return;
    }

    const uint32_t RingIdx    = SlotIdx % kLiveFrameSlots;
    const uint64_t CullUniOff = static_cast<uint64_t>(RingIdx) * 256ull;
    const bool     UsePrevHiZ = InstancedClusterHiZEnabled && PrevHiZValid && (HiZPyramidMipCount > 0u);

    GpuClusterCullUniforms256 CullUni {};
    std::memcpy(CullUni.CamOriginTanX,  CamOriginTanX,  sizeof(float) * 4u);
    std::memcpy(CullUni.CamRightTanY,   CamRightTanY,   sizeof(float) * 4u);
    std::memcpy(CullUni.CamUpNearZ,     CamUpNearZ,     sizeof(float) * 4u);
    std::memcpy(CullUni.CamForwardFarZ, CamForwardFarZ, sizeof(float) * 4u);
    if (UsePrevHiZ)
    {
        std::memcpy(CullUni.PrevCamOriginTanX,  PrevHiZCamOriginTanX,  sizeof(float) * 4u);
        std::memcpy(CullUni.PrevCamRightTanY,   PrevHiZCamRightTanY,   sizeof(float) * 4u);
        std::memcpy(CullUni.PrevCamUpNearZ,     PrevHiZCamUpNearZ,     sizeof(float) * 4u);
        std::memcpy(CullUni.PrevCamForwardFarZ, PrevHiZCamForwardFarZ, sizeof(float) * 4u);
    }
    else
    {
        std::memcpy(CullUni.PrevCamOriginTanX,  CamOriginTanX,  sizeof(float) * 4u);
        std::memcpy(CullUni.PrevCamRightTanY,   CamRightTanY,   sizeof(float) * 4u);
        std::memcpy(CullUni.PrevCamUpNearZ,     CamUpNearZ,     sizeof(float) * 4u);
        std::memcpy(CullUni.PrevCamForwardFarZ, CamForwardFarZ, sizeof(float) * 4u);
    }

    const float TanHalfY        = std::max(1.0e-4f, CamRightTanY[3]);
    const float PixelsPerRadian = static_cast<float>(HeightPx) / (2.0f * TanHalfY);
    CullUni.LodAndViewportParams[0] = PixelsPerRadian;
    CullUni.LodAndViewportParams[1] = MaxLodErrorPx;
    CullUni.LodAndViewportParams[2] = static_cast<float>(WidthPx);
    CullUni.LodAndViewportParams[3] = static_cast<float>(HeightPx);
    CullUni.CountsAndFlags[0]       = ClusterVisStats.InstanceCount;
    CullUni.CountsAndFlags[1]       = ClusterVisStats.TotalCandidateWorkItems;
    CullUni.CountsAndFlags[2]       = InstancedClusterMaxDraws;
    CullUni.CountsAndFlags[3]       = HiZPyramidMipCount;
    CullUni.ControlMask[0]          = UsePrevHiZ ? 1u : 0u;
    CullUni.ControlMask[1]          = InstancedClusterBackfaceCullEnabled ? 1u : 0u;
    CullUni.ControlMask[2]          = (ForcedLodLevel >= 0) ? static_cast<uint32_t>(ForcedLodLevel) : 0xFFFFFFFFu;
    CullUni.ControlMask[3]          = (InstancedClusterHiZEnabled && HiZPyramidMipCount > 0u) ? 1u : 0u;
    std::memcpy(static_cast<uint8_t*>(ClusterCullUniformBuffer.HostAddress) + CullUniOff, &CullUni, sizeof(CullUni));

    // Update vertex-stage graphics descriptor set for this ring slot (bindings 0..4)
    VkDescriptorSet VisDescSet = ClusterVisDescSets[RingIdx];
    VkDescriptorBufferInfo VPoolInfo { ClusterVertexPoolBuffer.BufferHandle,    0ull, VK_WHOLE_SIZE };
    VkDescriptorBufferInfo IPoolInfo { ClusterIndexPoolBuffer.BufferHandle,     0ull, VK_WHOLE_SIZE };
    VkDescriptorBufferInfo HPoolInfo { ClusterHeaderPoolBuffer.BufferHandle,    0ull, VK_WHOLE_SIZE };
    VkDescriptorBufferInfo InstInfo  { ClusterInstanceTableBuffer.BufferHandle, 0ull, VK_WHOLE_SIZE };
    VkDescriptorBufferInfo DrawInfo  { VisibleClusterDrawBuffer.BufferHandle,   0ull, VK_WHOLE_SIZE };
    std::array<VkWriteDescriptorSet, 5u> VisWrites {};
    VisWrites[0].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    VisWrites[0].dstSet          = VisDescSet;
    VisWrites[0].dstBinding      = 0u;
    VisWrites[0].descriptorCount = 1u;
    VisWrites[0].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    VisWrites[0].pBufferInfo     = &VPoolInfo;
    VisWrites[1]                 = VisWrites[0];
    VisWrites[1].dstBinding      = 1u;
    VisWrites[1].pBufferInfo     = &IPoolInfo;
    VisWrites[2]                 = VisWrites[0];
    VisWrites[2].dstBinding      = 2u;
    VisWrites[2].pBufferInfo     = &HPoolInfo;
    VisWrites[3]                 = VisWrites[0];
    VisWrites[3].dstBinding      = 3u;
    VisWrites[3].pBufferInfo     = &InstInfo;
    VisWrites[4]                 = VisWrites[0];
    VisWrites[4].dstBinding      = 4u;
    VisWrites[4].pBufferInfo     = &DrawInfo;
    vkUpdateDescriptorSets(BoundDevice->AccessDevice(), static_cast<uint32_t>(VisWrites.size()), VisWrites.data(), 0u, nullptr);

    const std::array<ComputeSlotDescriptor, 11u> CullSlots {{
        {  0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,         ClusterCullUniformBuffer.BufferHandle,     sizeof(GpuClusterCullUniforms256), CullUniOff },
        {  1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         ClusterHeaderPoolBuffer.BufferHandle,      VK_WHOLE_SIZE },
        {  2u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         ClusterInstanceTableBuffer.BufferHandle,   VK_WHOLE_SIZE },
        {  3u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         InstanceClusterPrefixBuffer.BufferHandle,  VK_WHOLE_SIZE },
        {  4u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_NULL_HANDLE, 0ull, 0ull, HiZPyramidImage2D.ViewHandle, NearestClampSampler2D, VK_IMAGE_LAYOUT_GENERAL },
        {  5u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         Phase1IndirectCmdBuffer.BufferHandle,      VK_WHOLE_SIZE },
        {  6u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         Phase2IndirectCmdBuffer.BufferHandle,      VK_WHOLE_SIZE },
        {  7u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         VisibleClusterDrawBuffer.BufferHandle,     VK_WHOLE_SIZE },
        {  8u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         Phase2CandidateBuffer.BufferHandle,        VK_WHOLE_SIZE },
        {  9u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         IndirectCountersBuffer.BufferHandle,       VK_WHOLE_SIZE },
        { 10u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         Phase2DispatchIndirectBuffer.BufferHandle, VK_WHOLE_SIZE },
    }};

    // 1. Zero all 8 atomic counters on GPU (and indirect command slots when falling back from drawIndirectCount to multiDrawIndirect)
    vkCmdFillBuffer(Cmd, IndirectCountersBuffer.BufferHandle, 0ull, 32ull, 0u);
    if (!BoundDevice->QueryDrawIndirectCountSupported())
    {
        const uint64_t IndirectFillBytes = static_cast<uint64_t>(InstancedClusterMaxDraws) * sizeof(GpuDrawIndirectCmd16);
        vkCmdFillBuffer(Cmd, Phase1IndirectCmdBuffer.BufferHandle, 0ull, IndirectFillBytes, 0u);
        if (UsePrevHiZ)
        {
            vkCmdFillBuffer(Cmd, Phase2IndirectCmdBuffer.BufferHandle, 0ull, IndirectFillBytes, 0u);
        }
    }
    {
        VkMemoryBarrier FillToComp {};
        FillToComp.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        FillToComp.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        FillToComp.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u, 1u, &FillToComp, 0u, nullptr, 0u, nullptr);
    }

    // 2. Phase 1 GPU Cull (LOD + Frustum + Backface + Prev-Frame Hi-Z)
    (void)DispatchEncoder.EncodeComputeDispatch(
        Cmd,
        ClusterCullPhase1ProgramHandle,
        CullSlots,
        (ClusterVisStats.TotalCandidateWorkItems + 63u) / 64u,
        1u,
        1u);
    {
        VkMemoryBarrier CompBar {};
        CompBar.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        CompBar.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        CompBar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u, 1u, &CompBar, 0u, nullptr, 0u, nullptr);
    }

    // 3. Finalize Phase 1 draw clamp & Phase 2 vkCmdDispatchIndirect args
    (void)DispatchEncoder.EncodeComputeDispatch(Cmd, ClusterCullFinalizeProgramHandle, CullSlots, 1u, 1u, 1u);
    {
        VkMemoryBarrier CullToDraw {};
        CullToDraw.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        CullToDraw.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        CullToDraw.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u, 1u, &CullToDraw, 0u, nullptr, 0u, nullptr);
    }

    struct ClusterVisPush64
    {
        float CamOriginTanX[4];
        float CamRightTanY[4];
        float CamUpNearZ[4];
        float CamForwardFarZ[4];
    } Push {};
    std::memcpy(Push.CamOriginTanX,  CamOriginTanX,  sizeof(float) * 4u);
    std::memcpy(Push.CamRightTanY,   CamRightTanY,   sizeof(float) * 4u);
    std::memcpy(Push.CamUpNearZ,     CamUpNearZ,     sizeof(float) * 4u);
    std::memcpy(Push.CamForwardFarZ, CamForwardFarZ, sizeof(float) * 4u);

    VkViewport Vp {};
    Vp.x        = 0.0f;
    Vp.y        = 0.0f;
    Vp.width    = static_cast<float>(WidthPx);
    Vp.height   = static_cast<float>(HeightPx);
    Vp.minDepth = 0.0f;
    Vp.maxDepth = 1.0f;
    VkRect2D Scissor { { 0, 0 }, { WidthPx, HeightPx } };

    // 4. Phase 1 Hardware VisBuffer Rasterization (LOAD_OP_CLEAR + vkCmdDrawIndexedIndirectCount)
    {
        std::array<VkClearValue, 2u> Clears {};
        Clears[0].color.uint32[0] = 0u;
        Clears[1].depthStencil    = { 0.0f, 0u }; // Reversed-Z far = 0.0

        VkRenderPassBeginInfo RpBegin {};
        RpBegin.sType             = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        RpBegin.renderPass        = PrimaryVisRenderPass;
        RpBegin.framebuffer       = PrimaryVisFramebuffer;
        RpBegin.renderArea.extent = { WidthPx, HeightPx };
        RpBegin.clearValueCount   = static_cast<uint32_t>(Clears.size());
        RpBegin.pClearValues      = Clears.data();

        vkCmdBeginRenderPass(Cmd, &RpBegin, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(Cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ClusterVisPipeline);
        vkCmdSetViewport(Cmd, 0u, 1u, &Vp);
        vkCmdSetScissor(Cmd, 0u, 1u, &Scissor);
        vkCmdBindDescriptorSets(Cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ClusterVisPipelineLayout, 0u, 1u, &VisDescSet, 0u, nullptr);
        vkCmdPushConstants(Cmd, ClusterVisPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0u, sizeof(Push), &Push);
        BoundDevice->CmdDrawIndirectCount(
            Cmd,
            Phase1IndirectCmdBuffer.BufferHandle,
            0ull,
            IndirectCountersBuffer.BufferHandle,
            0ull,
            InstancedClusterMaxDraws,
            sizeof(GpuDrawIndirectCmd16));
        vkCmdEndRenderPass(Cmd);
    }

    // 5. Phase 2 Disocclusion Rescue (only when Phase 1 used Prev-Frame Hi-Z)
    if (UsePrevHiZ)
    {
        // Build mid-frame Current-Frame Hi-Z directly from Phase 1 Reversed-Z depth
        RecordHiZPyramidBuild(Cmd, SlotIdx, WidthPx, HeightPx);

        // Re-test Phase-2 candidate clusters via vkCmdDispatchIndirect against fresh Current-Frame Hi-Z
        (void)DispatchEncoder.EncodeComputeDispatchIndirect(
            Cmd,
            ClusterCullPhase2ProgramHandle,
            CullSlots,
            Phase2DispatchIndirectBuffer.BufferHandle,
            0ull);

        VkMemoryBarrier Phase2ToDraw {};
        Phase2ToDraw.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        Phase2ToDraw.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        Phase2ToDraw.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u, 1u, &Phase2ToDraw, 0u, nullptr, 0u, nullptr);

        // Phase 2 Hardware VisBuffer Rasterization (LOAD_OP_LOAD + vkCmdDrawIndirectCount / vkCmdDrawIndirect)
        VkRenderPassBeginInfo RpBegin2 {};
        RpBegin2.sType             = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        RpBegin2.renderPass        = PrimaryVisPhase2RenderPass;
        RpBegin2.framebuffer       = PrimaryVisFramebuffer;
        RpBegin2.renderArea.extent = { WidthPx, HeightPx };

        vkCmdBeginRenderPass(Cmd, &RpBegin2, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(Cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ClusterVisPipeline);
        vkCmdSetViewport(Cmd, 0u, 1u, &Vp);
        vkCmdSetScissor(Cmd, 0u, 1u, &Scissor);
        vkCmdBindDescriptorSets(Cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ClusterVisPipelineLayout, 0u, 1u, &VisDescSet, 0u, nullptr);
        vkCmdPushConstants(Cmd, ClusterVisPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0u, sizeof(Push), &Push);
        BoundDevice->CmdDrawIndirectCount(
            Cmd,
            Phase2IndirectCmdBuffer.BufferHandle,
            0ull,
            IndirectCountersBuffer.BufferHandle,
            4ull, // Counters[1] = Phase2DrawCount
            InstancedClusterMaxDraws,
            sizeof(GpuDrawIndirectCmd16));
        vkCmdEndRenderPass(Cmd);
    }

    // 6. Refresh End-of-Vis Reversed-Z Hi-Z Pyramid for Next Frame's Phase 1 Occlusion Test
    if (InstancedClusterHiZEnabled && HiZPyramidMipCount > 0u)
    {
        RecordHiZPyramidBuild(Cmd, SlotIdx, WidthPx, HeightPx);
        std::memcpy(PrevHiZCamOriginTanX,  CamOriginTanX,  sizeof(float) * 4u);
        std::memcpy(PrevHiZCamRightTanY,   CamRightTanY,   sizeof(float) * 4u);
        std::memcpy(PrevHiZCamUpNearZ,     CamUpNearZ,     sizeof(float) * 4u);
        std::memcpy(PrevHiZCamForwardFarZ, CamForwardFarZ, sizeof(float) * 4u);
        PrevHiZValid = true;
    }
    else
    {
        PrevHiZValid = false;
    }
}

void VulkanWorldRenderSequence::RefreshClusterVisCountersFromHost() noexcept
{
    if (IndirectCountersBuffer.HostAddress == nullptr)
    {
        return;
    }
    uint32_t Counters[8] {};
    std::memcpy(Counters, IndirectCountersBuffer.HostAddress, sizeof(Counters));
    ClusterVisStats.LastPhase1DrawCount   = Counters[0];
    ClusterVisStats.LastPhase2DrawCount   = Counters[1];
    ClusterVisStats.LastTotalVisibleDraws = Counters[0] + Counters[1];
    ClusterVisStats.LastPhase2Candidates  = Counters[3];
    ClusterVisStats.LastCulledLod         = Counters[4];
    ClusterVisStats.LastCulledFrustum     = Counters[5];
    ClusterVisStats.LastCulledBackface    = Counters[6];
    ClusterVisStats.LastCulledHiZ         = Counters[7];
}

bool VulkanWorldRenderSequence::UploadToDeviceBuffer(
    DeviceBufferResource& TargetBuffer,
    const void*           SourceData,
    uint64_t              ByteCount,
    VkBufferUsageFlags    UsageMask)
{
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return false;
    }
    const uint64_t SafeBytes = std::max<uint64_t>(4ull, ByteCount);
    EnsureDeviceBufferCapacity(TargetBuffer, SafeBytes, UsageMask);
    if (TargetBuffer.BufferHandle == VK_NULL_HANDLE || SourceData == nullptr)
    {
        return false;
    }
    if (TargetBuffer.HostAddress != nullptr)
    {
        std::memcpy(TargetBuffer.HostAddress, SourceData, static_cast<std::size_t>(ByteCount));
        return true;
    }
    if (UploadStagingBuffer.BufferHandle == VK_NULL_HANDLE || UploadStagingBuffer.ByteCapacity < SafeBytes)
    {
        BoundDevice->ReleaseBuffer(UploadStagingBuffer);
        const uint64_t PaddedBytes = std::max<uint64_t>(SafeBytes, (SafeBytes * 5ull) / 4ull);
        UploadStagingBuffer        = DispatchEncoder.AllocateUploadStagingBuffer(PaddedBytes);
    }
    if (UploadStagingBuffer.HostAddress == nullptr)
    {
        return false;
    }
    std::memcpy(UploadStagingBuffer.HostAddress, SourceData, static_cast<std::size_t>(ByteCount));
    VkCommandBuffer Cmd = BoundDevice->BeginSingleTimeCommands();
    if (Cmd == VK_NULL_HANDLE)
    {
        return false;
    }
    VkBufferCopy CopyRegion {};
    CopyRegion.size = ByteCount;
    vkCmdCopyBuffer(Cmd, UploadStagingBuffer.BufferHandle, TargetBuffer.BufferHandle, 1u, &CopyRegion);
    VkMemoryBarrier CopyBarrier {};
    CopyBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    CopyBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    CopyBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0u,
        1u,
        &CopyBarrier,
        0u,
        nullptr,
        0u,
        nullptr);
    const uint64_t SyncPoint = BoundDevice->DispatchCommandBufferAsync(Cmd);
    const bool Ok = BoundDevice->AwaitTimelineTick(SyncPoint);
    BoundDevice->FreeCommandBuffer(Cmd);
    return Ok;
}

bool VulkanWorldRenderSequence::UploadHostVisibleBuffer(
    DeviceBufferResource& TargetBuffer,
    const void*           SourceBytes,
    uint64_t              ByteCount,
    VkBufferUsageFlags    UsageMask)
{
    if (BoundDevice == nullptr || !BoundDevice->Ready() || SourceBytes == nullptr)
    {
        return false;
    }
    const uint64_t SafeBytes = std::max<uint64_t>(4ull, ByteCount);
    EnsureBufferCapacity(TargetBuffer, SafeBytes, UsageMask);
    if (TargetBuffer.BufferHandle == VK_NULL_HANDLE || TargetBuffer.HostAddress == nullptr)
    {
        return false;
    }
    std::memcpy(TargetBuffer.HostAddress, SourceBytes, static_cast<std::size_t>(ByteCount));
    return true;
}

bool VulkanWorldRenderSequence::EnsureCloudLayerProgram()
{
    if (CloudLayerProgramHandle != UINT32_MAX)
    {
        return true;
    }
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return false;
    }
    HarvestBackgroundIsaPrewarm(true);
    const auto SlotTypes = MakeWorldComputeSlotTypes();
    CloudLayerProgramHandle = DispatchEncoder.RegisterProgram(
        CachedCompiledShaderDir / "WorldViewportCloudCompute.comp.spv",
        SlotTypes,
        "CloudComputeEntry");
    return CloudLayerProgramHandle != UINT32_MAX;
}

bool VulkanWorldRenderSequence::EnsureMotionBlurProgram()
{
    if (MotionBlurProgramHandle != UINT32_MAX)
    {
        return true;
    }
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return false;
    }
    HarvestBackgroundIsaPrewarm(true);
    const auto SlotTypes = MakeWorldComputeSlotTypes();
    MotionBlurProgramHandle = DispatchEncoder.RegisterProgram(
        CachedCompiledShaderDir / "WorldViewportMotionBlurCompute.comp.spv",
        SlotTypes,
        "MotionBlurPostEntry");
    return MotionBlurProgramHandle != UINT32_MAX;
}

bool VulkanWorldRenderSequence::EnsureSkyLutPrograms()
{
    if (TransmittanceLutProgramHandle != UINT32_MAX &&
        MultiScatterLutProgramHandle != UINT32_MAX &&
        SkyViewLutProgramHandle != UINT32_MAX)
    {
        return true;
    }
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return false;
    }
    constexpr std::array<VkDescriptorType, 2u> SkySlotTypes {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
    }};
    if (TransmittanceLutProgramHandle == UINT32_MAX)
    {
        TransmittanceLutProgramHandle = DispatchEncoder.RegisterProgram(
            CachedCompiledShaderDir / "TransmittanceLutCompute.comp.spv",
            SkySlotTypes,
            "TransmittanceLutComputeEntry");
    }
    if (MultiScatterLutProgramHandle == UINT32_MAX)
    {
        MultiScatterLutProgramHandle = DispatchEncoder.RegisterProgram(
            CachedCompiledShaderDir / "MultiScatterLutCompute.comp.spv",
            SkySlotTypes,
            "MultiScatterLutComputeEntry");
    }
    if (SkyViewLutProgramHandle == UINT32_MAX)
    {
        SkyViewLutProgramHandle = DispatchEncoder.RegisterProgram(
            CachedCompiledShaderDir / "SkyViewTransmittanceCompute.comp.spv",
            SkySlotTypes,
            "ComputeEntry");
    }
    const bool ReadyAll =
        TransmittanceLutProgramHandle != UINT32_MAX &&
        MultiScatterLutProgramHandle != UINT32_MAX &&
        SkyViewLutProgramHandle != UINT32_MAX;
    if (ReadyAll)
    {
        DispatchEncoder.PersistProgramCache();
    }
    return ReadyAll;
}

bool VulkanWorldRenderSequence::EnsureStellarPrograms()
{
    if (StellarClearProgramHandle != UINT32_MAX && StellarCullProgramHandle != UINT32_MAX)
    {
        return true;
    }
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return false;
    }
    constexpr std::array<VkDescriptorType, 4u> StellarCullSlotTypes {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
    }};
    if (StellarClearProgramHandle == UINT32_MAX)
    {
        StellarClearProgramHandle = DispatchEncoder.RegisterProgram(
            CachedCompiledShaderDir / "StellarTileClearCompute.comp.spv",
            StellarCullSlotTypes,
            "ClearStellarTilesEntry");
    }
    if (StellarCullProgramHandle == UINT32_MAX)
    {
        StellarCullProgramHandle = DispatchEncoder.RegisterProgram(
            CachedCompiledShaderDir / "StellarTileCullCompute.comp.spv",
            StellarCullSlotTypes,
            "ProjectCullStellarTilesEntry");
    }
    const bool ReadyAll =
        StellarClearProgramHandle != UINT32_MAX &&
        StellarCullProgramHandle != UINT32_MAX;
    return ReadyAll;
}

bool VulkanWorldRenderSequence::EnsureBackgroundSkyProgram()
{
    if (BackgroundSkyProgramHandle != UINT32_MAX)
    {
        return true;
    }
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return false;
    }
    HarvestBackgroundIsaPrewarm(true);
    const auto SlotTypes = MakeWorldComputeSlotTypes();
    if (ActiveEventPump)
    {
        ActiveEventPump();
    }
    BackgroundSkyProgramHandle = DispatchEncoder.RegisterProgram(
        CachedCompiledShaderDir / "WorldViewportBackgroundSkyCompute.comp.spv",
        SlotTypes,
        "BackgroundSkyCompositeEntry");
    if (ActiveEventPump)
    {
        ActiveEventPump();
    }
    return BackgroundSkyProgramHandle != UINT32_MAX;
}

bool VulkanWorldRenderSequence::EnsureVolumetricMediaProgram()
{
    if (VolumetricMediaProgramHandle != UINT32_MAX)
    {
        return true;
    }
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return false;
    }
    HarvestBackgroundIsaPrewarm(true);
    const auto SlotTypes = MakeWorldComputeSlotTypes();
    if (ActiveEventPump)
    {
        ActiveEventPump();
    }
    VolumetricMediaProgramHandle = DispatchEncoder.RegisterProgram(
        CachedCompiledShaderDir / "WorldViewportVolumetricMediaCompute.comp.spv",
        SlotTypes,
        "VolumetricMediaCompositeEntry");
    if (ActiveEventPump)
    {
        ActiveEventPump();
    }
    return VolumetricMediaProgramHandle != UINT32_MAX;
}

bool VulkanWorldRenderSequence::UploadDualDeviceBuffers(
    DeviceBufferResource& TargetBufferA,
    const void*           SourceDataA,
    uint64_t              ByteCountA,
    VkBufferUsageFlags    UsageMaskA,
    DeviceBufferResource& TargetBufferB,
    const void*           SourceDataB,
    uint64_t              ByteCountB,
    VkBufferUsageFlags    UsageMaskB)
{
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return false;
    }
    const uint64_t SafeBytesA = std::max<uint64_t>(4ull, ByteCountA);
    const uint64_t SafeBytesB = std::max<uint64_t>(4ull, ByteCountB);
    EnsureDeviceBufferCapacity(TargetBufferA, SafeBytesA, UsageMaskA);
    EnsureDeviceBufferCapacity(TargetBufferB, SafeBytesB, UsageMaskB);
    if (TargetBufferA.BufferHandle == VK_NULL_HANDLE || SourceDataA == nullptr ||
        TargetBufferB.BufferHandle == VK_NULL_HANDLE || SourceDataB == nullptr)
    {
        return false;
    }
    if (TargetBufferA.HostAddress != nullptr && TargetBufferB.HostAddress != nullptr)
    {
        std::memcpy(TargetBufferA.HostAddress, SourceDataA, static_cast<std::size_t>(ByteCountA));
        std::memcpy(TargetBufferB.HostAddress, SourceDataB, static_cast<std::size_t>(ByteCountB));
        return true;
    }

    const uint64_t OffsetB    = (SafeBytesA + 255ull) & ~255ull;
    const uint64_t TotalBytes = OffsetB + SafeBytesB;
    if (UploadStagingBuffer.BufferHandle == VK_NULL_HANDLE || UploadStagingBuffer.ByteCapacity < TotalBytes)
    {
        BoundDevice->ReleaseBuffer(UploadStagingBuffer);
        const uint64_t PaddedBytes = std::max<uint64_t>(TotalBytes, (TotalBytes * 5ull) / 4ull);
        UploadStagingBuffer        = DispatchEncoder.AllocateUploadStagingBuffer(PaddedBytes);
    }
    if (UploadStagingBuffer.HostAddress == nullptr)
    {
        return false;
    }

    uint8_t* StagingBytes = static_cast<uint8_t*>(UploadStagingBuffer.HostAddress);
    std::memcpy(StagingBytes, SourceDataA, static_cast<std::size_t>(ByteCountA));
    std::memcpy(StagingBytes + OffsetB, SourceDataB, static_cast<std::size_t>(ByteCountB));

    VkCommandBuffer Cmd = BoundDevice->BeginSingleTimeCommands();
    if (Cmd == VK_NULL_HANDLE)
    {
        return false;
    }
    VkBufferCopy CopyA {};
    CopyA.srcOffset = 0ull;
    CopyA.dstOffset = 0ull;
    CopyA.size      = ByteCountA;
    vkCmdCopyBuffer(Cmd, UploadStagingBuffer.BufferHandle, TargetBufferA.BufferHandle, 1u, &CopyA);

    VkBufferCopy CopyB {};
    CopyB.srcOffset = OffsetB;
    CopyB.dstOffset = 0ull;
    CopyB.size      = ByteCountB;
    vkCmdCopyBuffer(Cmd, UploadStagingBuffer.BufferHandle, TargetBufferB.BufferHandle, 1u, &CopyB);

    VkMemoryBarrier CopyBarrier {};
    CopyBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    CopyBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    CopyBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0u,
        1u,
        &CopyBarrier,
        0u,
        nullptr,
        0u,
        nullptr);
    const uint64_t SyncPoint = BoundDevice->DispatchCommandBufferAsync(Cmd);
    const bool Ok = BoundDevice->AwaitTimelineTick(SyncPoint);
    BoundDevice->FreeCommandBuffer(Cmd);
    return Ok;
}

[[nodiscard]] float PackSafeBits30ToFloat(uint32_t Word30) noexcept
{
    const uint32_t SafeWord = Word30 & 0x3FFFFFFFu;
    float          OutFloat = 0.0f;
    std::memcpy(&OutFloat, &SafeWord, sizeof(float));
    return OutFloat;
}

[[nodiscard]] uint32_t UnpackSafeBits30FromFloat(float InFloat) noexcept
{
    uint32_t Word = 0u;
    std::memcpy(&Word, &InFloat, sizeof(uint32_t));
    return Word & 0x3FFFFFFFu;
}

[[nodiscard]] float PackNaniteTriangleMetaWord(
    uint32_t LodLevel,
    uint32_t MaxLodLevel,
    uint32_t SeamEdgeMask,
    uint32_t GroupOrdinal) noexcept
{
    const uint32_t Word =
        (LodLevel & 0xFu) |
        ((MaxLodLevel & 0xFu) << 4u) |
        ((SeamEdgeMask & 0x7u) << 8u) |
        ((GroupOrdinal & 0x7FFFFu) << 11u);
    return PackSafeBits30ToFloat(Word);
}

void PackNaniteTriangleUvsToFloats(
    Mathematics::UVAxes Uv0,
    Mathematics::UVAxes Uv1,
    Mathematics::UVAxes Uv2,
    float&              OutWordA,
    float&              OutWordB) noexcept
{
    auto QuantizeUv10 = [](float Coord) noexcept -> uint32_t
    {
        const float   Wrapped = Coord - std::floor(Coord * 0.25f) * 4.0f;
        const int32_t Quant   = static_cast<int32_t>(std::lround(std::clamp(Wrapped * 0.25f, 0.0f, 1.0f) * 1023.0f));
        return static_cast<uint32_t>(std::clamp(Quant, 0, 1023));
    };
    const uint32_t U0 = QuantizeUv10(Uv0.U);
    const uint32_t V0 = QuantizeUv10(Uv0.V);
    const uint32_t U1 = QuantizeUv10(Uv1.U);
    const uint32_t V1 = QuantizeUv10(Uv1.V);
    const uint32_t U2 = QuantizeUv10(Uv2.U);
    const uint32_t V2 = QuantizeUv10(Uv2.V);
    OutWordA = PackSafeBits30ToFloat(U0 | (V0 << 10u) | (U1 << 20u));
    OutWordB = PackSafeBits30ToFloat(V1 | (U2 << 10u) | (V2 << 20u));
}

const VulkanWorldRenderSequence::CachedAssetClusterHierarchy&
VulkanWorldRenderSequence::AcquireAssetClusterHierarchy(
    const SpatialAcceleration::ClusterPyramid* PyramidAsset)
{
    for (const auto& Cached : AssetClusterTreeCache)
    {
        if (Cached.PyramidAsset == PyramidAsset &&
            Cached.SourceClusterCount == PyramidAsset->Clusters.size() &&
            Cached.SourceTriangleCount == PyramidAsset->Triangles.size())
        {
            return Cached;
        }
    }

    CachedAssetClusterHierarchy Built {};
    Built.PyramidAsset        = PyramidAsset;
    Built.SourceClusterCount  = PyramidAsset->Clusters.size();
    Built.SourceTriangleCount = PyramidAsset->Triangles.size();

    uint32_t LevelCount = std::clamp<uint32_t>(std::max<uint32_t>(1u, PyramidAsset->HierarchyDepth), 1u, 8u);
    for (const auto& Cluster : PyramidAsset->Clusters)
    {
        const uint32_t ClampedLevel = std::min(7u, static_cast<uint32_t>(Cluster.HierarchyLevel));
        LevelCount = std::max(LevelCount, ClampedLevel + 1u);
    }
    Built.LevelSubtrees.resize(LevelCount);

    const uint32_t MaxLevelIndex = (LevelCount > 0u) ? (LevelCount - 1u) : 0u;
    struct LocalTriangleNaniteAux
    {
        uint32_t GroupOrdinal    = 0u;
        uint32_t SeamEdgeMask    = 0u;
        float    SelfErrorMeters = 0.0f;
        float    PackedUvWordA   = 0.0f;
        float    PackedUvWordB   = 0.0f;
    };

    std::vector<SpatialAcceleration::RayTrianglePrimitive>  LocalPrims {};
    std::vector<SpatialAcceleration::TriangleSmoothNormals> LocalNormals {};
    std::vector<LocalTriangleNaniteAux>                     LocalAux {};

    for (uint32_t Level = 0u; Level < LevelCount; ++Level)
    {
        auto& Subtree          = Built.LevelSubtrees[Level];
        Subtree.HierarchyLevel = Level;

        LocalPrims.clear();
        LocalNormals.clear();
        LocalAux.clear();
        Mathematics::Axis3D BMin {  1.0e30f,  1.0e30f,  1.0e30f };
        Mathematics::Axis3D BMax { -1.0e30f, -1.0e30f, -1.0e30f };

        struct LevelEdgeEntry
        {
            uint32_t            UseCount     = 0u;
            uint16_t            FirstMat     = 0u;
            Mathematics::UVAxes FirstUvLo    {};
            Mathematics::UVAxes FirstUvHi    {};
            bool                SeamDetected = false;
        };
        std::unordered_map<uint64_t, LevelEdgeEntry> LevelEdges;
        auto EncodeEdgeKey = [](uint32_t A, uint32_t B) noexcept -> uint64_t
        {
            const uint32_t Lo = std::min(A, B);
            const uint32_t Hi = std::max(A, B);
            return (static_cast<uint64_t>(Lo) << 32u) | static_cast<uint64_t>(Hi);
        };

        for (std::size_t ClusterIdx = 0u; ClusterIdx < PyramidAsset->Clusters.size(); ++ClusterIdx)
        {
            const auto&    Cluster      = PyramidAsset->Clusters[ClusterIdx];
            const uint32_t ClampedLevel = std::min(7u, static_cast<uint32_t>(Cluster.HierarchyLevel));
            if (ClampedLevel != Level)
            {
                continue;
            }
            for (uint32_t TriOff = 0u; TriOff < Cluster.TriangleCount; ++TriOff)
            {
                const uint32_t TriGlobalIdx = Cluster.TriangleStartOffset + TriOff;
                if (TriGlobalIdx >= PyramidAsset->Triangles.size())
                {
                    break;
                }
                const auto& Tri = PyramidAsset->Triangles[TriGlobalIdx];
                const uint32_t V[3] = { Tri.VertexIndex0, Tri.VertexIndex1, Tri.VertexIndex2 };
                const Mathematics::UVAxes Uv[3] = { Tri.CornerUV0, Tri.CornerUV1, Tri.CornerUV2 };
                for (uint32_t K = 0u; K < 3u; ++K)
                {
                    const uint32_t NextK = (K + 1u) % 3u;
                    const bool     Swap  = (V[K] > V[NextK]);
                    const Mathematics::UVAxes UvLo = Swap ? Uv[NextK] : Uv[K];
                    const Mathematics::UVAxes UvHi = Swap ? Uv[K]     : Uv[NextK];
                    auto [It, Inserted] = LevelEdges.try_emplace(EncodeEdgeKey(V[K], V[NextK]));
                    LevelEdgeEntry& EdgeEntry = It->second;
                    ++EdgeEntry.UseCount;
                    if (Inserted)
                    {
                        EdgeEntry.FirstMat  = Tri.MaterialOrdinal;
                        EdgeEntry.FirstUvLo = UvLo;
                        EdgeEntry.FirstUvHi = UvHi;
                    }
                    else
                    {
                        const float JumpLo = std::fabs(EdgeEntry.FirstUvLo.U - UvLo.U) + std::fabs(EdgeEntry.FirstUvLo.V - UvLo.V);
                        const float JumpHi = std::fabs(EdgeEntry.FirstUvHi.U - UvHi.U) + std::fabs(EdgeEntry.FirstUvHi.V - UvHi.V);
                        if (EdgeEntry.FirstMat != Tri.MaterialOrdinal || std::max(JumpLo, JumpHi) > 2.0e-3f)
                        {
                            EdgeEntry.SeamDetected = true;
                        }
                    }
                }
            }
        }

        for (std::size_t ClusterIdx = 0u; ClusterIdx < PyramidAsset->Clusters.size(); ++ClusterIdx)
        {
            const auto&    Cluster      = PyramidAsset->Clusters[ClusterIdx];
            const uint32_t ClampedLevel = std::min(7u, static_cast<uint32_t>(Cluster.HierarchyLevel));
            if (ClampedLevel != Level)
            {
                continue;
            }

            for (uint32_t TriOff = 0u; TriOff < Cluster.TriangleCount; ++TriOff)
            {
                const uint32_t TriGlobalIdx = Cluster.TriangleStartOffset + TriOff;
                if (TriGlobalIdx >= PyramidAsset->Triangles.size())
                {
                    break;
                }
                const auto& Tri = PyramidAsset->Triangles[TriGlobalIdx];
                if (Tri.VertexIndex0 >= PyramidAsset->Positions.size() ||
                    Tri.VertexIndex1 >= PyramidAsset->Positions.size() ||
                    Tri.VertexIndex2 >= PyramidAsset->Positions.size())
                {
                    continue;
                }
                const Mathematics::Axis3D P0 = PyramidAsset->Positions[Tri.VertexIndex0];
                const Mathematics::Axis3D P1 = PyramidAsset->Positions[Tri.VertexIndex1];
                const Mathematics::Axis3D P2 = PyramidAsset->Positions[Tri.VertexIndex2];

                BMin.X = std::min({ BMin.X, P0.X, P1.X, P2.X });
                BMin.Y = std::min({ BMin.Y, P0.Y, P1.Y, P2.Y });
                BMin.Z = std::min({ BMin.Z, P0.Z, P1.Z, P2.Z });
                BMax.X = std::max({ BMax.X, P0.X, P1.X, P2.X });
                BMax.Y = std::max({ BMax.Y, P0.Y, P1.Y, P2.Y });
                BMax.Z = std::max({ BMax.Z, P0.Z, P1.Z, P2.Z });

                uint32_t SeamMask = 0u;
                const uint32_t V[3] = { Tri.VertexIndex0, Tri.VertexIndex1, Tri.VertexIndex2 };
                for (uint32_t K = 0u; K < 3u; ++K)
                {
                    const auto EdgeIt = LevelEdges.find(EncodeEdgeKey(V[K], V[(K + 1u) % 3u]));
                    if (EdgeIt != LevelEdges.end() && (EdgeIt->second.UseCount == 1u || EdgeIt->second.SeamDetected))
                    {
                        SeamMask |= (1u << K);
                    }
                }

                LocalTriangleNaniteAux Aux {};
                Aux.GroupOrdinal    = Cluster.EnclosingGroupOrdinal;
                Aux.SeamEdgeMask    = SeamMask;
                Aux.SelfErrorMeters = std::max(0.0f, Cluster.FinerSelfErrorMeters);
                PackNaniteTriangleUvsToFloats(Tri.CornerUV0, Tri.CornerUV1, Tri.CornerUV2, Aux.PackedUvWordA, Aux.PackedUvWordB);

                SpatialAcceleration::RayTrianglePrimitive Prim {};
                Prim.Corner0          = P0;
                Prim.Edge01           = P1 - P0;
                Prim.Edge02           = P2 - P0;
                Prim.SourceFaceIndex  = static_cast<uint32_t>(LocalAux.size());
                Prim.MaterialOrdinal  = Tri.MaterialOrdinal;
                Prim.OpaqueMask       = 1u;
                Prim.PrimitiveOrdinal = static_cast<uint32_t>(ClusterIdx);
                LocalPrims.push_back(Prim);
                LocalAux.push_back(Aux);

                SpatialAcceleration::TriangleSmoothNormals Smooth {};
                Smooth.Normal0 = GeometrySpace::UnpackOctahedralDirection32(Tri.PackedNormal0);
                Smooth.Normal1 = GeometrySpace::UnpackOctahedralDirection32(Tri.PackedNormal1);
                Smooth.Normal2 = GeometrySpace::UnpackOctahedralDirection32(Tri.PackedNormal2);
                LocalNormals.push_back(Smooth);
            }
        }

        if (LocalPrims.empty())
        {
            continue;
        }

        Subtree.LocalBoundsMin = { BMin.X - 1.0e-5f, BMin.Y - 1.0e-5f, BMin.Z - 1.0e-5f };
        Subtree.LocalBoundsMax = { BMax.X + 1.0e-5f, BMax.Y + 1.0e-5f, BMax.Z + 1.0e-5f };
        if (!Subtree.LocalBvh.BuildFromTrianglePrimitivesWithNormals(LocalPrims, LocalNormals) ||
            Subtree.LocalBvh.WideEntries.empty())
        {
            continue;
        }

        const std::size_t TriCount   = Subtree.LocalBvh.Primitives.size();
        const bool        HasNormals = (Subtree.LocalBvh.PrimitiveNormals.size() == TriCount);
        Subtree.TriangleCount = static_cast<uint32_t>(TriCount);
        Subtree.TriLocalClusterIndices.resize(TriCount);
        Subtree.LocalShadedTriBytes.resize(TriCount * sizeof(GpuShadedTriangle96));
        auto* OutTris = reinterpret_cast<GpuShadedTriangle96*>(Subtree.LocalShadedTriBytes.data());

        for (std::size_t Idx = 0u; Idx < TriCount; ++Idx)
        {
            const auto& Prim = Subtree.LocalBvh.Primitives[Idx];
            Subtree.TriLocalClusterIndices[Idx] = Prim.PrimitiveOrdinal;
            const LocalTriangleNaniteAux Aux = (Prim.SourceFaceIndex < LocalAux.size())
                ? LocalAux[Prim.SourceFaceIndex]
                : LocalTriangleNaniteAux{};

            const Mathematics::Axis3D N0 = HasNormals
                ? Subtree.LocalBvh.PrimitiveNormals[Idx].Normal0
                : Mathematics::NormalizeAxis(Mathematics::EvaluateCross(Prim.Edge01, Prim.Edge02), { 0.0f, 0.0f, 1.0f });
            const Mathematics::Axis3D N1 = HasNormals ? Subtree.LocalBvh.PrimitiveNormals[Idx].Normal1 : N0;
            const Mathematics::Axis3D N2 = HasNormals ? Subtree.LocalBvh.PrimitiveNormals[Idx].Normal2 : N0;

            GpuShadedTriangle96 OutTri {};
            OutTri.Corner0Pad[0]  = Prim.Corner0.X;
            OutTri.Corner0Pad[1]  = Prim.Corner0.Y;
            OutTri.Corner0Pad[2]  = Prim.Corner0.Z;
            OutTri.Corner0Pad[3]  = PackNaniteTriangleMetaWord(Level, MaxLevelIndex, Aux.SeamEdgeMask, Aux.GroupOrdinal);
            OutTri.Edge01Pad[0]   = Prim.Edge01.X;
            OutTri.Edge01Pad[1]   = Prim.Edge01.Y;
            OutTri.Edge01Pad[2]   = Prim.Edge01.Z;
            OutTri.Edge01Pad[3]   = static_cast<float>(Prim.PrimitiveOrdinal);
            OutTri.Edge02Pad[0]   = Prim.Edge02.X;
            OutTri.Edge02Pad[1]   = Prim.Edge02.Y;
            OutTri.Edge02Pad[2]   = Prim.Edge02.Z;
            OutTri.Edge02Pad[3]   = Aux.SelfErrorMeters;
            OutTri.Normal0Pad[0]  = N0.X;
            OutTri.Normal0Pad[1]  = N0.Y;
            OutTri.Normal0Pad[2]  = N0.Z;
            OutTri.Normal0Pad[3]  = Aux.PackedUvWordA;
            OutTri.Normal1Pad[0]  = N1.X;
            OutTri.Normal1Pad[1]  = N1.Y;
            OutTri.Normal1Pad[2]  = N1.Z;
            OutTri.Normal1Pad[3]  = Aux.PackedUvWordB;
            OutTri.Normal2Slot[0] = N2.X;
            OutTri.Normal2Slot[1] = N2.Y;
            OutTri.Normal2Slot[2] = N2.Z;
            OutTri.Normal2Slot[3] = static_cast<float>(Prim.MaterialOrdinal);
            OutTris[Idx]          = OutTri;
        }

        // Sub-split any mixed-cluster leaf (2..4 tris straddling a cluster boundary) into 1-tri lanes
        // inside a child WideTreeEntry so 100% of leaves are cluster-pure with zero per-triangle bit checks.
        const std::size_t OrigNodeCount = Subtree.LocalBvh.WideEntries.size();
        for (std::size_t NodeIdx = 0u; NodeIdx < OrigNodeCount; ++NodeIdx)
        {
            for (uint32_t Lane = 0u; Lane < 4u; ++Lane)
            {
                const uint32_t Ref = Subtree.LocalBvh.WideEntries[NodeIdx].BranchReference[Lane];
                const uint32_t Cnt = Subtree.LocalBvh.WideEntries[NodeIdx].BranchPrimitiveCount[Lane];
                if (Ref == SpatialAcceleration::EmptyBranchReference || Cnt <= 1u || Cnt > 4u)
                {
                    continue;
                }
                const uint32_t Start = Ref & 0x7FFFFFFFu;
                if (Start + Cnt > TriCount)
                {
                    continue;
                }
                const uint32_t FirstClust = Subtree.TriLocalClusterIndices[Start];
                bool MixedLeaf = false;
                for (uint32_t P = 1u; P < Cnt; ++P)
                {
                    if (Subtree.TriLocalClusterIndices[Start + P] != FirstClust)
                    {
                        MixedLeaf = true;
                        break;
                    }
                }
                if (!MixedLeaf)
                {
                    continue;
                }

                SpatialAcceleration::WideTreeEntry SplitChild {};
                for (uint32_t SubLane = 0u; SubLane < 4u; ++SubLane)
                {
                    if (SubLane < Cnt)
                    {
                        const uint32_t TriIdx = Start + SubLane;
                        const auto&    Prim   = Subtree.LocalBvh.Primitives[TriIdx];
                        const Mathematics::Axis3D P0 = Prim.Corner0;
                        const Mathematics::Axis3D P1 = P0 + Prim.Edge01;
                        const Mathematics::Axis3D P2 = P0 + Prim.Edge02;
                        SplitChild.BranchBoundsMinX[SubLane]     = std::min({ P0.X, P1.X, P2.X }) - 1.0e-6f;
                        SplitChild.BranchBoundsMaxX[SubLane]     = std::max({ P0.X, P1.X, P2.X }) + 1.0e-6f;
                        SplitChild.BranchBoundsMinY[SubLane]     = std::min({ P0.Y, P1.Y, P2.Y }) - 1.0e-6f;
                        SplitChild.BranchBoundsMaxY[SubLane]     = std::max({ P0.Y, P1.Y, P2.Y }) + 1.0e-6f;
                        SplitChild.BranchBoundsMinZ[SubLane]     = std::min({ P0.Z, P1.Z, P2.Z }) - 1.0e-6f;
                        SplitChild.BranchBoundsMaxZ[SubLane]     = std::max({ P0.Z, P1.Z, P2.Z }) + 1.0e-6f;
                        SplitChild.BranchReference[SubLane]      = SpatialAcceleration::WideLeafReferenceMask | TriIdx;
                        SplitChild.BranchPrimitiveCount[SubLane] = 1u;
                    }
                    else
                    {
                        SplitChild.BranchBoundsMinX[SubLane]     =  1.0e30f;
                        SplitChild.BranchBoundsMaxX[SubLane]     = -1.0e30f;
                        SplitChild.BranchBoundsMinY[SubLane]     =  1.0e30f;
                        SplitChild.BranchBoundsMaxY[SubLane]     = -1.0e30f;
                        SplitChild.BranchBoundsMinZ[SubLane]     =  1.0e30f;
                        SplitChild.BranchBoundsMaxZ[SubLane]     = -1.0e30f;
                        SplitChild.BranchReference[SubLane]      = SpatialAcceleration::EmptyBranchReference;
                        SplitChild.BranchPrimitiveCount[SubLane] = 0u;
                    }
                }
                const uint32_t ChildIdx = static_cast<uint32_t>(Subtree.LocalBvh.WideEntries.size());
                Subtree.LocalBvh.WideEntries.push_back(SplitChild);
                Subtree.LocalBvh.WideEntries[NodeIdx].BranchReference[Lane]      = ChildIdx;
                Subtree.LocalBvh.WideEntries[NodeIdx].BranchPrimitiveCount[Lane] = 0u;
            }
        }

        // Annotate ONLY the highest transition lane entering each single-cluster subtree (internal or leaf)
        // so rays test ActiveClusterBitmask at most once per homogeneous branch and zero times below it.
        const std::size_t NodeCount = Subtree.LocalBvh.WideEntries.size();
        Subtree.TransitionLaneClusterGate.assign(
            NodeCount,
            std::array<uint32_t, 4u>{ UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX });
        constexpr uint32_t kEmptySubtree = UINT32_MAX - 1u;
        constexpr uint32_t kMixedSubtree = UINT32_MAX;
        std::vector<uint8_t>                   EvalState(NodeCount, 0u);
        std::vector<uint32_t>                  NodeMemo(NodeCount, kMixedSubtree);
        std::vector<std::array<uint32_t, 4u>>  LaneMemo(
            NodeCount,
            std::array<uint32_t, 4u>{ kEmptySubtree, kEmptySubtree, kEmptySubtree, kEmptySubtree });

        auto EvalHomogeneousNode = [&](auto& Self, uint32_t NodeIdx) -> uint32_t
        {
            if (NodeIdx >= NodeCount)
            {
                return kEmptySubtree;
            }
            if (EvalState[NodeIdx] == 2u)
            {
                return NodeMemo[NodeIdx];
            }
            if (EvalState[NodeIdx] == 1u)
            {
                return kMixedSubtree;
            }
            EvalState[NodeIdx] = 1u;

            const auto& Entry       = Subtree.LocalBvh.WideEntries[NodeIdx];
            uint32_t    CommonClust = kEmptySubtree;
            for (uint32_t Lane = 0u; Lane < 4u; ++Lane)
            {
                const uint32_t Ref = Entry.BranchReference[Lane];
                const uint32_t Cnt = Entry.BranchPrimitiveCount[Lane];
                if (Ref == SpatialAcceleration::EmptyBranchReference)
                {
                    continue;
                }

                uint32_t LaneClust = kEmptySubtree;
                if (Cnt > 0u)
                {
                    const uint32_t Start = Ref & 0x7FFFFFFFu;
                    if (Start < TriCount)
                    {
                        LaneClust = Subtree.TriLocalClusterIndices[Start];
                    }
                }
                else
                {
                    LaneClust = Self(Self, Ref);
                }
                LaneMemo[NodeIdx][Lane] = LaneClust;

                if (LaneClust == kEmptySubtree)
                {
                    continue;
                }
                if (CommonClust == kEmptySubtree)
                {
                    CommonClust = LaneClust;
                }
                else if (CommonClust != LaneClust)
                {
                    CommonClust = kMixedSubtree;
                }
            }

            EvalState[NodeIdx] = 2u;
            NodeMemo[NodeIdx]  = CommonClust;
            return CommonClust;
        };
        (void)EvalHomogeneousNode(EvalHomogeneousNode, 0u);

        for (std::size_t NodeIdx = 0u; NodeIdx < NodeCount; ++NodeIdx)
        {
            if (NodeMemo[NodeIdx] != kMixedSubtree)
            {
                continue;
            }
            for (uint32_t Lane = 0u; Lane < 4u; ++Lane)
            {
                const uint32_t LaneClust = LaneMemo[NodeIdx][Lane];
                if (LaneClust < kEmptySubtree)
                {
                    Subtree.TransitionLaneClusterGate[NodeIdx][Lane] = LaneClust;
                }
            }
        }
    }

    for (auto& Existing : AssetClusterTreeCache)
    {
        if (Existing.PyramidAsset == PyramidAsset)
        {
            Existing = std::move(Built);
            return Existing;
        }
    }
    AssetClusterTreeCache.push_back(std::move(Built));
    return AssetClusterTreeCache.back();
}

void VulkanWorldRenderSequence::PropagateTopBranchGateBits(
    std::vector<uint32_t>& InOutMaskWords) const noexcept
{
    for (const TopBranchGateRule& Rule : TopBranchGateRules)
    {
        bool AnyChildActive = false;
        for (uint32_t K = 0u; K < 4u; ++K)
        {
            const uint32_t ChildOrd = Rule.ChildOrdinals[K];
            if (ChildOrd == UINT32_MAX)
            {
                continue;
            }
            const std::size_t WordIdx = static_cast<std::size_t>(ChildOrd >> 5u);
            if (WordIdx < InOutMaskWords.size() &&
                ((InOutMaskWords[WordIdx] >> (ChildOrd & 31u)) & 1u) != 0u)
            {
                AnyChildActive = true;
                break;
            }
        }
        if (AnyChildActive)
        {
            const std::size_t DstWord = static_cast<std::size_t>(Rule.GateOrdinal >> 5u);
            if (DstWord < InOutMaskWords.size())
            {
                InOutMaskWords[DstWord] |= (1u << (Rule.GateOrdinal & 31u));
            }
        }
    }
}

uint64_t VulkanWorldRenderSequence::ComputeResidentClusterTransformSignature(
    const WorldSceneSpecification& Scene) const noexcept
{
    uint64_t Sig = Frontier::Constants::Fnv1a64OffsetBasis;
    auto Mix = [&Sig](uint64_t Value) noexcept
    {
        Sig = (Sig ^ Value) * Frontier::Constants::Fnv1a64Prime;
    };
    Mix(static_cast<uint64_t>(Scene.ClusterInstances.size()));
    for (uint32_t InstIdx = 0u; InstIdx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++InstIdx)
    {
        const RigidClusterInstance& Inst = Scene.ClusterInstances[InstIdx];
        if (Inst.TransparentGlass || Inst.UniformScale <= 1.0e-4f)
        {
            Mix(0x9E3779B97F4A7C15ull ^ InstIdx);
            continue;
        }
        const float ScaleU = std::max(1.0e-4f, Inst.UniformScale);
        const float ScaleX = (Inst.NonUniformScale.X > 1.0e-4f) ? Inst.NonUniformScale.X : ScaleU;
        const float ScaleY = (Inst.NonUniformScale.Y > 1.0e-4f) ? Inst.NonUniformScale.Y : ScaleU;
        const float ScaleZ = (Inst.NonUniformScale.Z > 1.0e-4f) ? Inst.NonUniformScale.Z : ScaleU;
        Mix(InstIdx + 1u);
        Mix(reinterpret_cast<uintptr_t>(Inst.PyramidAsset));
        Mix(Inst.PyramidAsset != nullptr ? static_cast<uint64_t>(Inst.PyramidAsset->Clusters.size()) : 0ull);
        Mix(static_cast<uint64_t>(Inst.MaterialSlot));
        Mix(Inst.VisibilityEnabled ? 1u : 0u);
        Mix(Inst.CastShadows ? 1u : 0u);
        Mix(static_cast<uint64_t>(std::lround(Inst.RotationXDegrees * 100.0f)));
        Mix(static_cast<uint64_t>(std::lround(Inst.RotationYDegrees * 100.0f)));
        Mix(static_cast<uint64_t>(std::lround(Inst.RotationZDegrees * 100.0f)));
        Mix(static_cast<uint64_t>(std::lround(ScaleX * 1000.0f)));
        Mix(static_cast<uint64_t>(std::lround(ScaleY * 1000.0f)));
        Mix(static_cast<uint64_t>(std::lround(ScaleZ * 1000.0f)));
        Mix(static_cast<uint64_t>(std::lround(Inst.WorldTranslation.X * 1000.0f)));
        Mix(static_cast<uint64_t>(std::lround(Inst.WorldTranslation.Y * 1000.0f)));
        Mix(static_cast<uint64_t>(std::lround(Inst.WorldTranslation.Z * 1000.0f)));
    }
    return Sig;
}

uint64_t VulkanWorldRenderSequence::ComputeResidentClusterTopologySignature(
    const WorldSceneSpecification& Scene) const noexcept
{
    uint64_t Sig = Frontier::Constants::Fnv1a64OffsetBasis;
    auto Mix = [&](uint64_t V) noexcept
    {
        Sig ^= V;
        Sig *= Frontier::Constants::Fnv1a64Prime;
    };
    Mix(static_cast<uint64_t>(Scene.ClusterInstances.size()));
    for (uint32_t InstIdx = 0u; InstIdx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++InstIdx)
    {
        const RigidClusterInstance& Inst = Scene.ClusterInstances[InstIdx];
        if (Inst.TransparentGlass || Inst.UniformScale <= 1.0e-4f)
        {
            continue;
        }
        Mix(InstIdx + 1u);
        Mix(reinterpret_cast<uintptr_t>(Inst.PyramidAsset));
        Mix(Inst.PyramidAsset != nullptr ? static_cast<uint64_t>(Inst.PyramidAsset->Clusters.size()) : 0ull);
        Mix(Inst.PyramidAsset != nullptr ? static_cast<uint64_t>(Inst.PyramidAsset->Triangles.size()) : 0ull);
    }
    return Sig;
}

bool VulkanWorldRenderSequence::AssembleResidentClusterSceneBvh(
    const WorldSceneSpecification& Scene,
    bool                           ForceReassemble)
{
    if (Scene.ClusterInstances.empty())
    {
        return false;
    }

    uint32_t ActiveOpaqueInstanceCount = 0u;
    for (const RigidClusterInstance& Inst : Scene.ClusterInstances)
    {
        if (Inst.TransparentGlass || Inst.UniformScale <= 1.0e-4f)
        {
            continue;
        }
        if (Inst.PyramidAsset == nullptr || Inst.PyramidAsset->Clusters.empty())
        {
            return false;
        }
        ++ActiveOpaqueInstanceCount;
    }

    const uint64_t TransformSig = ComputeResidentClusterTransformSignature(Scene);
    const uint64_t TopologySig  = ComputeResidentClusterTopologySignature(Scene);
    if (!ForceReassemble && ResidentClusterBvhActive && TransformSig == CachedResidentTransformSig)
    {
        return true;
    }

    const bool CanAttemptGpuFastTransform =
        ResidentClusterBvhActive &&
        (TopologySig == CachedResidentTopologySig) &&
        (ReservedTopNodeCount > 0u) &&
        (ResidentLocalBvhBuffer.BufferHandle != VK_NULL_HANDLE) &&
        (ResidentLocalTriBuffer.BufferHandle != VK_NULL_HANDLE) &&
        (BvhEntryBuffer.BufferHandle != VK_NULL_HANDLE) &&
        (ShadedTriangleBuffer.BufferHandle != VK_NULL_HANDLE) &&
        (ActiveOpaqueInstanceCount == static_cast<uint32_t>(ResidentClusterInstances.size())) &&
        EnsureInstanceTransformPrograms();

    // Pre-warm per-asset local cluster sub-BVH4 cache (built once per asset across the entire session).
    for (const RigidClusterInstance& Inst : Scene.ClusterInstances)
    {
        if (!Inst.TransparentGlass && Inst.UniformScale > 1.0e-4f && Inst.PyramidAsset != nullptr)
        {
            (void)AcquireAssetClusterHierarchy(Inst.PyramidAsset);
        }
    }

    if (ActiveOpaqueInstanceCount == 0u)
    {
        SpatialAcceleration::WideTreeEntry DummyEntry {};
        for (uint32_t Lane = 0u; Lane < 4u; ++Lane)
        {
            DummyEntry.BranchBoundsMinX[Lane]     =  1.0e30f;
            DummyEntry.BranchBoundsMaxX[Lane]     = -1.0e30f;
            DummyEntry.BranchBoundsMinY[Lane]     =  1.0e30f;
            DummyEntry.BranchBoundsMaxY[Lane]     = -1.0e30f;
            DummyEntry.BranchBoundsMinZ[Lane]     =  1.0e30f;
            DummyEntry.BranchBoundsMaxZ[Lane]     = -1.0e30f;
            DummyEntry.BranchReference[Lane]      = SpatialAcceleration::EmptyBranchReference;
            DummyEntry.BranchPrimitiveCount[Lane] = 0u;
        }
        GpuShadedTriangle96 DummyTri {};
        UploadDualDeviceBuffers(
            BvhEntryBuffer, &DummyEntry, sizeof(DummyEntry), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            ShadedTriangleBuffer, &DummyTri, sizeof(DummyTri), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        UploadedBvhCount         = 0u;
        UploadedTriangleCount    = 0u;
        UploadedClusterSlotCount = 0u;
        ResidentClusterInstances.clear();
        TopBranchGateRules.clear();
        FinestClusterMaskWords.assign(1u, 0u);
        ViewportClusterMaskWords.assign(1u, 0u);
        MaskSliceOffsetBytes = 256ull;
        EnsureBufferCapacity(ActiveClusterMaskBuffer, MaskSliceOffsetBytes * 2ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        if (ActiveClusterMaskBuffer.HostAddress != nullptr)
        {
            std::memset(ActiveClusterMaskBuffer.HostAddress, 0, static_cast<std::size_t>(MaskSliceOffsetBytes * 2ull));
        }
        ResidentFinestTriangleCount = 0u;
        CachedResidentTransformSig  = TransformSig;
        CachedNaniteCutSignature    = 0u;
        ResidentClusterBvhActive    = true;
        ViewportMaskHoldsFinestOnly = true;
        NaniteLodStats.FullTriangleCount = 0u;
        return true;
    }

    struct ClusterWorldBoxRecord
    {
        Mathematics::Axis3D WorldMin              {};
        Mathematics::Axis3D WorldMax              {};
        Mathematics::Axis3D Centroid              {};
        float               HalfArea              = 0.0f;
        uint32_t            HierarchyBucket       = 0u;
        uint32_t            GlobalClusterOrdinal  = 0u;
        uint32_t            SubBvhRelativeNodeOff = 0u;
    };

    auto BuildEulerZyxMatrix = [](
        float RollDeg,
        float PitchDeg,
        float YawDeg,
        float OutR[3][3]) noexcept
    {
        const float Rx = RollDeg  * Constants::DegToRadFloat;
        const float Ry = PitchDeg * Constants::DegToRadFloat;
        const float Rz = YawDeg   * Constants::DegToRadFloat;
        const float Cx = std::cos(Rx), Sx = std::sin(Rx);
        const float Cy = std::cos(Ry), Sy = std::sin(Ry);
        const float Cz = std::cos(Rz), Sz = std::sin(Rz);

        OutR[0][0] = Cz * Cy;
        OutR[0][1] = Cz * Sy * Sx - Sz * Cx;
        OutR[0][2] = Cz * Sy * Cx + Sz * Sx;
        OutR[1][0] = Sz * Cy;
        OutR[1][1] = Sz * Sy * Sx + Cz * Cx;
        OutR[1][2] = Sz * Sy * Cx - Cz * Sx;
        OutR[2][0] = -Sy;
        OutR[2][1] = Cy * Sx;
        OutR[2][2] = Cy * Cx;
    };

    auto TransformAabbWorld = [](
        const Mathematics::Axis3D& LocalMin,
        const Mathematics::Axis3D& LocalMax,
        float                      ScaleX,
        float                      ScaleY,
        float                      ScaleZ,
        const float                R[3][3],
        const Mathematics::Axis3D& Translation,
        Mathematics::Axis3D&       OutMin,
        Mathematics::Axis3D&       OutMax) noexcept
    {
        const float CenterX = 0.5f * (LocalMin.X + LocalMax.X);
        const float CenterY = 0.5f * (LocalMin.Y + LocalMax.Y);
        const float CenterZ = 0.5f * (LocalMin.Z + LocalMax.Z);
        const float ExtentX = std::max(0.0f, 0.5f * std::fabs(LocalMax.X - LocalMin.X));
        const float ExtentY = std::max(0.0f, 0.5f * std::fabs(LocalMax.Y - LocalMin.Y));
        const float ExtentZ = std::max(0.0f, 0.5f * std::fabs(LocalMax.Z - LocalMin.Z));

        const float M00 = R[0][0] * ScaleX, M01 = R[0][1] * ScaleY, M02 = R[0][2] * ScaleZ;
        const float M10 = R[1][0] * ScaleX, M11 = R[1][1] * ScaleY, M12 = R[1][2] * ScaleZ;
        const float M20 = R[2][0] * ScaleX, M21 = R[2][1] * ScaleY, M22 = R[2][2] * ScaleZ;

        const float WcX = Translation.X + M00 * CenterX + M01 * CenterY + M02 * CenterZ;
        const float WcY = Translation.Y + M10 * CenterX + M11 * CenterY + M12 * CenterZ;
        const float WcZ = Translation.Z + M20 * CenterX + M21 * CenterY + M22 * CenterZ;

        const float WeX = std::fabs(M00) * ExtentX + std::fabs(M01) * ExtentY + std::fabs(M02) * ExtentZ;
        const float WeY = std::fabs(M10) * ExtentX + std::fabs(M11) * ExtentY + std::fabs(M12) * ExtentZ;
        const float WeZ = std::fabs(M20) * ExtentX + std::fabs(M21) * ExtentY + std::fabs(M22) * ExtentZ;

        OutMin = { WcX - WeX, WcY - WeY, WcZ - WeZ };
        OutMax = { WcX + WeX, WcY + WeY, WcZ + WeZ };
    };

    const std::vector<ResidentClusterInstanceSpan> PreviousSpans =
        CanAttemptGpuFastTransform ? ResidentClusterInstances : std::vector<ResidentClusterInstanceSpan>{};

    ResidentClusterInstances.clear();
    ResidentClusterInstances.reserve(ActiveOpaqueInstanceCount);

    std::vector<const CachedAssetClusterHierarchy*> InstanceHierarchies(Scene.ClusterInstances.size(), nullptr);
    uint32_t TotalClusterSlots = 0u;
    uint32_t TotalSubBvhNodes  = 0u;
    uint32_t TotalTriangles    = 0u;
    uint32_t FinestTriSum      = 0u;

    for (uint32_t InstIdx = 0u; InstIdx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++InstIdx)
    {
        const RigidClusterInstance& Inst = Scene.ClusterInstances[InstIdx];
        if (Inst.TransparentGlass || Inst.UniformScale <= 1.0e-4f)
        {
            continue;
        }
        const auto& Hierarchy        = AcquireAssetClusterHierarchy(Inst.PyramidAsset);
        InstanceHierarchies[InstIdx] = &Hierarchy;
        const uint32_t ClusterCnt    = static_cast<uint32_t>(Inst.PyramidAsset->Clusters.size());

        ResidentClusterInstanceSpan Span {};
        Span.InstanceIndex             = InstIdx;
        Span.FirstGlobalClusterOrdinal = TotalClusterSlots;
        Span.ClusterCount              = ClusterCnt;
        ResidentClusterInstances.push_back(Span);
        TotalClusterSlots += ClusterCnt;

        for (const auto& Sub : Hierarchy.LevelSubtrees)
        {
            TotalSubBvhNodes += static_cast<uint32_t>(Sub.LocalBvh.WideEntries.size());
            TotalTriangles   += Sub.TriangleCount;
            if (Sub.HierarchyLevel == 0u)
            {
                FinestTriSum += Sub.TriangleCount;
            }
        }
    }

    uint32_t NextLevelGateOrd = TotalClusterSlots;
    for (ResidentClusterInstanceSpan& Span : ResidentClusterInstances)
    {
        const auto& Hierarchy = *InstanceHierarchies[Span.InstanceIndex];
        for (uint32_t Level = 0u; Level < static_cast<uint32_t>(Hierarchy.LevelSubtrees.size()) && Level < 8u; ++Level)
        {
            const auto& Sub = Hierarchy.LevelSubtrees[Level];
            if (Sub.TriangleCount > 0u && !Sub.LocalBvh.WideEntries.empty())
            {
                Span.LevelGateOrdinals[Level] = NextLevelGateOrd++;
            }
        }
    }
    const uint32_t TotalClusterAndLevelSlots = NextLevelGateOrd;

    const std::size_t BaseMaskWords = std::max<std::size_t>(
        1u,
        (static_cast<std::size_t>(TotalClusterAndLevelSlots) + 31u) / 32u);
    FinestClusterMaskWords.assign(BaseMaskWords, 0u);

    std::vector<ClusterWorldBoxRecord> ClusterBoxes {};
    ClusterBoxes.reserve(std::max<uint32_t>(4u, TotalClusterAndLevelSlots - TotalClusterSlots));

    uint32_t RunningSubNodeOff = 0u;
    for (const ResidentClusterInstanceSpan& Span : ResidentClusterInstances)
    {
        const RigidClusterInstance& Inst      = Scene.ClusterInstances[Span.InstanceIndex];
        const auto&                 Hierarchy = *InstanceHierarchies[Span.InstanceIndex];
        const float ScaleU = std::max(1.0e-4f, Inst.UniformScale);
        const float ScaleX = (Inst.NonUniformScale.X > 1.0e-4f) ? Inst.NonUniformScale.X : ScaleU;
        const float ScaleY = (Inst.NonUniformScale.Y > 1.0e-4f) ? Inst.NonUniformScale.Y : ScaleU;
        const float ScaleZ = (Inst.NonUniformScale.Z > 1.0e-4f) ? Inst.NonUniformScale.Z : ScaleU;
        float InstR[3][3] {};
        BuildEulerZyxMatrix(Inst.RotationXDegrees, Inst.RotationYDegrees, Inst.RotationZDegrees, InstR);

        if (Inst.VisibilityEnabled)
        {
            for (uint32_t LocalClusterIdx = 0u; LocalClusterIdx < Span.ClusterCount; ++LocalClusterIdx)
            {
                if (Inst.PyramidAsset->Clusters[LocalClusterIdx].HierarchyLevel == 0u)
                {
                    const uint32_t GlobalOrd = Span.FirstGlobalClusterOrdinal + LocalClusterIdx;
                    FinestClusterMaskWords[GlobalOrd >> 5u] |= (1u << (GlobalOrd & 31u));
                }
            }
            if (Span.LevelGateOrdinals[0u] != UINT32_MAX)
            {
                const uint32_t Gate0 = Span.LevelGateOrdinals[0u];
                FinestClusterMaskWords[Gate0 >> 5u] |= (1u << (Gate0 & 31u));
            }
        }

        for (uint32_t Level = 0u; Level < static_cast<uint32_t>(Hierarchy.LevelSubtrees.size()) && Level < 8u; ++Level)
        {
            const auto&    Sub          = Hierarchy.LevelSubtrees[Level];
            const uint32_t LevelGateOrd = Span.LevelGateOrdinals[Level];
            if (LevelGateOrd == UINT32_MAX || Sub.TriangleCount == 0u || Sub.LocalBvh.WideEntries.empty())
            {
                continue;
            }
            ClusterWorldBoxRecord Rec {};
            TransformAabbWorld(
                Sub.LocalBoundsMin, Sub.LocalBoundsMax,
                ScaleX, ScaleY, ScaleZ, InstR, Inst.WorldTranslation,
                Rec.WorldMin, Rec.WorldMax);
            const float DX = std::max(0.0f, Rec.WorldMax.X - Rec.WorldMin.X);
            const float DY = std::max(0.0f, Rec.WorldMax.Y - Rec.WorldMin.Y);
            const float DZ = std::max(0.0f, Rec.WorldMax.Z - Rec.WorldMin.Z);
            Rec.Centroid              = (Rec.WorldMin + Rec.WorldMax) * 0.5f;
            Rec.HalfArea              = DX * DY + DY * DZ + DZ * DX;
            Rec.HierarchyBucket       = std::min(3u, Level);
            Rec.GlobalClusterOrdinal  = LevelGateOrd;
            Rec.SubBvhRelativeNodeOff = RunningSubNodeOff;
            ClusterBoxes.push_back(Rec);
            RunningSubNodeOff += static_cast<uint32_t>(Sub.LocalBvh.WideEntries.size());
        }
    }

    auto MakeEmptyWideNode = []() noexcept -> SpatialAcceleration::WideTreeEntry
    {
        SpatialAcceleration::WideTreeEntry Node {};
        for (uint32_t Lane = 0u; Lane < 4u; ++Lane)
        {
            Node.BranchBoundsMinX[Lane]     =  1.0e30f;
            Node.BranchBoundsMaxX[Lane]     = -1.0e30f;
            Node.BranchBoundsMinY[Lane]     =  1.0e30f;
            Node.BranchBoundsMaxY[Lane]     = -1.0e30f;
            Node.BranchBoundsMinZ[Lane]     =  1.0e30f;
            Node.BranchBoundsMaxZ[Lane]     = -1.0e30f;
            Node.BranchReference[Lane]      = SpatialAcceleration::EmptyBranchReference;
            Node.BranchPrimitiveCount[Lane] = 0u;
        }
        return Node;
    };

    TopBranchGateRules.clear();
    TopBranchGateRules.reserve(std::max<std::size_t>(4u, (ClusterBoxes.size() + 2u) / 3u));

    std::vector<SpatialAcceleration::WideTreeEntry> TopNodes {};
    TopNodes.reserve(std::max<std::size_t>(1u, (ClusterBoxes.size() + 2u) / 3u));
    uint32_t NextGateOrdinal = TotalClusterAndLevelSlots;

    auto BoxHalfArea = [](const Mathematics::Axis3D& BMin, const Mathematics::Axis3D& BMax) noexcept -> float
    {
        const float DX = std::max(0.0f, BMax.X - BMin.X);
        const float DY = std::max(0.0f, BMax.Y - BMin.Y);
        const float DZ = std::max(0.0f, BMax.Z - BMin.Z);
        return DX * DY + DY * DZ + DZ * DX;
    };

    auto PartitionRangeSah = [&](std::size_t Begin, std::size_t End) -> std::size_t
    {
        const std::size_t Count = End - Begin;
        if (Count <= 1u)
        {
            return Begin;
        }
        Mathematics::Axis3D CMin = ClusterBoxes[Begin].Centroid;
        Mathematics::Axis3D CMax = ClusterBoxes[Begin].Centroid;
        for (std::size_t I = Begin + 1u; I < End; ++I)
        {
            CMin.X = std::min(CMin.X, ClusterBoxes[I].Centroid.X);
            CMin.Y = std::min(CMin.Y, ClusterBoxes[I].Centroid.Y);
            CMin.Z = std::min(CMin.Z, ClusterBoxes[I].Centroid.Z);
            CMax.X = std::max(CMax.X, ClusterBoxes[I].Centroid.X);
            CMax.Y = std::max(CMax.Y, ClusterBoxes[I].Centroid.Y);
            CMax.Z = std::max(CMax.Z, ClusterBoxes[I].Centroid.Z);
        }

        constexpr uint32_t kNumBins = 12u;
        int   BestAxis     = -1;
        float BestSplitPos = 0.0f;
        float BestCost     = 1.0e30f;

        for (int Axis = 0; Axis < 3; ++Axis)
        {
            const float AxisMin  = (Axis == 0) ? CMin.X : ((Axis == 1) ? CMin.Y : CMin.Z);
            const float AxisMax  = (Axis == 0) ? CMax.X : ((Axis == 1) ? CMax.Y : CMax.Z);
            const float AxisSpan = AxisMax - AxisMin;
            if (AxisSpan < 1.0e-5f)
            {
                continue;
            }

            struct SahBin
            {
                Mathematics::Axis3D BMin  {  1.0e30f,  1.0e30f,  1.0e30f };
                Mathematics::Axis3D BMax  { -1.0e30f, -1.0e30f, -1.0e30f };
                uint32_t            Count = 0u;
            };
            std::array<SahBin, kNumBins> Bins {};
            const float Scale = static_cast<float>(kNumBins) / AxisSpan;

            for (std::size_t I = Begin; I < End; ++I)
            {
                const float CVal = (Axis == 0) ? ClusterBoxes[I].Centroid.X
                                 : ((Axis == 1) ? ClusterBoxes[I].Centroid.Y : ClusterBoxes[I].Centroid.Z);
                const uint32_t BinIdx = std::min<uint32_t>(
                    kNumBins - 1u,
                    static_cast<uint32_t>(std::max(0.0f, (CVal - AxisMin) * Scale)));
                auto& Bin = Bins[BinIdx];
                Bin.BMin.X = std::min(Bin.BMin.X, ClusterBoxes[I].WorldMin.X);
                Bin.BMin.Y = std::min(Bin.BMin.Y, ClusterBoxes[I].WorldMin.Y);
                Bin.BMin.Z = std::min(Bin.BMin.Z, ClusterBoxes[I].WorldMin.Z);
                Bin.BMax.X = std::max(Bin.BMax.X, ClusterBoxes[I].WorldMax.X);
                Bin.BMax.Y = std::max(Bin.BMax.Y, ClusterBoxes[I].WorldMax.Y);
                Bin.BMax.Z = std::max(Bin.BMax.Z, ClusterBoxes[I].WorldMax.Z);
                Bin.Count += 1u;
            }

            std::array<float, kNumBins - 1u>    RightArea {};
            std::array<uint32_t, kNumBins - 1u> RightCount {};
            Mathematics::Axis3D RMin {  1.0e30f,  1.0e30f,  1.0e30f };
            Mathematics::Axis3D RMax { -1.0e30f, -1.0e30f, -1.0e30f };
            uint32_t RCnt = 0u;
            for (int B = static_cast<int>(kNumBins) - 1; B >= 1; --B)
            {
                if (Bins[static_cast<std::size_t>(B)].Count > 0u)
                {
                    const auto& Src = Bins[static_cast<std::size_t>(B)];
                    RMin.X = std::min(RMin.X, Src.BMin.X);
                    RMin.Y = std::min(RMin.Y, Src.BMin.Y);
                    RMin.Z = std::min(RMin.Z, Src.BMin.Z);
                    RMax.X = std::max(RMax.X, Src.BMax.X);
                    RMax.Y = std::max(RMax.Y, Src.BMax.Y);
                    RMax.Z = std::max(RMax.Z, Src.BMax.Z);
                    RCnt  += Src.Count;
                }
                RightArea[static_cast<std::size_t>(B - 1)]  = (RCnt > 0u) ? BoxHalfArea(RMin, RMax) : 0.0f;
                RightCount[static_cast<std::size_t>(B - 1)] = RCnt;
            }

            Mathematics::Axis3D LMin {  1.0e30f,  1.0e30f,  1.0e30f };
            Mathematics::Axis3D LMax { -1.0e30f, -1.0e30f, -1.0e30f };
            uint32_t LCnt = 0u;
            for (uint32_t B = 0u; B + 1u < kNumBins; ++B)
            {
                if (Bins[B].Count > 0u)
                {
                    LMin.X = std::min(LMin.X, Bins[B].BMin.X);
                    LMin.Y = std::min(LMin.Y, Bins[B].BMin.Y);
                    LMin.Z = std::min(LMin.Z, Bins[B].BMin.Z);
                    LMax.X = std::max(LMax.X, Bins[B].BMax.X);
                    LMax.Y = std::max(LMax.Y, Bins[B].BMax.Y);
                    LMax.Z = std::max(LMax.Z, Bins[B].BMax.Z);
                    LCnt  += Bins[B].Count;
                }
                if (LCnt == 0u || RightCount[B] == 0u)
                {
                    continue;
                }
                const float Cost = static_cast<float>(LCnt) * BoxHalfArea(LMin, LMax) +
                                   static_cast<float>(RightCount[B]) * RightArea[B];
                if (Cost < BestCost)
                {
                    BestCost     = Cost;
                    BestAxis     = Axis;
                    BestSplitPos = AxisMin + AxisSpan * (static_cast<float>(B + 1u) / static_cast<float>(kNumBins));
                }
            }
        }

        if (BestAxis >= 0)
        {
            auto SplitIter = std::partition(
                ClusterBoxes.begin() + static_cast<std::ptrdiff_t>(Begin),
                ClusterBoxes.begin() + static_cast<std::ptrdiff_t>(End),
                [BestAxis, BestSplitPos](const ClusterWorldBoxRecord& Rec) noexcept
                {
                    const float CVal = (BestAxis == 0) ? Rec.Centroid.X
                                     : ((BestAxis == 1) ? Rec.Centroid.Y : Rec.Centroid.Z);
                    return CVal < BestSplitPos;
                });
            const std::size_t Mid = static_cast<std::size_t>(SplitIter - ClusterBoxes.begin());
            if (Mid > Begin && Mid < End)
            {
                return Mid;
            }
        }

        const std::size_t Mid = Begin + Count / 2u;
        std::nth_element(
            ClusterBoxes.begin() + static_cast<std::ptrdiff_t>(Begin),
            ClusterBoxes.begin() + static_cast<std::ptrdiff_t>(Mid),
            ClusterBoxes.begin() + static_cast<std::ptrdiff_t>(End),
            [](const ClusterWorldBoxRecord& A, const ClusterWorldBoxRecord& B) noexcept
            {
                return A.GlobalClusterOrdinal < B.GlobalClusterOrdinal;
            });
        return Mid;
    };

    auto BuildTopNode = [&](auto& Self, std::size_t Begin, std::size_t End) -> std::pair<uint32_t, uint32_t>
    {
        const uint32_t NodeIdx   = static_cast<uint32_t>(TopNodes.size());
        const uint32_t MyGateOrd = NextGateOrdinal++;
        TopNodes.push_back(MakeEmptyWideNode());
        TopBranchGateRule MyRule {};
        MyRule.GateOrdinal = MyGateOrd;

        const std::size_t Count = End - Begin;
        if (Count == 0u)
        {
            TopBranchGateRules.push_back(MyRule);
            return { NodeIdx, MyGateOrd };
        }
        if (Count <= 4u)
        {
            for (std::size_t Lane = 0u; Lane < Count; ++Lane)
            {
                const auto& Rec = ClusterBoxes[Begin + Lane];
                auto&       Dst = TopNodes[NodeIdx];
                Dst.BranchBoundsMinX[Lane]     = Rec.WorldMin.X;
                Dst.BranchBoundsMaxX[Lane]     = Rec.WorldMax.X;
                Dst.BranchBoundsMinY[Lane]     = Rec.WorldMin.Y;
                Dst.BranchBoundsMaxY[Lane]     = Rec.WorldMax.Y;
                Dst.BranchBoundsMinZ[Lane]     = Rec.WorldMin.Z;
                Dst.BranchBoundsMaxZ[Lane]     = Rec.WorldMax.Z;
                Dst.BranchReference[Lane]      = Rec.SubBvhRelativeNodeOff;
                Dst.BranchPrimitiveCount[Lane] = (Rec.GlobalClusterOrdinal + 1u) << 4u;
                MyRule.ChildOrdinals[Lane]     = Rec.GlobalClusterOrdinal;
            }
            TopBranchGateRules.push_back(MyRule);
            return { NodeIdx, MyGateOrd };
        }

        // Isolate extreme surface-area outliers (e.g. a 24 m ground plane sharing centroid (0,0,0) with foreground meshes)
        // into their own dedicated wide lane so foreground cluster AABBs stay razor-tight.
        std::size_t MaxAreaIdx = Begin;
        double      SumArea    = 0.0;
        for (std::size_t I = Begin; I < End; ++I)
        {
            SumArea += static_cast<double>(ClusterBoxes[I].HalfArea);
            if (ClusterBoxes[I].HalfArea > ClusterBoxes[MaxAreaIdx].HalfArea)
            {
                MaxAreaIdx = I;
            }
        }
        const double OtherMeanArea = (SumArea - static_cast<double>(ClusterBoxes[MaxAreaIdx].HalfArea)) /
                                     static_cast<double>(Count - 1u);

        std::array<std::pair<std::size_t, std::size_t>, 4u> SubRanges {};
        uint32_t SubCount = 0u;
        auto PushRange = [&](std::size_t R0, std::size_t R1)
        {
            if (R1 > R0 && SubCount < 4u)
            {
                SubRanges[SubCount++] = { R0, R1 };
            }
        };

        if (static_cast<double>(ClusterBoxes[MaxAreaIdx].HalfArea) > std::max(1.0e-3, OtherMeanArea * 12.0))
        {
            if (MaxAreaIdx != Begin)
            {
                std::swap(ClusterBoxes[Begin], ClusterBoxes[MaxAreaIdx]);
            }
            PushRange(Begin, Begin + 1u);
            const std::size_t RemBegin = Begin + 1u;
            const std::size_t Split1   = PartitionRangeSah(RemBegin, End);
            if ((Split1 - RemBegin) >= (End - Split1) && (Split1 - RemBegin) > 1u)
            {
                const std::size_t Split2 = PartitionRangeSah(RemBegin, Split1);
                PushRange(RemBegin, Split2);
                PushRange(Split2, Split1);
                PushRange(Split1, End);
            }
            else if ((End - Split1) > 1u)
            {
                const std::size_t Split2 = PartitionRangeSah(Split1, End);
                PushRange(RemBegin, Split1);
                PushRange(Split1, Split2);
                PushRange(Split2, End);
            }
            else
            {
                PushRange(RemBegin, Split1);
                PushRange(Split1, End);
            }
        }
        else
        {
            const std::size_t Mid = PartitionRangeSah(Begin, End);
            const std::size_t Q1  = (Mid - Begin > 1u) ? PartitionRangeSah(Begin, Mid) : Begin;
            const std::size_t Q3  = (End - Mid > 1u) ? PartitionRangeSah(Mid, End) : Mid;
            if (Mid - Begin > 1u)
            {
                PushRange(Begin, Q1);
                PushRange(Q1, Mid);
            }
            else
            {
                PushRange(Begin, Mid);
            }
            if (End - Mid > 1u)
            {
                PushRange(Mid, Q3);
                PushRange(Q3, End);
            }
            else
            {
                PushRange(Mid, End);
            }
        }

        for (uint32_t Lane = 0u; Lane < SubCount; ++Lane)
        {
            const auto [R0, R1] = SubRanges[Lane];
            if (R1 - R0 == 1u)
            {
                const auto& Rec = ClusterBoxes[R0];
                auto&       Dst = TopNodes[NodeIdx];
                Dst.BranchBoundsMinX[Lane]     = Rec.WorldMin.X;
                Dst.BranchBoundsMaxX[Lane]     = Rec.WorldMax.X;
                Dst.BranchBoundsMinY[Lane]     = Rec.WorldMin.Y;
                Dst.BranchBoundsMaxY[Lane]     = Rec.WorldMax.Y;
                Dst.BranchBoundsMinZ[Lane]     = Rec.WorldMin.Z;
                Dst.BranchBoundsMaxZ[Lane]     = Rec.WorldMax.Z;
                Dst.BranchReference[Lane]      = Rec.SubBvhRelativeNodeOff;
                Dst.BranchPrimitiveCount[Lane] = (Rec.GlobalClusterOrdinal + 1u) << 4u;
                MyRule.ChildOrdinals[Lane]     = Rec.GlobalClusterOrdinal;
            }
            else
            {
                Mathematics::Axis3D UMin = ClusterBoxes[R0].WorldMin;
                Mathematics::Axis3D UMax = ClusterBoxes[R0].WorldMax;
                for (std::size_t I = R0 + 1u; I < R1; ++I)
                {
                    UMin.X = std::min(UMin.X, ClusterBoxes[I].WorldMin.X);
                    UMin.Y = std::min(UMin.Y, ClusterBoxes[I].WorldMin.Y);
                    UMin.Z = std::min(UMin.Z, ClusterBoxes[I].WorldMin.Z);
                    UMax.X = std::max(UMax.X, ClusterBoxes[I].WorldMax.X);
                    UMax.Y = std::max(UMax.Y, ClusterBoxes[I].WorldMax.Y);
                    UMax.Z = std::max(UMax.Z, ClusterBoxes[I].WorldMax.Z);
                }
                const auto [ChildNodeIdx, ChildGateOrd] = Self(Self, R0, R1);
                auto& Dst = TopNodes[NodeIdx];
                Dst.BranchBoundsMinX[Lane]     = UMin.X;
                Dst.BranchBoundsMaxX[Lane]     = UMax.X;
                Dst.BranchBoundsMinY[Lane]     = UMin.Y;
                Dst.BranchBoundsMaxY[Lane]     = UMax.Y;
                Dst.BranchBoundsMinZ[Lane]     = UMin.Z;
                Dst.BranchBoundsMaxZ[Lane]     = UMax.Z;
                Dst.BranchReference[Lane]      = ChildNodeIdx;
                Dst.BranchPrimitiveCount[Lane] = (ChildGateOrd + 1u) << 4u;
                MyRule.ChildOrdinals[Lane]     = ChildGateOrd;
            }
        }

        TopBranchGateRules.push_back(MyRule);
        return { NodeIdx, MyGateOrd };
    };

    // Group clusters at Root Node 0 by LOD level bucket (0 = L0, 1 = L1, 2 = L2, 3 = L3+)
    // so inactive LOD levels (e.g. L1/L2 during shadow/GDF bake or LOD-off) skip in ONE bit test at depth 0.
    std::stable_sort(
        ClusterBoxes.begin(),
        ClusterBoxes.end(),
        [](const ClusterWorldBoxRecord& A, const ClusterWorldBoxRecord& B) noexcept
        {
            return A.HierarchyBucket < B.HierarchyBucket;
        });

    std::array<std::pair<std::size_t, std::size_t>, 4u> LevelRanges {};
    uint32_t LevelRangeCount = 0u;
    {
        std::size_t Cursor = 0u;
        while (Cursor < ClusterBoxes.size() && LevelRangeCount < 4u)
        {
            const uint32_t Bucket = ClusterBoxes[Cursor].HierarchyBucket;
            std::size_t    Next   = Cursor + 1u;
            while (Next < ClusterBoxes.size() && ClusterBoxes[Next].HierarchyBucket == Bucket)
            {
                ++Next;
            }
            LevelRanges[LevelRangeCount++] = { Cursor, Next };
            Cursor = Next;
        }
    }

    if (ClusterBoxes.size() <= 4u || LevelRangeCount <= 1u)
    {
        (void)BuildTopNode(BuildTopNode, 0u, ClusterBoxes.size());
    }
    else
    {
        TopNodes.push_back(MakeEmptyWideNode()); // Root Node 0
        for (uint32_t Lane = 0u; Lane < LevelRangeCount; ++Lane)
        {
            const auto [R0, R1] = LevelRanges[Lane];
            if (R1 - R0 == 1u)
            {
                const auto& Rec = ClusterBoxes[R0];
                auto&       Dst = TopNodes[0u];
                Dst.BranchBoundsMinX[Lane]     = Rec.WorldMin.X;
                Dst.BranchBoundsMaxX[Lane]     = Rec.WorldMax.X;
                Dst.BranchBoundsMinY[Lane]     = Rec.WorldMin.Y;
                Dst.BranchBoundsMaxY[Lane]     = Rec.WorldMax.Y;
                Dst.BranchBoundsMinZ[Lane]     = Rec.WorldMin.Z;
                Dst.BranchBoundsMaxZ[Lane]     = Rec.WorldMax.Z;
                Dst.BranchReference[Lane]      = Rec.SubBvhRelativeNodeOff;
                Dst.BranchPrimitiveCount[Lane] = (Rec.GlobalClusterOrdinal + 1u) << 4u;
            }
            else
            {
                Mathematics::Axis3D UMin = ClusterBoxes[R0].WorldMin;
                Mathematics::Axis3D UMax = ClusterBoxes[R0].WorldMax;
                for (std::size_t I = R0 + 1u; I < R1; ++I)
                {
                    UMin.X = std::min(UMin.X, ClusterBoxes[I].WorldMin.X);
                    UMin.Y = std::min(UMin.Y, ClusterBoxes[I].WorldMin.Y);
                    UMin.Z = std::min(UMin.Z, ClusterBoxes[I].WorldMin.Z);
                    UMax.X = std::max(UMax.X, ClusterBoxes[I].WorldMax.X);
                    UMax.Y = std::max(UMax.Y, ClusterBoxes[I].WorldMax.Y);
                    UMax.Z = std::max(UMax.Z, ClusterBoxes[I].WorldMax.Z);
                }
                const auto [ChildNodeIdx, ChildGateOrd] = BuildTopNode(BuildTopNode, R0, R1);
                auto& Dst = TopNodes[0u];
                Dst.BranchBoundsMinX[Lane]     = UMin.X;
                Dst.BranchBoundsMaxX[Lane]     = UMax.X;
                Dst.BranchBoundsMinY[Lane]     = UMin.Y;
                Dst.BranchBoundsMaxY[Lane]     = UMax.Y;
                Dst.BranchBoundsMinZ[Lane]     = UMin.Z;
                Dst.BranchBoundsMaxZ[Lane]     = UMax.Z;
                Dst.BranchReference[Lane]      = ChildNodeIdx;
                Dst.BranchPrimitiveCount[Lane] = (ChildGateOrd + 1u) << 4u;
            }
        }
    }

    const uint32_t TopNodeCount = static_cast<uint32_t>(TopNodes.size());
    const bool UseGpuFastTransform =
        CanAttemptGpuFastTransform &&
        (TopNodeCount <= ReservedTopNodeCount);
    const uint32_t EffectiveTopReserve = UseGpuFastTransform
        ? ReservedTopNodeCount
        : std::max(TopNodeCount, std::max<uint32_t>(4u, static_cast<uint32_t>(ClusterBoxes.size()) * 2u));

    for (auto& Node : TopNodes)
    {
        for (uint32_t Lane = 0u; Lane < 4u; ++Lane)
        {
            const uint32_t GatePlusOne = Node.BranchPrimitiveCount[Lane] >> 4u;
            if (GatePlusOne != 0u && (GatePlusOne - 1u) < TotalClusterAndLevelSlots)
            {
                Node.BranchReference[Lane] += EffectiveTopReserve;
            }
        }
    }

    const std::size_t FullMaskWordCount = std::max<std::size_t>(
        1u,
        (static_cast<std::size_t>(NextGateOrdinal) + 31u) / 32u);
    FinestClusterMaskWords.resize(FullMaskWordCount, 0u);
    PropagateTopBranchGateBits(FinestClusterMaskWords);

    if (UseGpuFastTransform)
    {
        struct alignas(16) GpuInstanceTransformUniformStd140
        {
            float    LocalToWorldRow0[4]  {};
            float    LocalToWorldRow1[4]  {};
            float    LocalToWorldRow2[4]  {};
            float    NormalToWorldRow0[4] {};
            float    NormalToWorldRow1[4] {};
            float    NormalToWorldRow2[4] {};
            uint32_t RangeMaterialFlags[4]{};
        };

        std::vector<uint32_t> DirtySpanIndices {};
        DirtySpanIndices.reserve(ResidentClusterInstances.size());
        uint32_t RunningFirstNode = EffectiveTopReserve;
        uint32_t RunningFirstTri  = 0u;

        for (uint32_t SpanIdx = 0u; SpanIdx < static_cast<uint32_t>(ResidentClusterInstances.size()); ++SpanIdx)
        {
            ResidentClusterInstanceSpan& Span = ResidentClusterInstances[SpanIdx];
            const RigidClusterInstance&  Inst = Scene.ClusterInstances[Span.InstanceIndex];
            const auto& Hierarchy             = *InstanceHierarchies[Span.InstanceIndex];

            uint32_t InstNodes = 0u;
            uint32_t InstTris  = 0u;
            for (uint32_t Level = 0u; Level < static_cast<uint32_t>(Hierarchy.LevelSubtrees.size()) && Level < 8u; ++Level)
            {
                const auto& Sub = Hierarchy.LevelSubtrees[Level];
                if (Span.LevelGateOrdinals[Level] == UINT32_MAX || Sub.TriangleCount == 0u || Sub.LocalBvh.WideEntries.empty())
                {
                    continue;
                }
                InstNodes += static_cast<uint32_t>(Sub.LocalBvh.WideEntries.size());
                InstTris  += Sub.TriangleCount;
            }
            Span.FirstBvhNode  = RunningFirstNode;
            Span.BvhNodeCount  = InstNodes;
            Span.FirstTriangle = RunningFirstTri;
            Span.TriangleCount = InstTris;
            RunningFirstNode  += InstNodes;
            RunningFirstTri   += InstTris;

            const float ScaleU = std::max(1.0e-4f, Inst.UniformScale);
            const float ScaleX = (Inst.NonUniformScale.X > 1.0e-4f) ? Inst.NonUniformScale.X : ScaleU;
            const float ScaleY = (Inst.NonUniformScale.Y > 1.0e-4f) ? Inst.NonUniformScale.Y : ScaleU;
            const float ScaleZ = (Inst.NonUniformScale.Z > 1.0e-4f) ? Inst.NonUniformScale.Z : ScaleU;

            const ResidentClusterInstanceSpan& PrevSpan = PreviousSpans[SpanIdx];
            const bool Dirty =
                (std::fabs(ScaleX - PrevSpan.CachedScaleX) > 1.0e-5f) ||
                (std::fabs(ScaleY - PrevSpan.CachedScaleY) > 1.0e-5f) ||
                (std::fabs(ScaleZ - PrevSpan.CachedScaleZ) > 1.0e-5f) ||
                (std::fabs(Inst.RotationXDegrees - PrevSpan.CachedRollDeg) > 1.0e-4f) ||
                (std::fabs(Inst.RotationYDegrees - PrevSpan.CachedPitchDeg) > 1.0e-4f) ||
                (std::fabs(Inst.RotationZDegrees - PrevSpan.CachedYawDeg) > 1.0e-4f) ||
                (std::fabs(Inst.WorldTranslation.X - PrevSpan.CachedTranslation.X) > 1.0e-5f) ||
                (std::fabs(Inst.WorldTranslation.Y - PrevSpan.CachedTranslation.Y) > 1.0e-5f) ||
                (std::fabs(Inst.WorldTranslation.Z - PrevSpan.CachedTranslation.Z) > 1.0e-5f) ||
                (static_cast<uint32_t>(Inst.MaterialSlot) != PrevSpan.CachedMaterialSlot) ||
                (Inst.CastShadows != PrevSpan.CachedCastShadows);

            Span.CachedScaleX       = ScaleX;
            Span.CachedScaleY       = ScaleY;
            Span.CachedScaleZ       = ScaleZ;
            Span.CachedRollDeg      = Inst.RotationXDegrees;
            Span.CachedPitchDeg     = Inst.RotationYDegrees;
            Span.CachedYawDeg       = Inst.RotationZDegrees;
            Span.CachedTranslation  = Inst.WorldTranslation;
            Span.CachedMaterialSlot = static_cast<uint32_t>(Inst.MaterialSlot);
            Span.CachedCastShadows  = Inst.CastShadows;
            if (Dirty)
            {
                DirtySpanIndices.push_back(SpanIdx);
            }
        }

        const uint64_t TopBytes = static_cast<uint64_t>(TopNodeCount) * sizeof(SpatialAcceleration::WideTreeEntry);
        const uint64_t UniStride = 256ull;
        const uint64_t NeededUniBytes = std::max<uint64_t>(1u, static_cast<uint64_t>(DirtySpanIndices.size()) * 2ull) * UniStride;
        RetirePendingTransform(true);
        EnsureBufferCapacity(TopNodeStagingBuffer, TopBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        EnsureBufferCapacity(InstanceTransformUniformBuffer, NeededUniBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);

        if (TopNodeStagingBuffer.HostAddress != nullptr && InstanceTransformUniformBuffer.HostAddress != nullptr)
        {
            std::memcpy(TopNodeStagingBuffer.HostAddress, TopNodes.data(), static_cast<std::size_t>(TopBytes));

            DispatchEncoder.SelectDescriptorRingSlot(3u);
            DispatchEncoder.ResetTransientDescriptors();
            VkCommandBuffer Cmd = BoundDevice->BeginSingleTimeCommands();
            if (Cmd != VK_NULL_HANDLE)
            {
                VkBufferCopy TopCopy {};
                TopCopy.srcOffset = 0ull;
                TopCopy.dstOffset = 0ull;
                TopCopy.size      = TopBytes;
                vkCmdCopyBuffer(Cmd, TopNodeStagingBuffer.BufferHandle, BvhEntryBuffer.BufferHandle, 1u, &TopCopy);

                auto* UniHost = reinterpret_cast<uint8_t*>(InstanceTransformUniformBuffer.HostAddress);
                uint64_t UniSlot = 0ull;
                for (uint32_t SpanIdx : DirtySpanIndices)
                {
                    const ResidentClusterInstanceSpan& Span = ResidentClusterInstances[SpanIdx];
                    const float ScaleX    = Span.CachedScaleX;
                    const float ScaleY    = Span.CachedScaleY;
                    const float ScaleZ    = Span.CachedScaleZ;
                    const float MaxScale  = std::max({ ScaleX, ScaleY, ScaleZ });
                    const bool  NonUni    = (std::fabs(ScaleX - ScaleY) > 1.0e-4f) || (std::fabs(ScaleX - ScaleZ) > 1.0e-4f);
                    float SpanR[3][3] {};
                    BuildEulerZyxMatrix(Span.CachedRollDeg, Span.CachedPitchDeg, Span.CachedYawDeg, SpanR);
                    const uint32_t Flags  =
                        (NonUni ? 2u : 0u) |
                        (!Span.CachedCastShadows ? 4u : 0u);

                    GpuInstanceTransformUniformStd140 BaseUni {};
                    BaseUni.LocalToWorldRow0[0]   = SpanR[0][0] * ScaleX;
                    BaseUni.LocalToWorldRow0[1]   = SpanR[0][1] * ScaleY;
                    BaseUni.LocalToWorldRow0[2]   = SpanR[0][2] * ScaleZ;
                    BaseUni.LocalToWorldRow0[3]   = Span.CachedTranslation.X;
                    BaseUni.LocalToWorldRow1[0]   = SpanR[1][0] * ScaleX;
                    BaseUni.LocalToWorldRow1[1]   = SpanR[1][1] * ScaleY;
                    BaseUni.LocalToWorldRow1[2]   = SpanR[1][2] * ScaleZ;
                    BaseUni.LocalToWorldRow1[3]   = Span.CachedTranslation.Y;
                    BaseUni.LocalToWorldRow2[0]   = SpanR[2][0] * ScaleX;
                    BaseUni.LocalToWorldRow2[1]   = SpanR[2][1] * ScaleY;
                    BaseUni.LocalToWorldRow2[2]   = SpanR[2][2] * ScaleZ;
                    BaseUni.LocalToWorldRow2[3]   = Span.CachedTranslation.Z;
                    BaseUni.NormalToWorldRow0[0]  = SpanR[0][0] / ScaleX;
                    BaseUni.NormalToWorldRow0[1]  = SpanR[0][1] / ScaleY;
                    BaseUni.NormalToWorldRow0[2]  = SpanR[0][2] / ScaleZ;
                    BaseUni.NormalToWorldRow0[3]  = MaxScale;
                    BaseUni.NormalToWorldRow1[0]  = SpanR[1][0] / ScaleX;
                    BaseUni.NormalToWorldRow1[1]  = SpanR[1][1] / ScaleY;
                    BaseUni.NormalToWorldRow1[2]  = SpanR[1][2] / ScaleZ;
                    BaseUni.NormalToWorldRow1[3]  = 0.0f;
                    BaseUni.NormalToWorldRow2[0]  = SpanR[2][0] / ScaleX;
                    BaseUni.NormalToWorldRow2[1]  = SpanR[2][1] / ScaleY;
                    BaseUni.NormalToWorldRow2[2]  = SpanR[2][2] / ScaleZ;
                    BaseUni.NormalToWorldRow2[3]  = 0.0f;
                    BaseUni.RangeMaterialFlags[2] = Span.CachedMaterialSlot;
                    BaseUni.RangeMaterialFlags[3] = Flags;

                    if (Span.BvhNodeCount > 0u)
                    {
                        const uint64_t OffBvh = (UniSlot++) * UniStride;
                        GpuInstanceTransformUniformStd140 BvhUni = BaseUni;
                        BvhUni.RangeMaterialFlags[0] = Span.FirstBvhNode;
                        BvhUni.RangeMaterialFlags[1] = Span.BvhNodeCount;
                        std::memcpy(UniHost + OffBvh, &BvhUni, sizeof(BvhUni));
                        const std::array<ComputeSlotDescriptor, 5u> Slots {{
                            { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, InstanceTransformUniformBuffer.BufferHandle, sizeof(BvhUni), OffBvh },
                            { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ResidentLocalBvhBuffer.BufferHandle,         VK_WHOLE_SIZE },
                            { 2u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BvhEntryBuffer.BufferHandle,                 VK_WHOLE_SIZE },
                            { 3u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ResidentLocalTriBuffer.BufferHandle,         VK_WHOLE_SIZE },
                            { 4u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ShadedTriangleBuffer.BufferHandle,           VK_WHOLE_SIZE },
                        }};
                        (void)DispatchEncoder.EncodeComputeDispatch(
                            Cmd,
                            InstanceTransformBvhProgramHandle,
                            Slots,
                            (Span.BvhNodeCount + 63u) / 64u,
                            1u,
                            1u);
                    }

                    if (Span.TriangleCount > 0u)
                    {
                        const uint64_t OffTri = (UniSlot++) * UniStride;
                        GpuInstanceTransformUniformStd140 TriUni = BaseUni;
                        TriUni.RangeMaterialFlags[0] = Span.FirstTriangle;
                        TriUni.RangeMaterialFlags[1] = Span.TriangleCount;
                        std::memcpy(UniHost + OffTri, &TriUni, sizeof(TriUni));
                        const std::array<ComputeSlotDescriptor, 5u> Slots {{
                            { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, InstanceTransformUniformBuffer.BufferHandle, sizeof(TriUni), OffTri },
                            { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ResidentLocalBvhBuffer.BufferHandle,         VK_WHOLE_SIZE },
                            { 2u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BvhEntryBuffer.BufferHandle,                 VK_WHOLE_SIZE },
                            { 3u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ResidentLocalTriBuffer.BufferHandle,         VK_WHOLE_SIZE },
                            { 4u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ShadedTriangleBuffer.BufferHandle,           VK_WHOLE_SIZE },
                        }};
                        (void)DispatchEncoder.EncodeComputeDispatch(
                            Cmd,
                            InstanceTransformTriProgramHandle,
                            Slots,
                            (Span.TriangleCount + 63u) / 64u,
                            1u,
                            1u);
                    }
                }

                VkMemoryBarrier DoneBarrier {};
                DoneBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
                DoneBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT;
                DoneBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
                vkCmdPipelineBarrier(
                    Cmd,
                    VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
                    0u,
                    1u,
                    &DoneBarrier,
                    0u,
                    nullptr,
                    0u,
                    nullptr);

                PendingTransformSignal = BoundDevice->DispatchCommandBufferAsync(Cmd);
                PendingTransformCmd    = Cmd;

                ViewportClusterMaskWords = FinestClusterMaskWords;
                const uint64_t RawWordBytes = static_cast<uint64_t>(FinestClusterMaskWords.size()) * sizeof(uint32_t);
                MaskSliceOffsetBytes = std::max<uint64_t>(256ull, (RawWordBytes + 255ull) & ~255ull);
                EnsureBufferCapacity(ActiveClusterMaskBuffer, MaskSliceOffsetBytes * 2ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
                if (ActiveClusterMaskBuffer.HostAddress != nullptr)
                {
                    auto* HostBytes = reinterpret_cast<uint8_t*>(ActiveClusterMaskBuffer.HostAddress);
                    std::memset(HostBytes, 0, static_cast<std::size_t>(MaskSliceOffsetBytes * 2ull));
                    std::memcpy(HostBytes, FinestClusterMaskWords.data(), static_cast<std::size_t>(RawWordBytes));
                    std::memcpy(HostBytes + MaskSliceOffsetBytes, ViewportClusterMaskWords.data(), static_cast<std::size_t>(RawWordBytes));
                }

                CachedResidentTransformSig  = TransformSig;
                CachedNaniteCutSignature    = 0u;
                ViewportMaskHoldsFinestOnly = true;
                return true;
            }
        }
    }

    std::vector<SpatialAcceleration::WideTreeEntry> AllBvhNodes(EffectiveTopReserve + RunningSubNodeOff);
    std::vector<SpatialAcceleration::WideTreeEntry> LocalBvhNodes(EffectiveTopReserve + RunningSubNodeOff);
    std::memcpy(
        AllBvhNodes.data(),
        TopNodes.data(),
        static_cast<std::size_t>(TopNodeCount) * sizeof(SpatialAcceleration::WideTreeEntry));
    std::memcpy(
        LocalBvhNodes.data(),
        TopNodes.data(),
        static_cast<std::size_t>(TopNodeCount) * sizeof(SpatialAcceleration::WideTreeEntry));

    std::vector<GpuShadedTriangle96> AllShadedTris(std::max<uint32_t>(1u, TotalTriangles));
    std::vector<GpuShadedTriangle96> LocalShadedTris(std::max<uint32_t>(1u, TotalTriangles));
    uint32_t CurNodeBase = EffectiveTopReserve;
    uint32_t CurTriBase  = 0u;

    for (ResidentClusterInstanceSpan& Span : ResidentClusterInstances)
    {
        const RigidClusterInstance& Inst      = Scene.ClusterInstances[Span.InstanceIndex];
        const auto&                 Hierarchy = *InstanceHierarchies[Span.InstanceIndex];
        const float ScaleU    = std::max(1.0e-4f, Inst.UniformScale);
        const float ScaleX    = (Inst.NonUniformScale.X > 1.0e-4f) ? Inst.NonUniformScale.X : ScaleU;
        const float ScaleY    = (Inst.NonUniformScale.Y > 1.0e-4f) ? Inst.NonUniformScale.Y : ScaleU;
        const float ScaleZ    = (Inst.NonUniformScale.Z > 1.0e-4f) ? Inst.NonUniformScale.Z : ScaleU;
        const float InvScaleX = 1.0f / ScaleX;
        const float InvScaleY = 1.0f / ScaleY;
        const float InvScaleZ = 1.0f / ScaleZ;
        float InstR[3][3] {};
        BuildEulerZyxMatrix(Inst.RotationXDegrees, Inst.RotationYDegrees, Inst.RotationZDegrees, InstR);

        Span.FirstBvhNode       = CurNodeBase;
        Span.FirstTriangle      = CurTriBase;
        Span.CachedScaleX       = ScaleX;
        Span.CachedScaleY       = ScaleY;
        Span.CachedScaleZ       = ScaleZ;
        Span.CachedRollDeg      = Inst.RotationXDegrees;
        Span.CachedPitchDeg     = Inst.RotationYDegrees;
        Span.CachedYawDeg       = Inst.RotationZDegrees;
        Span.CachedTranslation  = Inst.WorldTranslation;
        Span.CachedMaterialSlot = static_cast<uint32_t>(Inst.MaterialSlot);
        Span.CachedCastShadows  = Inst.CastShadows;

        auto Rot3D = [&InstR](Mathematics::Axis3D V) noexcept -> Mathematics::Axis3D
        {
            return {
                InstR[0][0] * V.X + InstR[0][1] * V.Y + InstR[0][2] * V.Z,
                InstR[1][0] * V.X + InstR[1][1] * V.Y + InstR[1][2] * V.Z,
                InstR[2][0] * V.X + InstR[2][1] * V.Y + InstR[2][2] * V.Z,
            };
        };
        auto ScaleVec = [ScaleX, ScaleY, ScaleZ](Mathematics::Axis3D V) noexcept -> Mathematics::Axis3D
        {
            return { V.X * ScaleX, V.Y * ScaleY, V.Z * ScaleZ };
        };
        auto XformNormal = [InvScaleX, InvScaleY, InvScaleZ, &Rot3D](Mathematics::Axis3D N) noexcept -> Mathematics::Axis3D
        {
            const Mathematics::Axis3D Sn { N.X * InvScaleX, N.Y * InvScaleY, N.Z * InvScaleZ };
            return Mathematics::NormalizeAxis(Rot3D(Sn), { 0.0f, 0.0f, 1.0f });
        };

        for (uint32_t Level = 0u; Level < static_cast<uint32_t>(Hierarchy.LevelSubtrees.size()) && Level < 8u; ++Level)
        {
            const auto& Sub = Hierarchy.LevelSubtrees[Level];
            if (Span.LevelGateOrdinals[Level] == UINT32_MAX || Sub.TriangleCount == 0u || Sub.LocalBvh.WideEntries.empty())
            {
                continue;
            }

            const std::size_t SubNodeCnt   = Sub.LocalBvh.WideEntries.size();
            const bool        HasTransGate = (Sub.TransitionLaneClusterGate.size() == SubNodeCnt);
            for (std::size_t NodeOff = 0u; NodeOff < SubNodeCnt; ++NodeOff)
            {
                SpatialAcceleration::WideTreeEntry LocalNode = Sub.LocalBvh.WideEntries[NodeOff];
                SpatialAcceleration::WideTreeEntry DstNode   = LocalNode;
                for (uint32_t Lane = 0u; Lane < 4u; ++Lane)
                {
                    if (DstNode.BranchReference[Lane] == SpatialAcceleration::EmptyBranchReference)
                    {
                        continue;
                    }
                    Mathematics::Axis3D LMin {
                        DstNode.BranchBoundsMinX[Lane],
                        DstNode.BranchBoundsMinY[Lane],
                        DstNode.BranchBoundsMinZ[Lane],
                    };
                    Mathematics::Axis3D LMax {
                        DstNode.BranchBoundsMaxX[Lane],
                        DstNode.BranchBoundsMaxY[Lane],
                        DstNode.BranchBoundsMaxZ[Lane],
                    };
                    Mathematics::Axis3D WMin {}, WMax {};
                    TransformAabbWorld(LMin, LMax, ScaleX, ScaleY, ScaleZ, InstR, Inst.WorldTranslation, WMin, WMax);
                    DstNode.BranchBoundsMinX[Lane] = WMin.X;
                    DstNode.BranchBoundsMaxX[Lane] = WMax.X;
                    DstNode.BranchBoundsMinY[Lane] = WMin.Y;
                    DstNode.BranchBoundsMaxY[Lane] = WMax.Y;
                    DstNode.BranchBoundsMinZ[Lane] = WMin.Z;
                    DstNode.BranchBoundsMaxZ[Lane] = WMax.Z;

                    const uint32_t TriCnt = DstNode.BranchPrimitiveCount[Lane] & 0xFu;
                    if (TriCnt > 0u)
                    {
                        const uint32_t LocalTriStart = DstNode.BranchReference[Lane] & 0x7FFFFFFFu;
                        DstNode.BranchReference[Lane] = SpatialAcceleration::WideLeafReferenceMask | (CurTriBase + LocalTriStart);
                    }
                    else
                    {
                        DstNode.BranchReference[Lane] = CurNodeBase + DstNode.BranchReference[Lane];
                    }

                    uint32_t PackedCnt = TriCnt;
                    if (HasTransGate)
                    {
                        const uint32_t TransClust = Sub.TransitionLaneClusterGate[NodeOff][Lane];
                        if (TransClust < Span.ClusterCount)
                        {
                            const uint32_t GlobalClust = Span.FirstGlobalClusterOrdinal + TransClust;
                            PackedCnt |= ((GlobalClust + 1u) << 4u);
                        }
                    }
                    DstNode.BranchPrimitiveCount[Lane]   = PackedCnt;
                    LocalNode.BranchReference[Lane]      = DstNode.BranchReference[Lane];
                    LocalNode.BranchPrimitiveCount[Lane] = PackedCnt;
                }
                AllBvhNodes[CurNodeBase + NodeOff]   = DstNode;
                LocalBvhNodes[CurNodeBase + NodeOff] = LocalNode;
            }

            const auto* SrcTris = reinterpret_cast<const GpuShadedTriangle96*>(Sub.LocalShadedTriBytes.data());
            for (uint32_t TriIdx = 0u; TriIdx < Sub.TriangleCount; ++TriIdx)
            {
                GpuShadedTriangle96 LocalTri = SrcTris[TriIdx];
                GpuShadedTriangle96 DstTri   = LocalTri;
                const Mathematics::Axis3D LC0  = ScaleVec({ DstTri.Corner0Pad[0], DstTri.Corner0Pad[1], DstTri.Corner0Pad[2] });
                const Mathematics::Axis3D LE01 = ScaleVec({ DstTri.Edge01Pad[0],  DstTri.Edge01Pad[1],  DstTri.Edge01Pad[2] });
                const Mathematics::Axis3D LE02 = ScaleVec({ DstTri.Edge02Pad[0],  DstTri.Edge02Pad[1],  DstTri.Edge02Pad[2] });
                const Mathematics::Axis3D WC0  = Inst.WorldTranslation + Rot3D(LC0);
                const Mathematics::Axis3D WE01 = Rot3D(LE01);
                const Mathematics::Axis3D WE02 = Rot3D(LE02);
                const Mathematics::Axis3D WN0  = XformNormal({ DstTri.Normal0Pad[0], DstTri.Normal0Pad[1], DstTri.Normal0Pad[2] });
                const Mathematics::Axis3D WN1  = XformNormal({ DstTri.Normal1Pad[0], DstTri.Normal1Pad[1], DstTri.Normal1Pad[2] });
                const Mathematics::Axis3D WN2  = XformNormal({ DstTri.Normal2Slot[0], DstTri.Normal2Slot[1], DstTri.Normal2Slot[2] });

                const uint32_t LocalMat = static_cast<uint32_t>(DstTri.Normal2Slot[3] + 0.5f);
                const uint32_t FinalMat = (LocalMat != 0u) ? LocalMat : static_cast<uint32_t>(Inst.MaterialSlot);
                const uint32_t LocalClust = (TriIdx < Sub.TriLocalClusterIndices.size())
                    ? Sub.TriLocalClusterIndices[TriIdx]
                    : 0u;
                const uint32_t GlobalOrd   = Span.FirstGlobalClusterOrdinal + LocalClust;
                const float    MaxScaleAbs = std::max({ ScaleX, ScaleY, ScaleZ });
                const uint32_t SrcMetaWord = UnpackSafeBits30FromFloat(DstTri.Corner0Pad[3]);
                const uint32_t LocalGroup  = (SrcMetaWord >> 11u) & 0x7FFFFu;
                const uint32_t GlobalGroup = Span.FirstGlobalClusterOrdinal + LocalGroup;
                const float    PackedMeta  = PackNaniteTriangleMetaWord(
                    SrcMetaWord & 0xFu,
                    (SrcMetaWord >> 4u) & 0xFu,
                    (SrcMetaWord >> 8u) & 0x7u,
                    GlobalGroup);

                LocalTri.Corner0Pad[3] = PackedMeta;
                LocalTri.Edge01Pad[3]  = static_cast<float>(GlobalOrd);
                LocalShadedTris[CurTriBase + TriIdx] = LocalTri;

                DstTri.Corner0Pad[0]  = WC0.X;
                DstTri.Corner0Pad[1]  = WC0.Y;
                DstTri.Corner0Pad[2]  = WC0.Z;
                DstTri.Corner0Pad[3]  = PackedMeta;
                DstTri.Edge01Pad[0]   = WE01.X;
                DstTri.Edge01Pad[1]   = WE01.Y;
                DstTri.Edge01Pad[2]   = WE01.Z;
                DstTri.Edge01Pad[3]   = static_cast<float>(GlobalOrd);
                DstTri.Edge02Pad[0]   = WE02.X;
                DstTri.Edge02Pad[1]   = WE02.Y;
                DstTri.Edge02Pad[2]   = WE02.Z;
                DstTri.Edge02Pad[3]   = DstTri.Edge02Pad[3] * MaxScaleAbs;
                DstTri.Normal0Pad[0]  = WN0.X;
                DstTri.Normal0Pad[1]  = WN0.Y;
                DstTri.Normal0Pad[2]  = WN0.Z;
                DstTri.Normal1Pad[0]  = WN1.X;
                DstTri.Normal1Pad[1]  = WN1.Y;
                DstTri.Normal1Pad[2]  = WN1.Z;
                DstTri.Normal2Slot[0] = WN2.X;
                DstTri.Normal2Slot[1] = WN2.Y;
                DstTri.Normal2Slot[2] = WN2.Z;
                DstTri.Normal2Slot[3] = Inst.CastShadows
                    ? static_cast<float>(FinalMat)
                    : -(static_cast<float>(FinalMat) + 1.0f);
                AllShadedTris[CurTriBase + TriIdx] = DstTri;
            }

            CurNodeBase += static_cast<uint32_t>(SubNodeCnt);
            CurTriBase  += Sub.TriangleCount;
        }
        Span.BvhNodeCount  = CurNodeBase - Span.FirstBvhNode;
        Span.TriangleCount = CurTriBase  - Span.FirstTriangle;
    }

    if (!UploadDualDeviceBuffers(
            BvhEntryBuffer,
            AllBvhNodes.data(),
            static_cast<uint64_t>(AllBvhNodes.size()) * sizeof(SpatialAcceleration::WideTreeEntry),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            ShadedTriangleBuffer,
            AllShadedTris.data(),
            static_cast<uint64_t>(AllShadedTris.size()) * sizeof(GpuShadedTriangle96),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT))
    {
        return false;
    }

    (void)UploadDualDeviceBuffers(
        ResidentLocalBvhBuffer,
        LocalBvhNodes.data(),
        static_cast<uint64_t>(LocalBvhNodes.size()) * sizeof(SpatialAcceleration::WideTreeEntry),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        ResidentLocalTriBuffer,
        LocalShadedTris.data(),
        static_cast<uint64_t>(LocalShadedTris.size()) * sizeof(GpuShadedTriangle96),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);

    ViewportClusterMaskWords = FinestClusterMaskWords;
    const uint64_t RawWordBytes = static_cast<uint64_t>(FinestClusterMaskWords.size()) * sizeof(uint32_t);
    MaskSliceOffsetBytes = std::max<uint64_t>(256ull, (RawWordBytes + 255ull) & ~255ull);
    EnsureBufferCapacity(ActiveClusterMaskBuffer, MaskSliceOffsetBytes * 2ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (ActiveClusterMaskBuffer.HostAddress != nullptr)
    {
        auto* HostBytes = reinterpret_cast<uint8_t*>(ActiveClusterMaskBuffer.HostAddress);
        std::memset(HostBytes, 0, static_cast<std::size_t>(MaskSliceOffsetBytes * 2ull));
        std::memcpy(HostBytes, FinestClusterMaskWords.data(), static_cast<std::size_t>(RawWordBytes));
        std::memcpy(HostBytes + MaskSliceOffsetBytes, ViewportClusterMaskWords.data(), static_cast<std::size_t>(RawWordBytes));
    }

    UploadedBvhCount                     = static_cast<uint32_t>(AllBvhNodes.size());
    UploadedTriangleCount                = static_cast<uint32_t>(AllShadedTris.size());
    UploadedClusterSlotCount             = static_cast<uint32_t>(FinestClusterMaskWords.size() * 32u);
    ReservedTopNodeCount                 = EffectiveTopReserve;
    ResidentFinestTriangleCount          = FinestTriSum;
    CachedResidentTransformSig           = TransformSig;
    CachedResidentTopologySig            = TopologySig;
    CachedNaniteCutSignature             = 0u;
    ResidentClusterBvhActive             = true;
    ViewportMaskHoldsFinestOnly          = true;
    NaniteLodStats.FullTriangleCount     = FinestTriSum;
    NaniteLodStats.GeometryRebuildCount += 1u;
    return true;
}

//------------------------------------------------------------------------------------------------------------------------
//                                               SCENE BUFFER UPLOAD
//------------------------------------------------------------------------------------------------------------------------

Mathematics::Axis3D VulkanWorldRenderSequence::ResolveDynamicClipFocusWorld(
    const PerspectiveCameraBasis*  OptionalCamera,
    const WorldSceneSpecification& Scene) const noexcept
{
    Mathematics::Axis3D FallbackCenter = (Scene.SceneTree.RootBoundsMin + Scene.SceneTree.RootBoundsMax) * 0.5f;

    // Anchor to movable non-floor foreground assets when no live camera is supplied,
    // or blend surface-projected camera focus with foreground assets so moving either the camera
    // OR a hero asset shifts the voxel-snapped SDF clipmap smoothly without detaching into mid-air
    // during forward/backward dolly or yaw/pitch camera-angle changes.
    Mathematics::Axis3D ForegroundSum { 0.0f, 0.0f, 0.0f };
    float               ForegroundWeight = 0.0f;
    for (const RigidClusterInstance& Inst : Scene.ClusterInstances)
    {
        if (!Inst.VisibilityEnabled || Inst.TransparentGlass || !Inst.CastShadows || Inst.UniformScale <= 1.0e-4f)
        {
            continue;
        }
        const float MaxHalf = std::max({ Inst.LocalHalfExtents.X, Inst.LocalHalfExtents.Y, Inst.LocalHalfExtents.Z }) * Inst.UniformScale;
        if (MaxHalf > 8.0f)
        {
            continue; // Exclude 24 m ground slab from pinning the fine clipmap center to world origin
        }
        Mathematics::Axis3D InstCenter = Inst.WorldTranslation;
        if (Inst.PyramidAsset != nullptr)
        {
            Mathematics::Axis3D LocalMin {}, LocalMax {};
            if (ComputePyramidLocalBounds(Inst.PyramidAsset, LocalMin, LocalMax))
            {
                const float ScaleU = std::max(MinimumValidScaleFloor, Inst.UniformScale);
                const float ScaleX = (Inst.NonUniformScale.X > MinimumValidScaleFloor) ? Inst.NonUniformScale.X : ScaleU;
                const float ScaleY = (Inst.NonUniformScale.Y > MinimumValidScaleFloor) ? Inst.NonUniformScale.Y : ScaleU;
                const float ScaleZ = (Inst.NonUniformScale.Z > MinimumValidScaleFloor) ? Inst.NonUniformScale.Z : ScaleU;
                const Mathematics::Axis3D LocalMid = (LocalMin + LocalMax) * 0.5f;
                InstCenter = {
                    Inst.WorldTranslation.X + LocalMid.X * ScaleX,
                    Inst.WorldTranslation.Y + LocalMid.Y * ScaleY,
                    Inst.WorldTranslation.Z + LocalMid.Z * ScaleZ
                };
            }
        }
        float Weight = 1.0f;
        if (OptionalCamera != nullptr)
        {
            const Mathematics::Axis3D ToTargetInst = InstCenter - OptionalCamera->TargetPoint;
            const float DistToTarget = std::sqrt(std::max(0.0f, Mathematics::EvaluateDot(ToTargetInst, ToTargetInst)));
            if (DistToTarget > 80.0f)
            {
                continue; // Exclude distant disconnected portal regions (e.g. World B at Y = -680 m)
            }
            Weight *= 1.0f / (1.0f + 0.18f * DistToTarget * DistToTarget);
        }
        else if (Mathematics::EvaluateLength(InstCenter) > 80.0f)
        {
            continue; // Keep initial clipmap focus anchored to primary World A region
        }
        ForegroundSum      = ForegroundSum + InstCenter * Weight;
        ForegroundWeight  += Weight;
    }
    if (ForegroundWeight > 0.0f)
    {
        FallbackCenter = ForegroundSum * (1.0f / ForegroundWeight);
    }

    if (OptionalCamera == nullptr)
    {
        return FallbackCenter;
    }

    const Mathematics::Axis3D SceneMin   = Scene.SceneTree.RootBoundsMin;
    const Mathematics::Axis3D SceneMax   = Scene.SceneTree.RootBoundsMax;
    const Mathematics::Axis3D BoundsSpan = SceneMax - SceneMin;
    const float SceneMaxSpan = std::max({ std::abs(BoundsSpan.X), std::abs(BoundsSpan.Y), std::abs(BoundsSpan.Z), 12.0f });
    const float AnchorPlaneZ = (ForegroundWeight > 0.0f) ? FallbackCenter.Z : SceneMin.Z;

    const Mathematics::Axis3D ToTarget = OptionalCamera->TargetPoint - OptionalCamera->CameraOrigin;
    const float TargetDist = std::sqrt(std::max(0.0f, Mathematics::EvaluateDot(ToTarget, ToTarget)));
    const Mathematics::Axis3D ViewDir = (TargetDist > 1.0e-4f)
        ? (ToTarget * (1.0f / TargetDist))
        : Mathematics::Axis3D{ 0.0f, 1.0f, 0.0f };

    // Project the camera view ray onto the active scene/foreground datum plane instead of clamping
    // a fixed look-ahead distance in mid-air, while bounding shallow grazing rays near TargetDist
    // so low-elevation studio cameras never launch the fine cascade meters past the framed subject.
    const float MaxFocusDist = std::clamp(SceneMaxSpan * 0.85f, 14.0f, 40.0f);
    const float GrazingCap   = (TargetDist > 1.0e-3f) ? std::clamp(TargetDist * 1.15f, 3.0f, MaxFocusDist) : MaxFocusDist;
    Mathematics::Axis3D CameraFocus = OptionalCamera->TargetPoint;
    if (ViewDir.Z < -0.05f && OptionalCamera->CameraOrigin.Z > AnchorPlaneZ + 0.05f)
    {
        const float PlaneHitDist = std::clamp(
            (AnchorPlaneZ - OptionalCamera->CameraOrigin.Z) / ViewDir.Z,
            1.5f,
            GrazingCap);
        CameraFocus = OptionalCamera->CameraOrigin + ViewDir * PlaneHitDist;
    }
    else if (ForegroundWeight > 0.0f)
    {
        const Mathematics::Axis3D ToForeground = FallbackCenter - OptionalCamera->CameraOrigin;
        const float AlongForeground = Mathematics::EvaluateDot(ToForeground, ViewDir);
        const float FocusDist = (AlongForeground > -3.0f && AlongForeground < MaxFocusDist)
            ? std::clamp(AlongForeground, 1.5f, 16.0f)
            : std::clamp(TargetDist, 2.2f, 11.5f);
        CameraFocus   = OptionalCamera->CameraOrigin + ViewDir * FocusDist;
        CameraFocus.Z = AnchorPlaneZ;
    }
    else
    {
        CameraFocus   = OptionalCamera->CameraOrigin + ViewDir * std::clamp(TargetDist, 2.2f, 11.5f);
        CameraFocus.Z = AnchorPlaneZ;
    }

    // When a foreground hero asset sits near the camera focus or inside the near view cone,
    // keep the fine clipmap anchored across camera-angle rotations while still responding to camera pan.
    if (ForegroundWeight > 0.0f)
    {
        const Mathematics::Axis3D Delta = FallbackCenter - CameraFocus;
        const float DistToForeground = std::sqrt(std::max(0.0f, Mathematics::EvaluateDot(Delta, Delta)));
        float Blend = (DistToForeground < 14.0f) ? (0.55f * (1.0f - DistToForeground / 14.0f)) : 0.0f;

        const Mathematics::Axis3D ToFg = FallbackCenter - OptionalCamera->CameraOrigin;
        const float CamToFgDist = std::sqrt(std::max(0.0f, Mathematics::EvaluateDot(ToFg, ToFg)));
        const float AlongFg     = Mathematics::EvaluateDot(ToFg, ViewDir);
        if (CamToFgDist < 12.0f && AlongFg > -2.5f)
        {
            const Mathematics::Axis3D PerpVec = ToFg - ViewDir * std::max(0.0f, AlongFg);
            const float RayPerpDist = std::sqrt(std::max(0.0f, Mathematics::EvaluateDot(PerpVec, PerpVec)));
            if (RayPerpDist < 5.5f)
            {
                const float AngleStableBlend = 0.72f * (1.0f - RayPerpDist / 5.5f);
                Blend = std::max(Blend, AngleStableBlend);
            }
        }
        if (Blend > 0.0f)
        {
            CameraFocus = CameraFocus * (1.0f - Blend) + FallbackCenter * Blend;
        }
    }

    if (SceneMax.X > SceneMin.X + 0.5f)
    {
        CameraFocus.X = std::clamp(CameraFocus.X, SceneMin.X, SceneMax.X);
        CameraFocus.Y = std::clamp(CameraFocus.Y, SceneMin.Y, SceneMax.Y);
        CameraFocus.Z = std::clamp(CameraFocus.Z, SceneMin.Z - 1.0f, SceneMax.Z + 3.5f);
    }
    return CameraFocus;
}

bool VulkanWorldRenderSequence::DispatchGpuScenePrecompute(
    const WorldSceneSpecification& Scene,
    uint32_t                       UpdateMask)
{
    if (!QueryReady() ||
        PrecomputeUniformBuffer.HostAddress == nullptr)
    {
        return false;
    }
    if (!EnsureShadowCascadeProgram())
    {
        return false;
    }

    uint32_t EffectiveMask = UpdateMask;
    if (!CascadeFocusInitialized)
    {
        EffectiveMask = kPrecomputeFullMask;
    }
    if ((EffectiveMask & (kPrecomputeFineShadow | kPrecomputeCoarseShadow)) == 0u)
    {
        return true;
    }
    if (PendingTransformCmd != VK_NULL_HANDLE)
    {
        RetirePendingTransform(true);
    }

    const bool AtmoActive = Scene.Atmosphere.Medium.AtmosphereEnabled || Scene.Atmosphere.Medium.OrbitalViewEnabled;
    const auto SolarSolved = CelestialEphemerisSolver::SolveSolarEphemeris(Scene.Atmosphere.Solar);
    const Mathematics::Axis3D SunDir = AtmoActive
        ? SolarSolved.WorldDirectionToSun
        : Mathematics::NormalizeAxis(Scene.Sun.DirectionToSun, { 0.42f, -0.55f, 0.72f });
    LastSyncedSunDir = SunDir;

    const Mathematics::Axis3D BoundsSpan  = Scene.SceneTree.RootBoundsMax - Scene.SceneTree.RootBoundsMin;
    const Mathematics::Axis3D SceneCenter = (Scene.SceneTree.RootBoundsMin + Scene.SceneTree.RootBoundsMax) * 0.5f;
    const float MaxHalfExtent = 0.5f * std::max({ std::abs(BoundsSpan.X), std::abs(BoundsSpan.Y), std::abs(BoundsSpan.Z), 5.6f });

    const Mathematics::Axis3D SceneObjectAnchor = ResolveDynamicClipFocusWorld(nullptr, Scene);
    const Mathematics::Axis3D FocusCenter = ActiveClipFocusInitialized ? ActiveClipFocusWorld : SceneObjectAnchor;
    constexpr float FineSunCascadeHalfSpanMeters = 6.00f;
    const float FocusFromObjectAnchor = std::max({
        std::abs(FocusCenter.X - SceneObjectAnchor.X),
        std::abs(FocusCenter.Y - SceneObjectAnchor.Y),
        std::abs(FocusCenter.Z - SceneObjectAnchor.Z),
    });
    const Mathematics::Axis3D FineShadowAnchor =
        (FocusFromObjectAnchor <= FineSunCascadeHalfSpanMeters * 0.55f) ? SceneObjectAnchor : FocusCenter;
    if (!CascadeFocusInitialized)
    {
        LastFineShadowFocusWorld   = FineShadowAnchor;
        LastCoarseShadowFocusWorld = SceneCenter;
        CascadeFocusInitialized    = true;
    }
    else
    {
        if ((EffectiveMask & kPrecomputeFineShadow) != 0u)
        {
            LastFineShadowFocusWorld = FineShadowAnchor;
        }
        if ((EffectiveMask & kPrecomputeCoarseShadow) != 0u)
        {
            LastCoarseShadowFocusWorld = SceneCenter;
        }
    }

    const Mathematics::Axis3D LightFwd = SunDir * -1.0f;
    Mathematics::Axis3D RightAxis {};
    Mathematics::Axis3D UpAxis    {};
    GeometrySpace::ConstructDuffOrthonormalBasis(LightFwd, RightAxis, UpAxis);

    auto InitCascadeBasis = [&](
        OrthographicShadowCascade& Cascade,
        const Mathematics::Axis3D& AnchorWorld,
        float                      HalfSpanMeters,
        uint32_t                   ResolutionTexels)
    {
        Cascade.HalfSpanMeters    = HalfSpanMeters;
        Cascade.DepthExtentMeters = 28.0f;
        Cascade.ResolutionTexels  = ResolutionTexels;
        Cascade.LightRightAxis    = RightAxis;
        Cascade.LightUpAxis       = UpAxis;
        Cascade.LightForwardAxis  = LightFwd;
        const float TexelSizeM = (2.0f * HalfSpanMeters) / static_cast<float>(Cascade.ResolutionTexels);
        const float ProjU      = std::round(Mathematics::EvaluateDot(AnchorWorld, RightAxis) / TexelSizeM) * TexelSizeM;
        const float ProjV      = std::round(Mathematics::EvaluateDot(AnchorWorld, UpAxis) / TexelSizeM) * TexelSizeM;
        const float ProjZ      = Mathematics::EvaluateDot(AnchorWorld, LightFwd);
        Cascade.CenterWorld    = RightAxis * ProjU + UpAxis * ProjV + LightFwd * ProjZ;
        Cascade.ClosestLightDepth.clear();
    };
    const uint32_t FineShadowRes = QueryHardwareGpuActive() ? 2048u : 1024u;
    InitCascadeBasis(CachedFineSunCascade, LastFineShadowFocusWorld, FineSunCascadeHalfSpanMeters, FineShadowRes);
    InitCascadeBasis(CachedSunCascade, LastCoarseShadowFocusWorld, std::clamp(MaxHalfExtent * 1.15f, 12.5f, 36.0f), 1024u);
    CoarseShadowOffsetTexels = CachedFineSunCascade.ResolutionTexels * CachedFineSunCascade.ResolutionTexels;

    const uint64_t ShadowDepthTexels =
        static_cast<uint64_t>(CoarseShadowOffsetTexels) +
        static_cast<uint64_t>(CachedSunCascade.ResolutionTexels) * static_cast<uint64_t>(CachedSunCascade.ResolutionTexels);
    const uint64_t ShadowDepthBytes = ShadowDepthTexels * sizeof(float);
    EnsureDeviceBufferCapacity(SolarShadowDepthBuffer, ShadowDepthBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);

    EnsureDeviceBufferCapacity(OutputPixelBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(AccumulationHdrBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(GBufPosMaskBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    EnsureDeviceBufferCapacity(GBufNormAoBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    EnsureDeviceBufferCapacity(GBufDirectBaseBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    EnsureDeviceBufferCapacity(GBufSunContribBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(GBufAlbedoBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(PingShadowAoBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(PongShadowAoBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(PingIndirectIrradianceBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(PongIndirectIrradianceBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(PingDirectDiffuseBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(PongDirectDiffuseBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(TemporalIndirectBufferA, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(TemporalIndirectBufferB, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(TemporalMomentsBufferA, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(TemporalMomentsBufferB, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(CloudRadiometricBuffer, 64ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);

    if (!EnsureSamplerResources() || !EnsurePrimaryVisTargets(std::max(16u, PrimaryVisImage2D.WidthPx), std::max(16u, PrimaryVisImage2D.HeightPx)))
    {
        return false;
    }

    Mathematics::LinearRGB EffectiveSunIrrad = Scene.Sun.SolarIrradiance;
    if (AtmoActive)
    {
        const float ObsAlt = Scene.Atmosphere.Medium.ObserverAltitudeMeters;
        const auto SolarTrans = AtmosphericSkySequence::ComputeSolarTransmittance(SunDir, Scene.Atmosphere.Medium, ObsAlt);
        const bool IsOrbital = Scene.Atmosphere.Medium.OrbitalViewEnabled ||
                               (ObsAlt > Scene.Atmosphere.Medium.AtmosphereThicknessMeters);
        const float SunVis     = IsOrbital ? 1.0f : std::clamp((SolarSolved.ElevationDegrees + 4.0f) / 10.0f, 0.0f, 1.0f);
        const float IrradScale = Scene.Atmosphere.Solar.SolarIntensityMultiplier *
                                 Scene.Atmosphere.Solar.DirectGainMultiplier * 0.044f * SunVis;
        EffectiveSunIrrad = Mathematics::LinearRGB{
            SolarSolved.EffectiveSolarTint.R * SolarTrans.R * IrradScale,
            SolarSolved.EffectiveSolarTint.G * SolarTrans.G * IrradScale,
            SolarSolved.EffectiveSolarTint.B * SolarTrans.B * IrradScale,
        };
    }

    WorldViewportUniformBlockStd140 Uniforms {};
    Uniforms.SunDirConeTan[0]           = SunDir.X;
    Uniforms.SunDirConeTan[1]           = SunDir.Y;
    Uniforms.SunDirConeTan[2]           = SunDir.Z;
    Uniforms.SunDirConeTan[3]           = std::tan(std::max(0.014f, Scene.Sun.SunAngularRadiusRadians));
    Uniforms.SolarIrradiancePad[0]      = EffectiveSunIrrad.R;
    Uniforms.SolarIrradiancePad[1]      = EffectiveSunIrrad.G;
    Uniforms.SolarIrradiancePad[2]      = EffectiveSunIrrad.B;
    Uniforms.SolarIrradiancePad[3]      = 5000.0f;
    Uniforms.SkyRadianceBvhCount[0]     = Scene.SkyRadiance.R;
    Uniforms.SkyRadianceBvhCount[1]     = Scene.SkyRadiance.G;
    Uniforms.SkyRadianceBvhCount[2]     = Scene.SkyRadiance.B;
    Uniforms.SkyRadianceBvhCount[3]     = static_cast<float>(UploadedBvhCount);
    Uniforms.LightGlassMaterialDebug[2] = UploadedMaterialCount;
    Uniforms.FineCascadeParams[0]       = static_cast<float>(CachedFineSunCascade.ResolutionTexels);
    Uniforms.FineCascadeParams[1]       = CachedFineSunCascade.DepthExtentMeters;
    Uniforms.FineCascadeParams[2]       = static_cast<float>(CoarseShadowOffsetTexels);
    Uniforms.FineCascadeCenterSpan[0]   = CachedFineSunCascade.CenterWorld.X;
    Uniforms.FineCascadeCenterSpan[1]   = CachedFineSunCascade.CenterWorld.Y;
    Uniforms.FineCascadeCenterSpan[2]   = CachedFineSunCascade.CenterWorld.Z;
    Uniforms.FineCascadeCenterSpan[3]   = CachedFineSunCascade.HalfSpanMeters;
    Uniforms.SunCascadeCenterSpan[0]    = CachedSunCascade.CenterWorld.X;
    Uniforms.SunCascadeCenterSpan[1]    = CachedSunCascade.CenterWorld.Y;
    Uniforms.SunCascadeCenterSpan[2]    = CachedSunCascade.CenterWorld.Z;
    Uniforms.SunCascadeCenterSpan[3]    = CachedSunCascade.HalfSpanMeters;
    Uniforms.SunCascadeRightRes[0]      = CachedSunCascade.LightRightAxis.X;
    Uniforms.SunCascadeRightRes[1]      = CachedSunCascade.LightRightAxis.Y;
    Uniforms.SunCascadeRightRes[2]      = CachedSunCascade.LightRightAxis.Z;
    Uniforms.SunCascadeRightRes[3]      = static_cast<float>(CachedSunCascade.ResolutionTexels);
    Uniforms.SunCascadeUpDepth[0]       = CachedSunCascade.LightUpAxis.X;
    Uniforms.SunCascadeUpDepth[1]       = CachedSunCascade.LightUpAxis.Y;
    Uniforms.SunCascadeUpDepth[2]       = CachedSunCascade.LightUpAxis.Z;
    Uniforms.SunCascadeUpDepth[3]       = CachedSunCascade.DepthExtentMeters;
    Uniforms.SunCascadeForwardPad[0]    = CachedSunCascade.LightForwardAxis.X;
    Uniforms.SunCascadeForwardPad[1]    = CachedSunCascade.LightForwardAxis.Y;
    Uniforms.SunCascadeForwardPad[2]    = CachedSunCascade.LightForwardAxis.Z;
    Uniforms.SurfelStepControl[3]       = UploadedCwbvhTlasNodeCount;

    RetirePendingPrecompute(true);

    constexpr uint64_t UniformStrideBytes = 8192ull;
    EnsureBufferCapacity(PrecomputeUniformBuffer, UniformStrideBytes * 4ull, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    uint8_t* UniformHostBytes = reinterpret_cast<uint8_t*>(PrecomputeUniformBuffer.HostAddress);
    EnsureBufferCapacity(ActiveClusterMaskBuffer, MaskSliceOffsetBytes * 2ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);

    const bool UseShadowHwRt =
        HardwareRayTracingActive &&
        (ShadowCascadeRtxProgramHandle != UINT32_MAX) &&
        (HardwareRtAccel.QueryTopLevelHandle() != VK_NULL_HANDLE) &&
        (UploadedClipRangeCount == 0u);
    const uint32_t ActiveShadowCascadeProg = UseShadowHwRt ? ShadowCascadeRtxProgramHandle : ShadowCascadeProgramHandle;

    auto ConstructPrecomputeSlots = [&](uint64_t UniOffs) -> std::array<ComputeSlotDescriptor, 53u>
    {
        return {{
            {  0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, PrecomputeUniformBuffer.BufferHandle,         sizeof(WorldViewportUniformBlockStd140), UniOffs },
            {  1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BvhEntryBuffer.BufferHandle,                  VK_WHOLE_SIZE },
            {  2u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ShadedTriangleBuffer.BufferHandle,            VK_WHOLE_SIZE },
            {  3u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, MaterialEntryBuffer.BufferHandle,             VK_WHOLE_SIZE },
            {  4u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, OutputPixelBuffer.BufferHandle,               VK_WHOLE_SIZE },
            {  5u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SolarShadowDepthBuffer.BufferHandle,          VK_WHOLE_SIZE },
            {  6u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, AccumulationHdrBuffer.BufferHandle,           VK_WHOLE_SIZE },
            {  7u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, AtmosphericSkyViewLutBuffer.BufferHandle,     VK_WHOLE_SIZE },
            {  8u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, LunarSurfaceAtlasBuffer.BufferHandle,         VK_WHOLE_SIZE },
            {  9u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BakedLensFlareAtlasBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 10u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, GBufPosMaskBuffer.BufferHandle,               VK_WHOLE_SIZE },
            { 11u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, GBufNormAoBuffer.BufferHandle,                VK_WHOLE_SIZE },
            { 12u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, GBufDirectBaseBuffer.BufferHandle,            VK_WHOLE_SIZE },
            { 13u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, GBufSunContribBuffer.BufferHandle,            VK_WHOLE_SIZE },
            { 14u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, GBufAlbedoBuffer.BufferHandle,                VK_WHOLE_SIZE },
            { 15u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PingShadowAoBuffer.BufferHandle,              VK_WHOLE_SIZE },
            { 16u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PongShadowAoBuffer.BufferHandle,              VK_WHOLE_SIZE },
            { 17u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CloudRadiometricBuffer.BufferHandle,          VK_WHOLE_SIZE },
            { 18u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ProjectedCatalogStarBuffer.BufferHandle,      VK_WHOLE_SIZE },
            { 19u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, StellarTileBinsBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 20u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PlanetaryCloudNoiseBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 21u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, RawCatalogStarBuffer.BufferHandle,            VK_WHOLE_SIZE },
            { 22u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PhotometricProfileTableBuffer.BufferHandle,   VK_WHOLE_SIZE },
            { 23u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PhotometricLampEntryBuffer.BufferHandle,      VK_WHOLE_SIZE },
            { 24u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PingIndirectIrradianceBuffer.BufferHandle,    VK_WHOLE_SIZE },
            { 25u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PongIndirectIrradianceBuffer.BufferHandle,    VK_WHOLE_SIZE },
            { 26u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ActiveClusterMaskBuffer.BufferHandle,         MaskSliceOffsetBytes, 0ull },
            { 27u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrimaryVisImage2D.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 28u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CockpitDisplayAtlasBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 29u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, EmissiveTriangleBuffer.BufferHandle,          VK_WHOLE_SIZE },
            { 30u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, EmissiveClusterBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 31u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelRadiosityBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 32u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PortalPairBuffer.BufferHandle,                VK_WHOLE_SIZE },
            { 33u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ClipInstanceRangeBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 34u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PingDirectDiffuseBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 35u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PongDirectDiffuseBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 36u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_NULL_HANDLE, 0ull, 0ull, PrimaryVisDepthImage2D.ViewHandle, NearestClampSampler2D, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL },
            MakeWorldAccelSlot37(UseShadowHwRt, HardwareRtAccel.QueryTopLevelHandle(), CwbvhNodeBuffer.BufferHandle),
            { 38u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CwbvhTriBuffer.BufferHandle,                  VK_WHOLE_SIZE },
            { 39u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CwbvhTriShadingBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 40u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CwbvhTlasNodeBuffer.BufferHandle,             VK_WHOLE_SIZE },
            { 41u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CwbvhTlasInstanceBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 42u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CwbvhTlasPrimIndexBuffer.BufferHandle,        VK_WHOLE_SIZE },
            { 43u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ClusterVertexPoolBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 44u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ClusterIndexPoolBuffer.BufferHandle,          VK_WHOLE_SIZE },
            { 45u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ClusterTriAttribPoolBuffer.BufferHandle,      VK_WHOLE_SIZE },
            { 46u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ClusterHeaderPoolBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 47u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ClusterInstanceTableBuffer.BufferHandle,      VK_WHOLE_SIZE },
            { 48u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VisibleClusterDrawBuffer.BufferHandle,        VK_WHOLE_SIZE },
            { 49u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, TemporalIndirectBufferA.BufferHandle,         VK_WHOLE_SIZE },
            { 50u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, TemporalIndirectBufferB.BufferHandle,         VK_WHOLE_SIZE },
            { 51u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, TemporalMomentsBufferA.BufferHandle,          VK_WHOLE_SIZE },
            { 52u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, TemporalMomentsBufferB.BufferHandle,          VK_WHOLE_SIZE },
        }};
    };

    DispatchEncoder.SelectDescriptorRingSlot(2u);
    DispatchEncoder.ResetTransientDescriptors();
    VkCommandBuffer Cmd = BoundDevice->BeginSingleTimeCommands();
    if (Cmd == VK_NULL_HANDLE)
    {
        return false;
    }

    RecordPendingCwbvhTlasUpload(Cmd, 0u);

    if (AtmoActive)
    {
        DispatchGpuSkyViewLut(Cmd, Scene);
    }

    const bool HasActiveSolarIrradiance =
        (EffectiveSunIrrad.R + EffectiveSunIrrad.G + EffectiveSunIrrad.B) > 1.0e-5f;
    const bool DoFineShadow   = HasActiveSolarIrradiance && ((EffectiveMask & kPrecomputeFineShadow) != 0u);
    const bool DoCoarseShadow = HasActiveSolarIrradiance && ((EffectiveMask & kPrecomputeCoarseShadow) != 0u);

    if ((UploadedBvhCount == 0u && UploadedCwbvhTlasNodeCount == 0u) || !HasActiveSolarIrradiance)
    {
        vkCmdFillBuffer(Cmd, SolarShadowDepthBuffer.BufferHandle, 0ull, ShadowDepthBytes, 0x49742400u); // 1.0e6f
    }
    else if (DoFineShadow || DoCoarseShadow)
    {
        WorldViewportUniformBlockStd140 ShadowUni = Uniforms;
        ShadowUni.GiControlParams[1] = (!DoFineShadow && DoCoarseShadow) ? 1u : 0u;
        std::memcpy(UniformHostBytes, &ShadowUni, sizeof(ShadowUni));

        const uint32_t CascadeCount = (DoFineShadow && DoCoarseShadow) ? 2u : 1u;
        const uint32_t MaxActiveRes = DoFineShadow
            ? std::max(CachedFineSunCascade.ResolutionTexels, DoCoarseShadow ? CachedSunCascade.ResolutionTexels : 0u)
            : CachedSunCascade.ResolutionTexels;
        const uint32_t ShadowGroups = (MaxActiveRes + 7u) / 8u;
        const auto CascadeSlots = ConstructPrecomputeSlots(0ull);
        if (!DispatchEncoder.EncodeComputeDispatch(Cmd, ActiveShadowCascadeProg, CascadeSlots, ShadowGroups, ShadowGroups, CascadeCount))
        {
            BoundDevice->FreeCommandBuffer(Cmd);
            return false;
        }
    }

    VkMemoryBarrier DoneBarrier {};
    DoneBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    DoneBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    DoneBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0u,
        1u,
        &DoneBarrier,
        0u,
        nullptr,
        0u,
        nullptr);

    PendingPrecomputeSignal = BoundDevice->DispatchCommandBufferAsync(Cmd);
    PendingPrecomputeCmd    = Cmd;
    return true;
}

void VulkanWorldRenderSequence::UploadSolarCascadeDepth(const WorldSceneSpecification& Scene)
{
    if (!QueryReady())
    {
        return;
    }

    if (DispatchGpuScenePrecompute(Scene))
    {
        return;
    }

    const Mathematics::Axis3D FocusCenter = (Scene.SceneTree.RootBoundsMin + Scene.SceneTree.RootBoundsMax) * 0.5f;
    SolarShadowSequence::BuildTwoCascadeContactClips(Scene.Sun, FocusCenter, Scene.SceneTree, CachedFineSunCascade, CachedSunCascade);
    if (!CachedFineSunCascade.ClosestLightDepth.empty() && !CachedSunCascade.ClosestLightDepth.empty())
    {
        CoarseShadowOffsetTexels = static_cast<uint32_t>(CachedFineSunCascade.ClosestLightDepth.size());
        static thread_local std::vector<float> CombinedShadowDepthScratch {};
        CombinedShadowDepthScratch.resize(CachedFineSunCascade.ClosestLightDepth.size() + CachedSunCascade.ClosestLightDepth.size());
        std::memcpy(CombinedShadowDepthScratch.data(), CachedFineSunCascade.ClosestLightDepth.data(), CachedFineSunCascade.ClosestLightDepth.size() * sizeof(float));
        std::memcpy(CombinedShadowDepthScratch.data() + CachedFineSunCascade.ClosestLightDepth.size(), CachedSunCascade.ClosestLightDepth.data(), CachedSunCascade.ClosestLightDepth.size() * sizeof(float));
        UploadToDeviceBuffer(SolarShadowDepthBuffer, CombinedShadowDepthScratch.data(), CombinedShadowDepthScratch.size() * sizeof(float), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    }
    else
    {
        CoarseShadowOffsetTexels = 0u;

        // CRITICAL: the cascade table has just been replaced by its 64 B placeholder, so every
        // resolution/half-span the shaders use to index it must be invalidated in the SAME step.
        // Leaving a previous level's (or previous engine's) resolutions in place made the shaders
        // compute texel indices against a 16-float buffer, which is an out-of-bounds device read and
        // surfaces as VK_ERROR_DEVICE_LOST at present time when switching engines or levels.
        CachedFineSunCascade.ResolutionTexels = 0u;
        CachedFineSunCascade.HalfSpanMeters   = 0.0f;
        CachedFineSunCascade.DepthExtentMeters = 0.0f;
        CachedSunCascade.ResolutionTexels     = 0u;
        CachedSunCascade.HalfSpanMeters       = 0.0f;
        CachedSunCascade.DepthExtentMeters    = 0.0f;

        const float FallbackDepth[4]{ 60.0f, 60.0f, 60.0f, 60.0f };
        UploadToDeviceBuffer(SolarShadowDepthBuffer, FallbackDepth, sizeof(FallbackDepth), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    }
}

void VulkanWorldRenderSequence::SynchronizeStokesSurfelPortalBuffers(
    const WorldSceneSpecification& Scene,
    bool                           UpdateSurfelPool)
{
    if (!QueryReady())
    {
        return;
    }

    auto TransformPointByInst = [](const RigidClusterInstance& Inst, const Mathematics::Axis3D& LocalP) noexcept -> Mathematics::Axis3D
    {
        Mathematics::Axis3D Bx {}, By {}, Bz {};
        Mathematics::EvaluateEulerZyxBasisDegrees(
            { Inst.RotationXDegrees, Inst.RotationYDegrees, Inst.RotationZDegrees },
            Bx, By, Bz);
        const float ScaleU = Inst.UniformScale;
        const float SX     = LocalP.X * ScaleU * ((Inst.NonUniformScale.X > 1.0e-4f) ? Inst.NonUniformScale.X : 1.0f);
        const float SY     = LocalP.Y * ScaleU * ((Inst.NonUniformScale.Y > 1.0e-4f) ? Inst.NonUniformScale.Y : 1.0f);
        const float SZ     = LocalP.Z * ScaleU * ((Inst.NonUniformScale.Z > 1.0e-4f) ? Inst.NonUniformScale.Z : 1.0f);
        return {
            Inst.WorldTranslation.X + Bx.X * SX + By.X * SY + Bz.X * SZ,
            Inst.WorldTranslation.Y + Bx.Y * SX + By.Y * SY + Bz.Y * SZ,
            Inst.WorldTranslation.Z + Bx.Z * SX + By.Z * SY + Bz.Z * SZ
        };
    };

    // -------------------------------------------------------------------------
    // 1. Live World-Space Emissive Triangles & Stokes/Spherical Luminaire Clusters
    //    Fast O(N_instances + N_lights) input signature skips the entire triangle scan on static/orbit frames!
    // -------------------------------------------------------------------------
    auto HashBytes64 = [](const void* Ptr, std::size_t Len, uint64_t Seed = Constants::Fnv1a64OffsetBasis) noexcept -> uint64_t
    {
        uint64_t H = Seed;
        const auto* Bytes = reinterpret_cast<const uint8_t*>(Ptr);
        for (std::size_t I = 0u; I < Len; ++I)
        {
            H ^= static_cast<uint64_t>(Bytes[I]);
            H *= Constants::Fnv1a64Prime;
        }
        return H;
    };

    uint64_t EmissiveInputSig = Constants::Fnv1a64OffsetBasis;
    const uint32_t MatSlotCount = Scene.MaterialRegister.QuerySlotCount();
    EmissiveInputSig = HashBytes64(&CachedMaterialEntriesSignature, sizeof(CachedMaterialEntriesSignature), EmissiveInputSig);
    EmissiveInputSig = HashBytes64(&MatSlotCount, sizeof(MatSlotCount), EmissiveInputSig);
    // Mix live emissive material properties directly in case materials mutated without SynchronizeMaterialEntriesIfChanged
    static thread_local std::vector<Mathematics::LinearRGB> EmissiveMatRadiance {};
    static thread_local std::vector<float>                  EmissiveMatLum      {};
    EmissiveMatRadiance.assign(MatSlotCount, Mathematics::LinearRGB {});
    EmissiveMatLum.assign(MatSlotCount, 0.0f);
    bool AnyEmissiveMaterial = false;
    for (uint32_t MIdx = 0u; MIdx < MatSlotCount; ++MIdx)
    {
        const auto& Mat = Scene.MaterialRegister.InspectAuthoredMaterial(static_cast<uint16_t>(MIdx));
        if (Mat.PorosityLight.DynamicDisplaySlot == 0u)
        {
            const auto Em  = MaterialSpace::Scattering::EvaluatePlanckianBlackbodyRadiance(Mat.PorosityLight);
            const float Lu = 0.2126f * Em.R + 0.7152f * Em.G + 0.0722f * Em.B;
            if (Lu > 0.04f)
            {
                EmissiveMatRadiance[MIdx] = Em;
                EmissiveMatLum[MIdx]      = Lu;
                AnyEmissiveMaterial       = true;
                EmissiveInputSig = HashBytes64(&MIdx, sizeof(MIdx), EmissiveInputSig);
                EmissiveInputSig = HashBytes64(&Em, sizeof(Em), EmissiveInputSig);
            }
        }
    }
    const uint32_t InstCountU32 = static_cast<uint32_t>(Scene.ClusterInstances.size());
    EmissiveInputSig = HashBytes64(&InstCountU32, sizeof(InstCountU32), EmissiveInputSig);
    for (const RigidClusterInstance& Inst : Scene.ClusterInstances)
    {
        const uint8_t Flags = static_cast<uint8_t>((Inst.VisibilityEnabled ? 1u : 0u) | (Inst.AnalyticalShapeCode << 1u));
        const uintptr_t PyrAddr = reinterpret_cast<uintptr_t>(Inst.PyramidAsset);
        EmissiveInputSig = HashBytes64(&Flags, sizeof(Flags), EmissiveInputSig);
        EmissiveInputSig = HashBytes64(&Inst.MaterialSlot, sizeof(Inst.MaterialSlot), EmissiveInputSig);
        EmissiveInputSig = HashBytes64(&PyrAddr, sizeof(PyrAddr), EmissiveInputSig);
        EmissiveInputSig = HashBytes64(&Inst.WorldTranslation, sizeof(Inst.WorldTranslation), EmissiveInputSig);
        EmissiveInputSig = HashBytes64(&Inst.RotationXDegrees, sizeof(Inst.RotationXDegrees), EmissiveInputSig);
        EmissiveInputSig = HashBytes64(&Inst.RotationYDegrees, sizeof(Inst.RotationYDegrees), EmissiveInputSig);
        EmissiveInputSig = HashBytes64(&Inst.RotationZDegrees, sizeof(Inst.RotationZDegrees), EmissiveInputSig);
        EmissiveInputSig = HashBytes64(&Inst.UniformScale, sizeof(Inst.UniformScale), EmissiveInputSig);
        EmissiveInputSig = HashBytes64(&Inst.NonUniformScale, sizeof(Inst.NonUniformScale), EmissiveInputSig);
        EmissiveInputSig = HashBytes64(&Inst.LocalHalfExtents, sizeof(Inst.LocalHalfExtents), EmissiveInputSig);
    }
    for (const auto& Quad : Scene.AreaLights)
    {
        EmissiveInputSig = HashBytes64(&Quad.CenterWorld, sizeof(Quad.CenterWorld), EmissiveInputSig);
        EmissiveInputSig = HashBytes64(&Quad.HalfWidthMeters, sizeof(Quad.HalfWidthMeters), EmissiveInputSig);
        EmissiveInputSig = HashBytes64(&Quad.HalfHeightMeters, sizeof(Quad.HalfHeightMeters), EmissiveInputSig);
        EmissiveInputSig = HashBytes64(&Quad.EmittedRadiance, sizeof(Quad.EmittedRadiance), EmissiveInputSig);
    }
    for (const auto& Lamp : Scene.PhotometricRadiators)
    {
        EmissiveInputSig = HashBytes64(&Lamp.PositionWorld, sizeof(Lamp.PositionWorld), EmissiveInputSig);
        EmissiveInputSig = HashBytes64(&Lamp.PeakIntensityRgb, sizeof(Lamp.PeakIntensityRgb), EmissiveInputSig);
    }
    if (Scene.ClusterInstances.empty())
    {
        const std::size_t PrimCount = Scene.SceneTree.Primitives.size();
        EmissiveInputSig = HashBytes64(&PrimCount, sizeof(PrimCount), EmissiveInputSig);
    }

    if (EmissiveInputSig != LastEmissiveInputSignature || EmissiveClusterBuffer.BufferHandle == VK_NULL_HANDLE)
    {
    static thread_local std::vector<GpuEmissiveTriangle80> EmissiveTris     {};
    static thread_local std::vector<GpuEmissiveCluster64>  EmissiveClusters {};
    EmissiveTris.clear();
    EmissiveClusters.clear();
    EmissiveTris.reserve(512u);
    EmissiveClusters.reserve(32u);

    constexpr uint32_t MaxGpuEmissiveTris     = 512u;
    constexpr uint32_t MaxGpuEmissiveClusters = 32u;

    auto AppendClusterFromTris = [&](
        uint32_t StartIdx,
        uint32_t EndIdx,
        uint32_t InstOrdinal,
        float    SphereRadiusM)
    {
        if (EndIdx <= StartIdx || EmissiveClusters.size() >= MaxGpuEmissiveClusters)
        {
            return;
        }
        Mathematics::Axis3D FluxCenter { 0.0f, 0.0f, 0.0f };
        Mathematics::Axis3D MeanNormal { 0.0f, 0.0f, 0.0f };
        float MeanR = 0.0f, MeanG = 0.0f, MeanB = 0.0f;
        float TotalWeight = 0.0f;
        float TotalArea   = 0.0f;
        for (uint32_t K = StartIdx; K < EndIdx; ++K)
        {
            const auto& T = EmissiveTris[K];
            const Mathematics::Axis3D Centroid {
                (T.VertexAPad[0] + T.VertexBPad[0] + T.VertexCPad[0]) * (1.0f / 3.0f),
                (T.VertexAPad[1] + T.VertexBPad[1] + T.VertexCPad[1]) * (1.0f / 3.0f),
                (T.VertexAPad[2] + T.VertexBPad[2] + T.VertexCPad[2]) * (1.0f / 3.0f)
            };
            const float Area = std::max(1.0e-5f, T.VertexBPad[3]);
            const float W    = Area * std::max(0.01f, T.LinearRadiance[3]);
            FluxCenter  = FluxCenter + Centroid * W;
            MeanNormal  = MeanNormal + Mathematics::Axis3D{ T.UnitNormalPad[0], T.UnitNormalPad[1], T.UnitNormalPad[2] } * Area;
            MeanR      += T.LinearRadiance[0] * Area;
            MeanG      += T.LinearRadiance[1] * Area;
            MeanB      += T.LinearRadiance[2] * Area;
            TotalWeight += W;
            TotalArea   += Area;
        }
        if (TotalWeight <= 1.0e-6f || TotalArea <= 1.0e-6f)
        {
            EmissiveTris.resize(StartIdx);
            return;
        }
        FluxCenter = FluxCenter * (1.0f / TotalWeight);
        // Avoid double-lighting physical softbox silk meshes lying right on an explicit Scene.AreaLights plane,
        // without swallowing vehicle headlights/taillights or desk screens meters below the ceiling!
        if (SphereRadiusM <= 0.0f)
        {
            for (const auto& Quad : Scene.AreaLights)
            {
                const Mathematics::Axis3D QuadNormal = Mathematics::NormalizeAxis(
                    Mathematics::EvaluateCross(Quad.RightTangent, Quad.UpBitangent),
                    { 0.0f, 0.0f, -1.0f });
                const Mathematics::Axis3D Delta = FluxCenter - Quad.CenterWorld;
                const float PlaneDist = std::fabs(Mathematics::EvaluateDot(Delta, QuadNormal));
                const float ProjU     = std::fabs(Mathematics::EvaluateDot(Delta, Quad.RightTangent));
                const float ProjV     = std::fabs(Mathematics::EvaluateDot(Delta, Quad.UpBitangent));
                if (PlaneDist <= 0.45f &&
                    ProjU <= std::max(0.55f, Quad.HalfWidthMeters * 1.12f) &&
                    ProjV <= std::max(0.55f, Quad.HalfHeightMeters * 1.12f))
                {
                    EmissiveTris.resize(StartIdx);
                    return;
                }
            }
            for (const auto& Lamp : Scene.PhotometricRadiators)
            {
                if (Mathematics::EvaluateLength(FluxCenter - Lamp.PositionWorld) <= 0.55f)
                {
                    EmissiveTris.resize(StartIdx);
                    return;
                }
            }
        }
        const Mathematics::Axis3D UnitMeanN = Mathematics::NormalizeAxis(MeanNormal, { 0.0f, 0.0f, 1.0f });
        float MaxRad = SphereRadiusM;
        for (uint32_t K = StartIdx; K < EndIdx; ++K)
        {
            const auto& T = EmissiveTris[K];
            const Mathematics::Axis3D C0{ T.VertexAPad[0], T.VertexAPad[1], T.VertexAPad[2] };
            const Mathematics::Axis3D C1{ T.VertexBPad[0], T.VertexBPad[1], T.VertexBPad[2] };
            const Mathematics::Axis3D C2{ T.VertexCPad[0], T.VertexCPad[1], T.VertexCPad[2] };
            MaxRad = std::max(MaxRad, Mathematics::EvaluateLength(C0 - FluxCenter));
            MaxRad = std::max(MaxRad, Mathematics::EvaluateLength(C1 - FluxCenter));
            MaxRad = std::max(MaxRad, Mathematics::EvaluateLength(C2 - FluxCenter));
        }

        GpuEmissiveCluster64 Cl {};
        Cl.CenterRadius[0]     = FluxCenter.X;
        Cl.CenterRadius[1]     = FluxCenter.Y;
        Cl.CenterRadius[2]     = FluxCenter.Z;
        Cl.CenterRadius[3]     = std::max(0.05f, MaxRad);
        Cl.MeanNormalSphere[0] = UnitMeanN.X;
        Cl.MeanNormalSphere[1] = UnitMeanN.Y;
        Cl.MeanNormalSphere[2] = UnitMeanN.Z;
        Cl.MeanNormalSphere[3] = SphereRadiusM;
        Cl.MeanRadianceArea[0] = MeanR / TotalArea;
        Cl.MeanRadianceArea[1] = MeanG / TotalArea;
        Cl.MeanRadianceArea[2] = MeanB / TotalArea;
        Cl.MeanRadianceArea[3] = TotalArea;
        Cl.TriRangeMask[0]    = StartIdx;
        Cl.TriRangeMask[1]    = EndIdx - StartIdx;
        Cl.TriRangeMask[2]    = (SphereRadiusM > 0.0f) ? 1u : 0u;
        Cl.TriRangeMask[3]    = InstOrdinal;
        EmissiveClusters.push_back(Cl);
    };

    if (AnyEmissiveMaterial && !Scene.ClusterInstances.empty())
    {
        // First register analytical spherical luminaires (e.g. DynamicEmissiveOrb) so they are never evicted when >32 vehicle lamp clusters exist
        for (uint32_t InstIdx = 0u; InstIdx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++InstIdx)
        {
            const RigidClusterInstance& Inst = Scene.ClusterInstances[InstIdx];
            if (!Inst.VisibilityEnabled || Inst.UniformScale <= 1.0e-4f || Inst.PyramidAsset == nullptr ||
                Inst.AnalyticalShapeCode != 2u || EmissiveClusters.size() >= MaxGpuEmissiveClusters)
            {
                continue;
            }
            const uint16_t MatId = Inst.MaterialSlot;
            if (MatId < MatSlotCount && EmissiveMatLum[MatId] > 0.15f)
            {
                const auto  Em      = EmissiveMatRadiance[MatId];
                const float SphereR = std::max(0.05f, Inst.LocalHalfExtents.X * Inst.UniformScale);
                GpuEmissiveCluster64 Cl {};
                Cl.CenterRadius[0]     = Inst.WorldTranslation.X;
                Cl.CenterRadius[1]     = Inst.WorldTranslation.Y;
                Cl.CenterRadius[2]     = Inst.WorldTranslation.Z;
                Cl.CenterRadius[3]     = SphereR;
                Cl.MeanNormalSphere[0] = 0.0f;
                Cl.MeanNormalSphere[1] = 0.0f;
                Cl.MeanNormalSphere[2] = 1.0f;
                Cl.MeanNormalSphere[3] = SphereR;
                Cl.MeanRadianceArea[0] = Em.R;
                Cl.MeanRadianceArea[1] = Em.G;
                Cl.MeanRadianceArea[2] = Em.B;
                Cl.MeanRadianceArea[3] = 4.0f * Constants::PiFloat * SphereR * SphereR;
                Cl.TriRangeMask[0]     = 0u;
                Cl.TriRangeMask[1]     = 0u;
                Cl.TriRangeMask[2]     = 1u;
                Cl.TriRangeMask[3]     = InstIdx;
                EmissiveClusters.push_back(Cl);
            }
        }

        for (uint32_t InstIdx = 0u; InstIdx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++InstIdx)
        {
            const RigidClusterInstance& Inst = Scene.ClusterInstances[InstIdx];
            if (!Inst.VisibilityEnabled || Inst.UniformScale <= 1.0e-4f || Inst.PyramidAsset == nullptr || EmissiveClusters.size() >= MaxGpuEmissiveClusters)
            {
                continue;
            }
            if (Inst.AnalyticalShapeCode == 2u && Inst.MaterialSlot < MatSlotCount && EmissiveMatLum[Inst.MaterialSlot] > 0.15f)
            {
                continue;
            }
            const auto& Asset = *Inst.PyramidAsset;

            // Collect world-space emissive triangles grouped by material slot (O(1) precomputed emissive lookup!)
            struct EmissiveMaterialBucket
            {
                uint16_t                           MaterialId = 0u;
                std::vector<GpuEmissiveTriangle80> Triangles  {};
                Mathematics::Axis3D                BMin       {  1.0e9f,  1.0e9f,  1.0e9f };
                Mathematics::Axis3D                BMax       { -1.0e9f, -1.0e9f, -1.0e9f };
            };
            std::vector<EmissiveMaterialBucket> InstBuckets;
            for (const auto& Clust : Asset.Clusters)
            {
                if (Clust.HierarchyLevel != 0u)
                {
                    continue;
                }
                for (uint32_t K = 0u; K < Clust.TriangleCount; ++K)
                {
                    const uint32_t TriIdx = Clust.TriangleStartOffset + K;
                    if (TriIdx >= Asset.Triangles.size())
                    {
                        break;
                    }
                    const auto& Tri = Asset.Triangles[TriIdx];
                    const uint16_t MatId = (Tri.MaterialOrdinal < MatSlotCount)
                        ? Tri.MaterialOrdinal
                        : Inst.MaterialSlot;
                    if (MatId >= MatSlotCount || EmissiveMatLum[MatId] <= 0.04f)
                    {
                        continue;
                    }
                    const auto  Em  = EmissiveMatRadiance[MatId];
                    const float Lum = EmissiveMatLum[MatId];
                    EmissiveMaterialBucket* Bucket = nullptr;
                    for (auto& Existing : InstBuckets)
                    {
                        if (Existing.MaterialId == MatId)
                        {
                            Bucket = &Existing;
                            break;
                        }
                    }
                    if (Bucket == nullptr)
                    {
                        if (InstBuckets.size() >= 6u)
                        {
                            continue;
                        }
                        InstBuckets.push_back(EmissiveMaterialBucket{ MatId, {}, { 1.0e9f, 1.0e9f, 1.0e9f }, { -1.0e9f, -1.0e9f, -1.0e9f } });
                        Bucket = &InstBuckets.back();
                    }
                    if (Bucket->Triangles.size() >= 32u)
                    {
                        continue;
                    }
                    const Mathematics::Axis3D V0 = TransformPointByInst(Inst, Asset.Positions[Tri.VertexIndex0]);
                    const Mathematics::Axis3D V1 = TransformPointByInst(Inst, Asset.Positions[Tri.VertexIndex1]);
                    const Mathematics::Axis3D V2 = TransformPointByInst(Inst, Asset.Positions[Tri.VertexIndex2]);
                    const Mathematics::Axis3D CrossN = Mathematics::EvaluateCross(V1 - V0, V2 - V0);
                    const float Area = 0.5f * Mathematics::EvaluateLength(CrossN);
                    if (Area <= 1.0e-5f)
                    {
                        continue;
                    }
                    const Mathematics::Axis3D UnitN = Mathematics::NormalizeAxis(CrossN, { 0.0f, 0.0f, 1.0f });
                    GpuEmissiveTriangle80 OutT {};
                    OutT.VertexAPad[0]     = V0.X; OutT.VertexAPad[1] = V0.Y; OutT.VertexAPad[2] = V0.Z; OutT.VertexAPad[3] = static_cast<float>(InstIdx);
                    OutT.VertexBPad[0]     = V1.X; OutT.VertexBPad[1] = V1.Y; OutT.VertexBPad[2] = V1.Z; OutT.VertexBPad[3] = Area;
                    OutT.VertexCPad[0]     = V2.X; OutT.VertexCPad[1] = V2.Y; OutT.VertexCPad[2] = V2.Z; OutT.VertexCPad[3] = 0.0f;
                    OutT.UnitNormalPad[0]  = UnitN.X; OutT.UnitNormalPad[1] = UnitN.Y; OutT.UnitNormalPad[2] = UnitN.Z; OutT.UnitNormalPad[3] = 0.0f;
                    OutT.LinearRadiance[0] = Em.R; OutT.LinearRadiance[1] = Em.G; OutT.LinearRadiance[2] = Em.B; OutT.LinearRadiance[3] = Lum;
                    Bucket->Triangles.push_back(OutT);
                    Bucket->BMin.X = std::min({ Bucket->BMin.X, V0.X, V1.X, V2.X }); Bucket->BMax.X = std::max({ Bucket->BMax.X, V0.X, V1.X, V2.X });
                    Bucket->BMin.Y = std::min({ Bucket->BMin.Y, V0.Y, V1.Y, V2.Y }); Bucket->BMax.Y = std::max({ Bucket->BMax.Y, V0.Y, V1.Y, V2.Y });
                    Bucket->BMin.Z = std::min({ Bucket->BMin.Z, V0.Z, V1.Z, V2.Z }); Bucket->BMax.Z = std::max({ Bucket->BMax.Z, V0.Z, V1.Z, V2.Z });
                }
            }
            for (const auto& Bucket : InstBuckets)
            {
                if (Bucket.Triangles.empty() || EmissiveClusters.size() >= MaxGpuEmissiveClusters)
                {
                    break;
                }
                // Split spatially separated lamps of the same material (e.g. Left vs Right taillights / headlights)
                // so a Left + Right lamp pair NEVER merges into a single midpoint buried inside the car trunk/hood!
                struct SpatialLampSplit
                {
                    Mathematics::Axis3D                SumCenter { 0.0f, 0.0f, 0.0f };
                    float                              SumArea   = 0.0f;
                    Mathematics::Axis3D                BMin      {  1.0e9f,  1.0e9f,  1.0e9f };
                    Mathematics::Axis3D                BMax      { -1.0e9f, -1.0e9f, -1.0e9f };
                    std::vector<GpuEmissiveTriangle80> Tris      {};
                };
                constexpr float kSplitDistSq = 0.55f * 0.55f;
                std::vector<SpatialLampSplit> Splits {};
                for (const auto& TriEntry : Bucket.Triangles)
                {
                    const Mathematics::Axis3D C0{ TriEntry.VertexAPad[0], TriEntry.VertexAPad[1], TriEntry.VertexAPad[2] };
                    const Mathematics::Axis3D C1{ TriEntry.VertexBPad[0], TriEntry.VertexBPad[1], TriEntry.VertexBPad[2] };
                    const Mathematics::Axis3D C2{ TriEntry.VertexCPad[0], TriEntry.VertexCPad[1], TriEntry.VertexCPad[2] };
                    const Mathematics::Axis3D Cent = (C0 + C1 + C2) * (1.0f / 3.0f);
                    const float Area = std::max(1.0e-5f, TriEntry.VertexBPad[3]);
                    int32_t BestSplit = -1;
                    float   BestD2    = kSplitDistSq;
                    for (size_t Si = 0u; Si < Splits.size(); ++Si)
                    {
                        const Mathematics::Axis3D MeanC = Splits[Si].SumCenter * (1.0f / std::max(1.0e-6f, Splits[Si].SumArea));
                        const float D2 = Mathematics::EvaluateLengthSquared(Cent - MeanC);
                        if (D2 < BestD2)
                        {
                            BestD2    = D2;
                            BestSplit = static_cast<int32_t>(Si);
                        }
                    }
                    if (BestSplit < 0 && Splits.size() < 4u)
                    {
                        BestSplit = static_cast<int32_t>(Splits.size());
                        Splits.emplace_back();
                    }
                    else if (BestSplit < 0)
                    {
                        BestSplit = 0;
                    }
                    auto& Sp = Splits[static_cast<size_t>(BestSplit)];
                    Sp.SumCenter = Sp.SumCenter + Cent * Area;
                    Sp.SumArea  += Area;
                    Sp.BMin.X = std::min({ Sp.BMin.X, C0.X, C1.X, C2.X }); Sp.BMax.X = std::max({ Sp.BMax.X, C0.X, C1.X, C2.X });
                    Sp.BMin.Y = std::min({ Sp.BMin.Y, C0.Y, C1.Y, C2.Y }); Sp.BMax.Y = std::max({ Sp.BMax.Y, C0.Y, C1.Y, C2.Y });
                    Sp.BMin.Z = std::min({ Sp.BMin.Z, C0.Z, C1.Z, C2.Z }); Sp.BMax.Z = std::max({ Sp.BMax.Z, C0.Z, C1.Z, C2.Z });
                    Sp.Tris.push_back(TriEntry);
                }

                for (const auto& Sp : Splits)
                {
                    if (Sp.Tris.empty() || EmissiveClusters.size() >= MaxGpuEmissiveClusters)
                    {
                        break;
                    }
                    const uint32_t FirstClusterTri = static_cast<uint32_t>(EmissiveTris.size());
                    for (const auto& TriEntry : Sp.Tris)
                    {
                        if (EmissiveTris.size() >= MaxGpuEmissiveTris)
                        {
                            break;
                        }
                        EmissiveTris.push_back(TriEntry);
                    }
                    const uint32_t AddedCount = static_cast<uint32_t>(EmissiveTris.size()) - FirstClusterTri;
                    if (AddedCount > 0u)
                    {
                        const float ExtX = Sp.BMax.X - Sp.BMin.X;
                        const float ExtY = Sp.BMax.Y - Sp.BMin.Y;
                        const float ExtZ = Sp.BMax.Z - Sp.BMin.Z;
                        const float MaxExt = std::max({ ExtX, ExtY, ExtZ });
                        const float MinExt = std::min({ ExtX, ExtY, ExtZ });
                        const float DetectedSphereR = (AddedCount >= 12u && MaxExt < 2.2f && MinExt > MaxExt * 0.72f)
                            ? (0.5f * (ExtX + ExtY + ExtZ) * (1.0f / 3.0f))
                            : 0.0f;
                        AppendClusterFromTris(FirstClusterTri, static_cast<uint32_t>(EmissiveTris.size()), InstIdx, DetectedSphereR);
                    }
                }
            }
        }
    }
    else if (AnyEmissiveMaterial)
    {
        uint32_t FirstFallback = 0u;
        for (const auto& Prim : Scene.SceneTree.Primitives)
        {
            if (EmissiveTris.size() >= MaxGpuEmissiveTris)
            {
                break;
            }
            if (Prim.MaterialOrdinal >= MatSlotCount || EmissiveMatLum[Prim.MaterialOrdinal] <= 0.04f)
            {
                continue;
            }
            const auto  Em  = EmissiveMatRadiance[Prim.MaterialOrdinal];
            const float Lum = EmissiveMatLum[Prim.MaterialOrdinal];
            const Mathematics::Axis3D V0 = Prim.Corner0;
            const Mathematics::Axis3D V1 = Prim.Corner0 + Prim.Edge01;
            const Mathematics::Axis3D V2 = Prim.Corner0 + Prim.Edge02;
            const Mathematics::Axis3D CrossN = Mathematics::EvaluateCross(Prim.Edge01, Prim.Edge02);
            const float Area = 0.5f * Mathematics::EvaluateLength(CrossN);
            if (Area <= 1.0e-5f)
            {
                continue;
            }
            const Mathematics::Axis3D UnitN = Mathematics::NormalizeAxis(CrossN, { 0.0f, 0.0f, 1.0f });
            GpuEmissiveTriangle80 OutT {};
            OutT.VertexAPad[0]     = V0.X; OutT.VertexAPad[1] = V0.Y; OutT.VertexAPad[2] = V0.Z; OutT.VertexAPad[3] = 0.0f;
            OutT.VertexBPad[0]     = V1.X; OutT.VertexBPad[1] = V1.Y; OutT.VertexBPad[2] = V1.Z; OutT.VertexBPad[3] = Area;
            OutT.VertexCPad[0]     = V2.X; OutT.VertexCPad[1] = V2.Y; OutT.VertexCPad[2] = V2.Z; OutT.VertexCPad[3] = 0.0f;
            OutT.UnitNormalPad[0]  = UnitN.X; OutT.UnitNormalPad[1] = UnitN.Y; OutT.UnitNormalPad[2] = UnitN.Z; OutT.UnitNormalPad[3] = 0.0f;
            OutT.LinearRadiance[0] = Em.R; OutT.LinearRadiance[1] = Em.G; OutT.LinearRadiance[2] = Em.B; OutT.LinearRadiance[3] = Lum;
            EmissiveTris.push_back(OutT);
        }
        if (!EmissiveTris.empty())
        {
            AppendClusterFromTris(FirstFallback, static_cast<uint32_t>(EmissiveTris.size()), 0u, 0.0f);
        }
    }

    UploadedEmissiveTriCount     = static_cast<uint32_t>(EmissiveTris.size());
    UploadedEmissiveClusterCount = static_cast<uint32_t>(EmissiveClusters.size());
    if (EmissiveTris.empty())
    {
        EmissiveTris.emplace_back();
    }
    if (EmissiveClusters.empty())
    {
        EmissiveClusters.emplace_back();
    }
    uint64_t EmissiveSig = HashBytes64(EmissiveClusters.data(), EmissiveClusters.size() * sizeof(GpuEmissiveCluster64));
    EmissiveSig = HashBytes64(EmissiveTris.data(), EmissiveTris.size() * sizeof(GpuEmissiveTriangle80), EmissiveSig);
    EmissiveSig ^= (static_cast<uint64_t>(UploadedEmissiveClusterCount) << 32u) | UploadedEmissiveTriCount;
    const bool EmissivesChanged = (EmissiveSig != CachedEmissiveBufferSignature) || (EmissiveClusterBuffer.BufferHandle == VK_NULL_HANDLE);
    if (EmissivesChanged)
    {
        UploadHostVisibleBuffer(EmissiveTriangleBuffer, EmissiveTris.data(), EmissiveTris.size() * sizeof(GpuEmissiveTriangle80), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        UploadHostVisibleBuffer(EmissiveClusterBuffer, EmissiveClusters.data(), EmissiveClusters.size() * sizeof(GpuEmissiveCluster64), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        CachedEmissiveBufferSignature = EmissiveSig;
    }
    LastEmissiveInputSignature = EmissiveInputSig;
    }

    // -------------------------------------------------------------------------
    // 2. Multi-World 2D Planar Portals (all 5 shapes + custom 32-vert cutouts)
    // -------------------------------------------------------------------------
    static thread_local std::vector<GpuPortalPair544> GpuPortals {};
    GpuPortals.clear();
    const uint32_t PortalCount = std::min<uint32_t>(8u, static_cast<uint32_t>(Scene.Portals.size()));
    GpuPortals.reserve(std::max(1u, PortalCount));
    for (uint32_t PIdx = 0u; PIdx < PortalCount; ++PIdx)
    {
        World::PortalPairSpecification CopyP = Scene.Portals[PIdx];
        CopyP.NormalizeAxes();
        GpuPortalPair544 OutP {};
        OutP.EntryCenterHalfW[0]   = CopyP.Entry.CenterWorld.X;
        OutP.EntryCenterHalfW[1]   = CopyP.Entry.CenterWorld.Y;
        OutP.EntryCenterHalfW[2]   = CopyP.Entry.CenterWorld.Z;
        OutP.EntryCenterHalfW[3]   = CopyP.HalfWidthMeters;
        OutP.EntryRightHalfH[0]    = CopyP.Entry.RightAxisWorld.X;
        OutP.EntryRightHalfH[1]    = CopyP.Entry.RightAxisWorld.Y;
        OutP.EntryRightHalfH[2]    = CopyP.Entry.RightAxisWorld.Z;
        OutP.EntryRightHalfH[3]    = CopyP.HalfHeightMeters;
        OutP.EntryUpRimThick[0]    = CopyP.Entry.UpAxisWorld.X;
        OutP.EntryUpRimThick[1]    = CopyP.Entry.UpAxisWorld.Y;
        OutP.EntryUpRimThick[2]    = CopyP.Entry.UpAxisWorld.Z;
        OutP.EntryUpRimThick[3]    = CopyP.RimThicknessMeters;
        OutP.EntryNormalRegion[0]  = CopyP.Entry.NormalAxisWorld.X;
        OutP.EntryNormalRegion[1]  = CopyP.Entry.NormalAxisWorld.Y;
        OutP.EntryNormalRegion[2]  = CopyP.Entry.NormalAxisWorld.Z;
        OutP.EntryNormalRegion[3]  = static_cast<float>(CopyP.Entry.WorldRegionOrdinal);
        OutP.EntryRimColorShape[0] = CopyP.RimColorEntryRgb.R;
        OutP.EntryRimColorShape[1] = CopyP.RimColorEntryRgb.G;
        OutP.EntryRimColorShape[2] = CopyP.RimColorEntryRgb.B;
        OutP.EntryRimColorShape[3] = static_cast<float>(static_cast<uint32_t>(CopyP.Shape));

        OutP.ExitCenterPolySides[0] = CopyP.Exit.CenterWorld.X;
        OutP.ExitCenterPolySides[1] = CopyP.Exit.CenterWorld.Y;
        OutP.ExitCenterPolySides[2] = CopyP.Exit.CenterWorld.Z;
        OutP.ExitCenterPolySides[3] = static_cast<float>(CopyP.PolygonSides);
        OutP.ExitRightVertCount[0]  = CopyP.Exit.RightAxisWorld.X;
        OutP.ExitRightVertCount[1]  = CopyP.Exit.RightAxisWorld.Y;
        OutP.ExitRightVertCount[2]  = CopyP.Exit.RightAxisWorld.Z;
        const uint32_t VCount = std::min<uint32_t>(static_cast<uint32_t>(CopyP.CustomPolygonUv.size()), World::MaximumPortalCutoutVertices);
        OutP.ExitRightVertCount[3]  = static_cast<float>(VCount);
        OutP.ExitUpMask[0]         = CopyP.Exit.UpAxisWorld.X;
        OutP.ExitUpMask[1]         = CopyP.Exit.UpAxisWorld.Y;
        OutP.ExitUpMask[2]         = CopyP.Exit.UpAxisWorld.Z;
        const uint32_t PortalMask = (CopyP.Enabled ? 1u : 0u) | (CopyP.Bidirectional ? 2u : 0u);
        OutP.ExitUpMask[3]         = static_cast<float>(PortalMask);
        OutP.ExitNormalRegion[0]    = CopyP.Exit.NormalAxisWorld.X;
        OutP.ExitNormalRegion[1]    = CopyP.Exit.NormalAxisWorld.Y;
        OutP.ExitNormalRegion[2]    = CopyP.Exit.NormalAxisWorld.Z;
        OutP.ExitNormalRegion[3]    = static_cast<float>(CopyP.Exit.WorldRegionOrdinal);
        OutP.ExitRimColorPad[0]     = CopyP.RimColorExitRgb.R;
        OutP.ExitRimColorPad[1]     = CopyP.RimColorExitRgb.G;
        OutP.ExitRimColorPad[2]     = CopyP.RimColorExitRgb.B;
        OutP.ExitRimColorPad[3]     = 0.0f;

        OutP.EntrySkyUpper[0]  = CopyP.Entry.SkyUpperRgb.R;
        OutP.EntrySkyUpper[1]  = CopyP.Entry.SkyUpperRgb.G;
        OutP.EntrySkyUpper[2]  = CopyP.Entry.SkyUpperRgb.B;
        OutP.EntrySkyLower[0] = CopyP.Entry.SkyLowerRgb.R;
        OutP.EntrySkyLower[1] = CopyP.Entry.SkyLowerRgb.G;
        OutP.EntrySkyLower[2] = CopyP.Entry.SkyLowerRgb.B;
        OutP.EntrySunDirPad[0]  = CopyP.Entry.SunDirectionWorld.X;
        OutP.EntrySunDirPad[1]  = CopyP.Entry.SunDirectionWorld.Y;
        OutP.EntrySunDirPad[2]  = CopyP.Entry.SunDirectionWorld.Z;
        OutP.EntrySunRadPad[0]  = CopyP.Entry.SunRadianceRgb.R;
        OutP.EntrySunRadPad[1]  = CopyP.Entry.SunRadianceRgb.G;
        OutP.EntrySunRadPad[2]  = CopyP.Entry.SunRadianceRgb.B;

        OutP.ExitSkyUpper[0]   = CopyP.Exit.SkyUpperRgb.R;
        OutP.ExitSkyUpper[1]   = CopyP.Exit.SkyUpperRgb.G;
        OutP.ExitSkyUpper[2]   = CopyP.Exit.SkyUpperRgb.B;
        OutP.ExitSkyLower[0]  = CopyP.Exit.SkyLowerRgb.R;
        OutP.ExitSkyLower[1]  = CopyP.Exit.SkyLowerRgb.G;
        OutP.ExitSkyLower[2]  = CopyP.Exit.SkyLowerRgb.B;
        OutP.ExitSunDirPad[0]   = CopyP.Exit.SunDirectionWorld.X;
        OutP.ExitSunDirPad[1]   = CopyP.Exit.SunDirectionWorld.Y;
        OutP.ExitSunDirPad[2]   = CopyP.Exit.SunDirectionWorld.Z;
        OutP.ExitSunRadPad[0]   = CopyP.Exit.SunRadianceRgb.R;
        OutP.ExitSunRadPad[1]   = CopyP.Exit.SunRadianceRgb.G;
        OutP.ExitSunRadPad[2]   = CopyP.Exit.SunRadianceRgb.B;

        for (uint32_t V = 0u; V < VCount; ++V)
        {
            const uint32_t PackIdx = V >> 1u;
            if ((V & 1u) == 0u)
            {
                OutP.CustomPolyVerts[PackIdx][0] = CopyP.CustomPolygonUv[V].X;
                OutP.CustomPolyVerts[PackIdx][1] = CopyP.CustomPolygonUv[V].Y;
            }
            else
            {
                OutP.CustomPolyVerts[PackIdx][2] = CopyP.CustomPolygonUv[V].X;
                OutP.CustomPolyVerts[PackIdx][3] = CopyP.CustomPolygonUv[V].Y;
            }
        }
        GpuPortals.push_back(OutP);
    }
    UploadedPortalPairCount = PortalCount;
    if (GpuPortals.empty())
    {
        GpuPortals.emplace_back();
    }
    const uint64_t PortalSig = HashBytes64(GpuPortals.data(), GpuPortals.size() * sizeof(GpuPortalPair544)) ^
                               (static_cast<uint64_t>(UploadedPortalPairCount) << 40u);
    if (PortalSig != CachedPortalBufferSignature || PortalPairBuffer.BufferHandle == VK_NULL_HANDLE)
    {
        UploadHostVisibleBuffer(PortalPairBuffer, GpuPortals.data(), GpuPortals.size() * sizeof(GpuPortalPair544), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        CachedPortalBufferSignature = PortalSig;
    }

    // -------------------------------------------------------------------------
    // 4. Per-Instance Exact Half-Space Clipping Planes (hidden clones are masked in ActiveClusterBitmask)
    // -------------------------------------------------------------------------
    static thread_local std::vector<GpuClipPlaneRange32> ClipRanges {};
    ClipRanges.clear();
    ClipRanges.reserve(16u);
    for (const ResidentClusterInstanceSpan& Span : ResidentClusterInstances)
    {
        if (ClipRanges.size() >= 64u || Span.InstanceIndex >= Scene.ClusterInstances.size() || Span.ClusterCount == 0u)
        {
            continue;
        }
        const RigidClusterInstance& Inst = Scene.ClusterInstances[Span.InstanceIndex];
        if (!Inst.VisibilityEnabled || !Inst.ClipPlaneEnabled)
        {
            continue;
        }
        GpuClipPlaneRange32 OutClip {};
        OutClip.ClusterRangePad[0] = Span.FirstGlobalClusterOrdinal;
        OutClip.ClusterRangePad[1] = Span.FirstGlobalClusterOrdinal + Span.ClusterCount;
        OutClip.ClusterRangePad[2] = 1u;
        OutClip.ClipPlaneWorld[0]  = Inst.ClipPlaneWorld[0];
        OutClip.ClipPlaneWorld[1]  = Inst.ClipPlaneWorld[1];
        OutClip.ClipPlaneWorld[2]  = Inst.ClipPlaneWorld[2];
        OutClip.ClipPlaneWorld[3]  = Inst.ClipPlaneWorld[3];
        ClipRanges.push_back(OutClip);
    }
    UploadedClipRangeCount = static_cast<uint32_t>(ClipRanges.size());
    if (ClipRanges.empty())
    {
        ClipRanges.emplace_back();
    }
    const uint64_t ClipSig = HashBytes64(ClipRanges.data(), ClipRanges.size() * sizeof(GpuClipPlaneRange32)) ^
                             (static_cast<uint64_t>(UploadedClipRangeCount) << 40u);
    if (ClipSig != CachedClipBufferSignature || ClipInstanceRangeBuffer.BufferHandle == VK_NULL_HANDLE)
    {
        UploadHostVisibleBuffer(ClipInstanceRangeBuffer, ClipRanges.data(), ClipRanges.size() * sizeof(GpuClipPlaneRange32), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        CachedClipBufferSignature = ClipSig;
    }

    // -------------------------------------------------------------------------
    // 5. Area-Stratified Multi-Bounce Surfel Radiosity Field (Albedo Color Bleed)
    //    Rebuilt ONLY when static scene topology changes — never rebuilt per-frame during motion!
    // -------------------------------------------------------------------------
    uint64_t SurfelGeoSig = Constants::Fnv1a64OffsetBasis;
    auto MixU32 = [&](uint32_t V)
    {
        SurfelGeoSig ^= static_cast<uint64_t>(V);
        SurfelGeoSig *= Constants::Fnv1a64Prime;
    };
    MixU32(static_cast<uint32_t>(Scene.ClusterInstances.size()));
    MixU32(static_cast<uint32_t>(Scene.SceneTree.Primitives.size()));
    for (const RigidClusterInstance& Inst : Scene.ClusterInstances)
    {
        MixU32(reinterpret_cast<uintptr_t>(Inst.PyramidAsset) & 0xFFFFFFFFu);
        MixU32(Inst.MaterialSlot);
        MixU32((Inst.VisibilityEnabled && Inst.UniformScale > 1.0e-4f) ? 1u : 0u);
    }
    // Check whether dynamic lights, area quads, photometric IES lamps, sky, or sun changed so the
    // lightweight 128-surfel GPU solve refreshes cleanly on the very same frame
    uint64_t SurfelLightSig = CachedEmissiveBufferSignature ^ CachedMaterialEntriesSignature ^ CachedPhotometricSignature;
    auto MixLightF32 = [&](float V)
    {
        uint32_t B = 0u;
        std::memcpy(&B, &V, sizeof(B));
        SurfelLightSig ^= static_cast<uint64_t>(B);
        SurfelLightSig *= Constants::Fnv1a64Prime;
    };
    MixLightF32(Scene.Sun.DirectionToSun.X);
    MixLightF32(Scene.Sun.DirectionToSun.Y);
    MixLightF32(Scene.Sun.DirectionToSun.Z);
    MixLightF32(Scene.Sun.SolarIrradiance.R);
    MixLightF32(Scene.Sun.SolarIrradiance.G);
    MixLightF32(Scene.Sun.SolarIrradiance.B);
    MixLightF32(Scene.SkyRadiance.R);
    MixLightF32(Scene.SkyRadiance.G);
    MixLightF32(Scene.SkyRadiance.B);
    SurfelLightSig ^= static_cast<uint64_t>(Scene.AreaLights.size()) * 0x9E3779B97F4A7C15ull;
    for (const auto& Quad : Scene.AreaLights)
    {
        MixLightF32(Quad.CenterWorld.X);
        MixLightF32(Quad.CenterWorld.Y);
        MixLightF32(Quad.CenterWorld.Z);
        MixLightF32(Quad.EmittedRadiance.R);
        MixLightF32(Quad.EmittedRadiance.G);
        MixLightF32(Quad.EmittedRadiance.B);
        MixLightF32(Quad.HalfWidthMeters);
        MixLightF32(Quad.HalfHeightMeters);
    }
    SurfelLightSig ^= static_cast<uint64_t>(Scene.PhotometricRadiators.size()) * 0xBF58476D1CE4E5B9ull;
    for (const auto& Lamp : Scene.PhotometricRadiators)
    {
        MixLightF32(Lamp.PositionWorld.X);
        MixLightF32(Lamp.PositionWorld.Y);
        MixLightF32(Lamp.PositionWorld.Z);
        MixLightF32(Lamp.PeakIntensityRgb.R);
        MixLightF32(Lamp.PeakIntensityRgb.G);
        MixLightF32(Lamp.PeakIntensityRgb.B);
    }
    SurfelLightSig ^= static_cast<uint64_t>(Scene.PointLights.size()) * 0x94D049BB133111EBull;
    for (const auto& Pt : Scene.PointLights)
    {
        MixLightF32(Pt.PositionWorld.X);
        MixLightF32(Pt.PositionWorld.Y);
        MixLightF32(Pt.PositionWorld.Z);
        MixLightF32(Pt.Color.R);
        MixLightF32(Pt.Color.G);
        MixLightF32(Pt.Color.B);
        MixLightF32(Pt.Intensity);
    }
    for (const RigidClusterInstance& Inst : Scene.ClusterInstances)
    {
        if (Inst.VisibilityEnabled && Inst.UniformScale > 1.0e-4f && Inst.CastShadows)
        {
            MixLightF32(std::round(Inst.WorldTranslation.X * 10.0f));
            MixLightF32(std::round(Inst.WorldTranslation.Y * 10.0f));
            MixLightF32(std::round(Inst.WorldTranslation.Z * 10.0f));
        }
    }
    if (SurfelLightSig != CachedSurfelLightSignature)
    {
        if (CachedSurfelLightSignature != 0ull)
        {
            // Instant 1-frame light-switch clearance for High-End GTX SVGF: never let turned-off lights linger in PrevTempInd!
            TemporalHistoryValid             = false;
            HighEndSvgfSettleFramesRemaining = 6u;
        }
        CachedSurfelLightSignature = SurfelLightSig;
    }
    if (!UpdateSurfelPool || (SurfelGeoSig == CachedSurfelGeometrySignature && UploadedSurfelCount > 0u))
    {
        return;
    }
    CachedSurfelGeometrySignature = SurfelGeoSig;

    struct SurfelCandidate
    {
        Mathematics::Axis3D Pos;
        Mathematics::Axis3D Normal;
        float               AreaM2;
        float               AlbR, AlbG, AlbB;
        float               Metal;
        float               EmR, EmG, EmB;
        float               Weight;
        uint32_t            InstOrd;
    };
    std::vector<SurfelCandidate> Pool;
    Pool.reserve(2048u);

    auto GatherTriangleForSurfels = [&](
        const Mathematics::Axis3D& V0,
        const Mathematics::Axis3D& V1,
        const Mathematics::Axis3D& V2,
        uint16_t                   MatId,
        uint32_t                   InstOrd)
    {
        const auto& Mat = Scene.MaterialRegister.InspectAuthoredMaterial(MatId);
        // Skip transparent thin glass & HUD displays
        if (Mat.Transmission.TransmissionWeight > 0.45f || Mat.PorosityLight.DynamicDisplaySlot != 0u)
        {
            return;
        }
        const Mathematics::Axis3D CrossN = Mathematics::EvaluateCross(V1 - V0, V2 - V0);
        const float Area = 0.5f * Mathematics::EvaluateLength(CrossN);
        if (Area <= 1.0e-4f)
        {
            return;
        }
        const Mathematics::Axis3D UnitN = Mathematics::NormalizeAxis(CrossN, { 0.0f, 0.0f, 1.0f });
        const float Metal = std::clamp(Mat.Specular.Metalness, 0.0f, 1.0f);
        const float AlbR  = std::clamp(Mat.Diffuse.BaseColor.R * Mat.Diffuse.BaseWeight, 0.0f, 1.0f) * (1.0f - 0.72f * Metal);
        const float AlbG  = std::clamp(Mat.Diffuse.BaseColor.G * Mat.Diffuse.BaseWeight, 0.0f, 1.0f) * (1.0f - 0.72f * Metal);
        const float AlbB  = std::clamp(Mat.Diffuse.BaseColor.B * Mat.Diffuse.BaseWeight, 0.0f, 1.0f) * (1.0f - 0.72f * Metal);
        const auto  Em    = MaterialSpace::Scattering::EvaluatePlanckianBlackbodyRadiance(Mat.PorosityLight);
        const float MaxC  = std::max({ AlbR, AlbG, AlbB });
        const float MinC  = std::min({ AlbR, AlbG, AlbB });
        const float ChromaBoost = 1.0f + 2.2f * (MaxC - MinC);

        // Subdivide large architectural floor/wall triangles into ~1.4 m surfels so localized color bleed
        // under vehicles, near colored walls, and under moving emissive orbs has crisp spatial resolution!
        const uint32_t Subdiv = (Area > 18.0f) ? 4u : ((Area > 4.5f) ? 3u : ((Area > 1.4f) ? 2u : 1u));
        const float SubArea   = Area / static_cast<float>(Subdiv * Subdiv);
        for (uint32_t Su = 0u; Su < Subdiv; ++Su)
        {
            for (uint32_t Sv = 0u; Sv < (Subdiv - Su); ++Sv)
            {
                const float U0 = (static_cast<float>(Su) + 0.3333f) / static_cast<float>(Subdiv);
                const float V0f = (static_cast<float>(Sv) + 0.3333f) / static_cast<float>(Subdiv);
                const float W0 = 1.0f - U0 - V0f;
                const Mathematics::Axis3D P = V0 * W0 + V1 * U0 + V2 * V0f;
                const float DistOrigin = Mathematics::EvaluateLength(P);
                const float FocusWeight = 1.0f / (1.0f + 0.0025f * DistOrigin * DistOrigin);
                Pool.push_back({
                    P, UnitN, SubArea, AlbR, AlbG, AlbB, Metal, Em.R, Em.G, Em.B,
                    std::sqrt(std::min(SubArea, 4.0f)) * ChromaBoost * FocusWeight,
                    InstOrd
                });
                if (Su + Sv + 1u < Subdiv)
                {
                    const float U1 = (static_cast<float>(Su) + 0.6667f) / static_cast<float>(Subdiv);
                    const float V1f = (static_cast<float>(Sv) + 0.6667f) / static_cast<float>(Subdiv);
                    const float W1 = 1.0f - U1 - V1f;
                    const Mathematics::Axis3D P2 = V0 * W1 + V1 * U1 + V2 * V1f;
                    const float D2 = Mathematics::EvaluateLength(P2);
                    const float FW2 = 1.0f / (1.0f + 0.0025f * D2 * D2);
                    Pool.push_back({
                        P2, UnitN, SubArea, AlbR, AlbG, AlbB, Metal, Em.R, Em.G, Em.B,
                        std::sqrt(std::min(SubArea, 4.0f)) * ChromaBoost * FW2,
                        InstOrd
                    });
                }
            }
        }
    };

    if (!Scene.ClusterInstances.empty())
    {
        for (uint32_t InstIdx = 0u; InstIdx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++InstIdx)
        {
            const RigidClusterInstance& Inst = Scene.ClusterInstances[InstIdx];
            if (!Inst.VisibilityEnabled || Inst.UniformScale <= 1.0e-4f || Inst.PyramidAsset == nullptr || Inst.ClipPlaneEnabled ||
                (Inst.AnalyticalShapeCode == 2u && Inst.MaterialSlot < MatSlotCount && EmissiveMatLum[Inst.MaterialSlot] > 0.15f))
            {
                continue;
            }
            const auto& Asset = *Inst.PyramidAsset;
            uint32_t LeafTriTotal = 0u;
            for (const auto& C : Asset.Clusters)
            {
                if (C.HierarchyLevel == 0u) LeafTriTotal += C.TriangleCount;
            }
            const uint32_t Stride = std::max(1u, LeafTriTotal / 180u);
            uint32_t Seen = 0u;
            for (const auto& C : Asset.Clusters)
            {
                if (C.HierarchyLevel != 0u) continue;
                for (uint32_t K = 0u; K < C.TriangleCount; ++K)
                {
                    if ((Seen++ % Stride) != 0u) continue;
                    const uint32_t TriIdx = C.TriangleStartOffset + K;
                    if (TriIdx >= Asset.Triangles.size()) break;
                    const auto& Tri = Asset.Triangles[TriIdx];
                    const uint16_t MatId = (Tri.MaterialOrdinal < Scene.MaterialRegister.QuerySlotCount())
                        ? Tri.MaterialOrdinal
                        : Inst.MaterialSlot;
                    GatherTriangleForSurfels(
                        TransformPointByInst(Inst, Asset.Positions[Tri.VertexIndex0]),
                        TransformPointByInst(Inst, Asset.Positions[Tri.VertexIndex1]),
                        TransformPointByInst(Inst, Asset.Positions[Tri.VertexIndex2]),
                        MatId,
                        InstIdx);
                }
            }
        }
    }
    else
    {
        const uint32_t TotalPrims = static_cast<uint32_t>(Scene.SceneTree.Primitives.size());
        const uint32_t Stride     = std::max(1u, TotalPrims / 1200u);
        for (uint32_t I = 0u; I < TotalPrims; I += Stride)
        {
            const auto& P = Scene.SceneTree.Primitives[I];
            GatherTriangleForSurfels(P.Corner0, P.Corner0 + P.Edge01, P.Corner0 + P.Edge02, P.MaterialOrdinal, 0u);
        }
    }

    constexpr uint32_t TargetGpuSurfels = 128u;
    std::vector<GpuSurfel96> Surfels;
    if (!Pool.empty())
    {
        double TotalWeight = 0.0;
        for (const auto& C : Pool) TotalWeight += static_cast<double>(std::max(1.0e-5f, C.Weight));
        const uint32_t OutCount = std::min<uint32_t>(TargetGpuSurfels, static_cast<uint32_t>(Pool.size()));
        Surfels.reserve(OutCount);
        const double Step = TotalWeight / static_cast<double>(OutCount);
        double Acc = 0.0;
        double NextSample = Step * 0.5;
        for (std::size_t I = 0u; I < Pool.size() && Surfels.size() < OutCount; ++I)
        {
            Acc += static_cast<double>(std::max(1.0e-5f, Pool[I].Weight));
            if (Acc >= NextSample)
            {
                const auto& C = Pool[I];
                const float RepArea = std::clamp(C.AreaM2 * (static_cast<float>(Pool.size()) / static_cast<float>(OutCount)), 0.04f, 6.5f);
                const float DiskR   = std::clamp(std::sqrt(RepArea / Constants::PiFloat), 0.14f, 1.45f);
                GpuSurfel96 S {};
                S.PositionRadius[0]   = C.Pos.X;
                S.PositionRadius[1]   = C.Pos.Y;
                S.PositionRadius[2]   = C.Pos.Z;
                S.PositionRadius[3]   = DiskR;
                S.NormalArea[0]       = C.Normal.X;
                S.NormalArea[1]       = C.Normal.Y;
                S.NormalArea[2]       = C.Normal.Z;
                S.NormalArea[3]       = RepArea;
                S.DiffuseAlbedoPad[0] = C.AlbR;
                S.DiffuseAlbedoPad[1] = C.AlbG;
                S.DiffuseAlbedoPad[2] = C.AlbB;
                S.DiffuseAlbedoPad[3] = C.Metal;
                S.DirectExitance[0]   = C.EmR;
                S.DirectExitance[1]   = C.EmG;
                S.DirectExitance[2]   = C.EmB;
                S.DirectExitance[3]   = 0.0f;
                S.BounceExitance[0]   = C.EmR;
                S.BounceExitance[1]   = C.EmG;
                S.BounceExitance[2]   = C.EmB;
                S.BounceExitance[3]   = static_cast<float>(C.InstOrd);
                S.EmissiveSelfPad[0]  = C.EmR;
                S.EmissiveSelfPad[1]  = C.EmG;
                S.EmissiveSelfPad[2]  = C.EmB;
                S.EmissiveSelfPad[3]  = 0.0f;
                Surfels.push_back(S);
                NextSample += Step;
            }
        }
    }
    UploadedSurfelCount = static_cast<uint32_t>(Surfels.size());
    if (Surfels.empty())
    {
        Surfels.emplace_back();
    }
    UploadHostVisibleBuffer(SurfelRadiosityBuffer, Surfels.data(), Surfels.size() * sizeof(GpuSurfel96), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
}

bool VulkanWorldRenderSequence::SynchronizeMaterialEntriesIfChanged(const WorldSceneSpecification& Scene)
{
    if (!QueryReady())
    {
        return false;
    }

    const uint32_t MatCount = std::max(1u, Scene.MaterialRegister.QuerySlotCount());
    std::vector<GpuWorldMaterial80> GpuMats(MatCount);
    uint64_t MatSig = Frontier::Constants::Fnv1a64OffsetBasis;
    const auto MixWord = [&MatSig](uint32_t Bits) noexcept
    {
        MatSig = (MatSig ^ static_cast<uint64_t>(Bits)) * Frontier::Constants::Fnv1a64Prime;
    };
    const auto MixFloat = [&MixWord](float V) noexcept
    {
        uint32_t Bits = 0u;
        std::memcpy(&Bits, &V, sizeof(Bits));
        MixWord(Bits);
    };
    MixWord(MatCount);

    for (uint32_t Slot = 0u; Slot < Scene.MaterialRegister.QuerySlotCount(); ++Slot)
    {
        const auto& Src = Scene.MaterialRegister.InspectAuthoredMaterial(static_cast<uint16_t>(Slot));
        const Mathematics::LinearRGB Emis = MaterialSpace::Scattering::EvaluatePlanckianBlackbodyRadiance(Src.PorosityLight);
        GpuWorldMaterial80 Dst {};
        Dst.DiffuseAlbedoRoughness[0] = Src.Diffuse.BaseColor.R * Src.Diffuse.BaseWeight;
        Dst.DiffuseAlbedoRoughness[1] = Src.Diffuse.BaseColor.G * Src.Diffuse.BaseWeight;
        Dst.DiffuseAlbedoRoughness[2] = Src.Diffuse.BaseColor.B * Src.Diffuse.BaseWeight;
        Dst.DiffuseAlbedoRoughness[3] = Src.Diffuse.DiffuseRoughness;
        Dst.SpecParams[0]             = Src.Specular.Roughness;
        Dst.SpecParams[1]             = Src.Specular.Metalness;
        Dst.SpecParams[2]             = Src.Specular.DielectricIOR;
        Dst.SpecParams[3]             = Src.Specular.Anisotropy;
        Dst.EdgeTintCoatWeight[0]     = Src.Specular.EdgeTintF82.R;
        Dst.EdgeTintCoatWeight[1]     = Src.Specular.EdgeTintF82.G;
        Dst.EdgeTintCoatWeight[2]     = Src.Specular.EdgeTintF82.B;
        Dst.EdgeTintCoatWeight[3]     = Src.Clearcoat.CoatWeight;
        Dst.CoatRoughnessOptics[0]    = Src.Clearcoat.CoatRoughness;
        Dst.CoatRoughnessOptics[1]    = Src.Transmission.TransmissionWeight;
        Dst.CoatRoughnessOptics[2]    = Src.Transmission.AbbeDispersionNumber;
        Dst.CoatRoughnessOptics[3]    = 0.0f;
        Dst.EmissiveRadiancePad[0]    = Emis.R;
        Dst.EmissiveRadiancePad[1]    = Emis.G;
        Dst.EmissiveRadiancePad[2]    = Emis.B;
        Dst.EmissiveRadiancePad[3]    = static_cast<float>(Src.PorosityLight.DynamicDisplaySlot);
        GpuMats[Slot]                 = Dst;

        MixFloat(Dst.DiffuseAlbedoRoughness[0]);
        MixFloat(Dst.DiffuseAlbedoRoughness[1]);
        MixFloat(Dst.DiffuseAlbedoRoughness[2]);
        MixFloat(Dst.SpecParams[0]);
        MixFloat(Dst.SpecParams[1]);
        MixFloat(Dst.EmissiveRadiancePad[0]);
        MixFloat(Dst.EmissiveRadiancePad[1]);
        MixFloat(Dst.EmissiveRadiancePad[2]);
        MixFloat(Dst.EmissiveRadiancePad[3]);
    }

    if (MatSig == CachedMaterialEntriesSignature &&
        MaterialEntryBuffer.BufferHandle != VK_NULL_HANDLE &&
        UploadedMaterialCount == MatCount)
    {
        return false;
    }

    const uint64_t MatBytes = GpuMats.size() * sizeof(GpuWorldMaterial80);
    UploadHostVisibleBuffer(MaterialEntryBuffer, GpuMats.data(), MatBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    UploadedMaterialCount          = MatCount;
    CachedMaterialEntriesSignature = MatSig;
    return true;
}

void VulkanWorldRenderSequence::SynchronizeCompressedBvh8Accelerator(
    const WorldSceneSpecification& Scene,
    bool                           DeferTlasUpload)
{
    using namespace SpatialAcceleration;

    const uint32_t MatCount = std::max(1u, Scene.MaterialRegister.QuerySlotCount());
    std::vector<uint8_t> MatOpaqueFlags(MatCount, 1u);
    uint64_t OpaqueSig = Frontier::Constants::Fnv1a64OffsetBasis;
    for (uint32_t M = 0u; M < Scene.MaterialRegister.QuerySlotCount(); ++M)
    {
        const auto& Auth = Scene.MaterialRegister.InspectAuthoredMaterial(static_cast<uint16_t>(M));
        const uint8_t IsOp = (Auth.Transmission.TransmissionWeight <= 0.50f) ? 1u : 0u;
        MatOpaqueFlags[M] = IsOp;
        OpaqueSig ^= static_cast<uint64_t>(IsOp + (M & 0xFFu));
        OpaqueSig *= Frontier::Constants::Fnv1a64Prime;
    }

    auto MixU64 = [](uint64_t& H, uint64_t V) noexcept
    {
        H ^= V;
        H *= Frontier::Constants::Fnv1a64Prime;
    };
    auto MixF32 = [&](uint64_t& H, float V) noexcept
    {
        uint32_t Bits = 0u;
        std::memcpy(&Bits, &V, sizeof(uint32_t));
        MixU64(H, static_cast<uint64_t>(Bits));
    };

    if (!Scene.ClusterInstances.empty())
    {
        // Deduplicate unique ClusterPyramid assets -> strictly 1 tinybvh BVH8_CWBVH BLAS per unique asset!
        std::unordered_map<const ClusterPyramid*, uint32_t> BlasIdxByAsset;
        std::vector<const ClusterPyramid*>                  UniqueAssets;
        UniqueAssets.reserve(Scene.ClusterInstances.size());

        uint64_t BlasTableSig = OpaqueSig;
        for (const RigidClusterInstance& Inst : Scene.ClusterInstances)
        {
            if (Inst.PyramidAsset == nullptr || Inst.PyramidAsset->Clusters.empty() || Inst.UniformScale <= 1.0e-4f)
            {
                continue;
            }
            if (BlasIdxByAsset.find(Inst.PyramidAsset) == BlasIdxByAsset.end())
            {
                const uint32_t NewIdx = static_cast<uint32_t>(UniqueAssets.size());
                BlasIdxByAsset.emplace(Inst.PyramidAsset, NewIdx);
                UniqueAssets.push_back(Inst.PyramidAsset);
                MixU64(BlasTableSig, reinterpret_cast<uintptr_t>(Inst.PyramidAsset));
                MixU64(BlasTableSig, static_cast<uint64_t>(Inst.PyramidAsset->Triangles.size()));
            }
        }

        if (UniqueAssets.empty())
        {
            UploadedCwbvhTlasNodeCount   = 0u;
            UploadedCwbvhInstanceCount   = 0u;
            UploadedCwbvhUniqueBlasCount = 0u;
            return;
        }

        // Rebuild / upload resident DEVICE_LOCAL BLAS pool ONLY when unique asset table changes
        if (BlasTableSig != CachedCwbvhBlasTableSig || ActiveCwbvhBlasTable.size() != UniqueAssets.size())
        {
            ActiveCwbvhBlasTable.clear();
            ActiveCwbvhNodeBases.clear();
            ActiveCwbvhTriBasesFloat4.clear();
            ActiveCwbvhShadingBases.clear();
            ActiveCwbvhBlasTable.reserve(UniqueAssets.size());
            ActiveCwbvhNodeBases.reserve(UniqueAssets.size());
            ActiveCwbvhTriBasesFloat4.reserve(UniqueAssets.size());
            ActiveCwbvhShadingBases.reserve(UniqueAssets.size());

            bool BuiltViaHardwareRt = false;
            if (HardwareRayTracingActive && BoundDevice != nullptr)
            {
                std::vector<std::shared_ptr<CompressedBvh8Blas>> RtShadingEntries(UniqueAssets.size());
                std::vector<std::vector<float>>                  RtFlatPosPerAsset(UniqueAssets.size());
                std::vector<uint8_t>                             RtAllOpaquePerAsset(UniqueAssets.size(), 1u);

                const uint32_t WorkerCount = std::min<uint32_t>(
                    std::max(1u, ActiveHardwareProfile.RecommendedBakeWorkerThreads),
                    static_cast<uint32_t>(UniqueAssets.size()));
                std::atomic<std::size_t> NextAssetIdx    { 0u };
                std::atomic<uint32_t>    FinishedWorkers { 0u };
                auto ExtractWorker = [&]()
                {
                    for (;;)
                    {
                        const std::size_t Idx = NextAssetIdx.fetch_add(1u, std::memory_order_relaxed);
                        if (Idx >= UniqueAssets.size())
                        {
                            break;
                        }
                        auto ShadingOnly = std::make_shared<CompressedBvh8Blas>();
                        bool AllOpaque   = true;
                        (void)ExtractClusterPyramidLevel0ShadingAndPositions(
                            *UniqueAssets[Idx],
                            *ShadingOnly,
                            &RtFlatPosPerAsset[Idx],
                            &AllOpaque,
                            &MatOpaqueFlags);
                        RtShadingEntries[Idx]    = std::move(ShadingOnly);
                        RtAllOpaquePerAsset[Idx] = AllOpaque ? 1u : 0u;
                    }
                    FinishedWorkers.fetch_add(1u, std::memory_order_release);
                };

                if (WorkerCount <= 1u)
                {
                    ExtractWorker();
                    if (ActiveEventPump) ActiveEventPump();
                }
                else
                {
                    std::vector<std::thread> Threads;
                    Threads.reserve(WorkerCount);
                    for (uint32_t T = 0u; T < WorkerCount; ++T)
                    {
                        Threads.emplace_back(ExtractWorker);
                    }
                    while (FinishedWorkers.load(std::memory_order_acquire) < WorkerCount)
                    {
                        if (ActiveEventPump) ActiveEventPump();
                        std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    }
                    for (std::thread& Th : Threads)
                    {
                        if (Th.joinable()) Th.join();
                    }
                }

                std::vector<WorldHardwareRtBlasInput> HwInputs(UniqueAssets.size());
                for (std::size_t Idx = 0u; Idx < UniqueAssets.size(); ++Idx)
                {
                    HwInputs[Idx].FlatPositionsFloat3 = RtFlatPosPerAsset[Idx].empty() ? nullptr : RtFlatPosPerAsset[Idx].data();
                    HwInputs[Idx].TriangleCount       = static_cast<uint32_t>(RtFlatPosPerAsset[Idx].size() / 9u);
                    HwInputs[Idx].AllTrianglesOpaque  = (RtAllOpaquePerAsset[Idx] != 0u);
                }

                if (HardwareRtAccel.BuildBlasTable(BoundDevice, HwInputs))
                {
                    BuiltViaHardwareRt = true;
                    for (std::size_t Idx = 0u; Idx < UniqueAssets.size(); ++Idx)
                    {
                        auto Fresh       = std::make_unique<CachedCwbvhBlasEntry>();
                        Fresh->OpaqueSig = OpaqueSig;
                        Fresh->TriCount  = static_cast<uint32_t>(UniqueAssets[Idx]->Triangles.size());
                        Fresh->BlasPtr   = std::move(RtShadingEntries[Idx]);
                        CwbvhBlasCache[UniqueAssets[Idx]] = std::move(Fresh);
                    }
                }
                else
                {
                    std::fprintf(stderr, "[FrontierWorld] WARNING: Hardware RTX BLAS build failed — falling back to software CWBVH8.\n");
                    HardwareRtAccel.ReleaseResources();
                    HardwareRayTracingActive = false;
                }
            }

            if (!BuiltViaHardwareRt)
            {
                const std::filesystem::path CacheRootDir =
                    Configuration::ResolvePersistentRenderCacheDirectory() / "Cwbvh8Baked";

                // Compute ASLR-invariant geometry ContentHashes up front (<0.05 ms stride-sampled) so sequential
                // scene_*.cwbvh8pack filenames never depend on randomized heap pointers across process launches!
                std::vector<uint64_t> AssetContentHashes(UniqueAssets.size(), 0ull);
                uint64_t              DeterministicPackSig = OpaqueSig;
                MixU64(DeterministicPackSig, static_cast<uint64_t>(UniqueAssets.size()));
                for (std::size_t Idx = 0u; Idx < UniqueAssets.size(); ++Idx)
                {
                    const uint64_t Hash     = ComputeCompressedBvh8ContentHash(*UniqueAssets[Idx], true, &MatOpaqueFlags);
                    AssetContentHashes[Idx] = Hash;
                    MixU64(DeterministicPackSig, Hash);
                }

                char PackFileName[48] {};
                std::snprintf(PackFileName, sizeof(PackFileName), "scene_%016llx.cwbvh8pack", static_cast<unsigned long long>(DeterministicPackSig));
                const std::filesystem::path ScenePackPath = CacheRootDir / PackFileName;
                if (ActiveHardwareProfile.PreferSequentialBakePack)
                {
                    TryLoadCwbvhPackIntoGlobalCache(ScenePackPath);
                }

                struct UniqueBlasJob
                {
                    const ClusterPyramid* Asset       = nullptr;
                    uint64_t              ContentHash = 0ull;
                    uint32_t              TriCount    = 0u;
                };
                std::vector<UniqueBlasJob> MissingJobs {};
                std::unordered_map<uint64_t, uint32_t> QueuedHashes {};

                for (std::size_t Idx = 0u; Idx < UniqueAssets.size(); ++Idx)
                {
                    const ClusterPyramid* Asset = UniqueAssets[Idx];
                    const uint32_t AssetTriCount = static_cast<uint32_t>(Asset->Triangles.size());
                    auto LocalIt = CwbvhBlasCache.find(Asset);
                    if (LocalIt != CwbvhBlasCache.end() &&
                        LocalIt->second &&
                        LocalIt->second->OpaqueSig == OpaqueSig &&
                        LocalIt->second->TriCount == AssetTriCount &&
                        LocalIt->second->BlasPtr &&
                        LocalIt->second->BlasPtr->NodeCount > 0u)
                    {
                        continue;
                    }
                    const uint64_t Hash = AssetContentHashes[Idx];

                    bool InGlobal = false;
                    {
                        std::lock_guard<std::mutex> Lock(AccessGlobalCwbvhBlasMutex());
                        auto Git = AccessGlobalCwbvhBlasCache().find(Hash);
                        if (Git != AccessGlobalCwbvhBlasCache().end() && Git->second && Git->second->NodeCount > 0u)
                        {
                            auto Fresh       = std::make_unique<CachedCwbvhBlasEntry>();
                            Fresh->OpaqueSig = OpaqueSig;
                            Fresh->TriCount  = AssetTriCount;
                            Fresh->BlasPtr   = Git->second;
                            CwbvhBlasCache[Asset] = std::move(Fresh);
                            InGlobal = true;
                        }
                    }
                    if (!InGlobal && QueuedHashes.emplace(Hash, 1u).second)
                    {
                        MissingJobs.push_back(UniqueBlasJob { Asset, Hash, AssetTriCount });
                    }
                }

                bool BakedColdBlas = false;
                if (!MissingJobs.empty())
                {
                    std::sort(MissingJobs.begin(), MissingJobs.end(), [](const UniqueBlasJob& A, const UniqueBlasJob& B)
                    {
                        return A.TriCount > B.TriCount;
                    });

                    const uint32_t WorkerCount = std::min<uint32_t>(
                        std::max(1u, ActiveHardwareProfile.RecommendedBakeWorkerThreads),
                        static_cast<uint32_t>(MissingJobs.size()));
                    std::atomic<std::size_t> NextJobIdx      { 0u };
                    std::atomic<uint32_t>    ColdBuildCount  { 0u };
                    std::atomic<uint32_t>    FinishedWorkers { 0u };
                    std::mutex               SerialDiskMtx   {};

                    auto WorkerFn = [&]()
                    {
                        for (;;)
                        {
                            const std::size_t J = NextJobIdx.fetch_add(1u, std::memory_order_relaxed);
                            if (J >= MissingJobs.size())
                            {
                                break;
                            }
                            const UniqueBlasJob& Job = MissingJobs[J];
                            char FileName[40] {};
                            std::snprintf(FileName, sizeof(FileName), "%016llx.cwbvh8", static_cast<unsigned long long>(Job.ContentHash));
                            const std::filesystem::path BakedPath = CacheRootDir / FileName;

                            auto Built = std::make_shared<CompressedBvh8Blas>();
                            bool LoadedDisk = false;
                            if (ActiveHardwareProfile.PreferSequentialBakePack)
                            {
                                std::lock_guard<std::mutex> IoLock(SerialDiskMtx);
                                LoadedDisk = LoadCompressedBvh8BlasFromFile(BakedPath, Job.ContentHash, *Built) && Built->NodeCount > 0u;
                            }
                            else
                            {
                                LoadedDisk = LoadCompressedBvh8BlasFromFile(BakedPath, Job.ContentHash, *Built) && Built->NodeCount > 0u;
                            }

                            if (!LoadedDisk)
                            {
                                ColdBuildCount.fetch_add(1u, std::memory_order_relaxed);
                                *Built = CompressedBvh8Blas {};
                                (void)BuildCompressedBvh8BlasFromClusterPyramid(*Job.Asset, *Built, true, &MatOpaqueFlags);
                                if (!ActiveHardwareProfile.PreferSequentialBakePack && Built->NodeCount > 0u)
                                {
                                    (void)SaveCompressedBvh8BlasToFile(BakedPath, *Built, Job.ContentHash);
                                }
                            }

                            if (Built->NodeCount > 0u)
                            {
                                std::lock_guard<std::mutex> Lock(AccessGlobalCwbvhBlasMutex());
                                AccessGlobalCwbvhBlasCache()[Job.ContentHash] = std::move(Built);
                            }
                        }
                        FinishedWorkers.fetch_add(1u, std::memory_order_release);
                    };

                    if (WorkerCount <= 1u)
                    {
                        WorkerFn();
                        if (ActiveEventPump) ActiveEventPump();
                    }
                    else
                    {
                        std::vector<std::thread> Threads;
                        Threads.reserve(WorkerCount);
                        for (uint32_t T = 0u; T < WorkerCount; ++T)
                        {
                            Threads.emplace_back(WorkerFn);
                        }
                        while (FinishedWorkers.load(std::memory_order_acquire) < WorkerCount)
                        {
                            if (ActiveEventPump) ActiveEventPump();
                            std::this_thread::sleep_for(std::chrono::milliseconds(4));
                        }
                        for (std::thread& Th : Threads)
                        {
                            if (Th.joinable()) Th.join();
                        }
                    }
                    BakedColdBlas = (ColdBuildCount.load(std::memory_order_relaxed) > 0u);
                }

                std::vector<uint64_t> AllSceneHashes {};
                AllSceneHashes.reserve(UniqueAssets.size());
                {
                    std::lock_guard<std::mutex> Lock(AccessGlobalCwbvhBlasMutex());
                    const auto& GlobalMap = AccessGlobalCwbvhBlasCache();
                    for (std::size_t Idx = 0u; Idx < UniqueAssets.size(); ++Idx)
                    {
                        const ClusterPyramid* Asset = UniqueAssets[Idx];
                        const uint32_t AssetTriCount = static_cast<uint32_t>(Asset->Triangles.size());
                        uint64_t Hash = AssetContentHashes[Idx];
                        if (Hash == 0ull)
                        {
                            Hash = ComputeCompressedBvh8ContentHash(*Asset, true, &MatOpaqueFlags);
                        }
                        AllSceneHashes.push_back(Hash);
                        auto LocalIt = CwbvhBlasCache.find(Asset);
                        if (LocalIt == CwbvhBlasCache.end() ||
                            !LocalIt->second ||
                            LocalIt->second->OpaqueSig != OpaqueSig ||
                            LocalIt->second->TriCount != AssetTriCount ||
                            !LocalIt->second->BlasPtr ||
                            LocalIt->second->BlasPtr->NodeCount == 0u)
                        {
                            auto Git = GlobalMap.find(Hash);
                            auto Fresh = std::make_unique<CachedCwbvhBlasEntry>();
                            Fresh->OpaqueSig = OpaqueSig;
                            Fresh->TriCount  = AssetTriCount;
                            if (Git != GlobalMap.end() && Git->second)
                            {
                                Fresh->BlasPtr = Git->second;
                            }
                            else
                            {
                                Fresh->BlasPtr = std::make_shared<CompressedBvh8Blas>();
                            }
                            CwbvhBlasCache[Asset] = std::move(Fresh);
                        }
                    }
                }

                if (ActiveHardwareProfile.PreferSequentialBakePack && (BakedColdBlas || !std::filesystem::exists(ScenePackPath)))
                {
                    SaveCwbvhPackFromHashes(ScenePackPath, AllSceneHashes);
                    std::error_code PruneEc {};
                    std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> PackFiles {};
                    for (const auto& DirEnt : std::filesystem::directory_iterator(CacheRootDir, PruneEc))
                    {
                        if (!PruneEc && DirEnt.is_regular_file(PruneEc) && DirEnt.path().extension() == ".cwbvh8pack")
                        {
                            PackFiles.emplace_back(DirEnt.last_write_time(PruneEc), DirEnt.path());
                        }
                    }
                    if (PackFiles.size() > 8u)
                    {
                        std::sort(PackFiles.begin(), PackFiles.end(), [](const auto& A, const auto& B) { return A.first > B.first; });
                        for (std::size_t PIdx = 8u; PIdx < PackFiles.size(); ++PIdx)
                        {
                            if (PackFiles[PIdx].second != ScenePackPath)
                            {
                                std::filesystem::remove(PackFiles[PIdx].second, PruneEc);
                            }
                        }
                    }
                }
            }

            uint32_t TotalNodesFloat4 = 0u;
            uint32_t TotalTrisFloat4  = 0u;
            uint32_t TotalShading     = 0u;
            static const CompressedBvh8Blas sEmptyFallbackBlas {};

            for (const ClusterPyramid* Asset : UniqueAssets)
            {
                auto& EntryPtr = CwbvhBlasCache[Asset];
                const CompressedBvh8Blas* BlasRef = (EntryPtr && EntryPtr->BlasPtr) ? EntryPtr->BlasPtr.get() : &sEmptyFallbackBlas;
                ActiveCwbvhBlasTable.push_back(BlasRef);
                ActiveCwbvhNodeBases.push_back(TotalNodesFloat4 / 5u);
                ActiveCwbvhTriBasesFloat4.push_back(TotalTrisFloat4);
                ActiveCwbvhShadingBases.push_back(TotalShading);

                TotalNodesFloat4 += static_cast<uint32_t>(BlasRef->NodesFloat4.size());
                TotalTrisFloat4  += static_cast<uint32_t>(BlasRef->TrisFloat4.size());
                TotalShading     += static_cast<uint32_t>(BlasRef->ShadingAttribs.size());
            }

            CombinedCwbvhBvhScratch.clear();
            CombinedCwbvhTrisScratch.clear();
            CombinedCwbvhShadingScratch.clear();
            CombinedCwbvhBvhScratch.reserve(std::max(5u, TotalNodesFloat4));
            CombinedCwbvhTrisScratch.reserve(std::max(3u, TotalTrisFloat4));
            CombinedCwbvhShadingScratch.reserve(std::max(1u, TotalShading));

            for (const CompressedBvh8Blas* Blas : ActiveCwbvhBlasTable)
            {
                CombinedCwbvhBvhScratch.insert(CombinedCwbvhBvhScratch.end(), Blas->NodesFloat4.begin(), Blas->NodesFloat4.end());
                CombinedCwbvhTrisScratch.insert(CombinedCwbvhTrisScratch.end(), Blas->TrisFloat4.begin(), Blas->TrisFloat4.end());
                CombinedCwbvhShadingScratch.insert(CombinedCwbvhShadingScratch.end(), Blas->ShadingAttribs.begin(), Blas->ShadingAttribs.end());
            }
            if (CombinedCwbvhBvhScratch.empty())     CombinedCwbvhBvhScratch.push_back({ 0.0f, 0.0f, 0.0f, 0.0f });
            if (CombinedCwbvhTrisScratch.empty())    CombinedCwbvhTrisScratch.push_back({ 0.0f, 0.0f, 0.0f, 0.0f });
            if (CombinedCwbvhShadingScratch.empty()) CombinedCwbvhShadingScratch.emplace_back();

            UploadToDeviceBuffer(
                CwbvhNodeBuffer,
                CombinedCwbvhBvhScratch.data(),
                CombinedCwbvhBvhScratch.size() * sizeof(std::array<float, 4u>),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            UploadToDeviceBuffer(
                CwbvhTriBuffer,
                CombinedCwbvhTrisScratch.data(),
                CombinedCwbvhTrisScratch.size() * sizeof(std::array<float, 4u>),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            UploadToDeviceBuffer(
                CwbvhTriShadingBuffer,
                CombinedCwbvhShadingScratch.data(),
                CombinedCwbvhShadingScratch.size() * sizeof(GpuCwbvhTriShading64),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);

            UploadedCwbvhNodeCount       = TotalNodesFloat4 / 5u;
            UploadedCwbvhTriCount        = TotalTrisFloat4 / 3u;
            UploadedCwbvhUniqueBlasCount = static_cast<uint32_t>(ActiveCwbvhBlasTable.size());
            CachedCwbvhBlasTableSig      = BlasTableSig;
            CachedCwbvhTlasTransformSig  = 0ull; // Force TLAS refresh when BLAS table changes
        }

        // Fast per-frame TLAS update (tiny < 16 KB host-visible upload; zero vertex/BLAS touch on object motion!)
        uint64_t TransformSig = BlasTableSig;
        std::vector<CwbvhInstancePlacementInput> Placements;
        Placements.reserve(Scene.ClusterInstances.size());

        uint32_t RunningClusterBase = 0u;
        for (uint32_t InstIdx = 0u; InstIdx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++InstIdx)
        {
            const RigidClusterInstance& Inst = Scene.ClusterInstances[InstIdx];
            const uint32_t InstClusterSpan = (Inst.PyramidAsset != nullptr) ? static_cast<uint32_t>(Inst.PyramidAsset->Clusters.size()) : 0u;
            auto It = BlasIdxByAsset.find(Inst.PyramidAsset);
            if (It != BlasIdxByAsset.end() && Inst.VisibilityEnabled && Inst.UniformScale > 1.0e-4f)
            {
                CwbvhInstancePlacementInput P {};
                P.BlasIndex            = It->second;
                P.WorldTranslation     = Inst.WorldTranslation;
                P.RotationXDegrees     = Inst.RotationXDegrees;
                P.RotationYDegrees     = Inst.RotationYDegrees;
                P.RotationZDegrees     = Inst.RotationZDegrees;
                P.UniformScale         = Inst.UniformScale;
                P.NonUniformScale      = Inst.NonUniformScale;
                P.ClusterBaseOrdinal   = RunningClusterBase;
                P.OverrideMaterialSlot = Inst.MaterialSlot;
                // Only force per-instance material override when the asset itself uses a uniform single material
                // (multi-material vehicles & studio props carry per-triangle MaterialOrdinal in CwbvhTriShading!)
                const bool SingleMatAsset = (Inst.PyramidAsset->Clusters.size() <= 1u) && (Inst.MaterialSlot != 0u);
                P.OverrideMaterial     = (Inst.TransparentGlass && Inst.MaterialSlot != 0u)
                                      || (SingleMatAsset && Inst.AnalyticalShapeCode != DistanceShapeBakedVolume);
                P.Visible              = true;
                P.CastShadows          = Inst.CastShadows && !Inst.TransparentGlass;
                P.ThinGlassShadow      = Inst.CastShadows && Inst.TransparentGlass;
                P.InstanceOrdinal      = InstIdx;
                Placements.push_back(P);

                MixU64(TransformSig, P.BlasIndex);
                MixF32(TransformSig, P.WorldTranslation.X);
                MixF32(TransformSig, P.WorldTranslation.Y);
                MixF32(TransformSig, P.WorldTranslation.Z);
                MixF32(TransformSig, P.RotationXDegrees);
                MixF32(TransformSig, P.RotationYDegrees);
                MixF32(TransformSig, P.RotationZDegrees);
                MixF32(TransformSig, P.UniformScale);
                MixF32(TransformSig, P.NonUniformScale.X);
                MixF32(TransformSig, P.NonUniformScale.Y);
                MixF32(TransformSig, P.NonUniformScale.Z);
                MixU64(TransformSig, P.CastShadows ? 1u : 0u);
                MixU64(TransformSig, P.ThinGlassShadow ? 1u : 0u);
                MixU64(TransformSig, P.OverrideMaterial ? (0x10000u | P.OverrideMaterialSlot) : 0u);
            }
            RunningClusterBase += InstClusterSpan;
        }

        if (TransformSig != CachedCwbvhTlasTransformSig || UploadedCwbvhTlasNodeCount == 0u)
        {
            CompressedBvh8TlasBuild Tlas {};
            BuildCompressedBvh8Tlas(
                Placements,
                ActiveCwbvhBlasTable,
                ActiveCwbvhNodeBases,
                ActiveCwbvhTriBasesFloat4,
                ActiveCwbvhShadingBases,
                Tlas);

            UploadedCwbvhTlasNodeCount = static_cast<uint32_t>(Tlas.TlasNodes.size());
            UploadedCwbvhInstanceCount = static_cast<uint32_t>(Tlas.TlasInstances.size());

            if (HardwareRayTracingActive)
            {
                if (!HardwareRtAccel.RebuildTopLevelFromTlasBuild(Tlas))
                {
                    std::fprintf(stderr, "[FrontierWorld] WARNING: Hardware RTX TLAS build failed — falling back to software CWBVH8.\n");
                    HardwareRtAccel.ReleaseResources();
                    HardwareRayTracingActive    = false;
                    CachedCwbvhBlasTableSig     = 0ull;
                    CachedCwbvhTlasTransformSig = 0ull;
                    SynchronizeCompressedBvh8Accelerator(Scene, DeferTlasUpload);
                    return;
                }
            }

            if (Tlas.TlasNodes.empty())       Tlas.TlasNodes.emplace_back();
            if (Tlas.TlasInstances.empty())   Tlas.TlasInstances.emplace_back();
            if (Tlas.TlasPrimIndices.empty()) Tlas.TlasPrimIndices.push_back(0u);

            if (DeferTlasUpload)
            {
                // Pre-ensure DEVICE_LOCAL TLAS capacities before command recording; actual data copy runs async inside Cmd!
                const VkBufferUsageFlags DstUsage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
                EnsureDeviceBufferCapacity(CwbvhTlasNodeBuffer,      Tlas.TlasNodes.size() * sizeof(GpuCwbvhTlasNode32),          DstUsage);
                EnsureDeviceBufferCapacity(CwbvhTlasInstanceBuffer,  Tlas.TlasInstances.size() * sizeof(GpuCwbvhTlasInstance128),  DstUsage);
                EnsureDeviceBufferCapacity(CwbvhTlasPrimIndexBuffer, Tlas.TlasPrimIndices.size() * sizeof(uint32_t),               DstUsage);
                PendingTlasNodes       = std::move(Tlas.TlasNodes);
                PendingTlasInstances   = std::move(Tlas.TlasInstances);
                PendingTlasPrimIndices = std::move(Tlas.TlasPrimIndices);
                PendingTlasGpuCopy     = true;
            }
            else
            {
                UploadToDeviceBuffer(
                    CwbvhTlasNodeBuffer,
                    Tlas.TlasNodes.data(),
                    Tlas.TlasNodes.size() * sizeof(GpuCwbvhTlasNode32),
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
                UploadToDeviceBuffer(
                    CwbvhTlasInstanceBuffer,
                    Tlas.TlasInstances.data(),
                    Tlas.TlasInstances.size() * sizeof(GpuCwbvhTlasInstance128),
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
                UploadToDeviceBuffer(
                    CwbvhTlasPrimIndexBuffer,
                    Tlas.TlasPrimIndices.data(),
                    Tlas.TlasPrimIndices.size() * sizeof(uint32_t),
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
                PendingTlasGpuCopy = false;
            }

            CachedCwbvhTlasTransformSig = TransformSig;
        }
        return;
    }

    // Fallback for non-instanced raw Scene.SceneTree scenes (e.g. unit-test exhibits):
    // Build a single tinybvh BVH8_CWBVH + 1-instance identity TLAS directly from SceneTree.Primitives.
    HardwareRtAccel.ReleaseResources();
    const auto& SrcPrims = Scene.SceneTree.Primitives;
    if (SrcPrims.empty())
    {
        UploadedCwbvhTlasNodeCount   = 0u;
        UploadedCwbvhInstanceCount   = 0u;
        UploadedCwbvhUniqueBlasCount = 0u;
        return;
    }

    uint64_t RawSig = OpaqueSig ^ static_cast<uint64_t>(SrcPrims.size());
    RawSig *= Frontier::Constants::Fnv1a64Prime;
    const std::size_t Step = std::max<std::size_t>(1u, SrcPrims.size() / 64u);
    for (std::size_t I = 0u; I < SrcPrims.size(); I += Step)
    {
        MixF32(RawSig, SrcPrims[I].Corner0.X);
        MixF32(RawSig, SrcPrims[I].Corner0.Y);
        MixF32(RawSig, SrcPrims[I].Corner0.Z);
        MixU64(RawSig, SrcPrims[I].MaterialOrdinal);
        MixU64(RawSig, SrcPrims[I].OpaqueMask);
    }
    if (RawSig == CachedCwbvhBlasTableSig && UploadedCwbvhTlasNodeCount > 0u)
    {
        return;
    }

    CompressedBvh8Blas RawBlas {};
    if (!BuildCompressedBvh8BlasFromRawPrimitives(SrcPrims, Scene.SceneTree.PrimitiveNormals, RawBlas, true))
    {
        UploadedCwbvhTlasNodeCount = 0u;
        return;
    }

    const CompressedBvh8Blas* BlasPtrArr[1]   { &RawBlas };
    const uint32_t            NodeBaseArr[1]  { 0u };
    const uint32_t            TriBaseArr[1]   { 0u };
    const uint32_t            ShadeBaseArr[1] { 0u };
    CwbvhInstancePlacementInput IdentityPlace {};
    IdentityPlace.BlasIndex   = 0u;
    IdentityPlace.Visible     = true;
    IdentityPlace.CastShadows = true;

    CompressedBvh8TlasBuild Tlas {};
    BuildCompressedBvh8Tlas(
        std::span<const CwbvhInstancePlacementInput>(&IdentityPlace, 1u),
        std::span<const CompressedBvh8Blas*>(BlasPtrArr, 1u),
        std::span<const uint32_t>(NodeBaseArr, 1u),
        std::span<const uint32_t>(TriBaseArr, 1u),
        std::span<const uint32_t>(ShadeBaseArr, 1u),
        Tlas);

    UploadToDeviceBuffer(CwbvhNodeBuffer, RawBlas.NodesFloat4.data(), RawBlas.NodesFloat4.size() * sizeof(std::array<float, 4u>), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    UploadToDeviceBuffer(CwbvhTriBuffer, RawBlas.TrisFloat4.data(), RawBlas.TrisFloat4.size() * sizeof(std::array<float, 4u>), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    UploadToDeviceBuffer(CwbvhTriShadingBuffer, RawBlas.ShadingAttribs.data(), RawBlas.ShadingAttribs.size() * sizeof(GpuCwbvhTriShading64), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    UploadToDeviceBuffer(CwbvhTlasNodeBuffer, Tlas.TlasNodes.data(), Tlas.TlasNodes.size() * sizeof(GpuCwbvhTlasNode32), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    UploadToDeviceBuffer(CwbvhTlasInstanceBuffer, Tlas.TlasInstances.data(), Tlas.TlasInstances.size() * sizeof(GpuCwbvhTlasInstance128), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    UploadToDeviceBuffer(CwbvhTlasPrimIndexBuffer, Tlas.TlasPrimIndices.data(), Tlas.TlasPrimIndices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);

    UploadedCwbvhNodeCount       = RawBlas.NodeCount;
    UploadedCwbvhTriCount        = static_cast<uint32_t>(RawBlas.TrisFloat4.size() / 3u);
    UploadedCwbvhTlasNodeCount   = static_cast<uint32_t>(Tlas.TlasNodes.size());
    UploadedCwbvhInstanceCount   = static_cast<uint32_t>(Tlas.TlasInstances.size());
    UploadedCwbvhUniqueBlasCount = 1u;
    CachedCwbvhBlasTableSig      = RawSig;
    CachedCwbvhTlasTransformSig  = RawSig;
}

void VulkanWorldRenderSequence::SynchronizeSceneResources(
    const WorldSceneSpecification& Scene,
    bool                           RebuildShadows,
    bool                           DeferDynamicForSurfelGi)
{
    if (!QueryReady())
    {
        return;
    }
    const auto SyncStart = std::chrono::steady_clock::now();

    bool AnyClipPlaneActive = false;
    for (const RigidClusterInstance& Inst : Scene.ClusterInstances)
    {
        if (Inst.VisibilityEnabled && Inst.ClipPlaneEnabled)
        {
            AnyClipPlaneActive = true;
            break;
        }
    }

    // Fast zero-stall dynamic sync across CWBVH8 + Phase 7A ClusterVis worlds (including multi-world portals when no half-space clip plane is active):
    // Avoids blocking UploadToDeviceBuffer / AwaitTimelineTick GPU drains (eliminating the 0.5 FPS Level 4 driving stall!)
    // AND skips unused legacy flat BVH4 + CPU surfel-pool rebuilds on rigid-body motion frames!
    if (DeferDynamicForSurfelGi && !RebuildShadows &&
        !Scene.ClusterInstances.empty() && !AnyClipPlaneActive)
    {
        const bool DeferUpload = SceneUploadedOnce;
        (void)SynchronizeMaterialEntriesIfChanged(Scene);
        SynchronizeCompressedBvh8Accelerator(Scene, DeferUpload);
        SynchronizeInstancedClusterPools(Scene, DeferUpload);
        if (!DeferUpload)
        {
            if (!Scene.Portals.empty())
            {
                SynchronizeStokesSurfelPortalBuffers(Scene, true);
            }
        }
        else if (!LastRenderedUsedSurfelGi || !Scene.Portals.empty())
        {
            // Host-visible memcpy of portals when active (Surfel GI never reads Stokes buffers; LegacyFlatSceneNeedsSync refreshes on engine switch)
            SynchronizeStokesSurfelPortalBuffers(Scene, false);
        }
        SceneUploadedOnce        = true;
        LegacyFlatSceneNeedsSync = true;
        const auto SyncEnd = std::chrono::steady_clock::now();
        LastSceneSyncMilliseconds = static_cast<float>(
            std::chrono::duration<double, std::milli>(SyncEnd - SyncStart).count());
        return;
    }

    LegacyFlatSceneNeedsSync = false;

    const bool DeferDynamicUploads = !RebuildShadows && SceneUploadedOnce;

    // 0. Synchronize shared two-level tinybvh BVH8_CWBVH + SBVH + split 48 B / 64 B triangle streams (1 BLAS per unique asset!)
    SynchronizeCompressedBvh8Accelerator(Scene, DeferDynamicUploads);

    // 0b. Phase 7A: Synchronize deduplicated compact cluster vertex/index/attrib/header pools + 128 B instance table
    SynchronizeInstancedClusterPools(Scene, DeferDynamicUploads);

    const bool BypassLegacyFlatClusterBvh =
        InstancedClusterVisReady &&
        !ForceLegacyFlatVisBuffer &&
        !AnyClipPlaneActive &&
        (UploadedCwbvhTlasNodeCount > 0u || HardwareRtAccel.IsReady());

    // 1 & 2. Assemble Resident Multi-LOD Cluster BVH4 + Shaded Triangles once (or bypass for huge instanced worlds!)
    if (BypassLegacyFlatClusterBvh)
    {
        ResidentClusterBvhActive = false;
        UploadedBvhCount         = 0u;
        UploadedTriangleCount    = 0u;
        MaskSliceOffsetBytes     = 256ull;
        EnsureBufferCapacity(ActiveClusterMaskBuffer, MaskSliceOffsetBytes * 2ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        if (ActiveClusterMaskBuffer.HostAddress != nullptr)
        {
            std::memset(ActiveClusterMaskBuffer.HostAddress, 0xFF, static_cast<std::size_t>(MaskSliceOffsetBytes * 2ull));
        }
    }
    else if (!AssembleResidentClusterSceneBvh(Scene, RebuildShadows))
    {
        ResidentClusterBvhActive = false;
        MaskSliceOffsetBytes     = 256ull;
        EnsureBufferCapacity(ActiveClusterMaskBuffer, MaskSliceOffsetBytes * 2ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        if (ActiveClusterMaskBuffer.HostAddress != nullptr)
        {
            std::memset(ActiveClusterMaskBuffer.HostAddress, 0xFF, static_cast<std::size_t>(MaskSliceOffsetBytes * 2ull));
        }
        if (!Scene.SceneTree.WideEntries.empty())
        {
            const uint64_t BvhBytes = Scene.SceneTree.WideEntries.size() * sizeof(SpatialAcceleration::WideTreeEntry);
            UploadToDeviceBuffer(BvhEntryBuffer, Scene.SceneTree.WideEntries.data(), BvhBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            UploadedBvhCount = static_cast<uint32_t>(Scene.SceneTree.WideEntries.size());
        }
        else
        {
            SpatialAcceleration::WideTreeEntry DummyEntry {};
            UploadToDeviceBuffer(BvhEntryBuffer, &DummyEntry, sizeof(DummyEntry), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            UploadedBvhCount = 0u;
        }

        // 2. Upload 96-byte shaded triangles
        const auto& SrcPrims   = Scene.SceneTree.Primitives;
    const auto& SrcNormals = Scene.SceneTree.PrimitiveNormals;
    std::vector<GpuShadedTriangle96> ShadedTris(std::max<std::size_t>(1u, SrcPrims.size()));
    if (!SrcPrims.empty())
    {
        if (SrcNormals.size() == SrcPrims.size())
        {
            for (std::size_t Idx = 0u; Idx < SrcPrims.size(); ++Idx)
            {
                const auto& Prim   = SrcPrims[Idx];
                const auto& Smooth = SrcNormals[Idx];

                GpuShadedTriangle96 OutTri {};
                OutTri.Corner0Pad[0]  = Prim.Corner0.X;
                OutTri.Corner0Pad[1]  = Prim.Corner0.Y;
                OutTri.Corner0Pad[2]  = Prim.Corner0.Z;
                OutTri.Edge01Pad[0]   = Prim.Edge01.X;
                OutTri.Edge01Pad[1]   = Prim.Edge01.Y;
                OutTri.Edge01Pad[2]   = Prim.Edge01.Z;
                OutTri.Edge02Pad[0]   = Prim.Edge02.X;
                OutTri.Edge02Pad[1]   = Prim.Edge02.Y;
                OutTri.Edge02Pad[2]   = Prim.Edge02.Z;
                OutTri.Normal0Pad[0]  = Smooth.Normal0.X;
                OutTri.Normal0Pad[1]  = Smooth.Normal0.Y;
                OutTri.Normal0Pad[2]  = Smooth.Normal0.Z;
                OutTri.Normal1Pad[0]  = Smooth.Normal1.X;
                OutTri.Normal1Pad[1]  = Smooth.Normal1.Y;
                OutTri.Normal1Pad[2]  = Smooth.Normal1.Z;
                OutTri.Normal2Slot[0] = Smooth.Normal2.X;
                OutTri.Normal2Slot[1] = Smooth.Normal2.Y;
                OutTri.Normal2Slot[2] = Smooth.Normal2.Z;
                OutTri.Normal2Slot[3] = (Prim.OpaqueMask != 0u)
                    ? static_cast<float>(Prim.MaterialOrdinal)
                    : -(static_cast<float>(Prim.MaterialOrdinal) + 1.0f);
                OutTri.Corner0Pad[3]  = PackNaniteTriangleMetaWord(0u, 0u, 0u, static_cast<uint32_t>(Idx / 512u));
                OutTri.Edge01Pad[3]   = static_cast<float>(Idx / 128u);
                OutTri.Edge02Pad[3]   = 0.0f;
                {
                    const Mathematics::Axis3D C0 = Prim.Corner0;
                    const Mathematics::Axis3D C1 = Prim.Corner0 + Prim.Edge01;
                    const Mathematics::Axis3D C2 = Prim.Corner0 + Prim.Edge02;
                    const Mathematics::Axis3D Fn = Mathematics::EvaluateCross(Prim.Edge01, Prim.Edge02);
                    const bool UseXY = (std::fabs(Fn.Z) >= std::fabs(Fn.X) && std::fabs(Fn.Z) >= std::fabs(Fn.Y));
                    const bool UseXZ = (!UseXY && std::fabs(Fn.Y) >= std::fabs(Fn.X));
                    auto Proj = [&](Mathematics::Axis3D P) noexcept -> Mathematics::UVAxes
                    {
                        return UseXY ? Mathematics::UVAxes { P.X * 0.25f, P.Y * 0.25f }
                             : UseXZ ? Mathematics::UVAxes { P.X * 0.25f, P.Z * 0.25f }
                                     : Mathematics::UVAxes { P.Y * 0.25f, P.Z * 0.25f };
                    };
                    PackNaniteTriangleUvsToFloats(Proj(C0), Proj(C1), Proj(C2), OutTri.Normal0Pad[3], OutTri.Normal1Pad[3]);
                }
                ShadedTris[Idx]       = OutTri;
            }
        }
        else
        {
            std::vector<Mathematics::Axis3D>          AreaWeightedNormals(SrcPrims.size());
            std::vector<QuantizedCornerTriangleEntry> SharedCornerEntries;
            SharedCornerEntries.reserve(SrcPrims.size() * 3u);

            for (uint32_t Idx = 0u; Idx < static_cast<uint32_t>(SrcPrims.size()); ++Idx)
            {
                const auto& Prim            = SrcPrims[Idx];
                AreaWeightedNormals[Idx]    = Mathematics::EvaluateCross(Prim.Edge01, Prim.Edge02);
                const Mathematics::Axis3D C0 = Prim.Corner0;
                const Mathematics::Axis3D C1 = Prim.Corner0 + Prim.Edge01;
                const Mathematics::Axis3D C2 = Prim.Corner0 + Prim.Edge02;
                SharedCornerEntries.push_back({ QuantizeVertexPosition(C0, Prim.MaterialOrdinal), Idx });
                SharedCornerEntries.push_back({ QuantizeVertexPosition(C1, Prim.MaterialOrdinal), Idx });
                SharedCornerEntries.push_back({ QuantizeVertexPosition(C2, Prim.MaterialOrdinal), Idx });
            }
            std::sort(SharedCornerEntries.begin(), SharedCornerEntries.end());

            for (std::size_t Idx = 0u; Idx < SrcPrims.size(); ++Idx)
            {
                const auto& Prim = SrcPrims[Idx];
                const Mathematics::Axis3D UnitFaceN = Mathematics::NormalizeAxis(AreaWeightedNormals[Idx], { 0.0f, 0.0f, 1.0f });
                const std::array<Mathematics::Axis3D, 3u> Corners {{
                    Prim.Corner0,
                    Prim.Corner0 + Prim.Edge01,
                    Prim.Corner0 + Prim.Edge02,
                }};

                std::array<Mathematics::Axis3D, 3u> SmoothCorners {};
                for (std::size_t CornerIdx = 0u; CornerIdx < 3u; ++CornerIdx)
                {
                    Mathematics::Axis3D SumNormal { 0.0f, 0.0f, 0.0f };
                    const QuantizedCornerTriangleEntry SearchCorner { QuantizeVertexPosition(Corners[CornerIdx], Prim.MaterialOrdinal), 0u };
                    auto Iter = std::lower_bound(
                        SharedCornerEntries.begin(),
                        SharedCornerEntries.end(),
                        SearchCorner,
                        [](const QuantizedCornerTriangleEntry& Lhs, const QuantizedCornerTriangleEntry& Rhs) noexcept
                        {
                            return Lhs.Key < Rhs.Key;
                        });
                    while (Iter != SharedCornerEntries.end() && Iter->Key == SearchCorner.Key)
                    {
                        const uint32_t PeerTriIdx = Iter->TriIndex;
                        const Mathematics::Axis3D PeerUnit = Mathematics::NormalizeAxis(AreaWeightedNormals[PeerTriIdx], UnitFaceN);
                        if (Mathematics::EvaluateDot(UnitFaceN, PeerUnit) > 0.65f)
                        {
                            SumNormal = SumNormal + AreaWeightedNormals[PeerTriIdx];
                        }
                        ++Iter;
                    }
                    SmoothCorners[CornerIdx] = Mathematics::NormalizeAxis(SumNormal, UnitFaceN);
                }

                GpuShadedTriangle96 OutTri {};
                OutTri.Corner0Pad[0]  = Prim.Corner0.X;
                OutTri.Corner0Pad[1]  = Prim.Corner0.Y;
                OutTri.Corner0Pad[2]  = Prim.Corner0.Z;
                OutTri.Edge01Pad[0]   = Prim.Edge01.X;
                OutTri.Edge01Pad[1]   = Prim.Edge01.Y;
                OutTri.Edge01Pad[2]   = Prim.Edge01.Z;
                OutTri.Edge02Pad[0]   = Prim.Edge02.X;
                OutTri.Edge02Pad[1]   = Prim.Edge02.Y;
                OutTri.Edge02Pad[2]   = Prim.Edge02.Z;
                OutTri.Normal0Pad[0]  = SmoothCorners[0u].X;
                OutTri.Normal0Pad[1]  = SmoothCorners[0u].Y;
                OutTri.Normal0Pad[2]  = SmoothCorners[0u].Z;
                OutTri.Normal1Pad[0]  = SmoothCorners[1u].X;
                OutTri.Normal1Pad[1]  = SmoothCorners[1u].Y;
                OutTri.Normal1Pad[2]  = SmoothCorners[1u].Z;
                OutTri.Normal2Slot[0] = SmoothCorners[2u].X;
                OutTri.Normal2Slot[1] = SmoothCorners[2u].Y;
                OutTri.Normal2Slot[2] = SmoothCorners[2u].Z;
                OutTri.Normal2Slot[3] = (Prim.OpaqueMask != 0u)
                    ? static_cast<float>(Prim.MaterialOrdinal)
                    : -(static_cast<float>(Prim.MaterialOrdinal) + 1.0f);
                OutTri.Corner0Pad[3]  = PackNaniteTriangleMetaWord(0u, 0u, 0u, static_cast<uint32_t>(Idx / 512u));
                OutTri.Edge01Pad[3]   = static_cast<float>(Idx / 128u);
                OutTri.Edge02Pad[3]   = 0.0f;
                {
                    const Mathematics::Axis3D C0 = Prim.Corner0;
                    const Mathematics::Axis3D C1 = Prim.Corner0 + Prim.Edge01;
                    const Mathematics::Axis3D C2 = Prim.Corner0 + Prim.Edge02;
                    const bool UseXY = (std::fabs(UnitFaceN.Z) >= std::fabs(UnitFaceN.X) && std::fabs(UnitFaceN.Z) >= std::fabs(UnitFaceN.Y));
                    const bool UseXZ = (!UseXY && std::fabs(UnitFaceN.Y) >= std::fabs(UnitFaceN.X));
                    auto Proj = [&](Mathematics::Axis3D P) noexcept -> Mathematics::UVAxes
                    {
                        return UseXY ? Mathematics::UVAxes { P.X * 0.25f, P.Y * 0.25f }
                             : UseXZ ? Mathematics::UVAxes { P.X * 0.25f, P.Z * 0.25f }
                                     : Mathematics::UVAxes { P.Y * 0.25f, P.Z * 0.25f };
                    };
                    PackNaniteTriangleUvsToFloats(Proj(C0), Proj(C1), Proj(C2), OutTri.Normal0Pad[3], OutTri.Normal1Pad[3]);
                }
                ShadedTris[Idx]       = OutTri;
            }
        }
    }
        const uint64_t TriBytes = ShadedTris.size() * sizeof(GpuShadedTriangle96);
        UploadToDeviceBuffer(ShadedTriangleBuffer, ShadedTris.data(), TriBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        UploadedTriangleCount                = static_cast<uint32_t>(ShadedTris.size());
        UploadedClusterSlotCount             = 0u;
        NaniteLodStats.FullTriangleCount     = static_cast<uint32_t>(SrcPrims.size());
        NaniteLodStats.GeometryRebuildCount += 1u;
    }

    // 3. Upload 80-byte OpenPBR surface material entries (force full sync only on full scene rebuild)
    if (RebuildShadows || !SceneUploadedOnce)
    {
        CachedMaterialEntriesSignature = 0ull;
    }
    (void)SynchronizeMaterialEntriesIfChanged(Scene);

    // 3b. Upload Resampled 128x32 LM-63 Photometric Tables & Point Emitters (only when changed!)
    {
        uint64_t PhotoSig = Constants::Fnv1a64OffsetBasis;
        auto MixPhotoU32 = [&](uint32_t V)
        {
            PhotoSig ^= static_cast<uint64_t>(V);
            PhotoSig *= Constants::Fnv1a64Prime;
        };
        auto MixPhotoF32 = [&](float V)
        {
            uint32_t B = 0u;
            std::memcpy(&B, &V, sizeof(B));
            MixPhotoU32(B);
        };
        MixPhotoU32(static_cast<uint32_t>(Scene.PhotometricProfiles.size()));
        MixPhotoU32(static_cast<uint32_t>(Scene.PhotometricRadiators.size()));
        for (const auto& Profile : Scene.PhotometricProfiles)
        {
            if (!Profile.NormalizedCandela.empty())
            {
                MixPhotoF32(Profile.NormalizedCandela.front());
                MixPhotoF32(Profile.NormalizedCandela[Profile.NormalizedCandela.size() / 2u]);
                MixPhotoF32(Profile.NormalizedCandela.back());
            }
        }
        for (const auto& Src : Scene.PhotometricRadiators)
        {
            MixPhotoF32(Src.PositionWorld.X);
            MixPhotoF32(Src.PositionWorld.Y);
            MixPhotoF32(Src.PositionWorld.Z);
            MixPhotoF32(Src.RangeMeters);
            MixPhotoF32(Src.BeamAxis.X);
            MixPhotoF32(Src.BeamAxis.Y);
            MixPhotoF32(Src.BeamAxis.Z);
            MixPhotoF32(Src.PeakIntensityRgb.R);
            MixPhotoF32(Src.PeakIntensityRgb.G);
            MixPhotoF32(Src.PeakIntensityRgb.B);
            MixPhotoU32(Src.ProfileOrdinal);
        }

        if (PhotoSig != CachedPhotometricSignature || RebuildShadows || !SceneUploadedOnce)
        {
            if (!Scene.PhotometricProfiles.empty())
            {
                std::vector<float> FlatTables;
                FlatTables.reserve(Scene.PhotometricProfiles.size() * Codecs::PhotometricGridStride);
                for (const auto& Profile : Scene.PhotometricProfiles)
                {
                    FlatTables.insert(
                        FlatTables.end(),
                        Profile.NormalizedCandela.begin(),
                        Profile.NormalizedCandela.end());
                }
                UploadToDeviceBuffer(
                    PhotometricProfileTableBuffer,
                    FlatTables.data(),
                    static_cast<uint64_t>(FlatTables.size()) * sizeof(float),
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
                UploadedPhotometricProfiles = static_cast<uint32_t>(Scene.PhotometricProfiles.size());
            }
            else
            {
                UploadedPhotometricProfiles = 0u;
            }

            if (!Scene.PhotometricRadiators.empty())
            {
                std::vector<GpuPhotometricLamp64> GpuLamps(Scene.PhotometricRadiators.size());
                for (std::size_t L = 0u; L < Scene.PhotometricRadiators.size(); ++L)
                {
                    const auto& Src = Scene.PhotometricRadiators[L];
                    auto&       Dst = GpuLamps[L];
                    Dst.PositionRange[0]      = Src.PositionWorld.X;
                    Dst.PositionRange[1]      = Src.PositionWorld.Y;
                    Dst.PositionRange[2]      = Src.PositionWorld.Z;
                    Dst.PositionRange[3]      = Src.RangeMeters;
                    Dst.BeamAxisRadius[0]     = Src.BeamAxis.X;
                    Dst.BeamAxisRadius[1]     = Src.BeamAxis.Y;
                    Dst.BeamAxisRadius[2]     = Src.BeamAxis.Z;
                    Dst.BeamAxisRadius[3]     = Src.RadiusMeters;
                    Dst.ZeroAzimuthProfile[0] = Src.ZeroAzimuthAxis.X;
                    Dst.ZeroAzimuthProfile[1] = Src.ZeroAzimuthAxis.Y;
                    Dst.ZeroAzimuthProfile[2] = Src.ZeroAzimuthAxis.Z;
                    Dst.ZeroAzimuthProfile[3] = static_cast<float>(Src.ProfileOrdinal);
                    Dst.PeakIntensityPad[0]   = Src.PeakIntensityRgb.R;
                    Dst.PeakIntensityPad[1]   = Src.PeakIntensityRgb.G;
                    Dst.PeakIntensityPad[2]   = Src.PeakIntensityRgb.B;
                    Dst.PeakIntensityPad[3]   = 0.0f;
                }
                UploadHostVisibleBuffer(
                    PhotometricLampEntryBuffer,
                    GpuLamps.data(),
                    static_cast<uint64_t>(GpuLamps.size()) * sizeof(GpuPhotometricLamp64),
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
                UploadedPhotometricLamps = static_cast<uint32_t>(GpuLamps.size());
            }
            else
            {
                UploadedPhotometricLamps = 0u;
            }
            CachedPhotometricSignature = PhotoSig;
        }
    }

    // 3c. Upload Emissive Triangles/Clusters, Surfel Field, Multi-World Portals & Clip Planes
    // Only rebuild the static CPU surfel pool on full scene/lighting init, never on per-frame rigid-body motion!
    const bool RebuildSurfelPool = RebuildShadows || !SceneUploadedOnce || (UploadedSurfelCount == 0u);
    SynchronizeStokesSurfelPortalBuffers(Scene, RebuildSurfelPool);

    // 4. Build Two-Cascade Solar Shadow Depth on GPU when static geometry or lighting changes
    if (RebuildShadows || !SceneUploadedOnce || SolarShadowDepthBuffer.BufferHandle == VK_NULL_HANDLE)
    {
        ActiveClipFocusWorld       = ResolveDynamicClipFocusWorld(nullptr, Scene);
        ActiveClipFocusInitialized = true;
        CascadeFocusInitialized    = false;
        UploadSolarCascadeDepth(Scene);
        CachedNaniteCutSignature   = 0u;
        ProgressiveSampleCount     = 0u;
    }

    if (RebuildShadows || !SceneUploadedOnce)
    {
        TemporalHistoryValid = false;
    }
    SceneUploadedOnce = true;
    const auto SyncEnd = std::chrono::steady_clock::now();
    LastSceneSyncMilliseconds = static_cast<float>(std::chrono::duration<double, std::milli>(SyncEnd - SyncStart).count());
}

// Nanite-like viewport LOD: all multi-LOD cluster sub-BVH4s live permanently in DEVICE_LOCAL VRAM.
// Camera movement and LOD toggles NEVER rebuild or re-upload the BVH or triangle buffers; only the
// compact ActiveClusterMaskBuffer (~64 B host-coherent bitmask) updates when the monotonic cut shifts.
void VulkanWorldRenderSequence::RefreshNaniteLodGeometry(
    const WorldRenderConfiguration& Config,
    const PerspectiveCameraBasis&   Camera,
    const WorldSceneSpecification&  Scene,
    bool                            AllowAsyncHysteresis)
{
    if (Scene.ClusterInstances.empty())
    {
        NaniteLodStats.FullTriangleCount   = static_cast<uint32_t>(Scene.SceneTree.Primitives.size());
        NaniteLodStats.Enabled             = false;
        NaniteLodStats.ActiveTriangleCount = NaniteLodStats.FullTriangleCount;
        return;
    }

    // Keep Phase 7A deduplicated cluster instance table live on dynamic transforms (O(N) 128 B/instance!)
    SynchronizeInstancedClusterPools(Scene);
    bool AnyClipPlaneActive = false;
    for (const RigidClusterInstance& Inst : Scene.ClusterInstances)
    {
        if (Inst.VisibilityEnabled && Inst.ClipPlaneEnabled)
        {
            AnyClipPlaneActive = true;
            break;
        }
    }
    const bool EngineUsesCwbvhOnly =
        (Config.Engine == WorldRenderEngine::MatCap ||
         Config.Engine == WorldRenderEngine::OpenPbrDirect ||
         Config.Engine == WorldRenderEngine::SurfelGi ||
         Config.Engine == WorldRenderEngine::RealTimeGiHighEnd ||
         Config.Engine == WorldRenderEngine::PathTracerGameRealtime ||
         Config.Engine == WorldRenderEngine::PathTracerSceneFinalRender) &&
        (UploadedCwbvhTlasNodeCount > 0u || HardwareRtAccel.IsReady()) &&
        !AnyClipPlaneActive &&
        !Config.NaniteWireframeOverlay &&
        (Config.DebugChannel == 0u || Config.DebugChannel >= 30u);
    if (InstancedClusterVisReady &&
        !ForceLegacyFlatVisBuffer &&
        (ClusterVisStats.TotalInstancedLevel0Triangles > 300000ull || EngineUsesCwbvhOnly))
    {
        SynchronizeCompressedBvh8Accelerator(Scene);
        NaniteLodStats.FullTriangleCount   = static_cast<uint32_t>(std::min<uint64_t>(ClusterVisStats.TotalInstancedLevel0Triangles, UINT32_MAX));
        NaniteLodStats.Enabled             = Config.NaniteLodEnabled;
        NaniteLodStats.ActiveClusterCount  = ClusterVisStats.LastTotalVisibleDraws;
        NaniteLodStats.ActiveTriangleCount = ClusterVisStats.LastTotalVisibleDraws * 96u;
        return;
    }

    const uint64_t TransformSig = ComputeResidentClusterTransformSignature(Scene);
    if (!ResidentClusterBvhActive || TransformSig != CachedResidentTransformSig)
    {
        SynchronizeCompressedBvh8Accelerator(Scene);
        if (!AssembleResidentClusterSceneBvh(Scene, true))
        {
            NaniteLodStats.FullTriangleCount   = static_cast<uint32_t>(Scene.SceneTree.Primitives.size());
            NaniteLodStats.Enabled             = false;
            NaniteLodStats.ActiveTriangleCount = NaniteLodStats.FullTriangleCount;
            return;
        }
    }

    NaniteLodStats.FullTriangleCount = (ResidentFinestTriangleCount > 0u)
        ? ResidentFinestTriangleCount
        : static_cast<uint32_t>(Scene.SceneTree.Primitives.size());

    if (!Config.NaniteLodEnabled)
    {
        if (!ViewportMaskHoldsFinestOnly && !FinestClusterMaskWords.empty())
        {
            ViewportClusterMaskWords = FinestClusterMaskWords;
            if (ActiveClusterMaskBuffer.HostAddress != nullptr)
            {
                const std::size_t CopyBytes = ViewportClusterMaskWords.size() * sizeof(uint32_t);
                std::memcpy(
                    reinterpret_cast<uint8_t*>(ActiveClusterMaskBuffer.HostAddress) + MaskSliceOffsetBytes,
                    ViewportClusterMaskWords.data(),
                    CopyBytes);
            }
            ViewportMaskHoldsFinestOnly          = true;
            CachedNaniteCutSignature             = 0u;
            NaniteLodStats.ClusterMaskUpdateCount += 1u;
        }
        NaniteLodStats.Enabled             = false;
        NaniteLodStats.ActiveTriangleCount = NaniteLodStats.FullTriangleCount;
        return;
    }

    if (ResidentClusterInstances.empty())
    {
        NaniteLodStats.Enabled             = false;
        NaniteLodStats.ActiveTriangleCount = 0u;
        NaniteLodStats.ActiveClusterCount  = 0u;
        return;
    }

    const OrthonormalCameraBasis Basis = ComputeCameraBasis(Camera);
    const float PixelsPerRadian = static_cast<float>(std::max(1u, Basis.HeightPx)) /
        std::max(1.0e-5f, 2.0f * Basis.TanHalfFovY);
    const float PixelError = std::clamp(Config.NanitePixelError, 0.10f, 16.0f);

    struct InstanceCut
    {
        uint32_t SpanOrdinal = 0u;
        SpatialAcceleration::ClusterCutSelection Selection {};
    };
    std::vector<InstanceCut> Cuts {};
    Cuts.reserve(ResidentClusterInstances.size());

    uint64_t Signature = 1469598103934665603ull;
    const auto MixSignature = [&Signature](uint64_t Value) noexcept
    {
        Signature = (Signature ^ Value) * Frontier::Constants::Fnv1a64Prime;
    };
    MixSignature(TransformSig);
    MixSignature(static_cast<uint64_t>(std::lround(PixelError * 100.0f)));
    MixSignature(static_cast<uint64_t>(static_cast<int64_t>(Config.NaniteForcedLodLevel) + 16));

    uint32_t ActiveClusters  = 0u;
    uint32_t ActiveTriangles = 0u;
    for (uint32_t SpanOrd = 0u; SpanOrd < static_cast<uint32_t>(ResidentClusterInstances.size()); ++SpanOrd)
    {
        const ResidentClusterInstanceSpan& Span = ResidentClusterInstances[SpanOrd];
        const RigidClusterInstance&        Inst = Scene.ClusterInstances[Span.InstanceIndex];
        if (!Inst.VisibilityEnabled)
        {
            continue;
        }
        const float ScaleU = std::max(1.0e-4f, Inst.UniformScale);
        const float ScaleX = (Inst.NonUniformScale.X > 1.0e-4f) ? (ScaleU * Inst.NonUniformScale.X) : ScaleU;
        const float ScaleY = (Inst.NonUniformScale.Y > 1.0e-4f) ? (ScaleU * Inst.NonUniformScale.Y) : ScaleU;
        const float ScaleZ = (Inst.NonUniformScale.Z > 1.0e-4f) ? (ScaleU * Inst.NonUniformScale.Z) : ScaleU;
        Mathematics::Axis3D Bx {}, By {}, Bz {};
        Mathematics::EvaluateEulerZyxBasisDegrees(
            { Inst.RotationXDegrees, Inst.RotationYDegrees, Inst.RotationZDegrees },
            Bx, By, Bz);
        Mathematics::Axis3D RelWorld = Camera.CameraOrigin - Inst.WorldTranslation;
        if (AllowAsyncHysteresis && !ViewportMaskHoldsFinestOnly)
        {
            const float RelDist = std::sqrt(std::max(1.0e-4f, Mathematics::EvaluateDot(RelWorld, RelWorld)));
            const float StepM   = std::clamp(RelDist * 0.025f, 0.05f, 0.45f);
            RelWorld.X = std::round(RelWorld.X / StepM) * StepM;
            RelWorld.Y = std::round(RelWorld.Y / StepM) * StepM;
            RelWorld.Z = std::round(RelWorld.Z / StepM) * StepM;
        }
        const Mathematics::Axis3D Unrotated {
            Mathematics::EvaluateDot(RelWorld, Bx),
            Mathematics::EvaluateDot(RelWorld, By),
            Mathematics::EvaluateDot(RelWorld, Bz)
        };
        const Mathematics::Axis3D LocalCamera { Unrotated.X / ScaleX, Unrotated.Y / ScaleY, Unrotated.Z / ScaleZ };

        InstanceCut Cut {};
        Cut.SpanOrdinal = SpanOrd;
        Cut.Selection   = Inst.PyramidAsset->SelectMonotonicCut(
            LocalCamera,
            PixelsPerRadian,
            PixelError,
            false,
            Config.NaniteForcedLodLevel);
        ActiveClusters  += static_cast<uint32_t>(Cut.Selection.ActiveClusterIndices.size());
        ActiveTriangles += Cut.Selection.ActiveTriangleCount;

        MixSignature(Span.InstanceIndex + 1u);
        for (const uint32_t ClusterIdx : Cut.Selection.ActiveClusterIndices)
        {
            MixSignature(ClusterIdx + 1u);
        }
        Cuts.push_back(std::move(Cut));
    }

    if (!ViewportMaskHoldsFinestOnly && Signature == CachedNaniteCutSignature)
    {
        NaniteLodStats.Enabled = true;
        return;
    }

    ViewportClusterMaskWords.assign(FinestClusterMaskWords.size(), 0u);
    std::array<uint32_t, 8u> LevelTriangles {};
    std::array<uint32_t, 8u> LevelClusters  {};

    for (const InstanceCut& Cut : Cuts)
    {
        const ResidentClusterInstanceSpan& Span    = ResidentClusterInstances[Cut.SpanOrdinal];
        const auto*                        Pyramid = Scene.ClusterInstances[Span.InstanceIndex].PyramidAsset;
        for (const uint32_t ClusterIdx : Cut.Selection.ActiveClusterIndices)
        {
            if (ClusterIdx >= Span.ClusterCount || ClusterIdx >= Pyramid->Clusters.size())
            {
                continue;
            }
            const uint32_t GlobalOrd = Span.FirstGlobalClusterOrdinal + ClusterIdx;
            ViewportClusterMaskWords[GlobalOrd >> 5u] |= (1u << (GlobalOrd & 31u));
            const auto&    Cluster   = Pyramid->Clusters[ClusterIdx];
            const uint32_t Level     = std::min(7u, static_cast<uint32_t>(Cluster.HierarchyLevel));
            const uint32_t LevelGate = Span.LevelGateOrdinals[Level];
            if (LevelGate != UINT32_MAX && (LevelGate >> 5u) < ViewportClusterMaskWords.size())
            {
                ViewportClusterMaskWords[LevelGate >> 5u] |= (1u << (LevelGate & 31u));
            }
            LevelClusters[Level]  += 1u;
            LevelTriangles[Level] += Cluster.TriangleCount;
        }
    }
    PropagateTopBranchGateBits(ViewportClusterMaskWords);

    if (ActiveClusterMaskBuffer.HostAddress != nullptr && !ViewportClusterMaskWords.empty())
    {
        const std::size_t CopyBytes = ViewportClusterMaskWords.size() * sizeof(uint32_t);
        std::memcpy(
            reinterpret_cast<uint8_t*>(ActiveClusterMaskBuffer.HostAddress) + MaskSliceOffsetBytes,
            ViewportClusterMaskWords.data(),
            CopyBytes);
    }

    const uint32_t PrevRebuilds = NaniteLodStats.GeometryRebuildCount;
    const uint32_t PrevMaskUpd  = NaniteLodStats.ClusterMaskUpdateCount;
    const uint32_t FullTris     = NaniteLodStats.FullTriangleCount;
    NaniteLodStats = {};
    NaniteLodStats.Enabled                = true;
    NaniteLodStats.ActiveClusterCount     = ActiveClusters;
    NaniteLodStats.ActiveTriangleCount    = ActiveTriangles;
    NaniteLodStats.FullTriangleCount      = FullTris;
    NaniteLodStats.GeometryRebuildCount   = PrevRebuilds;
    NaniteLodStats.ClusterMaskUpdateCount = PrevMaskUpd + 1u;
    for (uint32_t Level = 0u; Level < 8u; ++Level)
    {
        NaniteLodStats.LevelTriangleCount[Level] = LevelTriangles[Level];
        NaniteLodStats.LevelClusterCount[Level]  = LevelClusters[Level];
    }

    CachedNaniteCutSignature    = Signature;
    ViewportMaskHoldsFinestOnly = false;
}

//------------------------------------------------------------------------------------------------------------------------
//                                              GPU COMPUTE DISPATCH
//------------------------------------------------------------------------------------------------------------------------

bool VulkanWorldRenderSequence::RenderWorldViewportRgba8(
    WorldRenderTier                Tier,
    const PerspectiveCameraBasis&  Camera,
    const WorldSceneSpecification& Scene,
    uint32_t                       DebugChannel,
    std::vector<uint8_t>&          OutDisplayRgba8)
{
    FRONTIER_THOUGHT_SCOPE("Render.WorldViewportRgba8");
    WorldRenderConfiguration Config {};
    Config.DebugChannel     = DebugChannel;
    Config.Engine           = WorldRenderEngine::OpenPbrDirect;
    Config.ShadowAlgorithm  = (Tier == WorldRenderTier::Tier2RtxDeterministic)
        ? SolarShadowAlgorithm::WideTreeRayQuery
        : SolarShadowAlgorithm::ContactPcss;
    Config.ReflectionSource = SpecularReflectionSource::WideTreeRaytrace;
    return RenderWorldViewportWithEngine(Config, 0u, Camera, Scene, OutDisplayRgba8);
}

void VulkanWorldRenderSequence::DispatchGpuSkyViewLut(VkCommandBuffer Cmd, const WorldSceneSpecification& Scene)
{
    if (!EnsureSkyLutPrograms() ||
        SkyViewUniformBuffer.HostAddress == nullptr ||
        AtmosphericSkyViewLutBuffer.BufferHandle == VK_NULL_HANDLE)
    {
        return;
    }

    const auto& Atmo = Scene.Atmosphere;
    const auto SolarSolved = CelestialEphemerisSolver::SolveSolarEphemeris(Atmo.Solar);

    AtmosphericSkyUniformStd140 SkyUni {};
    SkyUni.SunDirectionIntensity[0] = SolarSolved.WorldDirectionToSun.X;
    SkyUni.SunDirectionIntensity[1] = SolarSolved.WorldDirectionToSun.Y;
    SkyUni.SunDirectionIntensity[2] = SolarSolved.WorldDirectionToSun.Z;
    SkyUni.SunDirectionIntensity[3] = Atmo.Solar.SolarIntensityMultiplier;

    SkyUni.ScatteringStrengths[0]   = Atmo.Medium.RayleighStrength;
    SkyUni.ScatteringStrengths[1]   = Atmo.Medium.MieStrength;
    SkyUni.ScatteringStrengths[2]   = Atmo.Medium.MieAnisotropy;
    SkyUni.ScatteringStrengths[3]   = Atmo.Medium.OzoneStrength;

    SkyUni.PlanetDimensions[0]      = Atmo.Medium.PlanetRadiusMeters;
    SkyUni.PlanetDimensions[1]      = Atmo.Medium.AtmosphereThicknessMeters;
    SkyUni.PlanetDimensions[2]      = Atmo.Medium.RayleighScaleHeightMeters;
    SkyUni.PlanetDimensions[3]      = Atmo.Medium.MieScaleHeightMeters;

    SkyUni.SkyTintBrightness[0]     = Atmo.Medium.SkyTint.R;
    SkyUni.SkyTintBrightness[1]     = Atmo.Medium.SkyTint.G;
    SkyUni.SkyTintBrightness[2]     = Atmo.Medium.SkyTint.B;
    SkyUni.SkyTintBrightness[3]     = Atmo.Medium.SkyBrightnessMultiplier;

    SkyUni.GroundAlbedoLimbGlow[0]  = Atmo.Medium.GroundAlbedo.R;
    SkyUni.GroundAlbedoLimbGlow[1]  = Atmo.Medium.GroundAlbedo.G;
    SkyUni.GroundAlbedoLimbGlow[2]  = Atmo.Medium.GroundAlbedo.B;
    SkyUni.GroundAlbedoLimbGlow[3]  = Atmo.Medium.LimbGlowIntensity;

    SkyUni.LutDimensions[0]         = AtmosphericSkySequence::SkyViewWidthPx;
    SkyUni.LutDimensions[1]         = AtmosphericSkySequence::SkyViewHeightPx;
    SkyUni.LutDimensions[2]         = (Atmo.Medium.ObserverAltitudeMeters > 0.0f)
        ? std::max(5u, static_cast<uint32_t>(std::lround(Atmo.Medium.ObserverAltitudeMeters)))
        : 100u;
    SkyUni.LutDimensions[3]         = (Atmo.Medium.OrbitalViewEnabled ||
                                       Atmo.Medium.ObserverAltitudeMeters > Atmo.Medium.AtmosphereThicknessMeters) ? 1u : 0u;

    static_assert(sizeof(SkyUni) <= 128u, "AtmosphericSkyUniformStd140 snapshot capacity check.");
    if (SkyViewLutValid && std::memcmp(&SkyUni, LastSkyViewUniformSnapshot.data(), sizeof(SkyUni)) == 0)
    {
        return;
    }
    std::memcpy(LastSkyViewUniformSnapshot.data(), &SkyUni, sizeof(SkyUni));
    SkyViewLutValid = true;

    std::memcpy(SkyViewUniformBuffer.HostAddress, &SkyUni, sizeof(SkyUni));

    const std::array<ComputeSlotDescriptor, 2u> SkySlots {{
        { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, SkyViewUniformBuffer.BufferHandle,          sizeof(AtmosphericSkyUniformStd140) },
        { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, AtmosphericSkyViewLutBuffer.BufferHandle, VK_WHOLE_SIZE },
    }};

    auto InsertComputeBarrier = [&]()
    {
        VkMemoryBarrier ComputeToCompute {};
        ComputeToCompute.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        ComputeToCompute.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        ComputeToCompute.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u,
            1u,
            &ComputeToCompute,
            0u,
            nullptr,
            0u,
            nullptr);
    };

    const uint32_t TransGroupsX = (AtmosphericSkySequence::TransmittanceWidthPx  + 7u) / 8u;
    const uint32_t TransGroupsY = (AtmosphericSkySequence::TransmittanceHeightPx + 7u) / 8u;
    if (DispatchEncoder.EncodeComputeDispatch(Cmd, TransmittanceLutProgramHandle, SkySlots, TransGroupsX, TransGroupsY, 1u))
    {
        InsertComputeBarrier();
    }

    const uint32_t MsGroupsX = (AtmosphericSkySequence::MultiScatterWidthPx  + 7u) / 8u;
    const uint32_t MsGroupsY = (AtmosphericSkySequence::MultiScatterHeightPx + 7u) / 8u;
    if (DispatchEncoder.EncodeComputeDispatch(Cmd, MultiScatterLutProgramHandle, SkySlots, MsGroupsX, MsGroupsY, 1u))
    {
        InsertComputeBarrier();
    }

    const uint32_t SkyGroupsX = (AtmosphericSkySequence::SkyViewWidthPx  + 7u) / 8u;
    const uint32_t SkyGroupsY = (AtmosphericSkySequence::SkyViewHeightPx + 7u) / 8u;
    if (DispatchEncoder.EncodeComputeDispatch(Cmd, SkyViewLutProgramHandle, SkySlots, SkyGroupsX, SkyGroupsY, 1u))
    {
        InsertComputeBarrier();
    }
}

void VulkanWorldRenderSequence::DispatchGpuStellarTileCull(
    VkCommandBuffer                Cmd,
    const PerspectiveCameraBasis&  Camera,
    const WorldSceneSpecification& Scene,
    uint32_t                       WidthPx,
    uint32_t                       HeightPx)
{
    if (StellarCullUniformBuffer.HostAddress == nullptr ||
        RawCatalogStarBuffer.BufferHandle == VK_NULL_HANDLE ||
        ProjectedCatalogStarBuffer.BufferHandle == VK_NULL_HANDLE ||
        StellarTileBinsBuffer.BufferHandle == VK_NULL_HANDLE)
    {
        return;
    }

    const uint32_t TileCols  = (std::max(1u, WidthPx) + 15u) / 16u;
    const uint32_t TileRows  = (std::max(1u, HeightPx) + 15u) / 16u;
    const uint32_t TileCount = TileCols * TileRows;
    const uint64_t TileBytes = static_cast<uint64_t>(TileCount) * 65ull * sizeof(uint32_t);

    if (!EnsureStellarPrograms())
    {
        vkCmdFillBuffer(Cmd, StellarTileBinsBuffer.BufferHandle, 0ull, TileBytes, 0u);
        VkMemoryBarrier FillBarrier {};
        FillBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        FillBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        FillBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u,
            1u,
            &FillBarrier,
            0u,
            nullptr,
            0u,
            nullptr);
        return;
    }

    const auto Basis = ComputeCameraBasis(Camera);
    const auto& Atmo = Scene.Atmosphere;
    const bool Orbital = Atmo.Medium.OrbitalViewEnabled ||
                         (Atmo.Medium.ObserverAltitudeMeters > Atmo.Medium.AtmosphereThicknessMeters);

    StellarCullUniformBlockStd140 CullUni {};
    CullUni.CameraForward[0]   = Basis.ForwardAxis.X;
    CullUni.CameraForward[1]   = Basis.ForwardAxis.Y;
    CullUni.CameraForward[2]   = Basis.ForwardAxis.Z;
    CullUni.CameraForward[3]   = Atmo.Stars.CelestialRotationDegrees * Constants::DegToRadFloat;
    CullUni.CameraRightTanX[0] = Basis.RightAxis.X;
    CullUni.CameraRightTanX[1] = Basis.RightAxis.Y;
    CullUni.CameraRightTanX[2] = Basis.RightAxis.Z;
    CullUni.CameraRightTanX[3] = Basis.TanHalfFovX;
    CullUni.CameraUpTanY[0]    = Basis.UpAxis.X;
    CullUni.CameraUpTanY[1]    = Basis.UpAxis.Y;
    CullUni.CameraUpTanY[2]    = Basis.UpAxis.Z;
    CullUni.CameraUpTanY[3]    = Basis.TanHalfFovY;
    CullUni.ViewportCatalog[0] = static_cast<float>(WidthPx);
    CullUni.ViewportCatalog[1] = static_cast<float>(HeightPx);
    CullUni.ViewportCatalog[2] = static_cast<float>(UploadedCatalogStarCount);
    CullUni.ViewportCatalog[3] = Atmo.Stars.LimitingMagnitude;
    CullUni.SkyFlags[0]        = Atmo.Stars.StarfieldEnabled ? 1.0f : 0.0f;
    CullUni.SkyFlags[1]        = Atmo.Stars.EnableBrightStarCatalog ? 1.0f : 0.0f;
    CullUni.SkyFlags[2]        = Orbital ? 1.0f : 0.0f;
    CullUni.SkyFlags[3]        = Atmo.Stars.BrightnessMultiplier;
    std::memcpy(StellarCullUniformBuffer.HostAddress, &CullUni, sizeof(CullUni));

    const std::array<ComputeSlotDescriptor, 4u> CullSlots {{
        { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, StellarCullUniformBuffer.BufferHandle,   sizeof(StellarCullUniformBlockStd140) },
        { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, RawCatalogStarBuffer.BufferHandle,       VK_WHOLE_SIZE },
        { 2u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ProjectedCatalogStarBuffer.BufferHandle, VK_WHOLE_SIZE },
        { 3u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, StellarTileBinsBuffer.BufferHandle,      VK_WHOLE_SIZE },
    }};

    auto InsertBarrier = [&]()
    {
        VkMemoryBarrier ComputeToCompute {};
        ComputeToCompute.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        ComputeToCompute.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        ComputeToCompute.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u,
            1u,
            &ComputeToCompute,
            0u,
            nullptr,
            0u,
            nullptr);
    };

    const uint32_t ClearGroups = (TileCount + 63u) / 64u;
    if (DispatchEncoder.EncodeComputeDispatch(Cmd, StellarClearProgramHandle, CullSlots, ClearGroups, 1u, 1u))
    {
        InsertBarrier();
    }

    const uint32_t StarGroups = (std::max(1u, UploadedCatalogStarCount) + 63u) / 64u;
    if (DispatchEncoder.EncodeComputeDispatch(Cmd, StellarCullProgramHandle, CullSlots, StarGroups, 1u, 1u))
    {
        InsertBarrier();
    }
}

bool VulkanWorldRenderSequence::RenderWorldViewportWithEngine(
    const WorldRenderConfiguration& Config,
    uint32_t                        FrameIndex,
    const PerspectiveCameraBasis&   Camera,
    const WorldSceneSpecification&  Scene,
    std::vector<uint8_t>&           OutDisplayRgba8)
{
    FRONTIER_THOUGHT_SCOPE("Render.WorldViewportWithEngine");
    return ExecuteWorldRenderDispatch(Config, FrameIndex, Camera, Scene, true, false, &OutDisplayRgba8);
}

bool VulkanWorldRenderSequence::RenderWorldViewportToGpuImage(
    const WorldRenderConfiguration& Config,
    uint32_t                        FrameIndex,
    const PerspectiveCameraBasis&   Camera,
    const WorldSceneSpecification&  Scene,
    VkImageView&                    OutDisplayImageView,
    uint32_t&                       OutWidthPx,
    uint32_t&                       OutHeightPx)
{
    OutDisplayImageView = VK_NULL_HANDLE;
    OutWidthPx          = 0u;
    OutHeightPx         = 0u;
    if (!ExecuteWorldRenderDispatch(Config, FrameIndex, Camera, Scene, false, true, nullptr))
    {
        return false;
    }
    if (DisplayOutputImage2D.ViewHandle == VK_NULL_HANDLE)
    {
        return false;
    }
    OutDisplayImageView = DisplayOutputImage2D.ViewHandle;
    OutWidthPx          = DisplayOutputImage2D.WidthPx;
    OutHeightPx         = DisplayOutputImage2D.HeightPx;
    return true;
}

bool VulkanWorldRenderSequence::ExecuteWorldRenderDispatch(
    const WorldRenderConfiguration& Config,
    uint32_t                        FrameIndex,
    const PerspectiveCameraBasis&   Camera,
    const WorldSceneSpecification&  Scene,
    bool                            CopyToReadbackStaging,
    bool                            CopyToDisplayImage2D,
    std::vector<uint8_t>*           OutDisplayRgba8)
{
    if (!QueryReady() || BoundDevice->QueryDeviceLost())
    {
        return false;
    }

    const auto StartClock = std::chrono::steady_clock::now();
    HarvestBackgroundIsaPrewarm(false);
    const float PreviousGpuPassMilliseconds = LastViewportTiming.GpuTotalPassMs;
    ReapRetiredDisplayImages(false);
    ReapRetiredPrimaryVisTargets(false);
    RetirePendingPrecompute(false);
    RetirePendingTransform(false);
    // Release buffers parked by earlier growth paths whose timeline has completed. Doing it here — at a
    // frame boundary, never mid-recording — is what keeps engine switches and level loads from freeing
    // memory that a recorded-but-unsubmitted command buffer still points at.
    BoundDevice->ReclaimRetiredBuffers(false);
    LastViewportTiming = {};

    if (!EnsureSamplerResources())
    {
        return false;
    }

    if (!SceneUploadedOnce)
    {
        SynchronizeSceneResources(Scene, true);
    }
    if (LastSceneSyncMilliseconds > 0.0f)
    {
        LastViewportTiming.SceneSyncGpuMs += LastSceneSyncMilliseconds;
        LastSceneSyncMilliseconds = 0.0f;
    }

    // Adaptive 3D Surfel GI + 4-Tier Hybrid Direct + SVGF + Hi-Z GTAO Pipeline (Engine == SurfelGi)
    const bool SurfelSupportedDebug =
        (Config.DebugChannel == 0u) ||
        (Config.DebugChannel >= 1u && Config.DebugChannel <= 11u) ||
        (Config.DebugChannel >= 28u && Config.DebugChannel <= 37u);
    if (Config.Engine == WorldRenderEngine::SurfelGi &&
        SurfelSupportedDebug &&
        !Config.NaniteWireframeOverlay &&
        Scene.Portals.empty() &&
        SurfelGiPass &&
        SurfelGiPass->Ready())
    {
        return ExecuteSurfelGiDispatch(
            Config, FrameIndex, Camera, Scene,
            CopyToReadbackStaging, CopyToDisplayImage2D, OutDisplayRgba8);
    }

    // Safe engine-switch transition from 3D Surfel GI -> High-End / OpenPBR / PathTracer:
    // Drain any in-flight Surfel GI frames BEFORE resizing shared GPU buffers/images, and materialize
    // deferred legacy BVH4 / Stokes portal tables if Surfel GI fast-sync skipped them during edits!
    if (LastRenderedUsedSurfelGi)
    {
        FlushAllAsyncDispatches();
        if (SurfelGiPass)
        {
            SurfelGiPass->ReleaseTransientViewportTargets();
        }
        LastRenderedUsedSurfelGi = false;
    }
    if (LegacyFlatSceneNeedsSync)
    {
        bool AnyClipPlaneActive       = false;
        bool AnyAnalyticalGlassSphere = false;
        for (const RigidClusterInstance& Inst : Scene.ClusterInstances)
        {
            if (!Inst.VisibilityEnabled)
            {
                continue;
            }
            if (Inst.ClipPlaneEnabled)
            {
                AnyClipPlaneActive = true;
            }
            if (Inst.TransparentGlass && Inst.AnalyticalShapeCode == DistanceShapeSphere && Inst.UniformScale > 1.0e-4f)
            {
                AnyAnalyticalGlassSphere = true;
            }
        }
        const SolarShadowAlgorithm InitialShadowAlgorithm =
            (Config.Engine == WorldRenderEngine::RealTimeGiHighEnd)
                ? SolarShadowAlgorithm::WideTreeRayQuery
                : Config.ShadowAlgorithm;
        const bool HighEndUsesPureCwbvh =
            Scene.Portals.empty() && !AnyAnalyticalGlassSphere;
        const bool TargetUsesCwbvhFastOnly =
            (Config.Engine == WorldRenderEngine::MatCap ||
             Config.Engine == WorldRenderEngine::OpenPbrDirect ||
             Config.Engine == WorldRenderEngine::SurfelGi ||
             (Config.Engine == WorldRenderEngine::RealTimeGiHighEnd && HighEndUsesPureCwbvh) ||
             Config.Engine == WorldRenderEngine::PathTracerGameRealtime ||
             Config.Engine == WorldRenderEngine::PathTracerSceneFinalRender) &&
            InstancedClusterVisReady &&
            !ForceLegacyFlatVisBuffer &&
            (UploadedCwbvhTlasNodeCount > 0u || HardwareRtAccel.IsReady()) &&
            !AnyClipPlaneActive &&
            !Config.NaniteWireframeOverlay &&
            (Config.DebugChannel == 0u || Config.DebugChannel >= 30u);
        if (TargetUsesCwbvhFastOnly)
        {
            // Real-time CWBVH8 / RTX + Phase 7A ClusterVis engines
            // never read legacy flat BVH4 when no portal half-space clip plane is active (~0.2 ms vs 178+ ms!).
            const auto FastSwitchStart = std::chrono::steady_clock::now();
            (void)SynchronizeMaterialEntriesIfChanged(Scene);
            const bool NeedSurfelPool =
                (Config.Engine == WorldRenderEngine::SurfelGi ||
                 (Config.Engine == WorldRenderEngine::RealTimeGiHighEnd && !Scene.Portals.empty())) &&
                (UploadedSurfelCount == 0u);
            SynchronizeStokesSurfelPortalBuffers(Scene, NeedSurfelPool);
            if (!Scene.PhotometricProfiles.empty() && UploadedPhotometricProfiles != static_cast<uint32_t>(Scene.PhotometricProfiles.size()))
            {
                std::vector<float> FlatTables;
                FlatTables.reserve(Scene.PhotometricProfiles.size() * Codecs::PhotometricGridStride);
                for (const auto& Profile : Scene.PhotometricProfiles)
                {
                    FlatTables.insert(
                        FlatTables.end(),
                        Profile.NormalizedCandela.begin(),
                        Profile.NormalizedCandela.end());
                }
                UploadToDeviceBuffer(
                    PhotometricProfileTableBuffer,
                    FlatTables.data(),
                    static_cast<uint64_t>(FlatTables.size()) * sizeof(float),
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
                UploadedPhotometricProfiles = static_cast<uint32_t>(Scene.PhotometricProfiles.size());
                CachedPhotometricSignature  = 0ull; // Force live lamp sync on this frame
            }
            if (Config.Engine == WorldRenderEngine::OpenPbrDirect &&
                InitialShadowAlgorithm != SolarShadowAlgorithm::WideTreeRayQuery &&
                (!CascadeFocusInitialized || SolarShadowDepthBuffer.BufferHandle == VK_NULL_HANDLE))
            {
                ActiveClipFocusWorld       = ResolveDynamicClipFocusWorld(nullptr, Scene);
                ActiveClipFocusInitialized = true;
                CascadeFocusInitialized    = false;
                UploadSolarCascadeDepth(Scene);
            }
            const auto FastSwitchEnd = std::chrono::steady_clock::now();
            LastViewportTiming.SceneSyncGpuMs += static_cast<float>(
                std::chrono::duration<double, std::milli>(FastSwitchEnd - FastSwitchStart).count());
            LegacyFlatSceneNeedsSync = false;
        }
        else
        {
            SynchronizeSceneResources(Scene, !CascadeFocusInitialized, false);
            LastViewportTiming.SceneSyncGpuMs += LastSceneSyncMilliseconds;
            LastSceneSyncMilliseconds = 0.0f;
        }
    }

    const float PriorSceneSyncMs = LastViewportTiming.SceneSyncGpuMs;

    const auto LodSyncStart = std::chrono::steady_clock::now();
    RefreshNaniteLodGeometry(Config, Camera, Scene, !CopyToReadbackStaging);
    const auto LodSyncEnd = std::chrono::steady_clock::now();
    LastViewportTiming.SceneSyncGpuMs += static_cast<float>(
        std::chrono::duration<double, std::milli>(LodSyncEnd - LodSyncStart).count());

    // Synchronize Unified 3-System Lighting (Static Toroidal Clipmap + Dynamic Cube-Grid Pods + Nanite Light BVH).
    // Simple direct-lit scenes (LightingMode == ExactReference, e.g. AutoSpace lobbies) incur zero clustering or bake overhead.
    if (Config.LightingMode != UnifiedLightingMode::ExactReference)
    {
        const auto SceneLights = ExtractSceneUnifiedLights(Scene.PointLights, Scene.PhotometricRadiators, Scene.AreaLights);
        if (!SceneLights.empty())
        {
            UnifiedLightingSyncOptions LightSyncOpts {};
            LightSyncOpts.Mode                   = Config.LightingMode;
            LightSyncOpts.ScalePreset            = Config.LightClipmapScale;
            LightSyncOpts.AutoBakeStaticClipmap  = Config.AutoBakeStaticClipmap;
            LightSyncOpts.NaniteErrorBudget      = Config.NaniteLightErrorBudget;
            LightSyncOpts.StaticClipmapErrorGate = Config.StaticClipmapErrorGate;
            UnifiedLights.Synchronize(
                SceneLights,
                Scene.StaticLightGeneration,
                Scene.DynamicLightGeneration,
                { Camera.CameraOrigin.X, Camera.CameraOrigin.Y, Camera.CameraOrigin.Z },
                LightSyncOpts);

            const StaticClipmapTelemetry& ClipTel = UnifiedLights.InspectStaticClipmap().QueryTelemetry();
            LastViewportTiming.GpuStaticClipmapBakeMs = ClipTel.LastBakeMilliseconds;
            LastViewportTiming.LightClipmapVramKb     = ClipTel.TotalVramKilobytes;
            LastViewportTiming.CubeGridPodAtlasVramKb = static_cast<float>(UnifiedLights.InspectAllPods().size()) * OneCubeGridPodVramKilobytes;
        }
    }

    const uint32_t WidthPx    = std::max(1u, Camera.ViewportWidthPx);
    const uint32_t HeightPx   = std::max(1u, Camera.ViewportHeightPx);
    const float    CloudScale = std::clamp(Scene.Atmosphere.Clouds.CloudRenderScale, 0.25f, 1.0f);
    const uint32_t CloudW     = std::max(1u, static_cast<uint32_t>(std::lround(static_cast<float>(WidthPx)  * CloudScale)));
    const uint32_t CloudH     = std::max(1u, static_cast<uint32_t>(std::lround(static_cast<float>(HeightPx) * CloudScale)));
    const uint64_t RawPixels      = static_cast<uint64_t>(WidthPx) * HeightPx;
    const uint64_t ReservedPixels = LowVramBudgetAdapter
        ? RawPixels
        : std::max<uint64_t>(RawPixels, 1344ull * 896ull);
    const uint64_t OutBytes         = RawPixels * 4ull;
    const uint64_t OutCapacityBytes = ReservedPixels * 4ull;
    const uint64_t AccCapacityBytes = ReservedPixels * 16ull;
    const bool     PathTraceOnly    =
        (Config.Engine == WorldRenderEngine::PathTracerGameRealtime ||
         Config.Engine == WorldRenderEngine::PathTracerSceneFinalRender) &&
        (Config.DebugChannel == 0u);
    const uint64_t DeferredGbufBytes = PathTraceOnly ? 64ull : AccCapacityBytes;
    const uint64_t CloudBytes        = Scene.Atmosphere.Clouds.CloudsEnabled
        ? (static_cast<uint64_t>(CloudW) * CloudH * 16ull)
        : 64ull;
    EnsureDeviceBufferCapacity(OutputPixelBuffer, OutCapacityBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (CopyToReadbackStaging)
    {
        EnsureReadbackBufferCapacity(OutputReadbackStagingBuffer, OutBytes);
    }
    if (CopyToDisplayImage2D)
    {
        EnsureDisplayOutputImage(WidthPx, HeightPx);
    }
    EnsureDeviceBufferCapacity(AccumulationHdrBuffer, AccCapacityBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(GBufPosMaskBuffer, AccCapacityBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    EnsureDeviceBufferCapacity(GBufNormAoBuffer, AccCapacityBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    EnsureDeviceBufferCapacity(GBufDirectBaseBuffer, DeferredGbufBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    EnsureDeviceBufferCapacity(GBufSunContribBuffer, DeferredGbufBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(GBufAlbedoBuffer, DeferredGbufBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(PingShadowAoBuffer, DeferredGbufBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(PongShadowAoBuffer, AccCapacityBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(PingIndirectIrradianceBuffer, DeferredGbufBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(PongIndirectIrradianceBuffer, DeferredGbufBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(PingDirectDiffuseBuffer, DeferredGbufBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(PongDirectDiffuseBuffer, DeferredGbufBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(TemporalIndirectBufferA, DeferredGbufBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(TemporalIndirectBufferB, DeferredGbufBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(TemporalMomentsBufferA, DeferredGbufBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(TemporalMomentsBufferB, DeferredGbufBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    EnsureDeviceBufferCapacity(CloudRadiometricBuffer, CloudBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    const uint32_t StarTileCols  = (std::max(1u, WidthPx) + 15u) / 16u;
    const uint32_t StarTileRows  = (std::max(1u, HeightPx) + 15u) / 16u;
    const uint64_t StarTileBytes = Scene.Atmosphere.Stars.StarfieldEnabled
        ? (static_cast<uint64_t>(StarTileCols) * static_cast<uint64_t>(StarTileRows) * 65ull * sizeof(uint32_t))
        : 64ull;
    EnsureDeviceBufferCapacity(StellarTileBinsBuffer, std::max<uint64_t>(64ull, StarTileBytes), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    if (OutputPixelBuffer.BufferHandle == VK_NULL_HANDLE ||
        (CopyToReadbackStaging && OutputReadbackStagingBuffer.HostAddress == nullptr) ||
        (CopyToDisplayImage2D && DisplayOutputImage2D.ImageHandle == VK_NULL_HANDLE) ||
        AccumulationHdrBuffer.BufferHandle == VK_NULL_HANDLE ||
        GBufPosMaskBuffer.BufferHandle == VK_NULL_HANDLE ||
        PongShadowAoBuffer.BufferHandle == VK_NULL_HANDLE ||
        PongIndirectIrradianceBuffer.BufferHandle == VK_NULL_HANDLE ||
        PingDirectDiffuseBuffer.BufferHandle == VK_NULL_HANDLE ||
        PongDirectDiffuseBuffer.BufferHandle == VK_NULL_HANDLE ||
        TemporalIndirectBufferA.BufferHandle == VK_NULL_HANDLE ||
        TemporalIndirectBufferB.BufferHandle == VK_NULL_HANDLE ||
        TemporalMomentsBufferA.BufferHandle == VK_NULL_HANDLE ||
        TemporalMomentsBufferB.BufferHandle == VK_NULL_HANDLE ||
        CloudRadiometricBuffer.BufferHandle == VK_NULL_HANDLE ||
        StellarTileBinsBuffer.BufferHandle == VK_NULL_HANDLE)
    {
        return false;
    }

    const OrthonormalCameraBasis Basis = ComputeCameraBasis(Camera);

    WorldViewportUniformBlockStd140 Uniforms {};
    Uniforms.CameraOriginTanX[0]    = Camera.CameraOrigin.X;
    Uniforms.CameraOriginTanX[1]    = Camera.CameraOrigin.Y;
    Uniforms.CameraOriginTanX[2]    = Camera.CameraOrigin.Z;
    Uniforms.CameraOriginTanX[3]    = Basis.TanHalfFovX;

    Uniforms.CameraRightTanY[0]     = Basis.RightAxis.X;
    Uniforms.CameraRightTanY[1]     = Basis.RightAxis.Y;
    Uniforms.CameraRightTanY[2]     = Basis.RightAxis.Z;
    Uniforms.CameraRightTanY[3]     = Basis.TanHalfFovY;

    Uniforms.CameraUpWidth[0]       = Basis.UpAxis.X;
    Uniforms.CameraUpWidth[1]       = Basis.UpAxis.Y;
    Uniforms.CameraUpWidth[2]       = Basis.UpAxis.Z;
    Uniforms.CameraUpWidth[3]       = static_cast<float>(WidthPx);

    Uniforms.CameraForwardHeight[0] = Basis.ForwardAxis.X;
    Uniforms.CameraForwardHeight[1] = Basis.ForwardAxis.Y;
    Uniforms.CameraForwardHeight[2] = Basis.ForwardAxis.Z;
    Uniforms.CameraForwardHeight[3] = static_cast<float>(HeightPx);
    Uniforms.DenoiseStepParams[2]   =
        ((UploadedPhotometricProfiles & 0xFFFFu) << 16u) |
        (UploadedPhotometricLamps & 0xFFFFu);
    Uniforms.DenoiseStepParams[3]   = FrameSequenceIndex++;

    const bool AtmoActive = Scene.Atmosphere.Medium.AtmosphereEnabled || Scene.Atmosphere.Medium.OrbitalViewEnabled;
    bool       AnyMoonVisible = false;
    for (const auto& Moon : Scene.Atmosphere.Moons)
    {
        if (Moon.Visible) { AnyMoonVisible = true; break; }
    }
    const bool CelestialOrCloudsActive =
        Scene.Atmosphere.Solar.SolarEnabled ||
        Scene.Atmosphere.Clouds.CloudsEnabled ||
        Scene.Atmosphere.Stars.StarfieldEnabled ||
        AnyMoonVisible;
    const auto SolarSolved = CelestialEphemerisSolver::SolveSolarEphemeris(Scene.Atmosphere.Solar);
    const Mathematics::Axis3D SunDir = (AtmoActive || Scene.Atmosphere.Solar.SolarEnabled)
        ? SolarSolved.WorldDirectionToSun
        : Mathematics::NormalizeAxis(Scene.Sun.DirectionToSun, { 0.42f, -0.55f, 0.72f });

    Mathematics::Axis3D DesiredClipFocus = ResolveDynamicClipFocusWorld(&Camera, Scene);
    const bool SunDirectionShifted = Mathematics::EvaluateDot(SunDir, LastSyncedSunDir) < 0.99995f;
    (void)SynchronizeMaterialEntriesIfChanged(Scene);

    const SolarShadowAlgorithm EffectiveShadowAlgorithm =
        (Config.Engine == WorldRenderEngine::RealTimeGiHighEnd)
            ? SolarShadowAlgorithm::WideTreeRayQuery
            : Config.ShadowAlgorithm;
    const bool UsesRasterShadowCascades =
        (Config.Engine == WorldRenderEngine::OpenPbrDirect) &&
        (EffectiveShadowAlgorithm != SolarShadowAlgorithm::WideTreeRayQuery);

    uint32_t PrecomputeMask = 0u;
    if (UsesRasterShadowCascades)
    {
        if (!ActiveClipFocusInitialized || !CascadeFocusInitialized)
        {
            PrecomputeMask = kPrecomputeFineShadow | kPrecomputeCoarseShadow;
        }
        else
        {
            if (SunDirectionShifted)
            {
                PrecomputeMask |= (kPrecomputeFineShadow | kPrecomputeCoarseShadow);
            }
            if (PendingTlasGpuCopy)
            {
                PrecomputeMask |= kPrecomputeFineShadow;
            }

            // Scroll the Fine Sun Shadow Cascade ONLY when solar irradiance is active and focus leaves its core.
            const bool HasActiveSolarIrradiance =
                AtmoActive ||
                (Scene.Sun.SolarIrradiance.R + Scene.Sun.SolarIrradiance.G + Scene.Sun.SolarIrradiance.B) > 1.0e-5f;
            if (HasActiveSolarIrradiance)
            {
                constexpr float FineSunHalfMeters = 6.00f;
                const Mathematics::Axis3D SceneObjectAnchor = ResolveDynamicClipFocusWorld(nullptr, Scene);
                const float FocusFromObject = std::max({
                    std::abs(DesiredClipFocus.X - SceneObjectAnchor.X),
                    std::abs(DesiredClipFocus.Y - SceneObjectAnchor.Y),
                    std::abs(DesiredClipFocus.Z - SceneObjectAnchor.Z),
                });
                const Mathematics::Axis3D DesiredFineShadowAnchor =
                    (FocusFromObject <= FineSunHalfMeters * 0.55f) ? SceneObjectAnchor : DesiredClipFocus;
                const float FineShadowDrift = std::max({
                    std::abs(DesiredFineShadowAnchor.X - LastFineShadowFocusWorld.X),
                    std::abs(DesiredFineShadowAnchor.Y - LastFineShadowFocusWorld.Y),
                    std::abs(DesiredFineShadowAnchor.Z - LastFineShadowFocusWorld.Z),
                });
                if (FineShadowDrift >= FineSunHalfMeters * 0.55f)
                {
                    PrecomputeMask |= kPrecomputeFineShadow;
                }
            }
        }
    }

    const bool SunHasEnergy =
        AtmoActive ||
        (Scene.Sun.SolarIrradiance.R + Scene.Sun.SolarIrradiance.G + Scene.Sun.SolarIrradiance.B) > 1.0e-5f;
    if (UsesRasterShadowCascades && SunHasEnergy && PrecomputeMask != 0u && EnsureShadowCascadeProgram())
    {
        ActiveClipFocusWorld       = DesiredClipFocus;
        ActiveClipFocusInitialized = true;
        const auto PreSyncStart = std::chrono::steady_clock::now();
        (void)DispatchGpuScenePrecompute(Scene, PrecomputeMask);
        const auto PreSyncEnd = std::chrono::steady_clock::now();
        LastViewportTiming.SceneSyncGpuMs += static_cast<float>(
            std::chrono::duration<double, std::milli>(PreSyncEnd - PreSyncStart).count());
    }
    Uniforms.SunDirConeTan[0]       = SunDir.X;
    Uniforms.SunDirConeTan[1]       = SunDir.Y;
    Uniforms.SunDirConeTan[2]       = SunDir.Z;
    const float AuthoredConeRad     = std::max(0.014f, Scene.Sun.SunAngularRadiusRadians);
    const float AtmoConeRad         = Scene.Atmosphere.Solar.AngularDiameterDegrees * 0.5f * Constants::DegToRadFloat;
    Uniforms.SunDirConeTan[3]       = std::tan(AtmoActive ? std::max(AuthoredConeRad, AtmoConeRad)
                                                          : std::max(0.004f, Scene.Sun.SunAngularRadiusRadians));

    Mathematics::LinearRGB EffectiveSunIrrad = Scene.Sun.SolarIrradiance;
    if (AtmoActive)
    {
        const float ObsAlt = Scene.Atmosphere.Medium.ObserverAltitudeMeters;
        const auto SolarTrans = AtmosphericSkySequence::ComputeSolarTransmittance(SunDir, Scene.Atmosphere.Medium, ObsAlt);
        const bool IsOrbital = Scene.Atmosphere.Medium.OrbitalViewEnabled ||
                               (ObsAlt > Scene.Atmosphere.Medium.AtmosphereThicknessMeters);
        const float SunVis     = IsOrbital ? 1.0f : std::clamp((SolarSolved.ElevationDegrees + 4.0f) / 10.0f, 0.0f, 1.0f);
        const float IrradScale = Scene.Atmosphere.Solar.SolarIntensityMultiplier *
                                 Scene.Atmosphere.Solar.DirectGainMultiplier * 0.044f * SunVis;
        EffectiveSunIrrad = Mathematics::LinearRGB{
            SolarSolved.EffectiveSolarTint.R * SolarTrans.R * IrradScale,
            SolarSolved.EffectiveSolarTint.G * SolarTrans.G * IrradScale,
            SolarSolved.EffectiveSolarTint.B * SolarTrans.B * IrradScale,
        };
    }

    Uniforms.SolarIrradiancePad[0]  = EffectiveSunIrrad.R;
    Uniforms.SolarIrradiancePad[1]  = EffectiveSunIrrad.G;
    Uniforms.SolarIrradiancePad[2]  = EffectiveSunIrrad.B;
    Uniforms.SolarIrradiancePad[3]  = std::max(120.0f, Camera.FarClipMeters);
    Uniforms.SkyRadianceBvhCount[0] = Scene.SkyRadiance.R;
    Uniforms.SkyRadianceBvhCount[1] = Scene.SkyRadiance.G;
    Uniforms.SkyRadianceBvhCount[2] = Scene.SkyRadiance.B;
    Uniforms.SkyRadianceBvhCount[3] = static_cast<float>(UploadedBvhCount);

    const uint32_t LightCount = static_cast<uint32_t>(std::min<std::size_t>(4u, Scene.AreaLights.size()));
    for (uint32_t Idx = 0u; Idx < LightCount; ++Idx)
    {
        const auto& Src = Scene.AreaLights[Idx];
        auto&       Dst = Uniforms.AreaLights[Idx];
        Dst.CenterHalfWidth[0] = Src.CenterWorld.X;
        Dst.CenterHalfWidth[1] = Src.CenterWorld.Y;
        Dst.CenterHalfWidth[2] = Src.CenterWorld.Z;
        Dst.CenterHalfWidth[3] = Src.HalfWidthMeters;
        Dst.RightHalfHeight[0] = Src.RightTangent.X;
        Dst.RightHalfHeight[1] = Src.RightTangent.Y;
        Dst.RightHalfHeight[2] = Src.RightTangent.Z;
        Dst.RightHalfHeight[3] = Src.HalfHeightMeters;
        Dst.UpTwoSided[0]      = Src.UpBitangent.X;
        Dst.UpTwoSided[1]      = Src.UpBitangent.Y;
        Dst.UpTwoSided[2]      = Src.UpBitangent.Z;
        Dst.UpTwoSided[3]      = Src.TwoSidedEmission ? 1.0f : 0.0f;
        Dst.RadiancePacked[0]  = Src.EmittedRadiance.R;
        Dst.RadiancePacked[1]  = Src.EmittedRadiance.G;
        Dst.RadiancePacked[2]  = Src.EmittedRadiance.B;
    }

    uint32_t GlassCount = 0u;
    for (const RigidClusterInstance& Inst : Scene.ClusterInstances)
    {
        // Uniforms.GlassSpheres[] models analytical refractive spheres ONLY (AnalyticalShapeCode == DistanceShapeSphere).
        // Non-spherical thin glass meshes (e.g. vehicle windshields) are traced directly via CWBVH8 2-hop mesh glass
        // in HighEndFastCwbvhEntry without injecting bogus bounding spheres or disabling FRONTIER_HIGHEND_CWBVH_ONLY!
        if (!Inst.VisibilityEnabled ||
            !Inst.TransparentGlass ||
            Inst.AnalyticalShapeCode != DistanceShapeSphere ||
            Inst.UniformScale <= 1.0e-4f ||
            GlassCount >= 4u)
        {
            continue;
        }
        const float LocalRadius = ComputePyramidLocalHalfExtent(Inst.PyramidAsset);
        const auto& GlassMat    = Scene.MaterialRegister.InspectAuthoredMaterial(Inst.MaterialSlot);
        auto&       Dst         = Uniforms.GlassSpheres[GlassCount++];
        Dst.CenterRadiusPacked[0] = Inst.WorldTranslation.X;
        Dst.CenterRadiusPacked[1] = Inst.WorldTranslation.Y;
        Dst.CenterRadiusPacked[2] = Inst.WorldTranslation.Z;
        Dst.CenterRadiusPacked[3] = std::max(0.04f, LocalRadius * Inst.UniformScale);
        Dst.OpticsSlotPacked[0]   = GlassMat.Specular.DielectricIOR;
        Dst.OpticsSlotPacked[1]   = GlassMat.Transmission.AbbeDispersionNumber;
        Dst.OpticsSlotPacked[2]   = static_cast<float>(Inst.MaterialSlot);
        Dst.OpticsSlotPacked[3]   = GlassMat.Specular.Roughness;
    }

    Uniforms.LightGlassMaterialDebug[0] = LightCount;
    Uniforms.LightGlassMaterialDebug[1] = GlassCount;
    Uniforms.LightGlassMaterialDebug[2] = UploadedMaterialCount;
    Uniforms.LightGlassMaterialDebug[3] = Config.DebugChannel;

    const uint32_t EngineOrdinal     = static_cast<uint32_t>(Config.Engine);
    const uint32_t SurfelTierOrdinal = static_cast<uint32_t>(Config.SurfelGiTier);
    const bool CameraOrModeShifted =
        EngineOrdinal != LastEngineOrdinal ||
        SurfelTierOrdinal != LastSurfelTierOrdinal ||
        Mathematics::EvaluateLengthSquared(Camera.CameraOrigin - LastCameraOrigin) > 1.0e-7f ||
        Mathematics::EvaluateLengthSquared(Basis.ForwardAxis - LastCameraForward) > 1.0e-7f;
    if (CameraOrModeShifted || EngineOrdinal < static_cast<uint32_t>(WorldRenderEngine::PathTracerGameRealtime))
    {
        ProgressiveSampleCount = 0u;
    }
    LastEngineOrdinal     = EngineOrdinal;
    LastSurfelTierOrdinal = SurfelTierOrdinal;
    LastCameraOrigin      = Camera.CameraOrigin;
    LastCameraForward     = Basis.ForwardAxis;

    // Progressive PT: accumulate PathTraceSamples spp per dispatch (clamped to the convergence
    // target when one is set); the editor keeps dispatching until the target is reached.
    const bool     ProgressivePtActive =
        EngineOrdinal >= static_cast<uint32_t>(WorldRenderEngine::PathTracerGameRealtime);
    uint32_t       ProgressiveBatchSpp = 1u;
    if (ProgressivePtActive)
    {
        ProgressiveBatchSpp = std::clamp(Config.PathTraceSamples, 1u, 8u);
        if (Config.PathTraceTargetSpp > 0u)
        {
            const uint32_t RemainingSpp = (Config.PathTraceTargetSpp > ProgressiveSampleCount)
                ? (Config.PathTraceTargetSpp - ProgressiveSampleCount)
                : 0u;
            ProgressiveBatchSpp = std::min(ProgressiveBatchSpp, std::max(1u, RemainingSpp));
        }
    }
    const uint32_t EffectiveTickOrSample = ProgressivePtActive ? ProgressiveSampleCount : FrameIndex;
    if (ProgressivePtActive)
    {
        ProgressiveSampleCount += ProgressiveBatchSpp;
    }

    Uniforms.EngineShadowReflPad[0] = EngineOrdinal;
    Uniforms.EngineShadowReflPad[1] = static_cast<uint32_t>(EffectiveShadowAlgorithm);
    Uniforms.EngineShadowReflPad[2] = static_cast<uint32_t>(Config.ReflectionSource);
    Uniforms.EngineShadowReflPad[3] = EffectiveTickOrSample;

    Uniforms.SunCascadeCenterSpan[0] = CachedSunCascade.CenterWorld.X;
    Uniforms.SunCascadeCenterSpan[1] = CachedSunCascade.CenterWorld.Y;
    Uniforms.SunCascadeCenterSpan[2] = CachedSunCascade.CenterWorld.Z;
    Uniforms.SunCascadeCenterSpan[3] = CachedSunCascade.HalfSpanMeters;

    Uniforms.SunCascadeRightRes[0]   = CachedSunCascade.LightRightAxis.X;
    Uniforms.SunCascadeRightRes[1]   = CachedSunCascade.LightRightAxis.Y;
    Uniforms.SunCascadeRightRes[2]   = CachedSunCascade.LightRightAxis.Z;
    Uniforms.SunCascadeRightRes[3]   = static_cast<float>(CachedSunCascade.ResolutionTexels);

    Uniforms.SunCascadeUpDepth[0]    = CachedSunCascade.LightUpAxis.X;
    Uniforms.SunCascadeUpDepth[1]    = CachedSunCascade.LightUpAxis.Y;
    Uniforms.SunCascadeUpDepth[2]    = CachedSunCascade.LightUpAxis.Z;
    Uniforms.SunCascadeUpDepth[3]    = CachedSunCascade.DepthExtentMeters;

    Uniforms.SunCascadeForwardPad[0] = CachedSunCascade.LightForwardAxis.X;
    Uniforms.SunCascadeForwardPad[1] = CachedSunCascade.LightForwardAxis.Y;
    Uniforms.SunCascadeForwardPad[2] = CachedSunCascade.LightForwardAxis.Z;
    Uniforms.SunCascadeForwardPad[3] = std::clamp(Config.NanitePixelError, 0.10f, 16.0f);

    Uniforms.FineCascadeCenterSpan[0] = CachedFineSunCascade.CenterWorld.X;
    Uniforms.FineCascadeCenterSpan[1] = CachedFineSunCascade.CenterWorld.Y;
    Uniforms.FineCascadeCenterSpan[2] = CachedFineSunCascade.CenterWorld.Z;
    Uniforms.FineCascadeCenterSpan[3] = CachedFineSunCascade.HalfSpanMeters;

    Uniforms.FineCascadeParams[0] = static_cast<float>(CachedFineSunCascade.ResolutionTexels);
    Uniforms.FineCascadeParams[1] = CachedFineSunCascade.DepthExtentMeters;
    Uniforms.FineCascadeParams[2] = static_cast<float>(CoarseShadowOffsetTexels);

    Uniforms.AtmosphereMaskPad[0] = (AtmoActive ? 1u : 0u) | (CelestialOrCloudsActive ? 2u : 0u);
    Uniforms.AtmosphereMaskPad[1] = AtmosphericSkySequence::SkyViewWidthPx;
    Uniforms.AtmosphereMaskPad[2] = AtmosphericSkySequence::SkyViewHeightPx;
    Uniforms.AtmosphereMaskPad[3] =
        (Config.ReflectionsEnabled     ? 0u : 2u) |
        (Config.RaytracingEnabled      ? 0u : 8u) |
        ((static_cast<uint32_t>(Config.GiCandidate) & 0x3u) << 20u) |
        (Config.NaniteWireframeOverlay ? (1u << 22u) : 0u);

    {
        const auto& Atmo = Scene.Atmosphere;
        const auto& Deck = Atmo.Clouds;
        ResolvedWindSample DeckWind {};
        if (Deck.FollowWindEnabled)
        {
            DeckWind = AtmosphericWindSolver::ResolveWindSample(
                Atmo.Wind,
                Deck.WindSpeedMetersPerSecond,
                Deck.WindBearingDegrees,
                Deck.WindSource,
                { 0.0f, 0.0f, Deck.CloudFloorMeters },
                Deck.CloudFloorMeters,
                Atmo.SimulationSeconds);
        }

        auto& C = Uniforms.CloudParams;
        C.OriginTimeVector[0]       = Camera.CameraOrigin.X;
        C.OriginTimeVector[1]       = Camera.CameraOrigin.Y;
        C.OriginTimeVector[2]       = Camera.CameraOrigin.Z;
        C.OriginTimeVector[3]       = Deck.FollowWindEnabled ? Atmo.SimulationSeconds : 0.0f;
        C.SunAxisToggle[0]          = SunDir.X;
        C.SunAxisToggle[1]          = SunDir.Y;
        C.SunAxisToggle[2]          = SunDir.Z;
        C.SunAxisToggle[3]          = Deck.CloudsEnabled ? 1.0f : 0.0f;
        C.SolarIrradianceExt[0]     = EffectiveSunIrrad.R * 0.44f;
        C.SolarIrradianceExt[1]     = EffectiveSunIrrad.G * 0.44f;
        C.SolarIrradianceExt[2]     = EffectiveSunIrrad.B * 0.44f;
        C.SolarIrradianceExt[3]     = std::max(500000.0f, Atmo.Medium.PlanetRadiusMeters);
        C.DeckGeometry[0]           = std::clamp(Deck.CloudFloorMeters, 50.0f, std::max(200.0f, Deck.DeckCeilingMeters - 50.0f));
        C.DeckGeometry[1]           = std::max(50.0f, Deck.LayerThicknessMeters);
        C.DeckGeometry[2]           = std::clamp(Deck.CloudFraction, 0.0f, 1.0f);
        C.DeckGeometry[3]           = std::max(0.0f, Deck.ExtinctionMultiplier);
        C.FormationOptics[0]        = static_cast<float>(static_cast<uint32_t>(Deck.Category));
        C.FormationOptics[1]        = std::max(0.30f, Deck.FeatureScaleMultiplier);
        C.FormationOptics[2]        = std::clamp(Deck.ForwardScatterAnisotropy, 0.0f, 0.95f);

        float DeckWindVX = DeckWind.VelocityMetersPerSec.X;
        float DeckWindVY = DeckWind.VelocityMetersPerSec.Y;
        if (!Deck.FollowWindEnabled)
        {
            const float BearRad = Deck.WindBearingDegrees * Constants::DegToRadFloat;
            DeckWindVX = std::cos(BearRad) * Deck.WindSpeedMetersPerSecond;
            DeckWindVY = -std::sin(BearRad) * Deck.WindSpeedMetersPerSecond;
        }
        C.WindVectorOcclude[0]      = DeckWindVX;
        C.WindVectorOcclude[1]      = DeckWindVY;
        C.WindVectorOcclude[2]      = Deck.CloudShadow.ShadowEnabled ? 1.0f : 0.0f;
        C.WindVectorOcclude[3]      = std::clamp(Deck.CloudShadow.ShadowDensityMultiplier, 0.0f, 1.0f);

        C.CloudPassControl[0]       = (AtmoActive && Deck.CloudsEnabled) ? static_cast<float>(CloudW) : 0.0f;
        C.CloudPassControl[1]       = (AtmoActive && Deck.CloudsEnabled) ? static_cast<float>(CloudH) : 0.0f;
        C.CloudPassControl[2]       = static_cast<float>(std::clamp(Deck.CloudMarchSteps, 16u, 64u));
        C.CloudPassControl[3]       = static_cast<float>(std::clamp(Deck.LightMarchTaps, 3u, 5u));

        C.WindForceMeta[0]          = Deck.WindShearPerKilometer;
        C.WindForceMeta[1]          = Deck.WindVeerDegreesPerKm * Constants::DegToRadFloat;
        C.WindForceMeta[2]          = std::max(Deck.WindTurbulence, DeckWind.TurbulenceScalar);
        C.WindForceMeta[3]          = std::max(0.0f, Atmo.Medium.ObserverAltitudeMeters);

        C.CloudAtmoStrengths[0]     = Atmo.Medium.RayleighStrength;
        C.CloudAtmoStrengths[1]     = Atmo.Medium.MieStrength;
        C.CloudAtmoStrengths[2]     = Atmo.Medium.OzoneStrength;
        C.CloudAtmoStrengths[3]     = Atmo.Medium.AtmosphereThicknessMeters;

        C.CloudAirScalesCyclone[0]  = Atmo.Medium.RayleighScaleHeightMeters;
        C.CloudAirScalesCyclone[1]  = Atmo.Medium.MieScaleHeightMeters;
        C.CloudAirScalesCyclone[2]  = std::clamp(Deck.AnvilTopSpread, 0.0f, 1.0f);
        C.CloudAirScalesCyclone[3]  = std::max(0.0f, Deck.SkyAmbientGain);

        C.CloudPhaseAbsorbPowder[0] = std::clamp(Deck.BackScatterAnisotropy, 0.0f, 0.90f);
        C.CloudPhaseAbsorbPowder[1] = std::clamp(Deck.PhaseLobeBlend, 0.0f, 1.0f);
        C.CloudPhaseAbsorbPowder[2] = std::max(0.0f, Deck.AbsorptionRatio);
        C.CloudPhaseAbsorbPowder[3] = std::clamp(Deck.PowderStrength, 0.0f, 1.0f);

        C.CloudAlbedoErosion[0]     = std::max(0.0f, Deck.CloudAlbedo.R);
        C.CloudAlbedoErosion[1]     = std::max(0.0f, Deck.CloudAlbedo.G);
        C.CloudAlbedoErosion[2]     = std::max(0.0f, Deck.CloudAlbedo.B);
        C.CloudAlbedoErosion[3]     = std::clamp(Deck.ErosionDetail, 0.0f, 1.0f);

        if (AtmoActive)
        {
            const float DayFade = std::clamp(SunDir.Z * 3.5f + 0.15f, 0.02f, 1.0f);
            C.CloudSkyAmbient[0] = 0.24f * DayFade * Atmo.Medium.SkyTint.R;
            C.CloudSkyAmbient[1] = 0.36f * DayFade * Atmo.Medium.SkyTint.G;
            C.CloudSkyAmbient[2] = 0.56f * DayFade * Atmo.Medium.SkyTint.B;
        }
        else
        {
            C.CloudSkyAmbient[0] = Scene.SkyRadiance.R;
            C.CloudSkyAmbient[1] = Scene.SkyRadiance.G;
            C.CloudSkyAmbient[2] = Scene.SkyRadiance.B;
        }
        C.CloudSkyAmbient[3] = 0.0f;

        uint32_t LocalCloudCount = 0u;
        auto PackLocalCloud = [&](const BoundedCloudVolume& Vol)
        {
            if (LocalCloudCount >= 8u || !Vol.LocalEnabled || Vol.CloudFraction <= 0.001f || Vol.ExtinctionMultiplier <= 0.001f)
            {
                return;
            }
            const ResolvedWindSample W = Vol.FollowWindEnabled
                ? AtmosphericWindSolver::ResolveWindSample(
                      Atmo.Wind, Deck.WindSpeedMetersPerSecond, Deck.WindBearingDegrees,
                      Vol.WindSource, Vol.VolumeCenterMeters, Vol.VolumeCenterMeters.Z,
                      Atmo.SimulationSeconds)
                : ResolvedWindSample {};
            auto& Dst = C.LocalClouds[LocalCloudCount++];
            Dst.CenterShape[0]           = Vol.VolumeCenterMeters.X;
            Dst.CenterShape[1]           = Vol.VolumeCenterMeters.Y;
            Dst.CenterShape[2]           = Vol.VolumeCenterMeters.Z;
            Dst.CenterShape[3]           = static_cast<float>(static_cast<uint32_t>(Vol.Shape));
            Dst.HalfExtentYaw[0]         = Vol.HalfExtentMeters.X;
            Dst.HalfExtentYaw[1]         = Vol.HalfExtentMeters.Y;
            Dst.HalfExtentYaw[2]         = Vol.HalfExtentMeters.Z;
            Dst.HalfExtentYaw[3]         = Vol.YawDegrees * Constants::DegToRadFloat;
            Dst.DensityCovScaleSides[0]  = Vol.ExtinctionMultiplier;
            Dst.DensityCovScaleSides[1]  = Vol.CloudFraction;
            Dst.DensityCovScaleSides[2]  = std::max(0.5f, Vol.FeatureScaleMeters);
            Dst.DensityCovScaleSides[3]  = static_cast<float>(std::clamp(Vol.PrismSides, 3u, 16u));
            Dst.WindVelCurl[0]           = W.VelocityMetersPerSec.X;
            Dst.WindVelCurl[1]           = W.VelocityMetersPerSec.Y;
            Dst.WindVelCurl[2]           = W.VelocityMetersPerSec.Z;
            Dst.WindVelCurl[3]           = std::clamp(Vol.EdgeSoftness, 0.02f, 1.0f);
            Dst.FormErosionAnisoSteps[0] = static_cast<float>(static_cast<uint32_t>(Vol.Form));
            Dst.FormErosionAnisoSteps[1] = std::clamp(Vol.ErosionDetail, 0.0f, 1.0f);
            Dst.FormErosionAnisoSteps[2] = std::clamp(Vol.ForwardScatterAnisotropy, 0.0f, 0.95f);
            Dst.FormErosionAnisoSteps[3] = static_cast<float>(std::clamp(Vol.MarchSteps, 16u, 48u));
        };
        if (Atmo.LocalCloud.LocalEnabled)
        {
            PackLocalCloud(Atmo.LocalCloud);
        }
        for (const auto& Vol : Atmo.LocalClouds)
        {
            PackLocalCloud(Vol);
        }
        C.FormationOptics[3] = static_cast<float>(LocalCloudCount);

        const auto& Fg = Atmo.Fog;
        auto& F        = Uniforms.FogParams;
        F.HeightParams0[0] = Fg.HeightFog.Enabled ? 1.0f : 0.0f;
        F.HeightParams0[1] = Fg.HeightFog.Density;
        F.HeightParams0[2] = Fg.HeightFog.FalloffHeightMeters;
        F.HeightParams0[3] = Fg.HeightFog.BaseAltitudeMeters;
        F.HeightParams1[0] = Fg.HeightFog.HeightColour.R;
        F.HeightParams1[1] = Fg.HeightFog.HeightColour.G;
        F.HeightParams1[2] = Fg.HeightFog.HeightColour.B;
        F.HeightParams1[3] = Fg.HeightFog.SunScatterIntensity;
        F.AerialParams[0]  = Fg.AerialFog.Enabled ? 1.0f : 0.0f;
        F.AerialParams[1]  = Fg.AerialFog.DensityMultiplier;
        F.AerialParams[2]  = Fg.AerialFog.StartDistanceMeters;
        F.AerialParams[3]  = Fg.AerialFog.MieBlend;

        const ResolvedWindSample HeightWind = Fg.HeightFog.FollowWind
            ? AtmosphericWindSolver::ResolveWindSample(
                  Atmo.Wind, Deck.WindSpeedMetersPerSecond, Deck.WindBearingDegrees,
                  Fg.HeightFog.WindSource, Camera.CameraOrigin, Fg.HeightFog.BaseAltitudeMeters,
                  Atmo.SimulationSeconds)
            : ResolvedWindSample {};
        F.FogWindClock[0] = Fg.HeightFog.FollowWind ? 1.0f : 0.0f;
        F.FogWindClock[1] = HeightWind.VelocityMetersPerSec.X;
        F.FogWindClock[2] = HeightWind.VelocityMetersPerSec.Y;
        F.FogWindClock[3] = Atmo.SimulationSeconds;

        uint32_t LocalFogCount = 0u;
        for (const auto& Vol : Fg.LocalFogs)
        {
            if (LocalFogCount >= 8u || !Vol.Enabled || Vol.Density <= 1.0e-4f)
            {
                continue;
            }
            const ResolvedWindSample FW = Vol.FollowWind
                ? AtmosphericWindSolver::ResolveWindSample(
                      Atmo.Wind, Deck.WindSpeedMetersPerSecond, Deck.WindBearingDegrees,
                      Vol.WindSource, Vol.VolumeCenterMeters, Vol.VolumeCenterMeters.Z,
                      Atmo.SimulationSeconds)
                : ResolvedWindSample {};
            auto& Dst = F.LocalFogs[LocalFogCount++];
            Dst.CenterShape[0]          = Vol.VolumeCenterMeters.X;
            Dst.CenterShape[1]          = Vol.VolumeCenterMeters.Y;
            Dst.CenterShape[2]          = Vol.VolumeCenterMeters.Z;
            Dst.CenterShape[3]          = static_cast<float>(static_cast<uint32_t>(Vol.Shape));
            Dst.HalfExtentYaw[0]        = Vol.HalfExtentMeters.X;
            Dst.HalfExtentYaw[1]        = Vol.HalfExtentMeters.Y;
            Dst.HalfExtentYaw[2]        = Vol.HalfExtentMeters.Z;
            Dst.HalfExtentYaw[3]        = Vol.YawDegrees * Constants::DegToRadFloat;
            Dst.DensityCovScaleSides[0] = Vol.Density;
            Dst.DensityCovScaleSides[1] = std::clamp(Vol.Coverage, 0.0f, 1.0f);
            Dst.DensityCovScaleSides[2] = std::max(0.25f, Vol.FeatureScaleMeters);
            Dst.DensityCovScaleSides[3] = static_cast<float>(std::clamp(Vol.PrismSides, 3u, 16u));
            Dst.WindVelCurl[0]          = FW.VelocityMetersPerSec.X;
            Dst.WindVelCurl[1]          = FW.VelocityMetersPerSec.Y;
            Dst.WindVelCurl[2]          = FW.VelocityMetersPerSec.Z;
            Dst.WindVelCurl[3]          = std::clamp(Vol.EdgeSoftness, 0.01f, 1.0f);
            Dst.TintAniso[0]            = Vol.FogTint.R;
            Dst.TintAniso[1]            = Vol.FogTint.G;
            Dst.TintAniso[2]            = Vol.FogTint.B;
            Dst.TintAniso[3]            = std::clamp(Vol.AnisotropyG, -0.95f, 0.95f);
            Dst.AbsorbShadowFalloffSteps[0]     = std::max(0.0f, Vol.AbsorptionRatio);
            Dst.AbsorbShadowFalloffSteps[1]     = Vol.SelfShadowEnabled ? 1.0f : 0.0f;
            Dst.AbsorbShadowFalloffSteps[2]     = Vol.DensityFalloffEnabled ? 1.0f : 0.0f;
            Dst.AbsorbShadowFalloffSteps[3]     = static_cast<float>(std::clamp(Vol.MarchSteps, 16u, 48u));
        }
        F.FogMeta[0] = static_cast<float>(LocalFogCount);
        F.FogMeta[1] = std::max(50.0f, Fg.AerialFog.ScaleHeightMeters);
        F.FogMeta[2] = std::clamp(Fg.AerialFog.AnisotropyG, 0.0f, 0.95f);
        F.FogMeta[3] = std::max(0.0f, Fg.AerialFog.SkyLightGain);

        F.GodRayParams0[0] = Fg.GodRays.Enabled ? 1.0f : 0.0f;
        F.GodRayParams0[1] = Fg.GodRays.Intensity;
        F.GodRayParams0[2] = Fg.GodRays.AnisotropyG;
        F.GodRayParams0[3] = Fg.GodRays.Density;
        F.GodRayParams1[0] = Fg.GodRays.MaxDistanceMeters;
        F.GodRayParams1[1] = static_cast<float>(std::clamp(Fg.GodRays.SampleSteps, 8u, 48u));
        F.GodRayParams1[2] = Fg.GodRays.InteractWithClouds ? 1.0f : 0.0f;
        F.GodRayParams1[3] = Fg.GodRays.InteractWithFog ? 1.0f : 0.0f;
        F.GodRayTint[0]    = Fg.GodRays.ShaftTint.R;
        F.GodRayTint[1]    = Fg.GodRays.ShaftTint.G;
        F.GodRayTint[2]    = Fg.GodRays.ShaftTint.B;
        F.GodRayTint[3]    = Fg.GodRays.Decay;

        F.AerialTintPad[0] = std::max(0.0f, Fg.AerialFog.AerialTint.R);
        F.AerialTintPad[1] = std::max(0.0f, Fg.AerialFog.AerialTint.G);
        F.AerialTintPad[2] = std::max(0.0f, Fg.AerialFog.AerialTint.B);
        F.AerialTintPad[3] = 0.0f;

        auto& Cel = Uniforms.CelestialParams;
        Cel.SunAxisRadius[0]    = SunDir.X;
        Cel.SunAxisRadius[1]    = SunDir.Y;
        Cel.SunAxisRadius[2]    = SunDir.Z;
        Cel.SunAxisRadius[3]    = Atmo.Solar.AngularDiameterDegrees * 0.5f * Constants::DegToRadFloat;
        Cel.SunTintIntensity[0] = SolarSolved.EffectiveSolarTint.R;
        Cel.SunTintIntensity[1] = SolarSolved.EffectiveSolarTint.G;
        Cel.SunTintIntensity[2] = SolarSolved.EffectiveSolarTint.B;
        Cel.SunTintIntensity[3] = (Atmo.Solar.SolarEnabled && Atmo.Solar.SolarIntensityMultiplier > 0.0f)
            ? (Atmo.Solar.SolarIntensityMultiplier * Atmo.Medium.SkyBrightnessMultiplier * 2.1f)
            : 0.0f;
        Cel.StarParams[0]            = Atmo.Stars.StarfieldEnabled ? 1.0f : 0.0f;
        Cel.StarParams[1]            = Atmo.Stars.LimitingMagnitude;
        Cel.StarParams[2]            = Atmo.Stars.BrightnessMultiplier;
        Cel.StarParams[3]            = Atmo.Stars.PointSizeScale;
        Cel.StarScintillationRot[0]  = Atmo.Stars.ScintillationEnabled ? 1.0f : 0.0f;
        Cel.StarScintillationRot[1]  = Atmo.Stars.ScintillationDepthPercent;
        Cel.StarScintillationRot[2]  = Atmo.Stars.ScintillationRateHertz;
        Cel.StarScintillationRot[3]  = Atmo.Stars.CelestialRotationDegrees * Constants::DegToRadFloat;
        Cel.ClockViewportDims[0]     = Atmo.SimulationSeconds;
        Cel.ClockViewportDims[1]     = static_cast<float>(WidthPx);
        Cel.ClockViewportDims[2]     = static_cast<float>(HeightPx);
        Cel.ClockViewportDims[3]     = static_cast<float>(LunarStarfieldSequence::MaxMoonSlots);

        const uint32_t ZodiacalQuant = Atmo.Stars.ZodiacalLightEnabled
            ? static_cast<uint32_t>(std::clamp(std::lround(std::max(0.0f, Atmo.Stars.ZodiacalRadianceScale) * 255.0f), 0l, 4095l))
            : 0u;
        const uint32_t FallbackBrightCnt = Atmo.Stars.EnableBrightStarCatalog
            ? std::min<uint32_t>(240u, UploadedCatalogStarCount)
            : 0u;
        const uint32_t AtmoFlags =
            (Atmo.Medium.AtmosphereEnabled ? 1u : 0u) |
            ((Atmo.Medium.OrbitalViewEnabled || (Atmo.Medium.ObserverAltitudeMeters > Atmo.Medium.AtmosphereThicknessMeters)) ? 2u : 0u) |
            (Atmo.Stars.EnableGalacticBand ? 4u : 0u) |
            (Atmo.Stars.ZodiacalLightEnabled ? 8u : 0u) |
            (ZodiacalQuant << 4u) |
            ((FallbackBrightCnt & 0xFFu) << 16u);
        Cel.AtmoMediumPack[0] = Atmo.Medium.RayleighStrength;
        Cel.AtmoMediumPack[1] = Atmo.Medium.MieStrength;
        Cel.AtmoMediumPack[2] = Atmo.Medium.OzoneStrength;
        Cel.AtmoMediumPack[3] = static_cast<float>(AtmoFlags);

        Cel.SolarOpticsParams[0] = (Atmo.Solar.SolarEnabled && Atmo.Solar.AppearanceMode == SolarAppearanceMode::Radiant)
            ? std::max(0.0f, Atmo.Solar.SunGlareStrength)
            : 0.0f;
        Cel.SolarOpticsParams[1] = (2.0f * Basis.TanHalfFovY) / static_cast<float>(std::max(1u, HeightPx));
        Cel.SolarOpticsParams[2] = Atmo.Medium.ObserverAltitudeMeters;
        Cel.SolarOpticsParams[3] = Atmo.Medium.PlanetRadiusMeters;

        for (uint32_t MIdx = 0u; MIdx < LunarStarfieldSequence::MaxMoonSlots; ++MIdx)
        {
            const auto& SrcM = Atmo.Moons[MIdx];
            auto&       DstM = Cel.Moons[MIdx];
            const auto  MDir = LunarStarfieldSequence::ResolveMoonWorldDirection(SrcM, SunDir);
            const auto  MTint = LunarStarfieldSequence::QueryPresetTint(SrcM.SurfacePreset);
            DstM.DirectionRadiusRad[0] = MDir.X;
            DstM.DirectionRadiusRad[1] = MDir.Y;
            DstM.DirectionRadiusRad[2] = MDir.Z;
            DstM.DirectionRadiusRad[3] = SrcM.AngularDiameterDegrees * 0.5f * Constants::DegToRadFloat;
            DstM.TintSynodicPhase[0]   = MTint.R;
            DstM.TintSynodicPhase[1]   = MTint.G;
            DstM.TintSynodicPhase[2]   = MTint.B;
            DstM.TintSynodicPhase[3]   = SrcM.SynodicPhaseFraction;
            DstM.OpticsOrientation[0]  = SrcM.BrightnessMultiplier;
            DstM.OpticsOrientation[1]  = SrcM.HaloGlowMultiplier;
            DstM.OpticsOrientation[2]  = SrcM.SurfaceRollDegrees * Constants::DegToRadFloat;
            DstM.OpticsOrientation[3]  = SrcM.SurfacePitchDegrees * Constants::DegToRadFloat;
            DstM.MetaMask[0]           = SrcM.Visible ? 1.0f : 0.0f;
            DstM.MetaMask[1]           = SrcM.HasAtmosphere ? SrcM.AtmosphereIntensity : 0.0f;
            DstM.MetaMask[2]           = static_cast<float>(static_cast<uint32_t>(SrcM.SurfacePreset));
            DstM.MetaMask[3]           = SrcM.HasAtmosphere ? SrcM.AtmosphereThicknessScale : 0.0f;
        }

        const auto& LF = Atmo.LensFlare;
        auto&       LFU = Uniforms.LensFlareParams;
        if (LF.Enabled && Config.DebugChannel == 0u)
        {
            const ProjectedLensFlareSlice FlareProj = LensFlareSequence::ResolveSolarFlareProjection(
                Basis.CameraOrigin,
                Basis.ForwardAxis,
                Basis.RightAxis,
                Basis.UpAxis,
                Basis.TanHalfFovX,
                Basis.TanHalfFovY,
                Atmo,
                &Scene.SceneTree);
            LFU.SourceScreenGain[0]  = FlareProj.ScreenU;
            LFU.SourceScreenGain[1]  = FlareProj.ScreenV;
            LFU.SourceScreenGain[2]  = FlareProj.EffectiveGain * std::clamp(LF.FlareIntensity, 0.0f, 3.0f);
            LFU.SourceScreenGain[3]  = std::clamp(LF.FlareSpread, 0.2f, 2.2f);
            LFU.OpticsStyleHalo[0]   = static_cast<float>(static_cast<uint32_t>(LF.Style));
            LFU.OpticsStyleHalo[1]   = std::clamp(LF.HaloIntensity, 0.0f, 2.5f);
            LFU.OpticsStyleHalo[2]   = std::clamp(LF.GhostIntensity, 0.0f, 2.5f);
            LFU.OpticsStyleHalo[3]   = std::clamp(LF.GhostSpacing, 0.2f, 2.0f);
            LFU.GhostRotationTint[0] = static_cast<float>(std::min(16u, LF.GhostCount));
            LFU.GhostRotationTint[1] = LF.StreakRotationDegrees * Constants::DegToRadFloat;
            LFU.GhostRotationTint[2] = static_cast<float>(std::min(16u, LF.GhostSides));
            LFU.GhostRotationTint[3] = (FlareProj.EffectiveGain > 1.0e-4f) ? 1.0f : 0.0f;
            LFU.SourceTintAspect[0]  = FlareProj.SourceTint.R;
            LFU.SourceTintAspect[1]  = FlareProj.SourceTint.G;
            LFU.SourceTintAspect[2]  = FlareProj.SourceTint.B;
            LFU.SourceTintAspect[3]  = static_cast<float>(WidthPx) / static_cast<float>(std::max(1u, HeightPx));
        }
    }

    constexpr uint64_t UniformStrideBytes = 8192ull;

    // Keep live emissive triangles/clusters, multi-world portals, clip planes & surfel field synchronized
    const bool NeedLegacyStokesSurfelPool =
        (Config.Engine == WorldRenderEngine::SurfelGi) ||
        (Config.Engine == WorldRenderEngine::RealTimeGiHighEnd && !Scene.Portals.empty());
    SynchronizeStokesSurfelPortalBuffers(Scene, NeedLegacyStokesSurfelPool);

    // Sync live PhotometricRadiators (IES intensity/visibility/position) cleanly via host-visible buffer if mutated
    {
        uint64_t LivePhotoSig = Constants::Fnv1a64OffsetBasis;
        auto MixU32 = [&](uint32_t V)
        {
            LivePhotoSig ^= static_cast<uint64_t>(V);
            LivePhotoSig *= Constants::Fnv1a64Prime;
        };
        auto MixF32 = [&](float V)
        {
            uint32_t B = 0u;
            std::memcpy(&B, &V, sizeof(B));
            MixU32(B);
        };
        MixU32(static_cast<uint32_t>(Scene.PhotometricProfiles.size()));
        MixU32(static_cast<uint32_t>(Scene.PhotometricRadiators.size()));
        for (const auto& Profile : Scene.PhotometricProfiles)
        {
            if (!Profile.NormalizedCandela.empty())
            {
                MixF32(Profile.NormalizedCandela.front());
                MixF32(Profile.NormalizedCandela[Profile.NormalizedCandela.size() / 2u]);
                MixF32(Profile.NormalizedCandela.back());
            }
        }
        for (const auto& Src : Scene.PhotometricRadiators)
        {
            MixF32(Src.PositionWorld.X);
            MixF32(Src.PositionWorld.Y);
            MixF32(Src.PositionWorld.Z);
            MixF32(Src.RangeMeters);
            MixF32(Src.BeamAxis.X);
            MixF32(Src.BeamAxis.Y);
            MixF32(Src.BeamAxis.Z);
            MixF32(Src.PeakIntensityRgb.R);
            MixF32(Src.PeakIntensityRgb.G);
            MixF32(Src.PeakIntensityRgb.B);
            MixU32(Src.ProfileOrdinal);
        }
        if (LivePhotoSig != CachedPhotometricSignature)
        {
            if (!Scene.PhotometricRadiators.empty())
            {
                std::vector<GpuPhotometricLamp64> GpuLamps(Scene.PhotometricRadiators.size());
                for (std::size_t L = 0u; L < Scene.PhotometricRadiators.size(); ++L)
                {
                    const auto& Src = Scene.PhotometricRadiators[L];
                    auto&       Dst = GpuLamps[L];
                    Dst.PositionRange[0]      = Src.PositionWorld.X;
                    Dst.PositionRange[1]      = Src.PositionWorld.Y;
                    Dst.PositionRange[2]      = Src.PositionWorld.Z;
                    Dst.PositionRange[3]      = Src.RangeMeters;
                    Dst.BeamAxisRadius[0]     = Src.BeamAxis.X;
                    Dst.BeamAxisRadius[1]     = Src.BeamAxis.Y;
                    Dst.BeamAxisRadius[2]     = Src.BeamAxis.Z;
                    Dst.BeamAxisRadius[3]     = Src.RadiusMeters;
                    Dst.ZeroAzimuthProfile[0] = Src.ZeroAzimuthAxis.X;
                    Dst.ZeroAzimuthProfile[1] = Src.ZeroAzimuthAxis.Y;
                    Dst.ZeroAzimuthProfile[2] = Src.ZeroAzimuthAxis.Z;
                    Dst.ZeroAzimuthProfile[3] = static_cast<float>(Src.ProfileOrdinal);
                    Dst.PeakIntensityPad[0]   = Src.PeakIntensityRgb.R;
                    Dst.PeakIntensityPad[1]   = Src.PeakIntensityRgb.G;
                    Dst.PeakIntensityPad[2]   = Src.PeakIntensityRgb.B;
                    Dst.PeakIntensityPad[3]   = 0.0f;
                }
                UploadHostVisibleBuffer(
                    PhotometricLampEntryBuffer,
                    GpuLamps.data(),
                    static_cast<uint64_t>(GpuLamps.size()) * sizeof(GpuPhotometricLamp64),
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
                UploadedPhotometricLamps = static_cast<uint32_t>(GpuLamps.size());
            }
            else
            {
                UploadedPhotometricLamps = 0u;
            }
            CachedPhotometricSignature = LivePhotoSig;
            Uniforms.DenoiseStepParams[2] =
                ((UploadedPhotometricProfiles & 0xFFFFu) << 16u) |
                (UploadedPhotometricLamps & 0xFFFFu);
        }
    }

    const bool     SyncReadbackMode      = CopyToReadbackStaging || (OutDisplayRgba8 != nullptr);
    const bool     HighEndSingleInFlight =
        (Config.Engine == WorldRenderEngine::RealTimeGiHighEnd) &&
        (LowVramBudgetAdapter || PreviousGpuPassMilliseconds > 28.0f);
    const uint32_t SlotIdx               = (SyncReadbackMode || HighEndSingleInFlight) ? 0u : LiveFrameCursor;
    if (!SyncReadbackMode && !HighEndSingleInFlight)
    {
        LiveFrameCursor = (LiveFrameCursor + 1u) % kLiveFrameSlots;
    }
    if (HighEndSingleInFlight)
    {
        // High-End CWBVH8 GI runs 1 frame in-flight max so two heavy dispatches never stack back-to-back and starve Windows DWM!
        FlushAllAsyncDispatches();
    }
    else
    {
        RetireLiveFrameSlot(SlotIdx, true);
    }
    AsyncLiveFrameSlot& ActiveSlot = LiveFrameSlots[SlotIdx];
    EnsureBufferCapacity(ActiveSlot.UniformBuffer, UniformStrideBytes * 64ull, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    if (ActiveSlot.UniformBuffer.HostAddress == nullptr)
    {
        return false;
    }

    // x: bits 0..2 = MatcapChannelIndex, bits 3..4 = MatcapShadowIndex, bit 5 = MatcapCavityEnabled,
    //    bits 8..15 = MatcapRimGain x255, bits 16..23 = MatcapCavityStrength x127.5
    Uniforms.GiControlParams[0] =
        (std::min(3u, Config.MatcapChannelIndex) & 0x7u) |
        ((std::min(2u, Config.MatcapShadowIndex) & 0x3u) << 3u) |
        (Config.MatcapCavityEnabled ? 32u : 0u) |
        ((static_cast<uint32_t>(std::round(std::clamp(Config.MatcapRimGain, 0.0f, 1.0f) * 255.0f)) & 0xFFu) << 8u) |
        ((static_cast<uint32_t>(std::round(std::clamp(Config.MatcapCavityStrength, 0.0f, 2.0f) * 127.5f)) & 0xFFu) << 16u);
    Uniforms.GiControlParams[1] = 0u;
    Uniforms.GiControlParams[2] = static_cast<uint32_t>(Config.SurfelGiTier);
    // w: bit0 = Hi-Z GTAO enabled, bits 8..15 = Hi-Z GTAO strength x255/2 (0..2 range)
    Uniforms.GiControlParams[3] =
        (Config.HiZGtaoEnabled ? 1u : 0u) |
        (static_cast<uint32_t>(std::clamp(Config.HiZGtaoStrength, 0.0f, 2.0f) * 127.5f) << 8u);

    Uniforms.SurfelGiParams[0] = std::clamp(Config.SurfelGiIntensity, 0.0f, 4.0f);
    Uniforms.SurfelGiParams[1] = std::clamp(Config.SurfelMaxTraceDistanceM, 2.0f, 128.0f);
    Uniforms.SurfelGiParams[2] = std::clamp(Config.HiZGtaoSearchRadiusM, 0.1f, 8.0f);
    Uniforms.SurfelGiParams[3] = BitCastU32ToF32(
        (std::clamp(Config.HiZGtaoSliceCount, 1u, 8u) & 0xFFu) |
        ((std::clamp(Config.HiZGtaoStepsPerSide, 2u, 16u) & 0xFFu) << 8u));

    Uniforms.SelectionOutlineSpan[0]       = 0u;
    Uniforms.SelectionOutlineSpan[1]       = 0u;
    Uniforms.SelectionOutlineSpan[2]       = std::clamp(Config.EmissiveShadowRayBudget, 1u, 8u);
    Uniforms.SelectionOutlineSpan[3]       = 0u;
    Uniforms.SelectionOutlineColorWidth[0] = std::pow(std::clamp(Config.SelectionOutlineColor.X, 0.0f, 1.0f), 2.2f);
    Uniforms.SelectionOutlineColorWidth[1] = std::pow(std::clamp(Config.SelectionOutlineColor.Y, 0.0f, 1.0f), 2.2f);
    Uniforms.SelectionOutlineColorWidth[2] = std::pow(std::clamp(Config.SelectionOutlineColor.Z, 0.0f, 1.0f), 2.2f);
    Uniforms.SelectionOutlineColorWidth[3] = std::clamp(Config.SelectionOutlineWidthPx, 1.0f, 3.0f);

    // Exposure & Post-Process grading parameters (neutral defaults {1, 1, 1, 0} when inactive)
    Uniforms.PostProcessParams[0] = std::clamp(Config.ExposureGain, 0.03125f, 16.0f);
    Uniforms.PostProcessParams[1] = std::clamp(Config.PostProcessSaturation, 0.0f, 2.0f);
    Uniforms.PostProcessParams[2] = std::clamp(Config.PostProcessContrast, 0.25f, 2.5f);
    Uniforms.PostProcessParams[3] = std::clamp(Config.PostProcessVignette, 0.0f, 1.0f);

    // Sub-effect & Rainbow post-process parameters
    const bool SpatialSubEffectsRequested =
        (Config.DebugChannel == 0u) &&
        ((Config.ChromaticAberrationAmount > 1.0e-4f) ||
         (std::fabs(Config.LensDistortionK1) > 1.0e-4f) ||
         (std::fabs(Config.LensDistortionScale - 1.0f) > 1.0e-4f) ||
         (Config.SharpenAmount > 1.0e-4f) ||
         (Config.HeatShimmerAmount > 1.0e-4f) ||
         (Config.GlitchAmount > 1.0e-4f));

    // Motion Blur + Spatial Post-Process pass (0.000 ms overhead when disabled; shader compiled lazily on first use)
    const bool MotionBlurRequested =
        Config.MotionBlurEnabled &&
        Config.DebugChannel == 0u &&
        Config.MotionBlurIntensity > 1.0e-4f &&
        Config.MotionBlurShutterAngleDeg > 0.5f;
    const bool SpatialPostPassActive =
        (MotionBlurRequested || SpatialSubEffectsRequested) && EnsureMotionBlurProgram();
    const bool MotionBlurActive = MotionBlurRequested && SpatialPostPassActive;

    Uniforms.PostProcessBloomChromatic[0] = std::clamp(Config.PostProcessBloomIntensity, 0.0f, 2.0f);
    Uniforms.PostProcessBloomChromatic[1] = std::clamp(Config.ChromaticAberrationAmount, 0.0f, 1.0f);
    Uniforms.PostProcessBloomChromatic[2] = Config.ChromaticRadialFalloff ? 1.0f : 0.0f;
    Uniforms.PostProcessBloomChromatic[3] = SpatialPostPassActive ? 1.0f : 0.0f;

    Uniforms.PostProcessGrainParams[0] = std::clamp(Config.FilmGrainAmount, 0.0f, 1.0f);
    Uniforms.PostProcessGrainParams[1] = std::clamp(Config.FilmGrainSize, 0.5f, 3.0f);
    Uniforms.PostProcessGrainParams[2] = Config.FilmGrainColor ? 1.0f : 0.0f;
    Uniforms.PostProcessGrainParams[3] = std::clamp(Config.FilmGrainLumaWeight, 0.0f, 1.0f);

    Uniforms.PostProcessLensScanParams[0] = std::clamp(Config.LensDistortionK1, -0.5f, 0.5f);
    Uniforms.PostProcessLensScanParams[1] = std::clamp(Config.LensDistortionScale, 0.5f, 1.5f);
    Uniforms.PostProcessLensScanParams[2] = std::clamp(Config.ScanlinesAmount, 0.0f, 1.0f);
    Uniforms.PostProcessLensScanParams[3] = std::clamp(Config.ScanlinesDensity, 0.25f, 4.0f);

    Uniforms.PostProcessSharpenTime[0] = std::clamp(Config.SharpenAmount, 0.0f, 2.0f);
    Uniforms.PostProcessSharpenTime[1] = std::clamp(Config.SharpenRadius, 0.5f, 3.0f);
    Uniforms.PostProcessSharpenTime[2] = std::clamp(Config.SharpenThreshold, 0.0f, 0.25f);
    Uniforms.PostProcessSharpenTime[3] = static_cast<float>(FrameIndex % 360000u) * (1.0f / 60.0f);

    Uniforms.PostProcessShimmerParams[0] = std::clamp(Config.HeatShimmerAmount, 0.0f, 1.0f);
    Uniforms.PostProcessShimmerParams[1] = std::clamp(Config.HeatShimmerSpeed, 0.0f, 5.0f);
    Uniforms.PostProcessShimmerParams[2] = std::clamp(Config.HeatShimmerScale, 0.2f, 4.0f);
    Uniforms.PostProcessShimmerParams[3] = 0.0f;

    Uniforms.PostProcessGlitchParams[0] = std::clamp(Config.GlitchAmount, 0.0f, 1.0f);
    Uniforms.PostProcessGlitchParams[1] = std::clamp(Config.GlitchBlockSize, 2.0f, 64.0f);
    Uniforms.PostProcessGlitchParams[2] = std::clamp(Config.GlitchColorSplit, 0.0f, 1.0f);
    Uniforms.PostProcessGlitchParams[3] = 0.0f;

    Uniforms.PostProcessRainbowParams[0] = std::clamp(Config.RainbowIntensity, 0.0f, 2.0f);
    Uniforms.PostProcessRainbowParams[1] = std::clamp(Config.RainbowPrimaryRadiusDeg, 36.0f, 48.0f);
    Uniforms.PostProcessRainbowParams[2] = std::clamp(Config.RainbowSecondaryStrength, 0.0f, 1.0f);
    Uniforms.PostProcessRainbowParams[3] = 0.0f;

    const float ShutterNorm = std::clamp(Config.MotionBlurShutterAngleDeg / 360.0f, 0.01f, 1.0f);
    Uniforms.MotionBlurParams0[0] = MotionBlurActive ? 1.0f : 0.0f;
    Uniforms.MotionBlurParams0[1] = ShutterNorm * std::clamp(Config.MotionBlurIntensity, 0.0f, 3.0f);
    Uniforms.MotionBlurParams0[2] = static_cast<float>(std::clamp(Config.MotionBlurSampleCount, 4u, 16u));
    Uniforms.MotionBlurParams0[3] = std::clamp(Config.MotionBlurMaxRadiusPx, 1.0f, 48.0f);
    Uniforms.MotionBlurParams1[0] = Config.MotionBlurVelocityUvOverrideX;
    Uniforms.MotionBlurParams1[1] = Config.MotionBlurVelocityUvOverrideY;
    Uniforms.MotionBlurParams1[2] = static_cast<float>(std::min(2u, Config.MotionBlurStyleIndex));
    Uniforms.MotionBlurParams1[3] = Config.MotionBlurDirectionalAngleRad;
    Uniforms.PrevCameraOriginTanX[0]   = PrevMotionBlurCameraBasis.CameraOrigin.X;
    Uniforms.PrevCameraOriginTanX[1]   = PrevMotionBlurCameraBasis.CameraOrigin.Y;
    Uniforms.PrevCameraOriginTanX[2]   = PrevMotionBlurCameraBasis.CameraOrigin.Z;
    Uniforms.PrevCameraOriginTanX[3]   = PrevMotionBlurCameraBasis.TanHalfFovX;
    Uniforms.PrevCameraForwardValid[0] = PrevMotionBlurCameraBasis.ForwardAxis.X;
    Uniforms.PrevCameraForwardValid[1] = PrevMotionBlurCameraBasis.ForwardAxis.Y;
    Uniforms.PrevCameraForwardValid[2] = PrevMotionBlurCameraBasis.ForwardAxis.Z;
    Uniforms.PrevCameraForwardValid[3] = HasPrevMotionBlurCameraBasis ? 1.0f : 0.0f;
    Uniforms.PrevCameraRightTanY[0]    = PrevMotionBlurCameraBasis.RightAxis.X;
    Uniforms.PrevCameraRightTanY[1]    = PrevMotionBlurCameraBasis.RightAxis.Y;
    Uniforms.PrevCameraRightTanY[2]    = PrevMotionBlurCameraBasis.RightAxis.Z;
    Uniforms.PrevCameraRightTanY[3]    = PrevMotionBlurCameraBasis.TanHalfFovY;
    Uniforms.PrevCameraUpPad[0]        = PrevMotionBlurCameraBasis.UpAxis.X;
    Uniforms.PrevCameraUpPad[1]        = PrevMotionBlurCameraBasis.UpAxis.Y;
    Uniforms.PrevCameraUpPad[2]        = PrevMotionBlurCameraBasis.UpAxis.Z;
    Uniforms.PrevCameraUpPad[3]        = 0.0f;

    // Upload dynamic cockpit display atlas (HMI + Cluster + Windshield HUD + On-Screen HUD) via host-visible memcpy (0 GPU stall!)
    if (!Scene.CockpitDisplayAtlasRgba8.empty() &&
        Scene.CockpitDisplayAtlasGeneration != CachedCockpitDisplayAtlasGen)
    {
        const uint64_t AtlasBytes = static_cast<uint64_t>(Scene.CockpitDisplayAtlasRgba8.size()) * sizeof(uint32_t);
        UploadHostVisibleBuffer(
            CockpitDisplayAtlasBuffer,
            Scene.CockpitDisplayAtlasRgba8.data(),
            AtlasBytes,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        CachedCockpitDisplayAtlasGen = Scene.CockpitDisplayAtlasGeneration;
    }
    for (uint32_t DispIdx = 0u; DispIdx < 4u; ++DispIdx)
    {
        const auto& SrcDisp = Scene.CockpitDisplays[DispIdx];
        auto&       DstDisp = Uniforms.CockpitDisplays[DispIdx];
        DstDisp.OriginGain[0] = SrcDisp.OriginWorld.X;
        DstDisp.OriginGain[1] = SrcDisp.OriginWorld.Y;
        DstDisp.OriginGain[2] = SrcDisp.OriginWorld.Z;
        DstDisp.OriginGain[3] = SrcDisp.LuminanceGain;
        DstDisp.RightWidth[0] = SrcDisp.RightAxisWorld.X;
        DstDisp.RightWidth[1] = SrcDisp.RightAxisWorld.Y;
        DstDisp.RightWidth[2] = SrcDisp.RightAxisWorld.Z;
        DstDisp.RightWidth[3] = std::max(1.0e-3f, SrcDisp.WidthMeters);
        DstDisp.UpHeight[0]   = SrcDisp.UpAxisWorld.X;
        DstDisp.UpHeight[1]   = SrcDisp.UpAxisWorld.Y;
        DstDisp.UpHeight[2]   = SrcDisp.UpAxisWorld.Z;
        DstDisp.UpHeight[3]   = std::max(1.0e-3f, SrcDisp.HeightMeters);
        const bool AtlasValid =
            SrcDisp.Enabled &&
            SrcDisp.WidthPx > 0u &&
            SrcDisp.HeightPx > 0u &&
            (static_cast<uint64_t>(SrcDisp.TexelOffset) +
             static_cast<uint64_t>(SrcDisp.WidthPx) * static_cast<uint64_t>(SrcDisp.HeightPx)) <=
                static_cast<uint64_t>(Scene.CockpitDisplayAtlasRgba8.size());
        DstDisp.AtlasMeta[0] = SrcDisp.WidthPx;
        DstDisp.AtlasMeta[1] = SrcDisp.HeightPx;
        DstDisp.AtlasMeta[2] = SrcDisp.TexelOffset;
        DstDisp.AtlasMeta[3] = (AtlasValid ? 1u : 0u) | (SrcDisp.AdditiveOptical ? 2u : 0u);
    }
    Uniforms.SelectionOutlineSpan[3] = (Config.SelectedClusterInstanceIndex != UINT32_MAX &&
                                        Config.SelectedClusterInstanceIndex < 0x007FFFFEu)
        ? (Config.SelectedClusterInstanceIndex + 1u)
        : 0u;
    if (Config.SelectedClusterInstanceIndex != UINT32_MAX)
    {
        for (const ResidentClusterInstanceSpan& Span : ResidentClusterInstances)
        {
            if (Span.InstanceIndex == Config.SelectedClusterInstanceIndex && Span.ClusterCount > 0u)
            {
                Uniforms.SelectionOutlineSpan[0] = Span.FirstGlobalClusterOrdinal;
                Uniforms.SelectionOutlineSpan[1] = Span.ClusterCount;
                break;
            }
        }
    }

    Uniforms.GiPortalCounts[0]    = UploadedEmissiveClusterCount;
    Uniforms.GiPortalCounts[1]    = ClusterVisStats.InstanceCount;
    Uniforms.GiPortalCounts[2]    = UploadedSurfelCount;
    Uniforms.GiPortalCounts[3]    = (UploadedPortalPairCount & 0xFFu) | ((UploadedClipRangeCount & 0xFFu) << 8u);
    Uniforms.SurfelStepControl[0] = 0u;
    Uniforms.SurfelStepControl[1] = UploadedEmissiveTriCount;
    Uniforms.SurfelStepControl[2] = 1u;
    Uniforms.SurfelStepControl[3] = UploadedCwbvhTlasNodeCount;

    const uint32_t EngIdxPre             = static_cast<uint32_t>(Config.Engine);
    const uint32_t SurfelGiOrdinalPre    = static_cast<uint32_t>(WorldRenderEngine::SurfelGi);
    const uint32_t HighEndBvhOrdinalPre  = static_cast<uint32_t>(WorldRenderEngine::RealTimeGiHighEnd);
    const bool     PathTracePre          = (EngIdxPre == 4u || EngIdxPre == 5u) && (Config.DebugChannel == 0u);

    // Keep Hardware Primary Vis active across Direct, Surfel GI, AND HighEnd CWBVH8 (0% visual loss; eliminates ~630k software primary rays/frame!).
    // Fall back to full BVH primary only while a vehicle actively straddles a portal with half-space clip planes.
    const bool     ActiveClipPlanes       = (UploadedClipRangeCount > 0u);
    const bool     UseInstancedClusterVis =
        InstancedClusterVisReady &&
        !ForceLegacyFlatVisBuffer &&
        (ClusterVisStats.TotalCandidateWorkItems > 0u) &&
        (ClusterVisPipeline != VK_NULL_HANDLE);
    const bool     UseHardwarePrimaryVis =
        !PathTracePre &&
        !ActiveClipPlanes &&
        (UseInstancedClusterVis
            ? true
            : (PrimaryVisPipeline != VK_NULL_HANDLE && UploadedTriangleCount > 0u)) &&
        EnsurePrimaryVisTargets(WidthPx, HeightPx);
    if (PrimaryVisImage2D.ViewHandle == VK_NULL_HANDLE || PrimaryVisDepthImage2D.ViewHandle == VK_NULL_HANDLE)
    {
        if (!EnsurePrimaryVisTargets(1u, 1u) ||
            PrimaryVisImage2D.ViewHandle == VK_NULL_HANDLE ||
            PrimaryVisDepthImage2D.ViewHandle == VK_NULL_HANDLE)
        {
            return false;
        }
    }
    ClusterVisStats.Active = UseHardwarePrimaryVis && UseInstancedClusterVis;

    const bool CwbvhFastEligible =
        (UploadedCwbvhTlasNodeCount > 0u) && !ActiveClipPlanes;
    const bool UseHighEndFastCwbvh =
        (EngIdxPre == HighEndBvhOrdinalPre) &&
        CwbvhFastEligible &&
        UseHardwarePrimaryVis &&
        UseInstancedClusterVis &&
        (UploadedPortalPairCount == 0u) &&
        (GlassCount == 0u) &&
        (Config.DebugChannel == 0u) &&
        !Config.NaniteWireframeOverlay;

    // Pre-register active non-SurfelGI compute pipelines lazily BEFORE opening Cmd (never compile SPIR-V inside an open command buffer!)
    const auto LazyViewportSlots    = MakeWorldComputeSlotTypes(false);
    const auto LazyRtxViewportSlots = MakeWorldComputeSlotTypes(true);
    const bool FrameHardwareRtReady =
        HardwareRayTracingActive &&
        (HardwareRtAccel.QueryTopLevelHandle() != VK_NULL_HANDLE) &&
        !ActiveClipPlanes;

    if (DenoiseProgramHandle == UINT32_MAX)
    {
        HarvestBackgroundIsaPrewarm(true);
        DenoiseProgramHandle = DispatchEncoder.RegisterProgram(
            CachedCompiledShaderDir / "WorldViewportDenoiseCompute.comp.spv",
            LazyViewportSlots,
            "DenoiseCompositeEntry");
        if (ActiveEventPump) ActiveEventPump();
    }

    if (FrameHardwareRtReady)
    {
        if (EngIdxPre == HighEndBvhOrdinalPre && CwbvhFastEligible && HalfResHighEndGiRtxProgramHandle == UINT32_MAX)
        {
            const auto P = CachedCompiledShaderDir / "WorldViewportHalfResHighEndGiCompute_RTX.comp.spv";
            if (std::filesystem::exists(P))
            {
                HarvestBackgroundIsaPrewarm(true);
                HalfResHighEndGiRtxProgramHandle = DispatchEncoder.RegisterProgram(P, LazyRtxViewportSlots, "HalfResHighEndGiEntry");
                if (ActiveEventPump) ActiveEventPump();
            }
        }
        if ((EngIdxPre == 4u || EngIdxPre == 5u) && Config.DebugChannel == 0u && ViewportPathTraceRtxProgramHandle == UINT32_MAX)
        {
            const auto P = CachedCompiledShaderDir / "WorldViewportPathTraceCompute_RTX.comp.spv";
            if (std::filesystem::exists(P))
            {
                HarvestBackgroundIsaPrewarm(true);
                ViewportPathTraceRtxProgramHandle = DispatchEncoder.RegisterProgram(P, LazyRtxViewportSlots, "ViewportPathTraceEntry");
                if (ActiveEventPump) ActiveEventPump();
            }
        }
        if (UseHighEndFastCwbvh && HighEndFastCwbvhRtxProgramHandle == UINT32_MAX)
        {
            const auto P = CachedCompiledShaderDir / "WorldViewportHighEndFastCompute_RTX.comp.spv";
            if (std::filesystem::exists(P))
            {
                HarvestBackgroundIsaPrewarm(true);
                HighEndFastCwbvhRtxProgramHandle = DispatchEncoder.RegisterProgram(P, LazyRtxViewportSlots, "HighEndFastCwbvhEntry");
                if (ActiveEventPump) ActiveEventPump();
            }
        }
        if (EngIdxPre == HighEndBvhOrdinalPre &&
            (!UseHighEndFastCwbvh || HighEndFastCwbvhRtxProgramHandle == UINT32_MAX) &&
            HighEndBvhRtxProgramHandle == UINT32_MAX)
        {
            const auto P = CachedCompiledShaderDir / "WorldViewportHighEndCompute_RTX.comp.spv";
            if (std::filesystem::exists(P))
            {
                HarvestBackgroundIsaPrewarm(true);
                HighEndBvhRtxProgramHandle = DispatchEncoder.RegisterProgram(P, LazyRtxViewportSlots, "HighEndBvhComputeEntry");
                if (ActiveEventPump) ActiveEventPump();
            }
        }
        const bool NeedsRtxRadiometric =
            (EngIdxPre != HighEndBvhOrdinalPre && !PathTracePre) ||
            (EngIdxPre == HighEndBvhOrdinalPre && HighEndFastCwbvhRtxProgramHandle == UINT32_MAX && HighEndBvhRtxProgramHandle == UINT32_MAX) ||
            (PathTracePre && ViewportPathTraceRtxProgramHandle == UINT32_MAX);
        if (NeedsRtxRadiometric && RadiometricRtxProgramHandle == UINT32_MAX)
        {
            const auto P = CachedCompiledShaderDir / "WorldViewportRadiometricCompute_RTX.comp.spv";
            if (std::filesystem::exists(P))
            {
                HarvestBackgroundIsaPrewarm(true);
                RadiometricRtxProgramHandle = DispatchEncoder.RegisterProgram(P, LazyRtxViewportSlots, "ComputeEntry");
                if (ActiveEventPump) ActiveEventPump();
            }
        }
        const bool NeedsRtxHalfRes =
            !PathTracePre &&
            ((EngIdxPre != HighEndBvhOrdinalPre) || !CwbvhFastEligible);
        if (NeedsRtxHalfRes && HalfResIndirectRtxProgramHandle == UINT32_MAX)
        {
            const auto P = CachedCompiledShaderDir / "WorldViewportHalfResIndirectCompute_RTX.comp.spv";
            if (std::filesystem::exists(P))
            {
                HarvestBackgroundIsaPrewarm(true);
                HalfResIndirectRtxProgramHandle = DispatchEncoder.RegisterProgram(P, LazyRtxViewportSlots, "HalfResIndirectEntry");
                if (ActiveEventPump) ActiveEventPump();
            }
        }
    }

    if (!FrameHardwareRtReady || HalfResHighEndGiRtxProgramHandle == UINT32_MAX)
    {
        if (EngIdxPre == HighEndBvhOrdinalPre && CwbvhFastEligible && HalfResHighEndGiProgramHandle == UINT32_MAX)
        {
            HarvestBackgroundIsaPrewarm(true);
            HalfResHighEndGiProgramHandle = DispatchEncoder.RegisterProgram(
                CachedCompiledShaderDir / "WorldViewportHalfResHighEndGiCompute.comp.spv",
                LazyViewportSlots,
                "HalfResHighEndGiEntry");
            if (ActiveEventPump) ActiveEventPump();
        }
    }
    if (!FrameHardwareRtReady || ViewportPathTraceRtxProgramHandle == UINT32_MAX)
    {
        if ((EngIdxPre == 4u || EngIdxPre == 5u) && Config.DebugChannel == 0u && ViewportPathTraceProgramHandle == UINT32_MAX)
        {
            HarvestBackgroundIsaPrewarm(true);
            ViewportPathTraceProgramHandle = DispatchEncoder.RegisterProgram(
                CachedCompiledShaderDir / "WorldViewportPathTraceCompute.comp.spv",
                LazyViewportSlots,
                "ViewportPathTraceEntry");
            if (ActiveEventPump) ActiveEventPump();
        }
    }
    if (!FrameHardwareRtReady || HighEndFastCwbvhRtxProgramHandle == UINT32_MAX)
    {
        if (UseHighEndFastCwbvh && HighEndFastCwbvhProgramHandle == UINT32_MAX)
        {
            const auto FastHighEndPath = CachedCompiledShaderDir / "WorldViewportHighEndFastCompute.comp.spv";
            if (std::filesystem::exists(FastHighEndPath))
            {
                HarvestBackgroundIsaPrewarm(true);
                HighEndFastCwbvhProgramHandle = DispatchEncoder.RegisterProgram(
                    FastHighEndPath,
                    LazyViewportSlots,
                    "HighEndFastCwbvhEntry");
                if (ActiveEventPump) ActiveEventPump();
            }
        }
    }
    if (!FrameHardwareRtReady || (HighEndFastCwbvhRtxProgramHandle == UINT32_MAX && HighEndBvhRtxProgramHandle == UINT32_MAX))
    {
        if (EngIdxPre == HighEndBvhOrdinalPre &&
            (!UseHighEndFastCwbvh || HighEndFastCwbvhProgramHandle == UINT32_MAX) &&
            HighEndBvhProgramHandle == UINT32_MAX)
        {
            HarvestBackgroundIsaPrewarm(true);
            HighEndBvhProgramHandle = DispatchEncoder.RegisterProgram(
                CachedCompiledShaderDir / "WorldViewportHighEndCompute.comp.spv",
                LazyViewportSlots,
                "HighEndBvhComputeEntry");
            if (ActiveEventPump) ActiveEventPump();
        }
    }
    const bool NeedsLegacyRadiometric =
        (!FrameHardwareRtReady || RadiometricRtxProgramHandle == UINT32_MAX) &&
        ((EngIdxPre != HighEndBvhOrdinalPre && !PathTracePre) ||
         (EngIdxPre == HighEndBvhOrdinalPre && HighEndFastCwbvhProgramHandle == UINT32_MAX && HighEndBvhProgramHandle == UINT32_MAX) ||
         (PathTracePre && ViewportPathTraceProgramHandle == UINT32_MAX));
    if (NeedsLegacyRadiometric && RadiometricProgramHandle == UINT32_MAX)
    {
        HarvestBackgroundIsaPrewarm(true);
        RadiometricProgramHandle = DispatchEncoder.RegisterProgram(
            CachedCompiledShaderDir / "WorldViewportRadiometricCompute.comp.spv",
            LazyViewportSlots,
            "ComputeEntry");
        if (ActiveEventPump) ActiveEventPump();
    }
    const bool NeedsLegacyHalfRes =
        (!FrameHardwareRtReady || HalfResIndirectRtxProgramHandle == UINT32_MAX) &&
        !PathTracePre &&
        ((EngIdxPre != HighEndBvhOrdinalPre) || !CwbvhFastEligible);
    if (NeedsLegacyHalfRes && HalfResIndirectProgramHandle == UINT32_MAX)
    {
        HarvestBackgroundIsaPrewarm(true);
        HalfResIndirectProgramHandle = DispatchEncoder.RegisterProgram(
            CachedCompiledShaderDir / "WorldViewportHalfResIndirectCompute.comp.spv",
            LazyViewportSlots,
            "HalfResIndirectEntry");
        if (ActiveEventPump) ActiveEventPump();
    }

    const bool     HalfResProgramReady =
        (EngIdxPre == HighEndBvhOrdinalPre && CwbvhFastEligible)
            ? ((FrameHardwareRtReady && HalfResHighEndGiRtxProgramHandle != UINT32_MAX) || HalfResHighEndGiProgramHandle != UINT32_MAX)
            : ((FrameHardwareRtReady && HalfResIndirectRtxProgramHandle != UINT32_MAX) || HalfResIndirectProgramHandle != UINT32_MAX);
    const bool     NeedsHalfResGiDebug   =
        (Config.DebugChannel == DebugChannelShadedLit) ||
        (Config.DebugChannel >= DebugChannelSunShadow && Config.DebugChannel <= DebugChannelSpecular && Config.DebugChannel != DebugChannelFilteredAo) ||
        (Config.DebugChannel >= 30u && Config.DebugChannel <= 37u);
    const bool     UseHalfResIndirect    =
        !PathTracePre &&
        HalfResProgramReady &&
        (EngIdxPre == SurfelGiOrdinalPre || EngIdxPre == HighEndBvhOrdinalPre) &&
        NeedsHalfResGiDebug;
    const bool     NeedsTemporalSvgfDebug =
        (Config.DebugChannel == DebugChannelShadedLit) ||
        (Config.DebugChannel >= 30u && Config.DebugChannel <= 36u);
    const bool     TemporalSvgfEnabled   =
        !PathTracePre &&
        (EngIdxPre == SurfelGiOrdinalPre || EngIdxPre == HighEndBvhOrdinalPre) &&
        NeedsTemporalSvgfDebug;
    if (WidthPx != TemporalHistoryWidthPx ||
        HeightPx != TemporalHistoryHeightPx ||
        EngIdxPre != TemporalHistoryEngineIndex)
    {
        TemporalHistoryValid = false;
    }
    Uniforms.PrevCameraUpPad[3] = (TemporalSvgfEnabled && TemporalHistoryValid) ? 1.0f : 0.0f;
    {
        const uint32_t RawFrameSeq = Uniforms.DenoiseStepParams[3];
        const uint32_t TempSeqBits = TemporalSvgfEnabled ? (RawFrameSeq & 1023u) : 0u;
        Uniforms.DenoiseStepParams[3] = (RawFrameSeq & 0xFFFFu) | (TempSeqBits << 16u);
    }

    const bool UseBackgroundSkyComposite =
        !PathTracePre &&
        (Config.DebugChannel == 0u) &&
        (AtmoActive || CelestialOrCloudsActive) &&
        EnsureBackgroundSkyProgram();
    const bool VolumetricMediaActive =
        (Uniforms.FogParams.HeightParams0[0] > 0.5f) ||
        (Uniforms.FogParams.AerialParams[0] > 0.5f) ||
        (Uniforms.FogParams.FogMeta[0] > 0.5f) ||
        (Uniforms.CloudParams.FormationOptics[3] > 0.5f) ||
        (Uniforms.FogParams.GodRayParams0[0] > 0.5f) ||
        (Uniforms.LensFlareParams.GhostRotationTint[3] > 0.5f);
    const bool UseVolumetricMediaComposite =
        !PathTracePre &&
        (Config.DebugChannel == 0u) &&
        VolumetricMediaActive &&
        EnsureVolumetricMediaProgram();

    if (UseHardwarePrimaryVis)
    {
        Uniforms.AtmosphereMaskPad[3] |= (1u << 24u);
        if (UseInstancedClusterVis)
        {
            Uniforms.AtmosphereMaskPad[3] |= (1u << 28u);
        }
    }
    if (UseHalfResIndirect)
    {
        Uniforms.AtmosphereMaskPad[3] |= (1u << 25u);
    }
    if (UseBackgroundSkyComposite)
    {
        Uniforms.AtmosphereMaskPad[3] |= (1u << 26u);
    }
    if (UseVolumetricMediaComposite)
    {
        Uniforms.AtmosphereMaskPad[3] |= (1u << 27u);
    }
    if (TemporalSvgfEnabled)
    {
        Uniforms.AtmosphereMaskPad[3] |= (1u << 29u);
    }

    uint8_t* UniformBytes = reinterpret_cast<uint8_t*>(ActiveSlot.UniformBuffer.HostAddress);
    std::memcpy(UniformBytes, &Uniforms, sizeof(Uniforms));

    const auto UniformDoneClock = std::chrono::steady_clock::now();
    const float CpuUniformMs = static_cast<float>(
        std::chrono::duration<double, std::milli>(UniformDoneClock - StartClock).count());

    DispatchEncoder.SelectDescriptorRingSlot(SlotIdx);
    DispatchEncoder.ResetTransientDescriptors();
    VkCommandBuffer Cmd = BoundDevice->BeginSingleTimeCommands();
    if (Cmd == VK_NULL_HANDLE)
    {
        return false;
    }

    // Initialize newly resized PrimaryVis + Hi-Z images inline (zero extra submit / zero AwaitTimelineTick!)
    RecordPrimaryVisLayoutInitIfNeeded(Cmd);

    // Flush any deferred CWBVH8 TLAS / cluster instance uploads (e.g., carried over when switching from 3D Surfel GI)
    RecordPendingCwbvhTlasUpload(Cmd, SlotIdx, !PendingClusterInstGpuCopy);
    RecordPendingClusterInstanceUpload(Cmd, SlotIdx);

    // Always split software CWBVH8 High-End GI & Path Tracer dispatches on non-RTX GPUs (e.g. GTX 1650 SUPER, SM_75)
    // into short preemptible WDDM command buffers — including Frame 1 immediately after switching from fast Surfel GI!
    const bool WillSplitHighEndSubmits =
        ((EngIdxPre == HighEndBvhOrdinalPre) || PathTracePre) &&
        (HeightPx > 96u) &&
        !FrameHardwareRtReady;

    const VkQueryPool ActiveQueryPool = ActiveSlot.TimestampQueryPool;
    const bool UseGpuTimers =
        !WillSplitHighEndSubmits &&
        (ActiveQueryPool != VK_NULL_HANDLE && BoundDevice->QueryTimestampValidBits() > 0u);
    auto WriteStamp = [&](uint32_t Index, VkPipelineStageFlagBits Stage)
    {
        if (UseGpuTimers)
        {
            vkCmdWriteTimestamp(Cmd, Stage, ActiveQueryPool, Index);
        }
    };
    if (UseGpuTimers)
    {
        vkCmdResetQueryPool(Cmd, ActiveQueryPool, 0u, 10u);
    }

    WriteStamp(0u, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT);
    if (AtmoActive)
    {
        DispatchGpuSkyViewLut(Cmd, Scene);
    }
    if (AtmoActive || CelestialOrCloudsActive)
    {
        const bool IsOrbitalSky = Scene.Atmosphere.Medium.OrbitalViewEnabled ||
                                  (Scene.Atmosphere.Medium.ObserverAltitudeMeters > Scene.Atmosphere.Medium.AtmosphereThicknessMeters);
        const bool StarsVisible = Scene.Atmosphere.Stars.StarfieldEnabled &&
                                  (!Scene.Atmosphere.Medium.AtmosphereEnabled || IsOrbitalSky || SolarSolved.ElevationDegrees < 5.0f);
        if (StarsVisible)
        {
            DispatchGpuStellarTileCull(Cmd, Camera, Scene, WidthPx, HeightPx);
        }
    }
    WriteStamp(1u, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

    EnsureBufferCapacity(ActiveClusterMaskBuffer, MaskSliceOffsetBytes * 2ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    auto ConstructStepSlots = [&](uint64_t UniOffset, bool SwapPingPong, bool BindHwRtSlot37 = false) -> std::array<ComputeSlotDescriptor, 53u>
    {
        const auto& InShadow      = SwapPingPong ? PongShadowAoBuffer : PingShadowAoBuffer;
        const auto& OutShadow     = SwapPingPong ? PingShadowAoBuffer : PongShadowAoBuffer;
        const auto& InIndir       = SwapPingPong ? PongIndirectIrradianceBuffer : PingIndirectIrradianceBuffer;
        const auto& OutIndir      = SwapPingPong ? PingIndirectIrradianceBuffer : PongIndirectIrradianceBuffer;
        const auto& InDirectDiff  = SwapPingPong ? PongDirectDiffuseBuffer : PingDirectDiffuseBuffer;
        const auto& OutDirectDiff = SwapPingPong ? PingDirectDiffuseBuffer : PongDirectDiffuseBuffer;
        const auto& PrevTempInd   = TemporalHistoryFlip ? TemporalIndirectBufferB : TemporalIndirectBufferA;
        const auto& CurrTempInd   = TemporalHistoryFlip ? TemporalIndirectBufferA : TemporalIndirectBufferB;
        const auto& PrevTempMom   = TemporalHistoryFlip ? TemporalMomentsBufferB  : TemporalMomentsBufferA;
        const auto& CurrTempMom   = TemporalHistoryFlip ? TemporalMomentsBufferA  : TemporalMomentsBufferB;
        return {{
            {  0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, ActiveSlot.UniformBuffer.BufferHandle,        sizeof(WorldViewportUniformBlockStd140), UniOffset },
            {  1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BvhEntryBuffer.BufferHandle,                  VK_WHOLE_SIZE },
            {  2u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ShadedTriangleBuffer.BufferHandle,            VK_WHOLE_SIZE },
            {  3u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, MaterialEntryBuffer.BufferHandle,             VK_WHOLE_SIZE },
            {  4u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, OutputPixelBuffer.BufferHandle,               VK_WHOLE_SIZE },
            {  5u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SolarShadowDepthBuffer.BufferHandle,          VK_WHOLE_SIZE },
            {  6u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, AccumulationHdrBuffer.BufferHandle,           VK_WHOLE_SIZE },
            {  7u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, AtmosphericSkyViewLutBuffer.BufferHandle,     VK_WHOLE_SIZE },
            {  8u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, LunarSurfaceAtlasBuffer.BufferHandle,         VK_WHOLE_SIZE },
            {  9u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BakedLensFlareAtlasBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 10u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, GBufPosMaskBuffer.BufferHandle,               VK_WHOLE_SIZE },
            { 11u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, GBufNormAoBuffer.BufferHandle,                VK_WHOLE_SIZE },
            { 12u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, GBufDirectBaseBuffer.BufferHandle,            VK_WHOLE_SIZE },
            { 13u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, GBufSunContribBuffer.BufferHandle,            VK_WHOLE_SIZE },
            { 14u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, GBufAlbedoBuffer.BufferHandle,                VK_WHOLE_SIZE },
            { 15u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, InShadow.BufferHandle,                        VK_WHOLE_SIZE },
            { 16u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, OutShadow.BufferHandle,                       VK_WHOLE_SIZE },
            { 17u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CloudRadiometricBuffer.BufferHandle,          VK_WHOLE_SIZE },
            { 18u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ProjectedCatalogStarBuffer.BufferHandle,      VK_WHOLE_SIZE },
            { 19u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, StellarTileBinsBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 20u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PlanetaryCloudNoiseBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 21u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, RawCatalogStarBuffer.BufferHandle,            VK_WHOLE_SIZE },
            { 22u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PhotometricProfileTableBuffer.BufferHandle,   VK_WHOLE_SIZE },
            { 23u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PhotometricLampEntryBuffer.BufferHandle,      VK_WHOLE_SIZE },
            { 24u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, InIndir.BufferHandle,                         VK_WHOLE_SIZE },
            { 25u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, OutIndir.BufferHandle,                        VK_WHOLE_SIZE },
            { 26u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ActiveClusterMaskBuffer.BufferHandle,         MaskSliceOffsetBytes, MaskSliceOffsetBytes },
            { 27u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrimaryVisImage2D.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 28u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CockpitDisplayAtlasBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 29u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, EmissiveTriangleBuffer.BufferHandle,          VK_WHOLE_SIZE },
            { 30u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, EmissiveClusterBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 31u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelRadiosityBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 32u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PortalPairBuffer.BufferHandle,                VK_WHOLE_SIZE },
            { 33u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ClipInstanceRangeBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 34u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, InDirectDiff.BufferHandle,                    VK_WHOLE_SIZE },
            { 35u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, OutDirectDiff.BufferHandle,                   VK_WHOLE_SIZE },
            { 36u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_NULL_HANDLE, 0ull, 0ull, PrimaryVisDepthImage2D.ViewHandle, NearestClampSampler2D, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL },
            MakeWorldAccelSlot37(BindHwRtSlot37, HardwareRtAccel.QueryTopLevelHandle(), CwbvhNodeBuffer.BufferHandle),
            { 38u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CwbvhTriBuffer.BufferHandle,                  VK_WHOLE_SIZE },
            { 39u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CwbvhTriShadingBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 40u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CwbvhTlasNodeBuffer.BufferHandle,             VK_WHOLE_SIZE },
            { 41u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CwbvhTlasInstanceBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 42u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CwbvhTlasPrimIndexBuffer.BufferHandle,        VK_WHOLE_SIZE },
            { 43u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ClusterVertexPoolBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 44u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ClusterIndexPoolBuffer.BufferHandle,          VK_WHOLE_SIZE },
            { 45u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ClusterTriAttribPoolBuffer.BufferHandle,      VK_WHOLE_SIZE },
            { 46u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ClusterHeaderPoolBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 47u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ClusterInstanceTableBuffer.BufferHandle,      VK_WHOLE_SIZE },
            { 48u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VisibleClusterDrawBuffer.BufferHandle,        VK_WHOLE_SIZE },
            { 49u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PrevTempInd.BufferHandle,                     VK_WHOLE_SIZE },
            { 50u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CurrTempInd.BufferHandle,                     VK_WHOLE_SIZE },
            { 51u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PrevTempMom.BufferHandle,                     VK_WHOLE_SIZE },
            { 52u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CurrTempMom.BufferHandle,                     VK_WHOLE_SIZE },
        }};
    };

    auto InsertComputeSyncBarrier = [&]()
    {
        VkMemoryBarrier Barrier {};
        Barrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        Barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        Barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u,
            1u,
            &Barrier,
            0u,
            nullptr,
            0u,
            nullptr);
    };

    auto SubmitPreemptibleChunkAndReopen = [&]() -> bool
    {
        VkMemoryBarrier FlushBarrier {};
        FlushBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        FlushBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
        FlushBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
            0u, 1u, &FlushBarrier, 0u, nullptr, 0u, nullptr);

        const uint64_t ChunkSignal = BoundDevice->DispatchCommandBufferAsync(Cmd);
        if (ChunkSignal == 0ull)
        {
            BoundDevice->FreeCommandBuffer(Cmd);
            return false;
        }
        ActiveSlot.ExtraChunkCmds.push_back(Cmd);
        Cmd = BoundDevice->BeginSingleTimeCommands();
        if (Cmd == VK_NULL_HANDLE)
        {
            return false;
        }
        InsertComputeSyncBarrier();
        return true;
    };

    const uint32_t CloudGroupsX = (CloudW   + 7u) / 8u;
    const uint32_t CloudGroupsY = (CloudH   + 7u) / 8u;
    const uint32_t GroupsX      = (WidthPx  + 7u) / 8u;
    const uint32_t GroupsY      = (HeightPx + 7u) / 8u;
    const uint32_t EngIdx       = static_cast<uint32_t>(Config.Engine);
    const auto     InitialSlots = ConstructStepSlots(0ull, false, false);

    WriteStamp(2u, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    if (Scene.Atmosphere.Clouds.CloudsEnabled && Config.DebugChannel == 0u && EnsureCloudLayerProgram())
    {
        if (!DispatchEncoder.EncodeComputeDispatch(Cmd, CloudLayerProgramHandle, InitialSlots, CloudGroupsX, CloudGroupsY, 1u, nullptr, 0u, false))
        {
            BoundDevice->FreeCommandBuffer(Cmd);
            return false;
        }
        InsertComputeSyncBarrier();
    }
    WriteStamp(3u, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

    const bool ActivePathTraceUsesRtx =
        FrameHardwareRtReady && (ViewportPathTraceRtxProgramHandle != UINT32_MAX);
    const uint32_t ActivePathTraceProg = ActivePathTraceUsesRtx
        ? ViewportPathTraceRtxProgramHandle
        : ViewportPathTraceProgramHandle;
    const bool UseDedicatedPathTracer =
        (EngIdx == 4u || EngIdx == 5u) &&
        (Config.DebugChannel == 0u) &&
        (ActivePathTraceProg != UINT32_MAX);

    bool MotionBlurSourceSwapPingPong = false;

    if (UseDedicatedPathTracer)
    {
        WriteStamp(4u, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        const bool SplitPtStrips = WillSplitHighEndSubmits && !ActivePathTraceUsesRtx;
        if (SplitPtStrips)
        {
            const uint32_t PtRowsPerChunk = LowVramBudgetAdapter ? 96u : 128u;
            uint32_t       UniCursor      = 14u;
            for (uint32_t BatchIdx = 0u; BatchIdx < ProgressiveBatchSpp; ++BatchIdx)
            {
                for (uint32_t StripY = 0u; StripY < HeightPx; StripY += PtRowsPerChunk)
                {
                    const uint32_t ChunkRows    = std::min(PtRowsPerChunk, HeightPx - StripY);
                    const uint32_t ChunkGroupsY = (ChunkRows + 7u) / 8u;
                    const bool     MoreStrips   = (StripY + ChunkRows < HeightPx) || (BatchIdx + 1u < ProgressiveBatchSpp);
                    const uint64_t StripUniOffs = static_cast<uint64_t>(std::min(UniCursor++, 63u)) * UniformStrideBytes;
                    WorldViewportUniformBlockStd140 StripUni = Uniforms;
                    StripUni.DenoiseStepParams[0]   = StripY;
                    StripUni.EngineShadowReflPad[3] = EffectiveTickOrSample + BatchIdx;
                    std::memcpy(UniformBytes + StripUniOffs, &StripUni, sizeof(StripUni));
                    const auto StripSlots = ConstructStepSlots(StripUniOffs, false, ActivePathTraceUsesRtx);
                    if (!DispatchEncoder.EncodeComputeDispatch(Cmd, ActivePathTraceProg, StripSlots, GroupsX, ChunkGroupsY, 1u, nullptr, 0u, !MoreStrips))
                    {
                        BoundDevice->FreeCommandBuffer(Cmd);
                        return false;
                    }
                    if (MoreStrips)
                    {
                        if (!SubmitPreemptibleChunkAndReopen())
                        {
                            return false;
                        }
                    }
                }
            }
        }
        else
        {
            const auto BasePtSlots = ConstructStepSlots(0ull, false, ActivePathTraceUsesRtx);
            for (uint32_t BatchIdx = 0u; BatchIdx < ProgressiveBatchSpp; ++BatchIdx)
            {
                auto SampleSlots = BasePtSlots;
                if (BatchIdx > 0u)
                {
                    const uint64_t SampleUniOffs = static_cast<uint64_t>(BatchIdx) * UniformStrideBytes;
                    WorldViewportUniformBlockStd140 SampleUni = Uniforms;
                    SampleUni.EngineShadowReflPad[3] = EffectiveTickOrSample + BatchIdx;
                    std::memcpy(UniformBytes + SampleUniOffs, &SampleUni, sizeof(SampleUni));
                    SampleSlots = ConstructStepSlots(SampleUniOffs, false, ActivePathTraceUsesRtx);
                }
                const bool MoreSamplesRemain = (BatchIdx + 1u < ProgressiveBatchSpp);
                if (!DispatchEncoder.EncodeComputeDispatch(Cmd, ActivePathTraceProg, SampleSlots, GroupsX, GroupsY, 1u, nullptr, 0u, !MoreSamplesRemain))
                {
                    BoundDevice->FreeCommandBuffer(Cmd);
                    return false;
                }
                if (MoreSamplesRemain)
                {
                    InsertComputeSyncBarrier();
                }
            }
        }
        WriteStamp(5u, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        WriteStamp(6u, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        WriteStamp(7u, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        TemporalHistoryValid = false;
    }
    else
    {
        WriteStamp(4u, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        if (UseHardwarePrimaryVis)
        {
            const float PrimaryFarZ = std::max(120.0f, Uniforms.SolarIrradiancePad[3]);
            const float CamUpNearZ[4]     { Uniforms.CameraUpWidth[0],       Uniforms.CameraUpWidth[1],       Uniforms.CameraUpWidth[2],       0.08f       };
            const float CamForwardFarZ[4] { Uniforms.CameraForwardHeight[0], Uniforms.CameraForwardHeight[1], Uniforms.CameraForwardHeight[2], PrimaryFarZ };
            if (UseInstancedClusterVis)
            {
                const int32_t EffectiveForcedLod = (Config.NaniteForcedLodLevel >= 0)
                    ? Config.NaniteForcedLodLevel
                    : (Config.NaniteLodEnabled ? -1 : 0);
                const float EffectiveMaxErrPx = Config.NaniteLodEnabled
                    ? std::clamp(Config.NanitePixelError, 0.05f, 32.0f)
                    : 0.0f;
                RecordInstancedClusterVisTwoPhasePass(
                    Cmd,
                    SlotIdx,
                    WidthPx,
                    HeightPx,
                    Uniforms.CameraOriginTanX,
                    Uniforms.CameraRightTanY,
                    CamUpNearZ,
                    CamForwardFarZ,
                    EffectiveForcedLod,
                    EffectiveMaxErrPx);
            }
            else
            {
                RecordPrimaryVisRasterPass(
                    Cmd,
                    SlotIdx,
                    WidthPx,
                    HeightPx,
                    Uniforms.CameraOriginTanX,
                    Uniforms.CameraRightTanY,
                    CamUpNearZ,
                    CamForwardFarZ);
            }
        }

        uint32_t PrimaryProgramHandle = RadiometricProgramHandle;
        bool     ActivePrimaryUsesRtx = false;
        if (EngIdx == 3u && UseHighEndFastCwbvh && UseHalfResIndirect)
        {
            if (FrameHardwareRtReady && HighEndFastCwbvhRtxProgramHandle != UINT32_MAX)
            {
                PrimaryProgramHandle = HighEndFastCwbvhRtxProgramHandle;
                ActivePrimaryUsesRtx = true;
            }
            else if (HighEndFastCwbvhProgramHandle != UINT32_MAX)
            {
                PrimaryProgramHandle = HighEndFastCwbvhProgramHandle;
            }
        }
        if (PrimaryProgramHandle == RadiometricProgramHandle && EngIdx == 3u)
        {
            if (FrameHardwareRtReady && HighEndBvhRtxProgramHandle != UINT32_MAX)
            {
                PrimaryProgramHandle = HighEndBvhRtxProgramHandle;
                ActivePrimaryUsesRtx = true;
            }
            else if (HighEndBvhProgramHandle != UINT32_MAX)
            {
                PrimaryProgramHandle = HighEndBvhProgramHandle;
            }
        }
        if (PrimaryProgramHandle == RadiometricProgramHandle && FrameHardwareRtReady && RadiometricRtxProgramHandle != UINT32_MAX)
        {
            PrimaryProgramHandle = RadiometricRtxProgramHandle;
            ActivePrimaryUsesRtx = true;
        }

        const auto PrimaryInitialSlots = ConstructStepSlots(0ull, false, ActivePrimaryUsesRtx);
        const bool IsHighEndPrimary =
            (PrimaryProgramHandle == HighEndFastCwbvhProgramHandle ||
             PrimaryProgramHandle == HighEndBvhProgramHandle ||
             PrimaryProgramHandle == HighEndFastCwbvhRtxProgramHandle ||
             PrimaryProgramHandle == HighEndBvhRtxProgramHandle);
        const bool SplitHighEndStrips = WillSplitHighEndSubmits && IsHighEndPrimary;
        if (SplitHighEndStrips)
        {
            // Keep each software CWBVH8 compute submit ~40-90 ms on Turing SM_75 / low-VRAM GPUs (~20x below 2.0s WDDM TdrDelay)
            const uint32_t TargetRows = (PrimaryProgramHandle == HighEndBvhProgramHandle)
                ? (LowVramBudgetAdapter ? 80u : 112u)
                : (LowVramBudgetAdapter ? 128u : 192u);
            const uint32_t RowsPerChunk = std::max(64u, (TargetRows + 7u) & ~7u);
            uint32_t       StripIdx     = 0u;
            for (uint32_t StripY = 0u; StripY < HeightPx; StripY += RowsPerChunk, ++StripIdx)
            {
                const uint32_t ChunkRows    = std::min(RowsPerChunk, HeightPx - StripY);
                const uint32_t ChunkGroupsY = (ChunkRows + 7u) / 8u;
                const bool     MoreStrips   = (StripY + ChunkRows < HeightPx);
                auto           StripSlots   = PrimaryInitialSlots;
                if (StripIdx > 0u)
                {
                    const uint64_t StripUniOffs = static_cast<uint64_t>(14u + std::min(StripIdx, 47u)) * UniformStrideBytes;
                    WorldViewportUniformBlockStd140 StripUni = Uniforms;
                    StripUni.DenoiseStepParams[0] = StripY;
                    std::memcpy(UniformBytes + StripUniOffs, &StripUni, sizeof(StripUni));
                    StripSlots = ConstructStepSlots(StripUniOffs, false, ActivePrimaryUsesRtx);
                }
                if (!DispatchEncoder.EncodeComputeDispatch(Cmd, PrimaryProgramHandle, StripSlots, GroupsX, ChunkGroupsY, 1u, nullptr, 0u, false))
                {
                    BoundDevice->FreeCommandBuffer(Cmd);
                    return false;
                }
                if (MoreStrips)
                {
                    if (!SubmitPreemptibleChunkAndReopen())
                    {
                        return false;
                    }
                }
            }
        }
        else
        {
            if (!DispatchEncoder.EncodeComputeDispatch(Cmd, PrimaryProgramHandle, PrimaryInitialSlots, GroupsX, GroupsY, 1u, nullptr, 0u, false))
            {
                BoundDevice->FreeCommandBuffer(Cmd);
                return false;
            }
        }
        InsertComputeSyncBarrier();

        if (UseBackgroundSkyComposite)
        {
            if (!DispatchEncoder.EncodeComputeDispatch(Cmd, BackgroundSkyProgramHandle, InitialSlots, GroupsX, GroupsY, 1u, nullptr, 0u, false))
            {
                BoundDevice->FreeCommandBuffer(Cmd);
                return false;
            }
            InsertComputeSyncBarrier();
        }

        constexpr uint32_t EnableHalfResIndirectBit = 8u;
        const uint32_t HalfW       = (WidthPx  + 1u) >> 1u;
        const uint32_t HalfH       = (HeightPx + 1u) >> 1u;
        const uint32_t HalfGroupsX = (HalfW + 7u) / 8u;
        const uint32_t HalfGroupsY = (HalfH + 7u) / 8u;
        bool     ActiveHalfResUsesRtx = false;
        uint32_t ActiveHalfResProgram = HalfResIndirectProgramHandle;
        if (EngIdx == 3u && CwbvhFastEligible)
        {
            if (FrameHardwareRtReady && HalfResHighEndGiRtxProgramHandle != UINT32_MAX)
            {
                ActiveHalfResProgram = HalfResHighEndGiRtxProgramHandle;
                ActiveHalfResUsesRtx = true;
            }
            else if (HalfResHighEndGiProgramHandle != UINT32_MAX)
            {
                ActiveHalfResProgram = HalfResHighEndGiProgramHandle;
            }
        }
        else if (FrameHardwareRtReady && HalfResIndirectRtxProgramHandle != UINT32_MAX)
        {
            ActiveHalfResProgram = HalfResIndirectRtxProgramHandle;
            ActiveHalfResUsesRtx = true;
        }
        auto DispatchHalfResIndirect = [&](bool SwapPingPongForFinalStep) -> bool
        {
            const auto HalfSlots = ConstructStepSlots(0ull, SwapPingPongForFinalStep, ActiveHalfResUsesRtx);
            if (!DispatchEncoder.EncodeComputeDispatch(Cmd, ActiveHalfResProgram, HalfSlots, HalfGroupsX, HalfGroupsY, 1u, nullptr, 0u, false))
            {
                return false;
            }
            InsertComputeSyncBarrier();
            return true;
        };

        const uint32_t DirectPbrOrdinal  = static_cast<uint32_t>(WorldRenderEngine::OpenPbrDirect);
        const uint32_t SurfelGiOrdinal   = static_cast<uint32_t>(WorldRenderEngine::SurfelGi);
        const uint32_t HighEndBvhOrdinal = static_cast<uint32_t>(WorldRenderEngine::RealTimeGiHighEnd);
        const bool ShadingDebug =
            (Config.DebugChannel == DebugChannelShadedLit) ||
            (Config.DebugChannel >= DebugChannelSunShadow && Config.DebugChannel <= DebugChannelSpecular) ||
            (Config.DebugChannel == 15u) ||
            (Config.DebugChannel >= 28u && Config.DebugChannel <= 37u);
        const bool MultiStepBilateralDenoise =
            ShadingDebug &&
            ((EngIdx >= DirectPbrOrdinal && EngIdx <= HighEndBvhOrdinal) ||
             Config.DebugChannel == DebugChannelFilteredAo ||
             Config.DebugChannel == 28u ||
             Config.DebugChannel == 29u);
        const bool MultiStepSunFilter =
            (EngIdx == HighEndBvhOrdinal) || (EngIdx == SurfelGiOrdinal);
        const bool FirstStepSunFilter =
            MultiStepSunFilter || (EngIdx == DirectPbrOrdinal);

        if (UseHalfResIndirect)
        {
            if (SplitHighEndStrips)
            {
                if (!SubmitPreemptibleChunkAndReopen())
                {
                    return false;
                }
            }
            if (!DispatchHalfResIndirect(true))
            {
                BoundDevice->FreeCommandBuffer(Cmd);
                return false;
            }
        }
        WriteStamp(5u, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

        if (SplitHighEndStrips && MultiStepBilateralDenoise)
        {
            if (!SubmitPreemptibleChunkAndReopen())
            {
                return false;
            }
        }

        WriteStamp(6u, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        if (MultiStepBilateralDenoise)
        {
            const bool     UseCompactLowVramSvgf = LowVramBudgetAdapter && (EngIdx == HighEndBvhOrdinal);
            const uint32_t ActiveDenoiseStepCount = UseCompactLowVramSvgf ? 3u : BilateralDenoiseStepCount;
            static constexpr std::array<uint32_t, 3u> CompactLowVramStrides {{ 1u, 1u, 3u }};
            for (uint32_t StepIndex = 0u; StepIndex < ActiveDenoiseStepCount; ++StepIndex)
            {
                const bool IsFinalStep  = (StepIndex + 1u == ActiveDenoiseStepCount);
                const bool SwapPingPong = (StepIndex & 1u) != 0u;
                if (IsFinalStep)
                {
                    MotionBlurSourceSwapPingPong = SwapPingPong;
                }
                const uint64_t UniformOffset = static_cast<uint64_t>(StepIndex + 1u) * UniformStrideBytes;
                WorldViewportUniformBlockStd140 StepUniforms = Uniforms;
                const bool FilterSunThisStep  = (StepIndex == 0u) ? FirstStepSunFilter : MultiStepSunFilter;
                const bool UpsampleHalfResNow = UseHalfResIndirect && (StepIndex == 0u);
                const bool RunTemporalSvgfNow = TemporalSvgfEnabled && (StepIndex == 0u);
                StepUniforms.DenoiseStepParams[0] = UseCompactLowVramSvgf
                    ? CompactLowVramStrides[StepIndex]
                    : BilateralDenoiseStrides[StepIndex];
                StepUniforms.DenoiseStepParams[1] =
                    (IsFinalStep ? EnableFinalToneStackBit : 0u) |
                    (UpsampleHalfResNow ? EnableHalfResIndirectBit : EnableSpatialAoDenoiseBit) |
                    (FilterSunThisStep ? EnableSpatialSunDenoiseBit : 0u) |
                    (RunTemporalSvgfNow ? EnableTemporalSvgfBit : 0u) |
                    ((StepIndex == 0u) ? 32u : 0u);
                std::memcpy(UniformBytes + UniformOffset, &StepUniforms, sizeof(StepUniforms));

                const auto StepSlots = ConstructStepSlots(UniformOffset, SwapPingPong);
                if (!DispatchEncoder.EncodeComputeDispatch(Cmd, DenoiseProgramHandle, StepSlots, GroupsX, GroupsY, 1u, nullptr, 0u, IsFinalStep))
                {
                    BoundDevice->FreeCommandBuffer(Cmd);
                    return false;
                }
                if (!IsFinalStep)
                {
                    InsertComputeSyncBarrier();
                }
            }
        }
        else
        {
            const uint64_t UniformOffset = UniformStrideBytes;
            WorldViewportUniformBlockStd140 StepUniforms = Uniforms;
            StepUniforms.DenoiseStepParams[0] = BilateralDenoiseStrides[0u];
            StepUniforms.DenoiseStepParams[1] =
                EnableFinalToneStackBit |
                (UseHalfResIndirect ? EnableHalfResIndirectBit : 0u);
            std::memcpy(UniformBytes + UniformOffset, &StepUniforms, sizeof(StepUniforms));

            const auto StepSlots = ConstructStepSlots(UniformOffset, false);
            if (!DispatchEncoder.EncodeComputeDispatch(Cmd, DenoiseProgramHandle, StepSlots, GroupsX, GroupsY, 1u))
            {
                BoundDevice->FreeCommandBuffer(Cmd);
                return false;
            }
        }
        if (UseVolumetricMediaComposite)
        {
            InsertComputeSyncBarrier();
            const auto MediaSlots = ConstructStepSlots(0ull, MotionBlurSourceSwapPingPong);
            if (!DispatchEncoder.EncodeComputeDispatch(Cmd, VolumetricMediaProgramHandle, MediaSlots, GroupsX, GroupsY, 1u))
            {
                BoundDevice->FreeCommandBuffer(Cmd);
                return false;
            }
        }
        WriteStamp(7u, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        if (TemporalSvgfEnabled && MultiStepBilateralDenoise)
        {
            TemporalHistoryFlip        = !TemporalHistoryFlip;
            TemporalHistoryValid       = true;
            TemporalHistoryWidthPx     = WidthPx;
            TemporalHistoryHeightPx    = HeightPx;
            TemporalHistoryEngineIndex = EngIdx;
            if (HighEndSvgfSettleFramesRemaining > 0u)
            {
                --HighEndSvgfSettleFramesRemaining;
            }
        }
        else
        {
            TemporalHistoryValid             = false;
            HighEndSvgfSettleFramesRemaining = 0u;
        }
    }

    if (SpatialPostPassActive)
    {
        VkMemoryBarrier CompositeToBlur {};
        CompositeToBlur.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        CompositeToBlur.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        CompositeToBlur.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u,
            1u,
            &CompositeToBlur,
            0u,
            nullptr,
            0u,
            nullptr);

        const auto BlurSlots = ConstructStepSlots(0ull, MotionBlurSourceSwapPingPong);
        if (!DispatchEncoder.EncodeComputeDispatch(Cmd, MotionBlurProgramHandle, BlurSlots, GroupsX, GroupsY, 1u))
        {
            BoundDevice->FreeCommandBuffer(Cmd);
            return false;
        }
    }
    PrevMotionBlurCameraBasis    = Basis;
    HasPrevMotionBlurCameraBasis = true;

    WriteStamp(8u, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    {
        VkMemoryBarrier ComputeToTransfer {};
        ComputeToTransfer.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        ComputeToTransfer.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        ComputeToTransfer.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            0u,
            1u,
            &ComputeToTransfer,
            0u,
            nullptr,
            0u,
            nullptr);

        if (CopyToDisplayImage2D && DisplayOutputImage2D.ImageHandle != VK_NULL_HANDLE)
        {
            VkImageMemoryBarrier ImgToDst {};
            ImgToDst.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            ImgToDst.srcAccessMask       = 0u;
            ImgToDst.dstAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT;
            ImgToDst.oldLayout           = VK_IMAGE_LAYOUT_UNDEFINED;
            ImgToDst.newLayout           = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            ImgToDst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            ImgToDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            ImgToDst.image               = DisplayOutputImage2D.ImageHandle;
            ImgToDst.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
            vkCmdPipelineBarrier(
                Cmd,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                0u,
                0u,
                nullptr,
                0u,
                nullptr,
                1u,
                &ImgToDst);

            VkBufferImageCopy ImgRegion {};
            ImgRegion.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            ImgRegion.imageSubresource.layerCount = 1u;
            ImgRegion.imageExtent                 = { WidthPx, HeightPx, 1u };
            vkCmdCopyBufferToImage(
                Cmd,
                OutputPixelBuffer.BufferHandle,
                DisplayOutputImage2D.ImageHandle,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                1u,
                &ImgRegion);

            VkImageMemoryBarrier ImgToSampled {};
            ImgToSampled.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            ImgToSampled.srcAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT;
            ImgToSampled.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT;
            ImgToSampled.oldLayout           = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            ImgToSampled.newLayout           = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            ImgToSampled.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            ImgToSampled.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            ImgToSampled.image               = DisplayOutputImage2D.ImageHandle;
            ImgToSampled.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
            vkCmdPipelineBarrier(
                Cmd,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                0u,
                0u,
                nullptr,
                0u,
                nullptr,
                1u,
                &ImgToSampled);
        }

        if (CopyToReadbackStaging && OutputPixelBuffer.BufferHandle != OutputReadbackStagingBuffer.BufferHandle)
        {
            VkBufferCopy ReadbackCopy {};
            ReadbackCopy.size = OutBytes;
            vkCmdCopyBuffer(Cmd, OutputPixelBuffer.BufferHandle, OutputReadbackStagingBuffer.BufferHandle, 1u, &ReadbackCopy);

            VkMemoryBarrier TransferToHost {};
            TransferToHost.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
            TransferToHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            TransferToHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            vkCmdPipelineBarrier(
                Cmd,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_HOST_BIT,
                0u,
                1u,
                &TransferToHost,
                0u,
                nullptr,
                0u,
                nullptr);
        }
    }
    WriteStamp(9u, VK_PIPELINE_STAGE_TRANSFER_BIT);

    const uint64_t SyncPoint = BoundDevice->DispatchCommandBufferAsync(Cmd);
    if (SyncPoint == 0ull)
    {
        std::fprintf(stderr, "[VulkanWorldRenderSequence] DispatchCommandBufferAsync failed (Engine=%u, %ux%u, DeviceLost=%d)\n",
                     static_cast<unsigned>(Config.Engine), WidthPx, HeightPx, BoundDevice->QueryDeviceLost() ? 1 : 0);
        BoundDevice->FreeCommandBuffer(Cmd);
        ActiveSlot.CommandBuffer    = VK_NULL_HANDLE;
        ActiveSlot.TimelineSignal   = 0ull;
        ActiveSlot.HasGpuTimestamps = false;
        return false;
    }
    ActiveSlot.CommandBuffer    = Cmd;
    ActiveSlot.TimelineSignal   = SyncPoint;
    ActiveSlot.HasGpuTimestamps = UseGpuTimers;

    if (SyncReadbackMode)
    {
        const uint64_t ReadbackTimeoutNs = QueryHardwareGpuActive()
            ? 60000000000ull
            : 180000000000ull;
        if (!BoundDevice->AwaitTimelineTick(SyncPoint, ReadbackTimeoutNs))
        {
            std::fprintf(stderr, "[VulkanWorldRenderSequence] AwaitTimelineTick timed out (Engine=%u, %ux%u)\n",
                         static_cast<unsigned>(Config.Engine), WidthPx, HeightPx);
            BoundDevice->FreeCommandBuffer(Cmd);
            ActiveSlot.CommandBuffer    = VK_NULL_HANDLE;
            ActiveSlot.TimelineSignal   = 0ull;
            ActiveSlot.HasGpuTimestamps = false;
            return false;
        }
        RetireLiveFrameSlot(SlotIdx, false);
        if (UseHardwarePrimaryVis && UseInstancedClusterVis)
        {
            RefreshClusterVisCountersFromHost();
        }
    }

    const auto CopyStart = std::chrono::steady_clock::now();
    if (CopyToReadbackStaging && OutDisplayRgba8 != nullptr)
    {
        OutDisplayRgba8->resize(static_cast<std::size_t>(OutBytes));
        std::memcpy(OutDisplayRgba8->data(), OutputReadbackStagingBuffer.HostAddress, static_cast<std::size_t>(OutBytes));
    }
    const auto EndClock = std::chrono::steady_clock::now();
    const float CopyMs = static_cast<float>(
        std::chrono::duration<double, std::milli>(EndClock - CopyStart).count());
    const float TotalDispatchMs = static_cast<float>(
        std::chrono::duration<double, std::milli>(EndClock - StartClock).count());

    LastViewportTiming.RenderWidthPx       = WidthPx;
    LastViewportTiming.RenderHeightPx      = HeightPx;
    LastViewportTiming.EngineMode          = EngIdx;
    LastViewportTiming.ShadowAlgorithm     = static_cast<uint32_t>(EffectiveShadowAlgorithm);
    LastViewportTiming.QualityTier         = Config.QualityTier;
    LastViewportTiming.HardwareGpuActive   = QueryHardwareGpuActive();
    LastViewportTiming.WorldDispatched     = true;
    LastViewportTiming.AdapterName         = std::string(QueryAdapterTitle());
    const float LocalSyncMs = std::max(0.0f, LastViewportTiming.SceneSyncGpuMs - PriorSceneSyncMs);
    LastViewportTiming.GpuHostSubmitWaitMs = SyncReadbackMode
        ? std::max(0.0f, TotalDispatchMs - LastViewportTiming.GpuTotalPassMs - LocalSyncMs) + CpuUniformMs * 0.0f + CopyMs * 0.0f
        : std::max(0.0f, TotalDispatchMs - LocalSyncMs) + CpuUniformMs * 0.0f + CopyMs * 0.0f;
    if (LastViewportTiming.SceneSyncGpuMs <= 0.0f && LastSceneSyncMilliseconds > 0.0f)
    {
        LastViewportTiming.SceneSyncGpuMs = LastSceneSyncMilliseconds;
        LastSceneSyncMilliseconds          = 0.0f;
    }

    LastRenderedPickWidthPx     = WidthPx;
    LastRenderedPickHeightPx    = HeightPx;
    LastRenderedUsedSurfelGi    = false;
    HasValidRadiometricPickGBuf = true;
    LastDispatchMilliseconds    = TotalDispatchMs;
    return true;
}

void VulkanWorldRenderSequence::RecordPendingCwbvhTlasUpload(VkCommandBuffer Cmd, uint32_t SlotIdx, bool AppendBarrier)
{
    if (!PendingTlasGpuCopy || BoundDevice == nullptr || Cmd == VK_NULL_HANDLE)
    {
        return;
    }
    const uint64_t NodesB = std::max<uint64_t>(sizeof(SpatialAcceleration::GpuCwbvhTlasNode32),
        static_cast<uint64_t>(PendingTlasNodes.size()) * sizeof(SpatialAcceleration::GpuCwbvhTlasNode32));
    const uint64_t InstsB = std::max<uint64_t>(sizeof(SpatialAcceleration::GpuCwbvhTlasInstance128),
        static_cast<uint64_t>(PendingTlasInstances.size()) * sizeof(SpatialAcceleration::GpuCwbvhTlasInstance128));
    const uint64_t PrimsB = std::max<uint64_t>(sizeof(uint32_t),
        static_cast<uint64_t>(PendingTlasPrimIndices.size()) * sizeof(uint32_t));

    const VkBufferUsageFlags DstUsage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    EnsureDeviceBufferCapacity(CwbvhTlasNodeBuffer,      NodesB, DstUsage);
    EnsureDeviceBufferCapacity(CwbvhTlasInstanceBuffer,  InstsB, DstUsage);
    EnsureDeviceBufferCapacity(CwbvhTlasPrimIndexBuffer, PrimsB, DstUsage);

    const uint64_t OffNodes = 0ull;
    const uint64_t OffInsts = (NodesB + 15ull) & ~15ull;
    const uint64_t OffPrims = (OffInsts + InstsB + 15ull) & ~15ull;
    const uint64_t TotalB   = OffPrims + PrimsB;

    DeviceBufferResource& Stage = CwbvhTlasStagingRing[SlotIdx % kLiveFrameSlots];
    if (Stage.BufferHandle == VK_NULL_HANDLE || Stage.ByteCapacity < TotalB)
    {
        if (Stage.BufferHandle != VK_NULL_HANDLE)
        {
            RetiredStagingBuffers.push_back(RetiredStagingBufferEntry { Stage, QueryLatestSubmittedTimelineSignal() });
            Stage = {};
        }
        const uint64_t AllocB = std::max<uint64_t>(65536ull, (TotalB * 3ull) / 2ull);
        Stage = DispatchEncoder.AllocateUploadStagingBuffer(AllocB);
    }

    if (Stage.BufferHandle == VK_NULL_HANDLE || Stage.HostAddress == nullptr)
    {
        return;
    }

    auto* DstPtr = static_cast<uint8_t*>(Stage.HostAddress);
    if (!PendingTlasNodes.empty())       std::memcpy(DstPtr + OffNodes, PendingTlasNodes.data(),       NodesB);
    if (!PendingTlasInstances.empty())   std::memcpy(DstPtr + OffInsts, PendingTlasInstances.data(),   InstsB);
    if (!PendingTlasPrimIndices.empty()) std::memcpy(DstPtr + OffPrims, PendingTlasPrimIndices.data(), PrimsB);

    const VkBufferCopy CopyNodes { OffNodes, 0ull, NodesB };
    const VkBufferCopy CopyInsts { OffInsts, 0ull, InstsB };
    const VkBufferCopy CopyPrims { OffPrims, 0ull, PrimsB };
    vkCmdCopyBuffer(Cmd, Stage.BufferHandle, CwbvhTlasNodeBuffer.BufferHandle,      1u, &CopyNodes);
    vkCmdCopyBuffer(Cmd, Stage.BufferHandle, CwbvhTlasInstanceBuffer.BufferHandle,  1u, &CopyInsts);
    vkCmdCopyBuffer(Cmd, Stage.BufferHandle, CwbvhTlasPrimIndexBuffer.BufferHandle, 1u, &CopyPrims);

    if (AppendBarrier)
    {
        VkMemoryBarrier TlasBarrier {};
        TlasBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        TlasBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        TlasBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u, 1u, &TlasBarrier, 0u, nullptr, 0u, nullptr);
    }

    PendingTlasGpuCopy = false;
}

void VulkanWorldRenderSequence::RecordPendingClusterInstanceUpload(VkCommandBuffer Cmd, uint32_t SlotIdx)
{
    if (!PendingClusterInstGpuCopy || BoundDevice == nullptr || Cmd == VK_NULL_HANDLE)
    {
        return;
    }
    const uint64_t InstB = std::max<uint64_t>(sizeof(GpuClusterInstance128), static_cast<uint64_t>(PendingClusterInstanceBytes.size()));
    const uint64_t PrefB = std::max<uint64_t>(sizeof(uint32_t) * 2ull, static_cast<uint64_t>(PendingClusterPrefixSums.size()) * sizeof(uint32_t));

    const VkBufferUsageFlags DstUsage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    EnsureDeviceBufferCapacity(ClusterInstanceTableBuffer,  InstB, DstUsage);
    EnsureDeviceBufferCapacity(InstanceClusterPrefixBuffer, PrefB, DstUsage);

    const uint64_t OffInst  = 0ull;
    const uint64_t OffPref  = (InstB + 15ull) & ~15ull;
    const uint64_t TotalB   = OffPref + PrefB;

    DeviceBufferResource& Stage = ClusterInstStagingRing[SlotIdx % kLiveFrameSlots];
    if (Stage.BufferHandle == VK_NULL_HANDLE || Stage.ByteCapacity < TotalB)
    {
        if (Stage.BufferHandle != VK_NULL_HANDLE)
        {
            RetiredStagingBuffers.push_back(RetiredStagingBufferEntry { Stage, QueryLatestSubmittedTimelineSignal() });
            Stage = {};
        }
        const uint64_t AllocB = std::max<uint64_t>(32768ull, (TotalB * 3ull) / 2ull);
        Stage = DispatchEncoder.AllocateUploadStagingBuffer(AllocB);
    }
    if (Stage.BufferHandle == VK_NULL_HANDLE || Stage.HostAddress == nullptr)
    {
        return;
    }

    auto* DstPtr = static_cast<uint8_t*>(Stage.HostAddress);
    if (!PendingClusterInstanceBytes.empty())
    {
        std::memcpy(DstPtr + OffInst, PendingClusterInstanceBytes.data(), PendingClusterInstanceBytes.size());
    }
    if (!PendingClusterPrefixSums.empty())
    {
        std::memcpy(DstPtr + OffPref, PendingClusterPrefixSums.data(), PendingClusterPrefixSums.size() * sizeof(uint32_t));
    }

    const VkBufferCopy CopyInst { OffInst, 0ull, InstB };
    const VkBufferCopy CopyPref { OffPref, 0ull, PrefB };
    vkCmdCopyBuffer(Cmd, Stage.BufferHandle, ClusterInstanceTableBuffer.BufferHandle,  1u, &CopyInst);
    vkCmdCopyBuffer(Cmd, Stage.BufferHandle, InstanceClusterPrefixBuffer.BufferHandle, 1u, &CopyPref);

    VkMemoryBarrier InstBarrier {};
    InstBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    InstBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    InstBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
        0u, 1u, &InstBarrier, 0u, nullptr, 0u, nullptr);

    PendingClusterInstGpuCopy = false;
}

bool VulkanWorldRenderSequence::ExecuteSurfelGiDispatch(
    const WorldRenderConfiguration& Config,
    uint32_t                        FrameIndex,
    const PerspectiveCameraBasis&   Camera,
    const WorldSceneSpecification&  Scene,
    bool                            CopyToReadbackStaging,
    bool                            CopyToDisplayImage2D,
    std::vector<uint8_t>*           OutDisplayRgba8)
{
    const auto StartClock = std::chrono::steady_clock::now();
    const float PriorSceneSyncMs = LastViewportTiming.SceneSyncGpuMs;
    const uint32_t WidthPx  = std::max(1u, Camera.ViewportWidthPx);
    const uint32_t HeightPx = std::max(1u, Camera.ViewportHeightPx);
    const uint64_t OutBytes = static_cast<uint64_t>(WidthPx) * HeightPx * 4ull;

    // Release High-End / OpenPBR / PathTracer full-resolution intermediate buffers when transitioning into 3D Surfel GI
    // on low-VRAM adapters (< 6 GiB) to reclaim ~165-205 MB of DEVICE_LOCAL memory before allocating Surfel GI's screen targets.
    if (LowVramBudgetAdapter && !LastRenderedUsedSurfelGi && AccumulationHdrBuffer.ByteCapacity > 65536ull)
    {
        FlushAllAsyncDispatches();
        ReleaseScreenIntermediateBuffers();
    }

    // 1. Keep CWBVH8 TLAS/BLAS + Phase 7A Cluster Instance Pools live on rigid-body transforms (zero-stall deferred GPU copies!)
    const auto SyncStart = std::chrono::steady_clock::now();
    SynchronizeCompressedBvh8Accelerator(Scene, true);
    SynchronizeInstancedClusterPools(Scene, true);

    const bool UseInstancedClusterVis =
        InstancedClusterVisReady &&
        !ForceLegacyFlatVisBuffer &&
        (ClusterVisStats.TotalCandidateWorkItems > 0u) &&
        (ClusterVisPipeline != VK_NULL_HANDLE);
    const bool UseLegacyFlatVis =
        !UseInstancedClusterVis &&
        ForceLegacyFlatVisBuffer &&
        (PrimaryVisPipeline != VK_NULL_HANDLE);

    if (UseLegacyFlatVis)
    {
        // Legacy Flat VisBuffer needs active cut triangles uploaded to ShadedTriangleBuffer
        RefreshNaniteLodGeometry(Config, Camera, Scene, false);
    }

    const bool UseHardwarePrimaryVis =
        (UseInstancedClusterVis || (UseLegacyFlatVis && UploadedTriangleCount > 0u)) &&
        EnsurePrimaryVisTargets(WidthPx, HeightPx);
    ClusterVisStats.Active = UseHardwarePrimaryVis && UseInstancedClusterVis;
    const auto SyncEnd = std::chrono::steady_clock::now();
    LastViewportTiming.SceneSyncGpuMs += static_cast<float>(
        std::chrono::duration<double, std::milli>(SyncEnd - SyncStart).count());

    if (CopyToReadbackStaging)
    {
        EnsureReadbackBufferCapacity(OutputReadbackStagingBuffer, OutBytes);
        if (OutputReadbackStagingBuffer.HostAddress == nullptr)
        {
            return false;
        }
    }
    if (CopyToDisplayImage2D)
    {
        EnsureDisplayOutputImage(WidthPx, HeightPx);
        if (DisplayOutputImage2D.ImageHandle == VK_NULL_HANDLE)
        {
            return false;
        }
    }

    // 2. Acquire async frame slot + run Phase 1 split warmup BEFORE starting the main frame command buffer
    //    (prevents monolithic 8-bounce GPU submits from hitting Windows 2s WDDM TDR!)
    const bool     SyncReadbackMode = CopyToReadbackStaging || (OutDisplayRgba8 != nullptr);
    const uint32_t SlotIdx          = SyncReadbackMode ? 0u : LiveFrameCursor;
    if (!SyncReadbackMode)
    {
        LiveFrameCursor = (LiveFrameCursor + 1u) % kLiveFrameSlots;
    }
    RetireLiveFrameSlot(SlotIdx, true);
    AsyncLiveFrameSlot& ActiveSlot = LiveFrameSlots[SlotIdx];

    // Ensure CWBVH8 TLAS is live ONLY before split warmup traces hemisphere rays;
    // normal live drags record the TLAS copy inline inside Cmd with ZERO GPU queue drain!
    if (PendingTlasGpuCopy && SurfelGiPass->QueryNeedsWarmup())
    {
        VkCommandBuffer TlasCmd = BoundDevice->BeginSingleTimeCommands();
        if (TlasCmd != VK_NULL_HANDLE)
        {
            RecordPendingCwbvhTlasUpload(TlasCmd, SlotIdx);
            const uint64_t TlasTick = BoundDevice->DispatchCommandBufferAsync(TlasCmd);
            if (TlasTick != 0ull)
            {
                (void)BoundDevice->AwaitTimelineTick(TlasTick, 10000000000ull);
            }
            BoundDevice->FreeCommandBuffer(TlasCmd);
        }
    }

    const VkAccelerationStructureKHR ActiveHwRtTlas =
        HardwareRayTracingActive ? HardwareRtAccel.QueryTopLevelHandle() : VK_NULL_HANDLE;

    SurfelGiExternalBindings WarmupExt {};
    WarmupExt.HardwareRtTopLevel   = ActiveHwRtTlas;
    WarmupExt.CwbvhNodes           = CwbvhNodeBuffer.BufferHandle;
    WarmupExt.CwbvhTris            = CwbvhTriBuffer.BufferHandle;
    WarmupExt.CwbvhTriShading      = CwbvhTriShadingBuffer.BufferHandle;
    WarmupExt.CwbvhTlasNodes       = CwbvhTlasNodeBuffer.BufferHandle;
    WarmupExt.CwbvhTlasInstances   = CwbvhTlasInstanceBuffer.BufferHandle;
    WarmupExt.CwbvhTlasPrimIndices = CwbvhTlasPrimIndexBuffer.BufferHandle;
    WarmupExt.CwbvhTlasNodeCount   = UploadedCwbvhTlasNodeCount;

    if (!SurfelGiPass->PrepareSceneAndRunSplitWarmupIfNeeded(SlotIdx, Config, Camera, Scene, WarmupExt))
    {
        return false;
    }

    DispatchEncoder.SelectDescriptorRingSlot(SlotIdx);
    DispatchEncoder.ResetTransientDescriptors();
    VkCommandBuffer Cmd = BoundDevice->BeginSingleTimeCommands();
    if (Cmd == VK_NULL_HANDLE)
    {
        return false;
    }

    const VkQueryPool ActiveQueryPool = ActiveSlot.TimestampQueryPool;
    const bool        UseGpuTimers    = (ActiveQueryPool != VK_NULL_HANDLE && BoundDevice->QueryTimestampValidBits() > 0u);
    if (UseGpuTimers)
    {
        vkCmdResetQueryPool(Cmd, ActiveQueryPool, 0u, 10u);
    }

    // Phase 1 Tightened InterFrameBarrier: only synchronize graphics stages when hardware primary VisBuffer raster is active!
    {
        VkMemoryBarrier InterFrameBarrier {};
        InterFrameBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        if (UseHardwarePrimaryVis)
        {
            InterFrameBarrier.srcAccessMask =
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT |
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
            InterFrameBarrier.dstAccessMask =
                VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT |
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT |
                VK_ACCESS_INDIRECT_COMMAND_READ_BIT |
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            vkCmdPipelineBarrier(
                Cmd,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                0u, 1u, &InterFrameBarrier, 0u, nullptr, 0u, nullptr);
        }
        else
        {
            InterFrameBarrier.srcAccessMask =
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT |
                VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
            InterFrameBarrier.dstAccessMask =
                VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT |
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT |
                VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
            vkCmdPipelineBarrier(
                Cmd,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                0u, 1u, &InterFrameBarrier, 0u, nullptr, 0u, nullptr);
        }
    }

    // Initialize newly resized PrimaryVis + Hi-Z images inline (zero extra submit / zero AwaitTimelineTick!)
    RecordPrimaryVisLayoutInitIfNeeded(Cmd);

    // Flush any deferred CWBVH8 TLAS & Phase 7A Cluster Instance transform updates inline (zero queue stall!)
    RecordPendingCwbvhTlasUpload(Cmd, SlotIdx, !PendingClusterInstGpuCopy);
    RecordPendingClusterInstanceUpload(Cmd, SlotIdx);

    // 3. Optional Hardware Primary VisBuffer raster pass (Phase 7A ClusterVis or Legacy Flat)
    const OrthonormalCameraBasis Basis = ComputeCameraBasis(Camera);
    const float CamOriginTanX[4]  = { Camera.CameraOrigin.X, Camera.CameraOrigin.Y, Camera.CameraOrigin.Z, Basis.TanHalfFovX };
    const float CamRightTanY[4]   = { Basis.RightAxis.X,     Basis.RightAxis.Y,     Basis.RightAxis.Z,     Basis.TanHalfFovY };
    const float CamUpNearZ[4]     = { Basis.UpAxis.X,        Basis.UpAxis.Y,        Basis.UpAxis.Z,        std::max(0.05f, Camera.NearClipMeters) };
    const float CamForwardFarZ[4] = { Basis.ForwardAxis.X,   Basis.ForwardAxis.Y,   Basis.ForwardAxis.Z,   std::max(120.0f, Camera.FarClipMeters) };

    uint32_t VisBufferMode = 0u;
    if (UseHardwarePrimaryVis)
    {
        if (UseInstancedClusterVis)
        {
            VisBufferMode = 1u;
            const int32_t EffectiveForcedLod = (Config.NaniteForcedLodLevel >= 0)
                ? Config.NaniteForcedLodLevel
                : (Config.NaniteLodEnabled ? -1 : 0);
            const float EffectiveMaxErrPx = Config.NaniteLodEnabled
                ? std::clamp(Config.NanitePixelError, 0.05f, 32.0f)
                : 0.0f;
            RecordInstancedClusterVisTwoPhasePass(
                Cmd, SlotIdx, WidthPx, HeightPx,
                CamOriginTanX, CamRightTanY, CamUpNearZ, CamForwardFarZ,
                EffectiveForcedLod, EffectiveMaxErrPx);
        }
        else
        {
            VisBufferMode = 2u;
            RecordPrimaryVisRasterPass(
                Cmd, SlotIdx, WidthPx, HeightPx,
                CamOriginTanX, CamRightTanY, CamUpNearZ, CamForwardFarZ);
        }

        VkMemoryBarrier VisToCompute {};
        VisToCompute.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        VisToCompute.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        VisToCompute.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u, 1u, &VisToCompute, 0u, nullptr, 0u, nullptr);
    }

    // 4. Record all 6 modular Surfel GI passes (timestamps 0..6)
    SurfelGiExternalBindings Ext {};
    Ext.HardwareRtTopLevel      = ActiveHwRtTlas;
    Ext.CwbvhNodes              = CwbvhNodeBuffer.BufferHandle;
    Ext.CwbvhTris               = CwbvhTriBuffer.BufferHandle;
    Ext.CwbvhTriShading         = CwbvhTriShadingBuffer.BufferHandle;
    Ext.CwbvhTlasNodes          = CwbvhTlasNodeBuffer.BufferHandle;
    Ext.CwbvhTlasInstances      = CwbvhTlasInstanceBuffer.BufferHandle;
    Ext.CwbvhTlasPrimIndices    = CwbvhTlasPrimIndexBuffer.BufferHandle;
    Ext.CwbvhTlasNodeCount      = UploadedCwbvhTlasNodeCount;
    Ext.VisBufferMode           = VisBufferMode;
    Ext.PrimaryVisImageView     = UseHardwarePrimaryVis ? PrimaryVisImage2D.ViewHandle : VK_NULL_HANDLE;
    Ext.ClusterVertexPool       = ClusterVertexPoolBuffer.BufferHandle;
    Ext.ClusterIndexPool        = ClusterIndexPoolBuffer.BufferHandle;
    Ext.ClusterTriAttribPool    = ClusterTriAttribPoolBuffer.BufferHandle;
    Ext.ClusterHeaderPool       = ClusterHeaderPoolBuffer.BufferHandle;
    Ext.ClusterInstanceTable    = ClusterInstanceTableBuffer.BufferHandle;
    Ext.VisibleClusterDrawTable = VisibleClusterDrawBuffer.BufferHandle;
    Ext.LegacyShadedTriangles   = ShadedTriangleBuffer.BufferHandle;

    if (!SurfelGiPass->RecordSurfelGiFrame(
            Cmd, SlotIdx, Config, FrameIndex, Camera, Scene, Ext,
            UseGpuTimers ? ActiveQueryPool : VK_NULL_HANDLE, 0u))
    {
        BoundDevice->FreeCommandBuffer(Cmd);
        return false;
    }

    // 5. Copy DisplayRgba8 -> DisplayOutputImage2D (editor viewport) and/or OutputReadbackStagingBuffer (validation)
    const VkImage SrcImg = SurfelGiPass->AccessDisplayImage();
    if (SrcImg != VK_NULL_HANDLE && (CopyToDisplayImage2D || CopyToReadbackStaging))
    {
        VkImageMemoryBarrier SrcToXfer {};
        SrcToXfer.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        SrcToXfer.srcAccessMask       = VK_ACCESS_SHADER_WRITE_BIT;
        SrcToXfer.dstAccessMask       = VK_ACCESS_TRANSFER_READ_BIT;
        SrcToXfer.oldLayout           = VK_IMAGE_LAYOUT_GENERAL;
        SrcToXfer.newLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        SrcToXfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        SrcToXfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        SrcToXfer.image               = SrcImg;
        SrcToXfer.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
        vkCmdPipelineBarrier(
            Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            0u, 0u, nullptr, 0u, nullptr, 1u, &SrcToXfer);

        if (CopyToDisplayImage2D && DisplayOutputImage2D.ImageHandle != VK_NULL_HANDLE)
        {
            VkImageMemoryBarrier DstToXfer {};
            DstToXfer.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            DstToXfer.srcAccessMask       = 0u;
            DstToXfer.dstAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT;
            DstToXfer.oldLayout           = VK_IMAGE_LAYOUT_UNDEFINED;
            DstToXfer.newLayout           = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            DstToXfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            DstToXfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            DstToXfer.image               = DisplayOutputImage2D.ImageHandle;
            DstToXfer.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
            vkCmdPipelineBarrier(
                Cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                0u, 0u, nullptr, 0u, nullptr, 1u, &DstToXfer);

            VkImageCopy CopyRegion {};
            CopyRegion.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u };
            CopyRegion.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u };
            CopyRegion.extent         = { WidthPx, HeightPx, 1u };
            vkCmdCopyImage(
                Cmd,
                SrcImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                DisplayOutputImage2D.ImageHandle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                1u, &CopyRegion);

            VkImageMemoryBarrier DstToSampled {};
            DstToSampled.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            DstToSampled.srcAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT;
            DstToSampled.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT;
            DstToSampled.oldLayout           = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            DstToSampled.newLayout           = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            DstToSampled.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            DstToSampled.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            DstToSampled.image               = DisplayOutputImage2D.ImageHandle;
            DstToSampled.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
            vkCmdPipelineBarrier(
                Cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                0u, 0u, nullptr, 0u, nullptr, 1u, &DstToSampled);
        }

        if (CopyToReadbackStaging && OutputReadbackStagingBuffer.BufferHandle != VK_NULL_HANDLE)
        {
            VkBufferImageCopy ImgToBuf {};
            ImgToBuf.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u };
            ImgToBuf.imageExtent      = { WidthPx, HeightPx, 1u };
            vkCmdCopyImageToBuffer(
                Cmd, SrcImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                OutputReadbackStagingBuffer.BufferHandle, 1u, &ImgToBuf);

            VkMemoryBarrier TransferToHost {};
            TransferToHost.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
            TransferToHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            TransferToHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            vkCmdPipelineBarrier(
                Cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                0u, 1u, &TransferToHost, 0u, nullptr, 0u, nullptr);
        }

        VkImageMemoryBarrier SrcToGen {};
        SrcToGen.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        SrcToGen.srcAccessMask       = VK_ACCESS_TRANSFER_READ_BIT;
        SrcToGen.dstAccessMask       = VK_ACCESS_SHADER_WRITE_BIT;
        SrcToGen.oldLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        SrcToGen.newLayout           = VK_IMAGE_LAYOUT_GENERAL;
        SrcToGen.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        SrcToGen.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        SrcToGen.image               = SrcImg;
        SrcToGen.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
        vkCmdPipelineBarrier(
            Cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u, 0u, nullptr, 0u, nullptr, 1u, &SrcToGen);
    }

    if (UseGpuTimers)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, ActiveQueryPool, 8u);
    }

    // 6. Zero-Bubble Low-Latency Frame Pacing:
    //    Frame N was recorded into SlotIdx in parallel while Frame N-1 (PrevSlotIdx) ran on GPU.
    //    Retire PrevSlotIdx right before submitting Frame N so AT MOST ONE heavy Surfel GI compute
    //    frame occupies the WDDM queue at a time (kills Present 6-13 ms sawtooth & 2x WDDM preemption
    //    spikes while preserving 100% CPU/GPU recording overlap and harvesting 1-frame-fresh timestamps!).
    if (!SyncReadbackMode && kLiveFrameSlots > 1u)
    {
        const uint32_t PrevSlotIdx = (SlotIdx + kLiveFrameSlots - 1u) % kLiveFrameSlots;
        RetireLiveFrameSlot(PrevSlotIdx, true);
    }

    // Submit async & await when readback requested (Phase 1: immediate failure on submit error / VK_ERROR_DEVICE_LOST)
    const uint64_t SyncPoint = BoundDevice->DispatchCommandBufferAsync(Cmd);
    SurfelGiPass->NotifySubmittedTick(SyncPoint);
    if (SyncPoint == 0ull)
    {
        std::fprintf(stderr, "[VulkanWorldRenderSequence] SurfelGi DispatchCommandBufferAsync failed (%ux%u, DeviceLost=%d)\n",
                     WidthPx, HeightPx, BoundDevice->QueryDeviceLost() ? 1 : 0);
        BoundDevice->FreeCommandBuffer(Cmd);
        ActiveSlot.CommandBuffer    = VK_NULL_HANDLE;
        ActiveSlot.TimelineSignal   = 0ull;
        ActiveSlot.HasGpuTimestamps = false;
        ActiveSlot.UsedSurfelGi     = false;
        return false;
    }
    ActiveSlot.CommandBuffer    = Cmd;
    ActiveSlot.TimelineSignal   = SyncPoint;
    ActiveSlot.HasGpuTimestamps = UseGpuTimers;
    ActiveSlot.UsedSurfelGi     = true;

    if (SyncReadbackMode)
    {
        const uint64_t ReadbackTimeoutNs = QueryHardwareGpuActive() ? 60000000000ull : 180000000000ull;
        if (!BoundDevice->AwaitTimelineTick(SyncPoint, ReadbackTimeoutNs))
        {
            std::fprintf(stderr, "[VulkanWorldRenderSequence] SurfelGi AwaitTimelineTick timed out (%ux%u)\n", WidthPx, HeightPx);
            BoundDevice->FreeCommandBuffer(Cmd);
            ActiveSlot.CommandBuffer    = VK_NULL_HANDLE;
            ActiveSlot.TimelineSignal   = 0ull;
            ActiveSlot.HasGpuTimestamps = false;
            ActiveSlot.UsedSurfelGi     = false;
            return false;
        }
        RetireLiveFrameSlot(SlotIdx, false);
        if (UseHardwarePrimaryVis && UseInstancedClusterVis)
        {
            RefreshClusterVisCountersFromHost();
        }
    }

    if (CopyToReadbackStaging && OutDisplayRgba8 != nullptr)
    {
        OutDisplayRgba8->resize(static_cast<std::size_t>(OutBytes));
        std::memcpy(OutDisplayRgba8->data(), OutputReadbackStagingBuffer.HostAddress, static_cast<std::size_t>(OutBytes));
    }

    const auto EndClock = std::chrono::steady_clock::now();
    const float TotalDispatchMs = static_cast<float>(
        std::chrono::duration<double, std::milli>(EndClock - StartClock).count());

    LastViewportTiming.RenderWidthPx       = WidthPx;
    LastViewportTiming.RenderHeightPx      = HeightPx;
    LastViewportTiming.EngineMode          = static_cast<uint32_t>(Config.Engine);
    LastViewportTiming.ShadowAlgorithm     = static_cast<uint32_t>(Config.ShadowAlgorithm);
    LastViewportTiming.QualityTier         = Config.QualityTier;
    LastViewportTiming.HardwareGpuActive   = QueryHardwareGpuActive();
    LastViewportTiming.WorldDispatched     = true;
    LastViewportTiming.AdapterName         = std::string(QueryAdapterTitle());
    const float LocalSyncMs = std::max(0.0f, LastViewportTiming.SceneSyncGpuMs - PriorSceneSyncMs);
    LastViewportTiming.GpuHostSubmitWaitMs = SyncReadbackMode
        ? std::max(0.0f, TotalDispatchMs - LastViewportTiming.GpuTotalPassMs - LocalSyncMs)
        : std::max(0.0f, TotalDispatchMs - LocalSyncMs);
    LastRenderedPickWidthPx  = WidthPx;
    LastRenderedPickHeightPx = HeightPx;
    LastRenderedUsedSurfelGi = true;
    LastDispatchMilliseconds = TotalDispatchMs;
    ++FrameSequenceIndex;
    return true;
}

bool VulkanWorldRenderSequence::PickObjectAtPixel(
    uint32_t                             PixelX,
    uint32_t                             PixelY,
    GpuViewportPickResult&               OutResult,
    const std::function<bool(uint32_t)>& IsSelectableInstance)
{
    OutResult = {};
    if (BoundDevice == nullptr || LastRenderedPickWidthPx == 0u || LastRenderedPickHeightPx == 0u)
    {
        return false;
    }

    // Ensure the latest rendered frame's G-buffer writes have completed before copying the 5x5 pick patch
    const uint64_t LatestSig = QueryLatestSubmittedTimelineSignal();
    if (LatestSig > 0ull)
    {
        (void)BoundDevice->AwaitTimelineTick(LatestSig, 10000000000ull);
    }

    if (LastRenderedUsedSurfelGi)
    {
        if (SurfelGiPass && SurfelGiPass->Ready())
        {
            return SurfelGiPass->PickObjectAtPixel(PixelX, PixelY, OutResult, IsSelectableInstance);
        }
        return false;
    }

    if (!HasValidRadiometricPickGBuf ||
        GBufNormAoBuffer.BufferHandle == VK_NULL_HANDLE ||
        GBufDirectBaseBuffer.BufferHandle == VK_NULL_HANDLE ||
        GBufPosMaskBuffer.BufferHandle == VK_NULL_HANDLE)
    {
        return false;
    }

    const auto StartClock = std::chrono::steady_clock::now();

    // Persistent 2 KB host-visible readback buffer (25 pixels * 16 B * 3 buffers = 1200 B)
    constexpr uint64_t kPickBufBytes = 2048ull;
    if (PickReadbackBuffer.BufferHandle == VK_NULL_HANDLE || PickReadbackBuffer.HostAddress == nullptr)
    {
        PickReadbackBuffer = BoundDevice->AllocateBuffer(
            kPickBufBytes,
            VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        if (PickReadbackBuffer.BufferHandle == VK_NULL_HANDLE || PickReadbackBuffer.HostAddress == nullptr)
        {
            return false;
        }
    }

    const uint32_t WidthPx  = LastRenderedPickWidthPx;
    const uint32_t HeightPx = LastRenderedPickHeightPx;
    const uint32_t ClampedX = std::min(PixelX, WidthPx - 1u);
    const uint32_t ClampedY = std::min(PixelY, HeightPx - 1u);
    const int32_t  MinX     = std::max(0, static_cast<int32_t>(ClampedX) - 2);
    const int32_t  MinY     = std::max(0, static_cast<int32_t>(ClampedY) - 2);
    const int32_t  MaxX     = std::min(static_cast<int32_t>(WidthPx) - 1, static_cast<int32_t>(ClampedX) + 2);
    const int32_t  MaxY     = std::min(static_cast<int32_t>(HeightPx) - 1, static_cast<int32_t>(ClampedY) + 2);
    const uint32_t PatchW   = static_cast<uint32_t>(MaxX - MinX + 1);
    const uint32_t PatchH   = static_cast<uint32_t>(MaxY - MinY + 1);
    const uint64_t PlaneB   = static_cast<uint64_t>(PatchW) * PatchH * 16ull;

    VkCommandBuffer Cmd = BoundDevice->BeginSingleTimeCommands();
    if (Cmd == VK_NULL_HANDLE)
    {
        return false;
    }

    VkMemoryBarrier PreBarrier {};
    PreBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    PreBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    PreBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        0u, 1u, &PreBarrier, 0u, nullptr, 0u, nullptr);

    std::array<VkBufferCopy, 5u> NormCopies {};
    std::array<VkBufferCopy, 5u> DepCopies  {};
    std::array<VkBufferCopy, 5u> PosCopies  {};
    const uint64_t RowBytes = static_cast<uint64_t>(PatchW) * 16ull;
    for (uint32_t Row = 0u; Row < PatchH; ++Row)
    {
        const uint64_t SrcOff = (static_cast<uint64_t>(MinY + static_cast<int32_t>(Row)) * WidthPx +
                                 static_cast<uint64_t>(MinX)) * 16ull;
        const uint64_t DstOff = static_cast<uint64_t>(Row) * RowBytes;
        NormCopies[Row] = { SrcOff, DstOff,                RowBytes };
        DepCopies[Row]  = { SrcOff, PlaneB + DstOff,       RowBytes };
        PosCopies[Row]  = { SrcOff, PlaneB * 2ull + DstOff, RowBytes };
    }
    vkCmdCopyBuffer(Cmd, GBufNormAoBuffer.BufferHandle,     PickReadbackBuffer.BufferHandle, PatchH, NormCopies.data());
    vkCmdCopyBuffer(Cmd, GBufDirectBaseBuffer.BufferHandle, PickReadbackBuffer.BufferHandle, PatchH, DepCopies.data());
    vkCmdCopyBuffer(Cmd, GBufPosMaskBuffer.BufferHandle,    PickReadbackBuffer.BufferHandle, PatchH, PosCopies.data());

    VkMemoryBarrier HostBarrier {};
    HostBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    HostBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    HostBarrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_HOST_BIT,
        0u, 1u, &HostBarrier, 0u, nullptr, 0u, nullptr);

    const uint64_t Tick = BoundDevice->DispatchCommandBufferAsync(Cmd);
    const bool Ok = (Tick != 0ull) && BoundDevice->AwaitTimelineTick(Tick, 10000000000ull);
    BoundDevice->FreeCommandBuffer(Cmd);
    if (!Ok)
    {
        return false;
    }

    const auto* BaseBytes   = static_cast<const uint8_t*>(PickReadbackBuffer.HostAddress);
    const auto* NormSamples = reinterpret_cast<const float*>(BaseBytes);
    const auto* DepSamples  = reinterpret_cast<const float*>(BaseBytes + PlaneB);
    const auto* PosSamples  = reinterpret_cast<const float*>(BaseBytes + PlaneB * 2ull);

    auto DecodeSample = [&](uint32_t LocalX, uint32_t LocalY, uint32_t& OutInst, float& OutDep, float OutPos[3]) -> bool
    {
        const uint32_t Idx = LocalY * PatchW + LocalX;
        const float Dep = DepSamples[Idx * 4u + 3u];
        if (!(Dep > 0.0f && Dep < 50000.0f))
        {
            return false;
        }
        uint32_t PackedBits = 0u;
        std::memcpy(&PackedBits, &NormSamples[Idx * 4u + 3u], sizeof(uint32_t));
        if ((PackedBits & 0xFF800000u) != 0x3F800000u)
        {
            return false;
        }
        const uint32_t InstPlus1 = PackedBits & 0x007FFFFFu;
        if (InstPlus1 == 0u)
        {
            return false;
        }
        OutInst   = InstPlus1 - 1u;
        OutDep    = Dep;
        OutPos[0] = PosSamples[Idx * 4u + 0u];
        OutPos[1] = PosSamples[Idx * 4u + 1u];
        OutPos[2] = PosSamples[Idx * 4u + 2u];
        return true;
    };

    const uint32_t CenterLX = static_cast<uint32_t>(static_cast<int32_t>(ClampedX) - MinX);
    const uint32_t CenterLY = static_cast<uint32_t>(static_cast<int32_t>(ClampedY) - MinY);
    const auto IsSelectable = [&](uint32_t InstIdx) -> bool
    {
        return !IsSelectableInstance || IsSelectableInstance(InstIdx);
    };

    OutResult.Valid         = true;
    OutResult.SampledPixelX = ClampedX;
    OutResult.SampledPixelY = ClampedY;

    uint32_t CenterInst = UINT32_MAX;
    float    CenterDep  = 1.0e6f;
    float    CenterPos[3] {};
    const bool CenterHit = DecodeSample(CenterLX, CenterLY, CenterInst, CenterDep, CenterPos);

    if (CenterHit && IsSelectable(CenterInst))
    {
        OutResult.Hit                  = true;
        OutResult.UsedNeighborhoodPick = false;
        OutResult.ClusterInstanceIndex = CenterInst;
        OutResult.DepthMeters          = CenterDep;
        OutResult.WorldHitX            = CenterPos[0];
        OutResult.WorldHitY            = CenterPos[1];
        OutResult.WorldHitZ            = CenterPos[2];
    }
    else
    {
        int32_t  BestDistSq = 1000000;
        float    BestDepth  = 1.0e9f;
        uint32_t BestInst   = UINT32_MAX;
        float    BestPos[3] {};
        uint32_t BestPxX    = ClampedX;
        uint32_t BestPxY    = ClampedY;

        for (uint32_t Ly = 0u; Ly < PatchH; ++Ly)
        {
            for (uint32_t Lx = 0u; Lx < PatchW; ++Lx)
            {
                if (Lx == CenterLX && Ly == CenterLY) continue;
                uint32_t InstIdx = UINT32_MAX;
                float    Dep     = 1.0e6f;
                float    Pos[3] {};
                if (!DecodeSample(Lx, Ly, InstIdx, Dep, Pos) || !IsSelectable(InstIdx))
                {
                    continue;
                }
                const int32_t Dx = static_cast<int32_t>(Lx) - static_cast<int32_t>(CenterLX);
                const int32_t Dy = static_cast<int32_t>(Ly) - static_cast<int32_t>(CenterLY);
                const int32_t D2 = Dx * Dx + Dy * Dy;
                if (D2 < BestDistSq || (D2 == BestDistSq && Dep < BestDepth))
                {
                    BestDistSq = D2;
                    BestDepth  = Dep;
                    BestInst   = InstIdx;
                    BestPos[0] = Pos[0];
                    BestPos[1] = Pos[1];
                    BestPos[2] = Pos[2];
                    BestPxX    = static_cast<uint32_t>(MinX + static_cast<int32_t>(Lx));
                    BestPxY    = static_cast<uint32_t>(MinY + static_cast<int32_t>(Ly));
                }
            }
        }

        if (BestInst != UINT32_MAX)
        {
            OutResult.Hit                  = true;
            OutResult.UsedNeighborhoodPick = true;
            OutResult.ClusterInstanceIndex = BestInst;
            OutResult.DepthMeters          = BestDepth;
            OutResult.WorldHitX            = BestPos[0];
            OutResult.WorldHitY            = BestPos[1];
            OutResult.WorldHitZ            = BestPos[2];
            OutResult.SampledPixelX        = BestPxX;
            OutResult.SampledPixelY        = BestPxY;
        }
        else if (CenterHit && !IsSelectableInstance)
        {
            OutResult.Hit                  = true;
            OutResult.ClusterInstanceIndex = CenterInst;
            OutResult.DepthMeters          = CenterDep;
            OutResult.WorldHitX            = CenterPos[0];
            OutResult.WorldHitY            = CenterPos[1];
            OutResult.WorldHitZ            = CenterPos[2];
        }
    }

    const auto EndClock = std::chrono::steady_clock::now();
    OutResult.ReadbackMs = static_cast<float>(
        std::chrono::duration<double, std::milli>(EndClock - StartClock).count());
    return true;
}

} // namespace Frontier::GeometricRaster
