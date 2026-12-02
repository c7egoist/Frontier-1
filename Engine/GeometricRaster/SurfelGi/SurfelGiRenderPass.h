/*============================================================================================================================================
                                                        SURFELGIRENDERPASS.H
============================================================================================================================================*/
// Modular Native Vulkan Adaptive 3D Surfel GI Pipeline (4-Tier Deterministic Direct Lighting + 3-Step Joint SVGF + Hi-Z GTAO):
//   Pass 1  : SurfelVisibilityGBuffer  (CWBVH8 / Phase 7A ClusterVis / LegacyFlat GpuShadedTriangle96)
//   Pass 2a : SurfelLodTransfer        (LOD split/merge SH1 radiance inheritance)
//   Pass 2b : SurfelActiveCompact -> SurfelActiveFinalize -> Indirect Coherent Std/Hi SurfelRadiosityIntegrate -> SurfelRadiosityCommit
//   Pass 3  : SurfelDirectLighting     (Single-Pass Deterministic 4-Tier Hybrid: Tier0 Sun, Tier1 Top-4, Tier2 PodAtlas, Tier3 StaticClipmap)
//   Pass 4a : SurfelDepthPyramid + SurfelHiZGtao (5-mip view-Z pyramid + horizon AO & world bent normals)
//   Pass 4b : SurfelShadowTemporal     (Joint Temporal Reprojection + Instant SunVis Reset + SVGF Moment/Variance Estimation)
//   Pass 4c : 3-Step SurfelSvgfAtrous  (StepSize 1, 2, 4 edge-stopping wavelet denoiser over Local Direct, Contact-Hardened SunVis & GTAO)
//   Pass 4d : SurfelTileClassify + SurfelTileFinalize (8x8 tile classifier, sky fast-write, indirect matte/complex/glossy queues)
//   Pass 4e : Indirect Glossy-Only SurfelGlossyReflections + SurfelSpecularDenoise (with lazy half-res VRAM allocation)
//   Pass 5+6: Indirect Lean BVH-Free SurfelGiMatteResolve + Complex-Only SurfelGiSpecularResolve -> AgX Studio Neutral RGBA8

#pragma once

#include "Engine/Components/Diagnostics/ViewportTimingTelemetry.h"
#include "Engine/GeometricRaster/Compute/ComputeDispatchEncoder.h"
#include "Engine/GeometricRaster/DirectLighting/StaticToroidalLightClipmap.h"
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
    float    CamOriginTanX[4]         {};
    float    CamRightTanY[4]          {};
    float    CamUpNearZ[4]            {};
    float    CamForwardFarZ[4]        {};
    float    PrevCamOriginTanX[4]     {};
    float    PrevCamRightTanY[4]      {};
    float    PrevCamUpNearZ[4]        {};
    float    PrevCamForwardFarZ[4]    {};
    uint32_t ViewportAndFrame[4]      {};
    uint32_t SceneMeta[4]             {};
    uint32_t GridAndVisMeta[4]        {};
    float    SkyTopAndExposure[4]     {};
    float    SkyGroundAndFlags[4]     {};
    float    QualityKnobs[4]          {};
    float    GiTraceKnobs[4]          {};
    float    ClipmapMeta[4]           {};
    float    PostProcessParams[4]     {};
    int32_t  ClipmapOrigin[6][4]      {};
    float    HiZGtaoParams[4]         {};
    uint32_t DebugAndGtaoMeta[4]      {};
    uint32_t SelectionOutlineMeta[4]  {};
    float    SelectionOutlineColor[4] {};
    float    SunDirAndRadius[4]       {};
    float    SunIrradianceAndMode[4]  {};
    float    ClipmapFineParams[4]     {};
    float    ClipmapCoarseAndGate[4]  {};
};
static_assert(sizeof(GpuSurfelGiFrameUniforms) == 496u, "GpuSurfelGiFrameUniforms must be 496 bytes.");
static_assert(offsetof(GpuSurfelGiFrameUniforms, QualityKnobs) == 208u, "QualityKnobs offset mismatch.");
static_assert(offsetof(GpuSurfelGiFrameUniforms, ClipmapOrigin) == 272u, "ClipmapOrigin offset mismatch.");
static_assert(offsetof(GpuSurfelGiFrameUniforms, HiZGtaoParams) == 368u, "HiZGtaoParams offset mismatch.");
static_assert(offsetof(GpuSurfelGiFrameUniforms, DebugAndGtaoMeta) == 384u, "DebugAndGtaoMeta offset mismatch.");
static_assert(offsetof(GpuSurfelGiFrameUniforms, SelectionOutlineMeta) == 400u, "SelectionOutlineMeta offset mismatch.");
static_assert(offsetof(GpuSurfelGiFrameUniforms, SunDirAndRadius) == 432u, "SunDirAndRadius offset mismatch.");
static_assert(offsetof(GpuSurfelGiFrameUniforms, ClipmapFineParams) == 464u, "ClipmapFineParams offset mismatch.");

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
    VkBuffer                   CwbvhNodes              = VK_NULL_HANDLE;
    VkBuffer                   CwbvhTris               = VK_NULL_HANDLE;
    VkBuffer                   CwbvhTriShading         = VK_NULL_HANDLE;
    VkBuffer                   CwbvhTlasNodes          = VK_NULL_HANDLE;
    VkBuffer                   CwbvhTlasInstances      = VK_NULL_HANDLE;
    VkBuffer                   CwbvhTlasPrimIndices    = VK_NULL_HANDLE;
    uint32_t                   CwbvhTlasNodeCount      = 0u;
    VkAccelerationStructureKHR HardwareRtTopLevel      = VK_NULL_HANDLE; // Non-null when Hardware RTX RayQuery is active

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

