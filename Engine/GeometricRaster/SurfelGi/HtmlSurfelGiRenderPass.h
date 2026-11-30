/*============================================================================================================================================
                                                        HTMLSURFELGIRENDERPASS.H
============================================================================================================================================*/
// 6-Pass Native Vulkan 3D Surfel GI Pipeline (1:1 port of AutoSpace HTML/WebGPU WebGpuSurfelGiEngine.js):
//   Pass 1  : SurfelVisibilityGBuffer  (CWBVH8 / Phase 7A ClusterVis / LegacyFlat GpuShadedTriangle96)
//   Pass 2a : SurfelLodTransfer        (LOD split/merge SH1 radiance inheritance)
//   Pass 2b : SurfelRadiosityIntegrate (1/4 staggered multi-bounce SH1 + coplanar diffusion; skipped when Frozen -> 0 ms!)
//   Pass 3  : EmissiveDirectShadow     (AreaQuad/IES/Sun/Point Karis GGX + 2-ray STBN blue-noise CWBVH8 shadow trace)
//   Pass 4  : BlockerPenumbraFilter    (5x5 coplanar edge-stopping penumbra filter + clip-W temporal reprojection)
//   Pass 5+6: SurfelGiSpecularResolve  (3D Surfel SH1 gather + CWBVH8 contact AO + CWBVH8 reflections + 9 modes + AgX)

#pragma once

