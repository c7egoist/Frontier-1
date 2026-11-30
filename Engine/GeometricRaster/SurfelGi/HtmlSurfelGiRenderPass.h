/*============================================================================================================================================
                                                        HTMLSURFELGIRENDERPASS.H
============================================================================================================================================*/
// Modular Native Vulkan 3D Surfel GI Pipeline (Phase 1 WDDM/VRAM Hardened + Phase 2 GPU-Driven Indirect Execution):
//   Pass 1  : SurfelVisibilityGBuffer  (CWBVH8 / Phase 7A ClusterVis / LegacyFlat GpuShadedTriangle96)
//   Pass 2a : SurfelLodTransfer        (LOD split/merge SH1 radiance inheritance)
//   Pass 2b : SurfelActiveCompact -> SurfelActiveFinalize -> Indirect Coherent Std/Hi SurfelRadiosityIntegrate -> SurfelRadiosityCommit
//   Pass 3  : Single-Pass Exact Top-4 (<=6 lights / Exact mode) OR 2-Pass ReSTIR-DI (16x16 LDS Tile-Coherent 4-Tap Reciprocal Spatial)
//   Pass 4  : BlockerPenumbraFilter    (5x5 coplanar edge-stopping penumbra filter + clip-W temporal reprojection)
//   Pass 4a : SurfelDepthPyramid + SurfelHiZGtao (5-mip view-Z pyramid + horizon AO & world bent normals)
//   Pass 4b : SurfelTileClassify + SurfelTileFinalize (8x8 tile classifier, sky fast-write, indirect matte/complex/glossy queues)
//   Pass 4c/d: Indirect Glossy-Only SurfelGlossyReflections + SurfelSpecularDenoise (with lazy half-res VRAM allocation)
//   Pass 5+6: Indirect Lean BVH-Free SurfelGiMatteResolve + Complex-Only SurfelGiSpecularResolve -> AgX Studio Neutral RGBA8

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
    [[nodiscard]] bool QueryNeedsWarmup() const noexcept { return NeedsWarmup; }

    void ResetTemporalHistory() noexcept;

    // Phase 1 WDDM TDR Protection: executes scene sync + split 1-sweep-per-submit radiosity warmup
    // BEFORE the main frame command buffer begins, eliminating monolithic 8-sweep >2s GPU submits!
    [[nodiscard]] bool PrepareSceneAndRunSplitWarmupIfNeeded(
        uint32_t                        FrameSlot,
        const WorldRenderConfiguration& Config,
        const PerspectiveCameraBasis&   Camera,
        const WorldSceneSpecification&  Scene,
        const SurfelGiExternalBindings& Ext);

    // Records all Surfel GI passes (+ staging copies & timestamps) into Cmd.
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

    // Stamps any transient overflow staging buffers referenced by the just-submitted frame Cmd with its timeline tick
    void NotifySubmittedTick(uint64_t SubmittedTimelineTick) noexcept;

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
    [[nodiscard]] bool     WasSinglePassExactDirectLastFrame() const noexcept { return LastFrameUsedExactDirect; }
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

    struct RetiredBufferEntry
    {
        DeviceBufferResource Buffer           {};
        uint64_t             SafeTimelineTick = 0ull;
    };

    struct RetiredImagePoolEntry
    {
        std::vector<VkImageView>            ExtraViews       {};
        std::vector<DeviceImageResource>    Images           {};
        PooledMemoryPool                    MemoryPool       {};
        uint64_t                            SafeTimelineTick = 0ull;
    };

    void RetireViewportImagesDeferred(uint64_t SafeTick) noexcept;
    void RetireLazyHalfReflPoolDeferred(uint64_t SafeTick) noexcept;
    void RetireLazyRestirPoolDeferred(uint64_t SafeTick) noexcept;
    void ReapRetiredResources(bool ForceWaitAll) noexcept;

    [[nodiscard]] bool EnsureViewportImages(uint32_t WidthPx, uint32_t HeightPx, bool NeedHalfReflPool, bool NeedRestirPool);
    [[nodiscard]] bool EnsureLazyHalfReflPool(uint32_t WidthPx, uint32_t HeightPx);
    [[nodiscard]] bool EnsureLazyRestirPool(uint32_t WidthPx, uint32_t HeightPx);
    [[nodiscard]] bool EnsureDeviceBuffer(DeviceBufferResource& Buf, uint64_t MinBytes, VkBufferUsageFlags Usage);
    void StageCopyToDevice(VkCommandBuffer Cmd, uint32_t RingSlot, VkBuffer Dst, uint64_t DstOffset, const void* Src, uint64_t Bytes);
    void ClearPersistentSurfelStateIfNeeded(VkCommandBuffer Cmd) noexcept;
    [[nodiscard]] bool RecordRadiositySweepIndirect(
        VkCommandBuffer                 Cmd,
        VkBuffer                        UboBuf,
        uint64_t                        UboOff,
        uint32_t                        HighWater,
        const SurfelGiExternalBindings& Ext);

    void RebuildSceneFieldIfNeeded(const WorldSceneSpecification& Scene, float BaseSpacingM, bool& OutRebuilt);
    void UploadMaterialsAndLuminairesIfNeeded(
        VkCommandBuffer Cmd, uint32_t RingSlot, const WorldSceneSpecification& Scene, bool Force,
        bool& OutLightsChanged, bool& OutLumTopologyChanged);

    VulkanInterchange*     BoundDevice      = nullptr;
    ComputeDispatchEncoder ComputeEncoder   {};
    bool                   Initialized      = false;

    // Modular standalone compute pipelines (core + Phase 2 indirect compaction / tile classification / exact direct)
    uint32_t ProgVisibilityGBuffer  = UINT32_MAX;
    uint32_t ProgLodTransfer        = UINT32_MAX;
    uint32_t ProgActiveCompact      = UINT32_MAX; // Phase 2.1: Active surfel compaction + Std/Hi ray bucketing
    uint32_t ProgActiveFinalize     = UINT32_MAX; // Phase 2.1: Indirect dispatch arg builder (Std/Hi/Commit)
    uint32_t ProgRadiosityIntegrate = UINT32_MAX; // Phase 2.1: Coherent indirect multi-bounce SH1 integration
    uint32_t ProgRadiosityCommit    = UINT32_MAX; // Phase 2.1: Active-only IrrB -> canonical IrrA commit
    uint32_t ProgDirectShadow       = UINT32_MAX; // Phase 2.2: ReSTIR-DI Pass 3a (temporal)
    uint32_t ProgDirectShadowExact  = UINT32_MAX; // Phase 2.2: Single-pass exact Top-4 direct lighting
    uint32_t ProgRestirSpatial      = UINT32_MAX; // Phase 2.2: 16x16 LDS tile-coherent 4-tap reciprocal spatial reuse
    uint32_t ProgPenumbraFilter     = UINT32_MAX;
    uint32_t ProgDepthPyramid       = UINT32_MAX;
    uint32_t ProgHiZGtao            = UINT32_MAX;
    uint32_t ProgTileClassify       = UINT32_MAX; // Phase 2.3: 8x8 tile classifier + sky fast-write
    uint32_t ProgTileFinalize       = UINT32_MAX; // Phase 2.3: Indirect tile-queue arg builder
    uint32_t ProgGlossyReflections  = UINT32_MAX; // Phase 2.3: Indirect glossy-only reflection trace
    uint32_t ProgSpecularDenoise    = UINT32_MAX; // Phase 2.3: Indirect glossy-only BRDF denoiser
    uint32_t ProgMatteResolve       = UINT32_MAX; // Phase 2.3: Lean BVH-free indirect matte resolve
    uint32_t ProgSpecularResolve    = UINT32_MAX; // Phase 2.3: Complex-only indirect specular/glass/debug resolve

    // Persistent DEVICE_LOCAL Surfel GI VRAM pools
    DeviceBufferResource SurfelGeomBuffer               {}; // Capacity * 48 B
    DeviceBufferResource SurfelGridBuffer               {}; // Header + CSR segments
    DeviceBufferResource SurfelIrrBufferA               {}; // Capacity * 64 B (ALWAYS canonical!)
    DeviceBufferResource SurfelIrrBufferB               {}; // Capacity * 64 B (active scratch target)
    DeviceBufferResource SurfelMsmeBuffer               {}; // Capacity * 32 B (P1: per-surfel MSME state + variance)
    DeviceBufferResource SurfelDepthAtlasBuffer         {}; // Capacity * 256 B (P2: 4x4 MSM4 radial depth atlas)
    DeviceBufferResource SurfelGuideAtlasBuffer         {}; // Capacity * 144 B (P2: 6x6 guided hemisphere weights)
    DeviceBufferResource SurfelTransferBuffer           {}; // Transfer records (20 u32 each)
    DeviceBufferResource SurfelMaterialBuffer           {}; // MatCount * 80 B
    DeviceBufferResource SurfelLuminaireBuffer          {}; // LumCount * 64 B
    DeviceBufferResource SurfelIesBuffer                {}; // IesCount * 4096 * 4 B
    DeviceBufferResource SurfelBlueNoiseBuffer          {}; // 16 KB STBN
    DeviceBufferResource SurfelInstanceMotionBuffer     {}; // InstCount * 32 B
    DeviceBufferResource DummyZeroBuffer                {}; // 256 B fallback for unbound optional slots

    // Phase 2.1 Active-Surfel Compaction & Indirect Dispatch buffers
    DeviceBufferResource ActiveSurfelCountersBuffer     {}; // 16 B ([0]=Std, [1]=Hi, [2]=All)
    DeviceBufferResource ActiveSurfelQueueBuffer        {}; // 3 * Capacity * 4 B
    DeviceBufferResource ActiveSurfelIndirectArgsBuffer {}; // 36 B (3 VkDispatchIndirectCommand)

    // Phase 2.3 8x8 Screen-Tile Classification & Indirect Dispatch buffers (resized with viewport)
    DeviceBufferResource TileCountersBuffer             {}; // 16 B ([0]=Matte, [1]=Complex, [2]=GlossyFull, [3]=HalfGlossy)
    DeviceBufferResource TileListsBuffer                {}; // 4 * MaxFullTiles * 4 B
    DeviceBufferResource HalfTileDirtyBuffer            {}; // MaxHalfTiles * 4 B
    DeviceBufferResource TileIndirectArgsBuffer         {}; // 48 B (4 VkDispatchIndirectCommand)

    // Per-slot UBO ring + 24 MB staging ring
    std::array<DeviceBufferResource, kStagingRingSlots> UboRingBuffers     {};
    std::array<DeviceBufferResource, kStagingRingSlots> StagingRingBuffers {};
    std::array<uint64_t,             kStagingRingSlots> StagingCursor      {};
    bool BlueNoiseUploaded                 = false;
    bool NeedsInitialPersistentBufferClear = true;

    // Pooled Viewport DEVICE_LOCAL 2D Images (1-2 VkDeviceMemory slabs instead of 25 raw vkAllocateMemory calls!)
    uint32_t ViewportWidth                      = 0u;
    uint32_t ViewportHeight                     = 0u;
    bool     ViewportImagesNeedInitTransition   = true;
    bool     HalfReflImagesNeedInitTransition   = false;
    bool     RestirImagesNeedInitTransition     = false;

    PooledMemoryPool CoreViewportPool {};
    PooledMemoryPool HalfReflPool     {}; // Lazy: allocated ONLY when Half-Res RIS mode is used!
    PooledMemoryPool RestirPool       {}; // Lazy: allocated ONLY when 2-Pass ReSTIR-DI is used!

    // Core pooled viewport images
    DeviceImageResource GBufPosMat        {}; // RGBA32_SFLOAT
    DeviceImageResource GBufNormDepA      {}; // RGBA32_SFLOAT
    DeviceImageResource GBufNormDepB      {}; // RGBA32_SFLOAT
    DeviceImageResource GBufGeomNorm      {}; // RGBA16_SFLOAT
    DeviceImageResource RawDiff           {}; // RGBA16_SFLOAT
    DeviceImageResource RawSpec           {}; // RGBA16_SFLOAT
    DeviceImageResource HistDiffA         {}; // RGBA16_SFLOAT
    DeviceImageResource HistDiffB         {}; // RGBA16_SFLOAT
    DeviceImageResource HistSpecA         {}; // RGBA16_SFLOAT
    DeviceImageResource HistSpecB         {}; // RGBA16_SFLOAT
    DeviceImageResource HistGiA           {}; // RGBA16_SFLOAT
    DeviceImageResource HistGiB           {}; // RGBA16_SFLOAT
    DeviceImageResource DisplayRgba8      {}; // RGBA8_UNORM
    DeviceImageResource DummyVisUint      {}; // 1x1 R32_UINT fallback for VisBufferMode == 0
    DeviceImageResource DummyReflRgba16f  {}; // 1x1 RGBA16_SFLOAT fallback when lazy reflection pool is unallocated
    DeviceImageResource GtaoBentVis       {}; // RGBA16_SFLOAT (WorldBentNormal.xyz, AoVisibility)
    DeviceImageResource FilteredRefl      {}; // RGBA16_SFLOAT (Full-Res Glossy Reflection output)
    DeviceImageResource HiZDepthPyramid   {}; // R32_SFLOAT linear view-Z pyramid (up to 5 mips)
    std::array<VkImageView, 5u> HiZDepthMipViews {};
    uint32_t            HiZDepthMipCount = 0u;

    // Lazy Half-Res RIS Reflection images (allocated ONLY when SurfelReflectionMode::GlossyHalfResRis is active!)
    DeviceImageResource HalfReflRadDist   {}; // Half-Res RGBA16_SFLOAT
    DeviceImageResource HalfReflMeta      {}; // Half-Res RGBA16_SFLOAT
    DeviceImageResource HistReflA         {}; // Full-Res RGBA16_SFLOAT
    DeviceImageResource HistReflB         {}; // Full-Res RGBA16_SFLOAT

    // Lazy ReSTIR-DI Reservoir images (allocated ONLY when 2-Pass ReSTIR-DI is active!)
    DeviceImageResource RestirResA0       {}; // RGBA32_UINT
    DeviceImageResource RestirResB0       {}; // RGBA32_UINT
    DeviceImageResource RestirResA1       {}; // RGBA16_SFLOAT
    DeviceImageResource RestirResB1       {}; // RGBA16_SFLOAT

    // Phase 1 Timeline-Deferred Retirement Queues (zero mid-frame vkDeviceWaitIdle!)
    std::vector<RetiredBufferEntry>    RetiredBuffers              {};
    std::vector<DeviceBufferResource>  PendingCurrentCmdStaging    {};
    std::vector<RetiredImagePoolEntry> RetiredImagePools           {};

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

    uint32_t ScreenHistPing            = 0u;
    uint32_t InternalFrameCounter      = 0u;
    uint32_t LightBurstFramesRemaining = 0u;
    bool     NeedsWarmup               = true;
    bool     HasPrevFrameHistory       = false;
    bool     LastFrameRadiosityFrozen  = false;
    bool     LastFrameUsedExactDirect  = false;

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
    std::vector<SurfelInstancePose>        PrevInstancePoses {};
    std::vector<SurfelInstancePose>        ScratchCurrPoses  {};
    std::vector<GpuSurfelInstanceMotion32> ScratchMotionRecs {};
};

} // namespace Frontier::GeometricRaster