class SurfelGiRenderPass
{
public:
    SurfelGiRenderPass() = default;
    ~SurfelGiRenderPass();

    SurfelGiRenderPass(const SurfelGiRenderPass&)            = delete;
    SurfelGiRenderPass& operator=(const SurfelGiRenderPass&) = delete;

    [[nodiscard]] bool Initialize(
        VulkanInterchange*           Device,
        const std::filesystem::path& ShaderDir,
        std::function<void()>        EventPumpCallback = {});
    void               Teardown() noexcept;
    [[nodiscard]] bool Ready() const noexcept { return Initialized; }
    [[nodiscard]] bool QueryNeedsWarmup() const noexcept { return NeedsWarmup; }

    void ResetTemporalHistory() noexcept;

    // Executes scene sync + split 1-sweep-per-submit radiosity warmup BEFORE the main frame command buffer begins
    [[nodiscard]] bool PrepareSceneAndRunSplitWarmupIfNeeded(
        uint32_t                        FrameSlot,
        const WorldRenderConfiguration& Config,
        const PerspectiveCameraBasis&   Camera,
        const WorldSceneSpecification&  Scene,
        const SurfelGiExternalBindings& Ext);

    // Records all Surfel GI passes (+ staging copies & timestamps) into Cmd.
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

    void NotifySubmittedTick(uint64_t SubmittedTimelineTick) noexcept;
    void ReleaseTransientViewportTargets() noexcept;

    // Drops every cache that is keyed by a raw ClusterPyramid pointer owned by the outgoing scene.
    // A ProjectBrowser level switch frees the ShowcaseWorldSceneBundle, so keeping these entries alive
    // would compare/hash dangling pointers on the next scene sync (the level-switch crash).
    void ReleaseSceneReferences() noexcept;

    void PopulateTimingFromTimestamps(
        const uint64_t*          Timestamps,
        uint32_t                 SlotCount,
        float                    TimestampPeriodNs,
        ViewportTimingBreakdown& OutTiming) const noexcept;

    [[nodiscard]] VkImage  AccessDisplayImage() const noexcept { return DisplayRgba8.ImageHandle; }
    [[nodiscard]] uint32_t QueryResidentSurfelCount() const noexcept { return Field.QueryResidentCount(); }
    [[nodiscard]] uint32_t QueryHighWaterSurfelCount() const noexcept { return Field.QueryHighWater(); }
    [[nodiscard]] uint32_t QueryActiveLuminaireCount() const noexcept { return UploadedLumCount; }
    [[nodiscard]] uint32_t QueryActivePodCount() const noexcept { return UploadedPodCount; }
    [[nodiscard]] bool     QueryStaticClipmapActive() const noexcept { return StaticClipmapActive; }
    [[nodiscard]] bool     WasPass2bFrozenLastFrame() const noexcept { return LastFrameRadiosityFrozen; }
    [[nodiscard]] bool     QueryHasPendingSettleFrames() const noexcept { return (LightBurstFramesRemaining > 0u) || (ShadowSettleFramesRemaining > 0u); }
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
    void RetireLightingAtlasImagesDeferred(uint64_t SafeTick, bool RetirePod, bool RetireClipmap) noexcept;
    void ReapRetiredResources(bool ForceWaitAll) noexcept;