#include "Engine/Components/Diagnostics/ViewportTimingTelemetry.h"
#include "Engine/GeometricRaster/Compute/ComputeDispatchEncoder.h"
#include "Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.h"
#include "Engine/GeometricRaster/SurfelGi/ToroidalSurfelClipmap.h"
#include "Engine/GeometricRaster/SurfelGi/UnifiedLuminairePacker.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Frontier::GeometricRaster
{

struct alignas(16) GpuSurfelGiFrameUniforms
{
    float    CamOriginTanX[4]      {};
    float    CamRightTanY[4]       {};
    float    CamUpNearZ[4]         {};
    float    CamForwardFarZ[4]     {};
    float    PrevCamOriginTanX[4]  {};
    float    PrevCamRightTanY[4]   {};
    float    PrevCamUpNearZ[4]     {};
    float    PrevCamForwardFarZ[4] {};
    uint32_t ViewportAndFrame[4]   {};
    uint32_t SceneMeta[4]          {};
    uint32_t GridAndVisMeta[4]     {};
    float    SkyTopAndExposure[4]  {};
    float    SkyGroundAndFlags[4]  {};
    float    QualityKnobs[4]       {};
    float    GiTraceKnobs[4]       {};
    float    ClipmapMeta[4]        {};
    float    PostProcessParams[4]  {};
    int32_t  ClipmapOrigin[6][4]   {};
    float    HiZGtaoParams[4]         {};
    uint32_t DebugAndGtaoMeta[4]      {};
    uint32_t SelectionOutlineMeta[4]  {};
    float    SelectionOutlineColor[4] {};
};
static_assert(sizeof(GpuSurfelGiFrameUniforms) == 432u, "GpuSurfelGiFrameUniforms must be 432 bytes.");
static_assert(offsetof(GpuSurfelGiFrameUniforms, QualityKnobs) == 208u, "QualityKnobs offset mismatch.");
static_assert(offsetof(GpuSurfelGiFrameUniforms, ClipmapOrigin) == 272u, "ClipmapOrigin offset mismatch.");
static_assert(offsetof(GpuSurfelGiFrameUniforms, HiZGtaoParams) == 368u, "HiZGtaoParams offset mismatch.");
static_assert(offsetof(GpuSurfelGiFrameUniforms, DebugAndGtaoMeta) == 384u, "DebugAndGtaoMeta offset mismatch.");
static_assert(offsetof(GpuSurfelGiFrameUniforms, SelectionOutlineMeta) == 400u, "SelectionOutlineMeta offset mismatch.");

struct alignas(16) GpuSurfelMaterial80
{
    float AlbedoRoughness[4]     {};
    float MetalCoatSpecIor[4]    {};
    float EmissiveRadiancePad[4] {};
    float TransmissionFlags[4]   {};
    float ReservedPad[4]         {};
};
static_assert(sizeof(GpuSurfelMaterial80) == 80u, "GpuSurfelMaterial80 must be 80 bytes.");

struct alignas(16) GpuSurfelInstanceMotion32
{
    float CurrTransAndYaw[4] {};
    float PrevTransAndYaw[4] {};
};
static_assert(sizeof(GpuSurfelInstanceMotion32) == 32u, "GpuSurfelInstanceMotion32 must be 32 bytes.");

struct SurfelGiExternalBindings
{
    VkBuffer    CwbvhNodes              = VK_NULL_HANDLE;
    VkBuffer    CwbvhTris               = VK_NULL_HANDLE;
    VkBuffer    CwbvhTriShading         = VK_NULL_HANDLE;
    VkBuffer    CwbvhTlasNodes          = VK_NULL_HANDLE;
    VkBuffer    CwbvhTlasInstances      = VK_NULL_HANDLE;
    VkBuffer    CwbvhTlasPrimIndices    = VK_NULL_HANDLE;
    uint32_t    CwbvhTlasNodeCount      = 0u;

    // Optional hardware primary VisBuffer (VisBufferMode: 0=CWBVH8, 1=Phase7A, 2=LegacyFlat)
    uint32_t    VisBufferMode           = 0u;
    VkImageView PrimaryVisImageView     = VK_NULL_HANDLE;
    VkBuffer    ClusterVertexPool       = VK_NULL_HANDLE;
    VkBuffer    ClusterIndexPool        = VK_NULL_HANDLE;
    VkBuffer    ClusterTriAttribPool    = VK_NULL_HANDLE;
    VkBuffer    ClusterHeaderPool       = VK_NULL_HANDLE;
    VkBuffer    ClusterInstanceTable    = VK_NULL_HANDLE;
    VkBuffer    VisibleClusterDrawTable = VK_NULL_HANDLE;
    VkBuffer    LegacyShadedTriangles   = VK_NULL_HANDLE;

    // Destination image (RGBA8_UNORM, GENERAL layout) to receive final tonemapped frame (or internal DisplayRgba8 if VK_NULL_HANDLE)
    VkImage     ExternalOutputImage     = VK_NULL_HANDLE;
    VkImageView ExternalOutputView      = VK_NULL_HANDLE;
};

class HtmlSurfelGiRenderPass
{
public:
    HtmlSurfelGiRenderPass() = default;
    ~HtmlSurfelGiRenderPass();

    HtmlSurfelGiRenderPass(const HtmlSurfelGiRenderPass&)            = delete;
    HtmlSurfelGiRenderPass& operator=(const HtmlSurfelGiRenderPass&) = delete;

    [[nodiscard]] bool Initialize(
        VulkanInterchange*           Device,
        const std::filesystem::path& ShaderDir,
        std::function<void()>        EventPumpCallback = {});
    void               Teardown() noexcept;
    [[nodiscard]] bool Ready() const noexcept { return Initialized; }

    void ResetTemporalHistory() noexcept;

    // Records all 6 Surfel GI passes (+ staging copies & timestamps) into Cmd.
    // Returns false on allocation/dispatch error.
    [[nodiscard]] bool RecordSurfelGiFrame(
        VkCommandBuffer                 Cmd,
        uint32_t                        FrameSlot,
        const WorldRenderConfiguration& Config,
        uint32_t                        CallerFrameIndex,
        const PerspectiveCameraBasis&   Camera,
        const WorldSceneSpecification&  Scene,
        const SurfelGiExternalBindings& Ext,
        VkQueryPool                     TimestampPool,
        uint32_t                        TimestampBaseSlot);

    void PopulateTimingFromTimestamps(
        const uint64_t*          Timestamps,
        uint32_t                 SlotCount,
        float                    TimestampPeriodNs,
        ViewportTimingBreakdown& OutTiming) const noexcept;

    [[nodiscard]] VkImage  AccessDisplayImage() const noexcept { return DisplayRgba8.ImageHandle; }
    [[nodiscard]] uint32_t QueryResidentSurfelCount() const noexcept { return Field.QueryResidentCount(); }
    [[nodiscard]] uint32_t QueryHighWaterSurfelCount() const noexcept { return Field.QueryHighWater(); }
    [[nodiscard]] uint32_t QueryActiveLuminaireCount() const noexcept { return UploadedLumCount; }
    [[nodiscard]] bool     WasPass2bFrozenLastFrame() const noexcept { return LastFrameRadiosityFrozen; }
    [[nodiscard]] bool     QueryHasPendingSettleFrames() const noexcept { return LightBurstFramesRemaining > 0u; }
    [[nodiscard]] uint32_t QueryBakedLodCacheHits() const noexcept { return BakedLodCacheHits; }
    [[nodiscard]] uint32_t QueryBakedLodCacheMisses() const noexcept { return BakedLodCacheMisses; }

    // On-click 5x5 GPU Object-ID + Linear-Depth readback directly from Pass 1 G-Buffer (0.000 ms steady-state cost)
    [[nodiscard]] bool PickObjectAtPixel(
        uint32_t                              PixelX,
        uint32_t                              PixelY,
        GpuViewportPickResult&                OutResult,
        const std::function<bool(uint32_t)>&  IsSelectableInstance = {});

private:
    static constexpr uint32_t kUboSliceStrideB     = 512u;
    static constexpr uint32_t kMaxUboSlicesPerSlot = 24u;
    static constexpr uint32_t kStagingRingSlots    = 2u;
    static constexpr uint64_t kStagingRingBytes    = 24ull * 1024ull * 1024ull;

    void ReleaseViewportImages() noexcept;
    [[nodiscard]] bool EnsureViewportImages(uint32_t WidthPx, uint32_t HeightPx);
    [[nodiscard]] bool EnsureDeviceBuffer(DeviceBufferResource& Buf, uint64_t MinBytes, VkBufferUsageFlags Usage);
    void StageCopyToDevice(VkCommandBuffer Cmd, uint32_t RingSlot, VkBuffer Dst, uint64_t DstOffset, const void* Src, uint64_t Bytes);
    void RebuildSceneFieldIfNeeded(const WorldSceneSpecification& Scene, float BaseSpacingM, bool& OutRebuilt);
    void UploadMaterialsAndLuminairesIfNeeded(
        VkCommandBuffer Cmd, uint32_t RingSlot, const WorldSceneSpecification& Scene, bool Force,
        bool& OutLightsChanged, bool& OutLumTopologyChanged);

    VulkanInterchange*     BoundDevice      = nullptr;
    ComputeDispatchEncoder ComputeEncoder   {};
    bool                   Initialized      = false;

    // 9 lean standalone compute pipelines (7 Surfel GI w/ 2-pass ReSTIR-DI + 2 Hi-Z GTAO)
    uint32_t ProgVisibilityGBuffer  = UINT32_MAX;
    uint32_t ProgLodTransfer        = UINT32_MAX;
    uint32_t ProgRadiosityIntegrate = UINT32_MAX;
    uint32_t ProgDirectShadow       = UINT32_MAX;
    uint32_t ProgRestirSpatial      = UINT32_MAX;
    uint32_t ProgPenumbraFilter     = UINT32_MAX;
    uint32_t ProgDepthPyramid       = UINT32_MAX;
    uint32_t ProgHiZGtao            = UINT32_MAX;
    uint32_t ProgGlossyReflections  = UINT32_MAX; // P3: Half-Res RIS Glossy Reflections
    uint32_t ProgSpecularDenoise    = UINT32_MAX; // P3: Full-Res Blue-Noise BRDF Filter + Bilateral Cleanup
    uint32_t ProgSpecularResolve    = UINT32_MAX;

    // Persistent DEVICE_LOCAL Surfel GI VRAM pools
    DeviceBufferResource SurfelGeomBuffer           {}; // Capacity * 48 B
    DeviceBufferResource SurfelGridBuffer           {}; // Header + CSR segments
    DeviceBufferResource SurfelIrrBufferA           {}; // Capacity * 64 B
    DeviceBufferResource SurfelIrrBufferB           {}; // Capacity * 64 B
    DeviceBufferResource SurfelMsmeBuffer           {}; // Capacity * 32 B (P1: per-surfel MSME state + variance)
    DeviceBufferResource SurfelDepthAtlasBuffer     {}; // Capacity * 256 B (P2: 4x4 MSM4 radial depth atlas per surfel)
    DeviceBufferResource SurfelGuideAtlasBuffer     {}; // Capacity * 144 B (P2: 6x6 guided hemisphere sampling weights)
    DeviceBufferResource SurfelTransferBuffer       {}; // Transfer records (20 u32 each)
    DeviceBufferResource SurfelMaterialBuffer       {}; // MatCount * 80 B
    DeviceBufferResource SurfelLuminaireBuffer      {}; // LumCount * 64 B
    DeviceBufferResource SurfelIesBuffer            {}; // IesCount * 4096 * 4 B
    DeviceBufferResource SurfelBlueNoiseBuffer      {}; // 16 KB STBN
    DeviceBufferResource SurfelInstanceMotionBuffer {}; // InstCount * 32 B
    DeviceBufferResource DummyZeroBuffer            {}; // 256 B fallback for unbound optional slots

    // Per-slot UBO ring + 24 MB staging ring
    std::array<DeviceBufferResource, kStagingRingSlots> UboRingBuffers     {};
    std::array<DeviceBufferResource, kStagingRingSlots> StagingRingBuffers {};
    std::array<uint64_t,             kStagingRingSlots> StagingCursor      {};
    bool BlueNoiseUploaded = false;

    // 15 Viewport DEVICE_LOCAL 2D Images
    uint32_t ViewportWidth  = 0u;
    uint32_t ViewportHeight = 0u;
    bool     ViewportImagesNeedInitTransition = true;
    DeviceImageResource GBufPosMat    {}; // RGBA32_SFLOAT
    DeviceImageResource GBufNormDepA  {}; // RGBA32_SFLOAT
    DeviceImageResource GBufNormDepB  {}; // RGBA32_SFLOAT
    DeviceImageResource GBufGeomNorm  {}; // RGBA16_SFLOAT
    DeviceImageResource RestirResA0   {}; // RGBA32_UINT (LumIdx, W, M, Xi)
    DeviceImageResource RestirResB0   {}; // RGBA32_UINT
    DeviceImageResource RestirResA1   {}; // RGBA16_SFLOAT (TargetPdf, PenumbraW, UnoccLuma, HitFlag)
    DeviceImageResource RestirResB1   {}; // RGBA16_SFLOAT
    DeviceImageResource RawDiff       {}; // RGBA16_SFLOAT
    DeviceImageResource RawSpec       {}; // RGBA16_SFLOAT
    DeviceImageResource HistDiffA     {}; // RGBA16_SFLOAT
    DeviceImageResource HistDiffB     {}; // RGBA16_SFLOAT
    DeviceImageResource HistSpecA     {}; // RGBA16_SFLOAT
    DeviceImageResource HistSpecB     {}; // RGBA16_SFLOAT
    DeviceImageResource HistGiA       {}; // RGBA16_SFLOAT
    DeviceImageResource HistGiB       {}; // RGBA16_SFLOAT
    DeviceImageResource HistReflA     {}; // RGBA16_SFLOAT
    DeviceImageResource HistReflB     {}; // RGBA16_SFLOAT
    DeviceImageResource DisplayRgba8  {}; // RGBA8_UNORM
    DeviceImageResource DummyVisUint  {}; // 1x1 R32_UINT fallback for VisBufferMode == 0
    DeviceImageResource HiZDepthPyramid {}; // R32_SFLOAT linear view-Z pyramid (up to 5 mips)
    std::array<VkImageView, 5u> HiZDepthMipViews {};
    uint32_t            HiZDepthMipCount = 0u;
    DeviceImageResource GtaoBentVis     {}; // RGBA16_SFLOAT (WorldBentNormal.xyz, AoVisibility)
    DeviceImageResource HalfReflRadDist {}; // P3: Half-Res RGBA16_SFLOAT (RIS ReflRadiance.rgb, HitDistance)
    DeviceImageResource HalfReflMeta    {}; // P3: Half-Res RGBA16_SFLOAT (SubIdx, EffRough, BrdfPdf, MatSlot)
    DeviceImageResource FilteredRefl    {}; // P3: Full-Res RGBA16_SFLOAT (Bilateral-Cleaned Refl.rgb, HitDistance)

    // CPU Surfel Forest Cache & Toroidal Clipmap Field
    struct CachedPyramidForest
    {
        float                                  SpacingM    = 0.0f;
        uint16_t                               DefaultMat  = 0u;
        std::shared_ptr<const SurfelLodForest> Forest      {};
        float                                  LocalMin[3] { -0.5f, -0.5f, -0.5f };
        float                                  LocalMax[3] {  0.5f,  0.5f,  0.5f };
    };
    std::unordered_map<const SpatialAcceleration::ClusterPyramid*, CachedPyramidForest> PyramidForestCache {};
    AdaptiveSurfelField Field {};

    // Frame / ping-pong / signature tracking
    uint64_t CachedSceneTopologySig   = 0ull;
    uint64_t CachedMaterialSig        = 0ull;
    uint64_t CachedLuminaireSig       = 0ull;
    uint64_t CachedLumTopologySig     = 0ull;
    float    CachedTotalLumFlux       = -1.0f;
    float    CachedBaseSpacingM       = 0.24f;
    uint32_t UploadedMatCount         = 1u;
    uint32_t UploadedLumCount         = 0u;
    uint32_t UploadedIesCount         = 0u;
    uint32_t UploadedInstCount        = 1u;
    std::array<int32_t, kSurfelClipmapLevels * 4u> ActiveClipmapOrigins {};

    uint32_t SurfelIrrLatestIsB        = 0u;
    uint32_t ScreenHistPing            = 0u;
    uint32_t InternalFrameCounter      = 0u;
    uint32_t LightBurstFramesRemaining = 0u;
    bool     NeedsWarmup               = true;
    bool     HasPrevFrameHistory       = false;
    bool     LastFrameRadiosityFrozen  = false;

    float    PrevCamOriginTanX[4]     {};
    float    PrevCamRightTanY[4]      {};
    float    PrevCamUpNearZ[4]        {};
    float    PrevCamForwardFarZ[4]    {};
    uint32_t LastCallerFrameIndex     = UINT32_MAX;
    uint32_t LastLiveFrameIdx         = 0u;
    bool     LastUsedHistPrev         = false;
    uint32_t LastRenderMode           = 0u;
    uint32_t LastDebugChannel         = 0u;
    uint32_t LastSelectedInstanceIdx  = UINT32_MAX;
    uint32_t LastWrittenNormDepPing   = 0u;
    bool     HasValidPickGBuffer      = false;
    bool     LastFrameHiZGtaoActive   = false;
    uint32_t BakedLodCacheHits        = 0u;
    uint32_t BakedLodCacheMisses      = 0u;
    DeviceBufferResource PickReadbackBuffer {}; // Tiny 2 KB host-visible buffer for 5x5 click readback
    std::vector<SurfelInstancePose>       PrevInstancePoses {};
    std::vector<SurfelInstancePose>       ScratchCurrPoses  {};
    std::vector<GpuSurfelInstanceMotion32> ScratchMotionRecs {};
};

} // namespace Frontier::GeometricRaster