    [[nodiscard]] bool EnsureViewportImages(uint32_t WidthPx, uint32_t HeightPx, bool NeedHalfReflPool);
    [[nodiscard]] bool EnsureLazyHalfReflPool(uint32_t WidthPx, uint32_t HeightPx);
    [[nodiscard]] bool EnsurePodAtlasImage(uint32_t WidthPx, uint32_t HeightPx);
    [[nodiscard]] bool EnsureStaticClipmapImages(uint32_t FineRes, uint32_t CoarseRes);
    [[nodiscard]] bool EnsureDeviceBuffer(DeviceBufferResource& Buf, uint64_t MinBytes, VkBufferUsageFlags Usage);
    void StageCopyToDevice(VkCommandBuffer Cmd, uint32_t RingSlot, VkBuffer Dst, uint64_t DstOffset, const void* Src, uint64_t Bytes);
    void StageCopyToImage2D(
        VkCommandBuffer Cmd,
        uint32_t        RingSlot,
        VkImage         DstImage,
        uint32_t        WidthPx,
        uint32_t        HeightPx,
        const void*     SrcData,
        uint64_t        Bytes,
        bool            IsInitialUndefined);
    void ClearPersistentSurfelStateIfNeeded(VkCommandBuffer Cmd) noexcept;
    [[nodiscard]] bool RecordRadiositySweepIndirect(
        VkCommandBuffer                 Cmd,
        VkBuffer                        UboBuf,
        uint64_t                        UboOff,
        uint32_t                        HighWater,
        const SurfelGiExternalBindings& Ext);

    void RebuildSceneFieldIfNeeded(const WorldSceneSpecification& Scene, float BaseSpacingM, bool& OutRebuilt);
    void PopulateSharedSceneUniforms(
        GpuSurfelGiFrameUniforms&       UniformOut,
        const WorldRenderConfiguration& Configuration,
        const WorldSceneSpecification&  Scene,
        uint32_t                        TlasEntryCount,
        uint32_t                        HighWaterCount,
        uint32_t                        VisBufferMode,
        uint32_t                        InstanceCount,
        float                           RaysPerSurfelCount,
        float                           TimeSeconds,
        float                           WarmupModeSelector,
        uint32_t                        PackedModeMask) const noexcept;
    void UploadMaterialsAndLuminairesIfNeeded(
        VkCommandBuffer                 Cmd,
        uint32_t                        RingSlot,
        const WorldRenderConfiguration& Config,
        const PerspectiveCameraBasis&   Camera,
        const WorldSceneSpecification&  Scene,
        bool                            Force,
        bool&                           OutLightsChanged,
        bool&                           OutLumTopologyChanged,
        bool&                           OutSunMoved);
    void PopulateCurrentInstancePoses(const WorldSceneSpecification& Scene);
    void UploadResidencyDeltaBuffers(
        VkCommandBuffer              Cmd,
        uint32_t                     RingSlot,
        const SurfelResidencyDelta&  Delta);

    VulkanInterchange*     BoundDevice      = nullptr;
    ComputeDispatchEncoder ComputeEncoder   {};
    std::function<void()>  EventPump        {};
    bool                   Initialized      = false;
    bool                   HardwareRtPipelinesReady = false;

    // Modular standalone compute pipelines (Deterministic 4-Tier Hybrid + 3-Step Joint SVGF — Zero ReSTIR-DI!)
    uint32_t ProgVisibilityGBuffer     = UINT32_MAX;
    uint32_t ProgLodTransfer           = UINT32_MAX;
    uint32_t ProgActiveCompact         = UINT32_MAX;
    uint32_t ProgActiveFinalize        = UINT32_MAX;
    uint32_t ProgRadiosityIntegrate    = UINT32_MAX;
    uint32_t ProgRadiosityCommit       = UINT32_MAX;
    uint32_t ProgDirectLighting        = UINT32_MAX; // Single-pass Deterministic 4-Tier Hybrid (Sun / Top-4 / PodAtlas / StaticClipmap)
    uint32_t ProgDepthPyramid          = UINT32_MAX;
    uint32_t ProgHiZGtao               = UINT32_MAX;
    uint32_t ProgShadowTemporal        = UINT32_MAX; // Joint Temporal Reprojection + Instant SunVis Reset + SVGF Variance
    uint32_t ProgSvgfAtrous            = UINT32_MAX; // 3-Step Joint Edge-Stopping SVGF A-Trous (StepSize 1, 2, 4)
    uint32_t ProgTileClassify          = UINT32_MAX;
    uint32_t ProgTileFinalize          = UINT32_MAX;
    uint32_t ProgGlossyReflections     = UINT32_MAX;
    uint32_t ProgSpecularDenoise       = UINT32_MAX;
    uint32_t ProgMatteResolve          = UINT32_MAX;
    uint32_t ProgSpecularResolve       = UINT32_MAX;

    // Hardware RTX (VK_KHR_ray_query) variants of the 5 raytracing Surfel GI passes
    uint32_t ProgVisibilityGBufferRtx  = UINT32_MAX;
    uint32_t ProgRadiosityIntegrateRtx = UINT32_MAX;
    uint32_t ProgDirectLightingRtx     = UINT32_MAX;
    uint32_t ProgGlossyReflectionsRtx  = UINT32_MAX;
    uint32_t ProgSpecularResolveRtx    = UINT32_MAX;

    // Persistent DEVICE_LOCAL Surfel GI VRAM pools
    DeviceBufferResource SurfelGeomBuffer               {}; // Capacity * 48 B
    DeviceBufferResource SurfelGridBuffer               {}; // Header + CSR segments
    DeviceBufferResource SurfelIrrBufferA               {}; // Capacity * 64 B (canonical)
    DeviceBufferResource SurfelIrrBufferB               {}; // Capacity * 64 B (scratch)
    DeviceBufferResource SurfelMsmeBuffer               {}; // Capacity * 32 B
    DeviceBufferResource SurfelDepthAtlasBuffer         {}; // Capacity * 256 B
    DeviceBufferResource SurfelGuideAtlasBuffer         {}; // Capacity * 144 B
    DeviceBufferResource SurfelTransferBuffer           {}; // Transfer records (20 u32 each)
    DeviceBufferResource SurfelMaterialBuffer           {}; // MatCount * 80 B
    DeviceBufferResource SurfelLuminaireBuffer          {}; // LumCount * 64 B
    DeviceBufferResource SurfelLumTierMetaBuffer        {}; // LumCount * 4 B (Tier 1/2/3 ownership metadata)
    DeviceBufferResource SurfelLightPodBuffer           {}; // PodCount * 96 B (Tier 2 CubeGridPodAtlas descriptors)
    DeviceBufferResource SurfelIesBuffer                {}; // IesCount * 4096 * 4 B
    DeviceBufferResource SurfelBlueNoiseBuffer          {}; // 16 KB STBN
    DeviceBufferResource SurfelInstanceMotionBuffer     {}; // InstCount * 32 B
    DeviceBufferResource DummyZeroBuffer                {}; // 256 B fallback for unbound optional slots

    // Active-Surfel Compaction & Indirect Dispatch buffers
    DeviceBufferResource ActiveSurfelCountersBuffer     {};
    DeviceBufferResource ActiveSurfelQueueBuffer        {};
    DeviceBufferResource ActiveSurfelIndirectArgsBuffer {};

    // 8x8 Screen-Tile Classification & Indirect Dispatch buffers
    DeviceBufferResource TileCountersBuffer             {};
    DeviceBufferResource TileListsBuffer                {};
    DeviceBufferResource HalfTileDirtyBuffer            {};
    DeviceBufferResource TileIndirectArgsBuffer         {};

    // Tier 2 (CubeGridPodAtlas) & Tier 3 (StaticToroidalLightClipmap) GPU textures + CPU host state
    PooledMemoryPool           PodAtlasPool            {};
    DeviceImageResource        PodAtlasImage           {}; // RGBA32_SFLOAT bleed-free octahedral pod sheet
    bool                       PodAtlasNeedsInit       = true;
    PooledMemoryPool           StaticClipmapPool       {};
    DeviceImageResource        StaticFineIrrImage      {}; // RGBA32_SFLOAT
    DeviceImageResource        StaticFineDirImage      {}; // RGBA32_SFLOAT
    DeviceImageResource        StaticCoarseIrrImage    {}; // RGBA32_SFLOAT
    DeviceImageResource        StaticCoarseDirImage    {}; // RGBA32_SFLOAT
    bool                       StaticClipmapNeedsInit  = true;
    StaticToroidalLightClipmap StaticClipmap           {};
    std::vector<UnifiedLightSource> CachedStaticClipmapSourcesYUp {};
    uint64_t                   StaticClipmapGenCounter       = 1ull;
    uint64_t                   PriorStaticClipmapSignature64 = 0ull;
    uint64_t                   PriorPodAtlasSignature64      = 0ull;
    uint32_t                   UploadedPodCount        = 0u;
    bool                       StaticClipmapActive     = false;

    // Per-slot UBO ring + 24 MB staging ring
    std::array<DeviceBufferResource, kStagingRingSlots> UboRingBuffers     {};
    std::array<DeviceBufferResource, kStagingRingSlots> StagingRingBuffers {};
    std::array<uint64_t,             kStagingRingSlots> StagingCursor      {};
    bool BlueNoiseUploaded                 = false;
    bool NeedsInitialPersistentBufferClear = true;

    // Pooled Viewport DEVICE_LOCAL 2D Images (single-slab CoreViewportPool + lazy HalfReflPool)
    uint32_t ViewportWidth                    = 0u;
    uint32_t ViewportHeight                   = 0u;
    bool     ViewportImagesNeedInitTransition = true;
    bool     HalfReflImagesNeedInitTransition = false;

    PooledMemoryPool CoreViewportPool {};
    PooledMemoryPool HalfReflPool     {};

    // Core pooled viewport images
    DeviceImageResource GBufPosMat        {}; // RGBA32_SFLOAT
    DeviceImageResource GBufNormDepA      {}; // RGBA32_SFLOAT
    DeviceImageResource GBufNormDepB      {}; // RGBA32_SFLOAT
    DeviceImageResource GBufGeomNorm      {}; // RGBA16_SFLOAT
    DeviceImageResource RawDiff           {}; // RGBA16_SFLOAT (Pass 3 LocalDiff -> reused as SVGF final LocalDiff!)
    DeviceImageResource RawSpec           {}; // RGBA16_SFLOAT (Pass 3 LocalSpec -> reused as SVGF final LocalSpec!)
    DeviceImageResource SunVisRaw         {}; // RGBA16_SFLOAT (SunVis, SunBlockerM, LocalPenumbraM, TierPromotedShare)
    DeviceImageResource HistDiffA         {}; // RGBA16_SFLOAT (Pristine temporal history)
    DeviceImageResource HistDiffB         {}; // RGBA16_SFLOAT
    DeviceImageResource HistSpecA         {}; // RGBA16_SFLOAT
    DeviceImageResource HistSpecB         {}; // RGBA16_SFLOAT
    DeviceImageResource SunMomentsA       {}; // RGBA16_SFLOAT (SunVis, SunBlockerM, LumaM1, LumaM2)
    DeviceImageResource SunMomentsB       {}; // RGBA16_SFLOAT
    DeviceImageResource GtaoHistA         {}; // RGBA16_SFLOAT (Pristine GTAO temporal history)
    DeviceImageResource GtaoHistB         {}; // RGBA16_SFLOAT
    DeviceImageResource SvgfDiffA         {}; // RGBA16_SFLOAT (SVGF ping-pong scratch)
    DeviceImageResource SvgfSpecA         {}; // RGBA16_SFLOAT
    DeviceImageResource SvgfSunA          {}; // RGBA16_SFLOAT
    DeviceImageResource SvgfGtaoA         {}; // RGBA16_SFLOAT
    DeviceImageResource HistGiA           {}; // RGBA16_SFLOAT
    DeviceImageResource HistGiB           {}; // RGBA16_SFLOAT
    DeviceImageResource DisplayRgba8      {}; // RGBA8_UNORM
    DeviceImageResource DummyVisUint      {}; // 1x1 R32_UINT fallback for VisBufferMode == 0
    DeviceImageResource DummyReflRgba16f  {}; // 1x1 RGBA16_SFLOAT fallback when lazy reflection pool is unallocated
    DeviceImageResource GtaoBentVis       {}; // RGBA16_SFLOAT (Pass 4a raw GTAO -> reused as SVGF final GTAO!)
    DeviceImageResource FilteredRefl      {}; // RGBA16_SFLOAT (Full-Res Glossy Reflection output)
    DeviceImageResource HiZDepthPyramid   {}; // R32_SFLOAT linear view-Z pyramid (up to 5 mips)
    std::array<VkImageView, 5u> HiZDepthMipViews {};
    uint32_t            HiZDepthMipCount = 0u;

    // Lazy Half-Res RIS Reflection images (allocated ONLY when SurfelReflectionMode::GlossyHalfResRis is active!)
    DeviceImageResource HalfReflRadDist   {};
    DeviceImageResource HalfReflMeta      {};
    DeviceImageResource HistReflA         {};
    DeviceImageResource HistReflB         {};

    // Timeline-Deferred Retirement Queues (zero mid-frame vkDeviceWaitIdle!)
    std::vector<RetiredBufferEntry>    RetiredBuffers           {};
    std::vector<DeviceBufferResource>  PendingCurrentCmdStaging {};
    std::vector<RetiredImagePoolEntry> RetiredImagePools        {};

    // CPU Surfel Forest Cache & Toroidal Clipmap Field
    struct CachedPyramidForest
    {
        float                                  SpacingM    = 0.0f;
        uint16_t                               DefaultMat  = 0u;
        std::shared_ptr<const SurfelLodForest> Forest      {};
        float                                  LocalMin[3] { -0.5f, -0.5f, -0.5f };
        float                                  LocalMax[3] {  0.5f,  0.5f,  0.5f };
    };
    struct PyramidMaterialSummary
    {
        uint32_t              ObservedTriangleCount = 0u;
        uint64_t              LowSlotBitmask        = 0ull;
        std::vector<uint16_t> HighSlotOrdinals      {};
    };
    std::unordered_map<const SpatialAcceleration::ClusterPyramid*, CachedPyramidForest>    PyramidForestCache {};
    std::unordered_map<const SpatialAcceleration::ClusterPyramid*, PyramidMaterialSummary> PyramidMaterialSummaries {};
    AdaptiveSurfelField Field {};

    // Frame / ping-pong / signature tracking
    uint64_t CachedSceneTopologySig   = 0ull;
    uint64_t CachedMaterialSig        = 0ull;
    uint64_t CachedLuminaireSig       = 0ull;
    uint64_t CachedSunSig             = 0ull;
    uint64_t CachedLumTopologySig     = 0ull;
    float    CachedTotalLumFlux       = -1.0f;
    float    CachedBaseSpacingM       = 0.24f;
    uint32_t UploadedMatCount         = 1u;
    uint32_t UploadedLumCount         = 0u;
    uint32_t UploadedIesCount         = 0u;
    uint32_t UploadedInstCount        = 1u;
    std::array<int32_t, kSurfelClipmapLevels * 4u> ActiveClipmapOrigins {};

    uint32_t ScreenHistPing              = 0u;
    uint32_t InternalFrameCounter        = 0u;
    uint32_t LightBurstFramesRemaining   = 0u;
    uint32_t ShadowSettleFramesRemaining = 0u; // 6-frame fast settle window after Sun rotation or occluder move!
    bool     NeedsWarmup                 = true;
    bool     HasPrevFrameHistory         = false;
    bool     LastFrameRadiosityFrozen    = false;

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
    DeviceBufferResource PickReadbackBuffer {};
    std::vector<SurfelInstancePose>        PrevInstancePoses       {};
    std::vector<SurfelInstancePose>        ScratchCurrPoses        {};
    std::vector<GpuSurfelInstanceMotion32> ScratchMotionRecs       {};
    std::vector<GpuSurfelMaterial80>       MaterialUploadScratch   {};
    std::vector<uint8_t>                   EmissiveSlotMaskScratch {};
    std::vector<GpuSurfelLuminaire64>      PrevUploadedLuminaires  {};
    SurfelResidencyDelta                   ResidencyDeltaScratch   {};
};

} // namespace Frontier::GeometricRaster
