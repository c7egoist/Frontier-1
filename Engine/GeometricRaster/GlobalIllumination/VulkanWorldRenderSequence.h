/*============================================================================================================================================
                                                         VULKANWORLDRENDERSEQUENCE.H
============================================================================================================================================*/
// 🧩 Hardware Vulkan .slang compute sequence executing MatCap & OpenPbrDirect + Shadow Lab + BVH4 Reflections

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Diagnostics/ViewportTimingTelemetry.h"
#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"
#include "Engine/GeometricRaster/Compute/ComputeDispatchEncoder.h"
#include "Engine/GeometricRaster/DirectLighting/UnifiedLightHierarchy.h"
#include "Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.h"
#include "Engine/SpatialAcceleration/CompressedBvh8Accelerator.h"
#include "Engine/SpatialAcceleration/WorldHardwareRtAccelerator.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <span>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace Frontier::GeometricRaster
{

class SurfelGiRenderPass;

namespace Instrumentation
{
class VulkanInstrumentSurfaceRasterizer;
}

//------------------------------------------------------------------------------------------------------------------------
//                                           VULKAN WORLD RENDER SEQUENCE
//------------------------------------------------------------------------------------------------------------------------

class VulkanWorldRenderSequence
{
public:
    VulkanWorldRenderSequence();
    ~VulkanWorldRenderSequence();

    VulkanWorldRenderSequence(const VulkanWorldRenderSequence&)            = delete;
    VulkanWorldRenderSequence& operator=(const VulkanWorldRenderSequence&) = delete;

    [[nodiscard]] bool InitializeSequence(
        VulkanInterchange&           TargetDevice,
        const std::filesystem::path& CompiledShaderDirectory,
        std::function<void()>        EventPumpCallback = {});

    void TeardownSequence() noexcept;

    [[nodiscard]] bool                       QueryReady() const noexcept;
    [[nodiscard]] bool                       QueryHardwareGpuActive() const noexcept;
    [[nodiscard]] bool                       QueryGpuShadowCascadeReady() const noexcept
    {
        return ShadowCascadeProgramHandle != UINT32_MAX ||
               (SequenceInitialized && std::filesystem::exists(CachedCompiledShaderDir / "WorldViewportShadowCascadeCompute.comp.spv"));
    }
    [[nodiscard]] std::string_view           QueryAdapterTitle() const noexcept;
    [[nodiscard]] float                      QueryLastDispatchMilliseconds() const noexcept { return LastDispatchMilliseconds; }
    [[nodiscard]] float                      QueryLastSceneSyncMilliseconds() const noexcept { return LastSceneSyncMilliseconds; }
    [[nodiscard]] uint32_t                   QueryProgressiveSampleCount() const noexcept { return ProgressiveSampleCount; }
    [[nodiscard]] bool                       QueryNeedsTemporalSettleFrame() const noexcept;
    void                                       ResetProgressiveAccumulation() noexcept { ProgressiveSampleCount = 0u; }

    // Live Nanite-like cluster LOD state of the geometry the viewport actually traced last frame.
    struct NaniteViewportLodStats
    {
        bool     Enabled                = false; // [-]   - LOD cut drove the active cluster bitmask
        uint32_t ActiveClusterCount     = 0u;    // [cnt] - Clusters in the current cut (all instances)
        uint32_t ActiveTriangleCount    = 0u;    // [cnt] - Active triangles traced via the cluster bitmask
        uint32_t FullTriangleCount      = 0u;    // [cnt] - Full-resolution triangle count of the scene
        uint32_t LevelTriangleCount[8]  {};      // [cnt] - Active triangles per hierarchy level (0 = finest)
        uint32_t LevelClusterCount[8]   {};      // [cnt] - Active clusters per hierarchy level
        uint32_t GeometryRebuildCount   = 0u;    // [cnt] - Times the resident GPU BVH buffer was uploaded
        uint32_t ClusterMaskUpdateCount = 0u;    // [cnt] - Lightweight host-coherent bitmask updates (0 BVH rebuilds)
    };
    // Phase 7A: Instanced Compact Cluster Pool + GPU Two-Phase Hi-Z Cull + Continuous DAG LOD telemetry
    struct InstancedClusterVisStats
    {
        bool     Active                        = false; // [-]   - True when Phase 7A vkCmdDrawIndexedIndirectCount VisBuffer ran
        uint32_t UniqueAssetCount              = 0u;    // [cnt] - Deduplicated ClusterPyramid assets uploaded once
        uint32_t InstanceCount                 = 0u;    // [cnt] - Active GPU instances in 128 B instance table
        uint32_t UniqueVertexCount             = 0u;    // [cnt] - Deduplicated 16 B vertices in ClusterVertexPool
        uint32_t UniqueTriangleCount           = 0u;    // [cnt] - Deduplicated triangles (all LODs) in ClusterIndex/AttribPool
        uint32_t UniqueClusterCount            = 0u;    // [cnt] - Deduplicated 128 B cluster headers in ClusterHeaderPool
        uint32_t TotalCandidateWorkItems       = 0u;    // [cnt] - Sum of (instance x cluster) GPU cull threads
        uint64_t TotalInstancedLevel0Triangles = 0ull;  // [cnt] - Effective scene triangles across all visible instances
        uint64_t StaticPoolVramBytes           = 0ull;  // [B]   - Total deduplicated static geometry VRAM bytes
        uint32_t LastPhase1DrawCount           = 0u;    // [cnt] - Clusters rasterized in Phase 1 (Prev-Hi-Z passed)
        uint32_t LastPhase2DrawCount           = 0u;    // [cnt] - Disoccluded clusters rasterized in Phase 2 (Curr-Hi-Z passed)
        uint32_t LastTotalVisibleDraws         = 0u;    // [cnt] - Total visible cluster draws (Phase 1 + Phase 2)
        uint32_t LastPhase2Candidates          = 0u;    // [cnt] - Clusters deferred by Phase-1 Prev-Hi-Z occlusion
        uint32_t LastCulledLod                 = 0u;    // [cnt] - Candidate clusters skipped by continuous DAG LOD cut
        uint32_t LastCulledFrustum             = 0u;    // [cnt] - Candidate clusters rejected by 6-plane frustum
        uint32_t LastCulledBackface            = 0u;    // [cnt] - Candidate clusters rejected by normal-cone backface
        uint32_t LastCulledHiZ                 = 0u;    // [cnt] - Candidate clusters remaining occluded after Phase 2 Hi-Z
    };
    [[nodiscard]] const InstancedClusterVisStats& QueryInstancedClusterVisStats() const noexcept { return ClusterVisStats; }
    void SetForceLegacyFlatVisBuffer(bool ForceLegacy) noexcept
    {
        if (ForceLegacyFlatVisBuffer != ForceLegacy)
        {
            ForceLegacyFlatVisBuffer = ForceLegacy;
            TemporalHistoryValid     = false;
        }
    }
    void SetInstancedClusterLodMaxErrorPx(float MaxErrorPx) noexcept { InstancedClusterLodMaxErrorPx = MaxErrorPx; }
    void SetInstancedClusterHiZEnabled(bool Enabled) noexcept { InstancedClusterHiZEnabled = Enabled; if (!Enabled) PrevHiZValid = false; }
    void SetInstancedClusterBackfaceCullEnabled(bool Enabled) noexcept { InstancedClusterBackfaceCullEnabled = Enabled; }

    [[nodiscard]] const NaniteViewportLodStats&   QueryNaniteLodStats() const noexcept { return NaniteLodStats; }
    [[nodiscard]] const ViewportTimingBreakdown&  QueryLastTimingBreakdown() const noexcept { return LastViewportTiming; }
    [[nodiscard]] const UnifiedLightingSystem&    QueryUnifiedLightingSystem() const noexcept { return UnifiedLights; }
    [[nodiscard]] const std::array<UnifiedLightModeMetrics, 5u>& QueryUnifiedLightMetrics() const noexcept { return CachedLightModeMetrics; }

    void SynchronizeSceneResources(
        const WorldSceneSpecification& Scene,
        bool                           RebuildShadows          = true,
        bool                           DeferDynamicForSurfelGi = false);

    void QueryLastRenderedPickDimensions(uint32_t& OutWidthPx, uint32_t& OutHeightPx) const noexcept
    {
        OutWidthPx  = LastRenderedPickWidthPx;
        OutHeightPx = LastRenderedPickHeightPx;
    }

    bool SynchronizeMaterialEntriesIfChanged(const WorldSceneSpecification& Scene);

    [[nodiscard]] bool RenderWorldViewportWithEngine(
        const WorldRenderConfiguration& Config,
        uint32_t                        FrameIndex,
        const PerspectiveCameraBasis&   Camera,
        const WorldSceneSpecification&  Scene,
        std::vector<uint8_t>&           OutDisplayRgba8);

    [[nodiscard]] bool RenderWorldViewportToGpuImage(
        const WorldRenderConfiguration& Config,
        uint32_t                        FrameIndex,
        const PerspectiveCameraBasis&   Camera,
        const WorldSceneSpecification&  Scene,
        VkImageView&                    OutDisplayImageView,
        uint32_t&                       OutWidthPx,
        uint32_t&                       OutHeightPx);

    [[nodiscard]] bool RenderWorldViewportRgba8(
        WorldRenderTier                Tier,
        const PerspectiveCameraBasis&  Camera,
        const WorldSceneSpecification& Scene,
        uint32_t                       DebugChannel,
        std::vector<uint8_t>&          OutDisplayRgba8);

    [[nodiscard]] const SurfelGiRenderPass* QuerySurfelGiPass() const noexcept { return SurfelGiPass.get(); }
    [[nodiscard]] uint64_t QueryDisplayOutputGeneration() const noexcept { return DisplayOutputGeneration; }
    void PurgeSceneResidencyForLevelSwitch() noexcept;
    void ConfigureForceLowVramBudgetForTesting(bool ForceLowVram) noexcept { LowVramBudgetAdapter = ForceLowVram; }
    [[nodiscard]] bool QueryLowVramBudgetAdapter() const noexcept { return LowVramBudgetAdapter; }

    // Unreal HitProxy / Blender GPU-ID style pixel-exact picking with 5x5 spiral tolerance (0.000 ms steady-state cost)
    [[nodiscard]] bool PickObjectAtPixel(
        uint32_t                             PixelX,
        uint32_t                             PixelY,
        GpuViewportPickResult&               OutResult,
        const std::function<bool(uint32_t)>& IsSelectableInstance = {});

    // Executes InstrumentPrimitiveRasterization.slang on Vulkan GPU for Slot 0 (Tablet HMI) or Slot 1 (Instrument Cluster)
    // and copies the rendered RGBA8 target GPU-to-GPU straight into CockpitDisplayAtlasBuffer (zero CPU pixel loop).
    [[nodiscard]] bool RasterizeCockpitInstrumentSlotToAtlas(
        uint32_t                                                      SlotIndex,
        const Components::Instrumentation::InstrumentPrimitiveBuffer& PrimitiveBuffer,
        const Components::Instrumentation::ProceduralTypefaceSheet&   TypefaceSheet,
        std::span<const uint8_t>                                      WaveformRgba8,
        uint32_t                                                      WaveformWidthPx,
        uint32_t                                                      WaveformHeightPx,
        std::span<const uint8_t>                                      AuxCameraRgba8,
        uint32_t                                                      AuxCameraWidthPx,
        uint32_t                                                      AuxCameraHeightPx,
        const Components::Instrumentation::RgbaColor&                 ClearColor,
        float                                                         ElapsedSeconds,
        uint32_t                                                      AtlasTexelOffset,
        uint32_t                                                      TotalAtlasTexels);

    // Returns the live Pass-1 G-Buffer world-position RGBA32F VkImageView (VK_IMAGE_LAYOUT_GENERAL) when
    // SurfelGi rendered the active frame, or VK_NULL_HANDLE otherwise (for depth-accurate volumetric smoke occlusion).
    [[nodiscard]] VkImageView QueryPrimaryGBufPosMatView() const noexcept;
    // The portal-capable radiometric route already owns equivalent full-resolution Z-up position/normal buffers.
    // Borrow both together for the current viewport, before the next world dispatch: normal.w carries the instance token;
    // position.w can be zero for a valid opaque hit. Consumers must use the same viewport dimensions.
    [[nodiscard]] VkBuffer QueryPrimaryGBufPositionBuffer() const noexcept;
    [[nodiscard]] VkBuffer QueryPrimaryGBufNormalBuffer() const noexcept;

private:
    enum PrecomputeUpdateBits : uint32_t
    {
        kPrecomputeFineShadow    = 1u << 0u,
        kPrecomputeCoarseShadow  = 1u << 1u,
        kPrecomputeStaticLightClipmap = 1u << 7u,
        kPrecomputeFullMask           = 0xFFu,
    };

    struct CachedLocalLevelSubtree
    {
        SpatialAcceleration::WideBoundingTree       LocalBvh                  {};
        std::vector<std::array<uint32_t, 4u>>       TransitionLaneClusterGate {};
        std::vector<uint8_t>                        LocalShadedTriBytes       {};
        std::vector<uint32_t>                       TriLocalClusterIndices    {};
        Mathematics::Axis3D                         LocalBoundsMin            {};
        Mathematics::Axis3D                         LocalBoundsMax            {};
        uint32_t                                    HierarchyLevel            = 0u;
        uint32_t                                    TriangleCount             = 0u;
    };

    struct CachedAssetClusterHierarchy
    {
        const SpatialAcceleration::ClusterPyramid* PyramidAsset        = nullptr;
        std::size_t                                SourceClusterCount  = 0u;
        std::size_t                                SourceTriangleCount = 0u;
        std::vector<CachedLocalLevelSubtree>       LevelSubtrees       {};
    };

    struct ResidentClusterInstanceSpan
    {
        uint32_t                 InstanceIndex             = 0u;
        uint32_t                 FirstGlobalClusterOrdinal = 0u;
        uint32_t                 ClusterCount              = 0u;
        uint32_t                 FirstBvhNode              = 0u;
        uint32_t                 BvhNodeCount              = 0u;
        uint32_t                 FirstTriangle             = 0u;
        uint32_t                 TriangleCount             = 0u;
        float                    CachedScaleX              = 1.0f;
        float                    CachedScaleY              = 1.0f;
        float                    CachedScaleZ              = 1.0f;
        float                    CachedRollDeg             = 0.0f;
        float                    CachedPitchDeg            = 0.0f;
        float                    CachedYawDeg              = 0.0f;
        Mathematics::Axis3D      CachedTranslation         { 0.0f, 0.0f, 0.0f };
        uint32_t                 CachedMaterialSlot        = 0u;
        bool                     CachedCastShadows         = true;
        std::array<uint32_t, 8u> LevelGateOrdinals         {
            UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX,
            UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX
        };
    };

    struct RetiredDisplayImageEntry
    {
        DeviceImageResource Image            {};
        uint64_t            TimelineSignal   = 0ull;
        uint32_t            RetireAfterFrame = 0u;
    };

    struct RetiredPrimaryVisTargets
    {
        VkFramebuffer            Framebuffer      = VK_NULL_HANDLE;
        DeviceImageResource      VisImage         {};
        DeviceImageResource      DepthImage       {};
        DeviceImageResource      HiZImage         {};
        std::vector<VkImageView> HiZMipViews      {};
        PooledMemoryPool         MemoryPool       {};
        uint64_t                 TimelineSignal   = 0ull;
        uint32_t                 RetireAfterFrame = 0u;
    };

    static constexpr uint32_t kLiveFrameSlots = 2u;
    struct AsyncLiveFrameSlot
    {
        DeviceBufferResource         UniformBuffer       {};
        VkQueryPool                  TimestampQueryPool  = VK_NULL_HANDLE;
        VkCommandBuffer              CommandBuffer       = VK_NULL_HANDLE;
        std::vector<VkCommandBuffer> ExtraChunkCmds      {}; // WDDM-preemptible strip submits retired with TimelineSignal
        uint64_t                     TimelineSignal      = 0ull;
        bool                         HasGpuTimestamps    = false;
        bool                         UsedSurfelGi        = false;
    };

    struct TopBranchGateRule
    {
        uint32_t GateOrdinal      = 0u;
        uint32_t ChildOrdinals[4] { UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX };
    };

    void PropagateTopBranchGateBits(std::vector<uint32_t>& InOutMaskWords) const noexcept;

    void EnsureBufferCapacity(
        DeviceBufferResource& TargetBuffer,
        uint64_t              MinimumBytes,
        VkBufferUsageFlags    UsageMask);

    void EnsureDeviceBufferCapacity(
        DeviceBufferResource& TargetBuffer,
        uint64_t              MinimumBytes,
        VkBufferUsageFlags    UsageMask);

    void EnsureReadbackBufferCapacity(
        DeviceBufferResource& TargetBuffer,
        uint64_t              MinimumBytes);

    bool UploadToDeviceBuffer(
        DeviceBufferResource& TargetBuffer,
        const void*           SourceData,
        uint64_t              ByteCount,
        VkBufferUsageFlags    UsageMask);

    bool UploadHostVisibleBuffer(
        DeviceBufferResource& TargetBuffer,
        const void*           SourceBytes,
        uint64_t              ByteCount,
        VkBufferUsageFlags    UsageMask);

    bool EnsureCloudLayerProgram();
    bool EnsureMotionBlurProgram();
    bool EnsureSkyLutPrograms();
    bool EnsureStellarPrograms();
    bool EnsureBackgroundSkyProgram();
    bool EnsureVolumetricMediaProgram();

    bool UploadDualDeviceBuffers(
        DeviceBufferResource& TargetBufferA,
        const void*           SourceDataA,
        uint64_t              ByteCountA,
        VkBufferUsageFlags    UsageMaskA,
        DeviceBufferResource& TargetBufferB,
        const void*           SourceDataB,
        uint64_t              ByteCountB,
        VkBufferUsageFlags    UsageMaskB);

    [[nodiscard]] const CachedAssetClusterHierarchy& AcquireAssetClusterHierarchy(
        const SpatialAcceleration::ClusterPyramid* PyramidAsset);
    [[nodiscard]] uint64_t ComputeResidentClusterTransformSignature(
        const WorldSceneSpecification& Scene) const noexcept;
    [[nodiscard]] uint64_t ComputeResidentClusterTopologySignature(
        const WorldSceneSpecification& Scene) const noexcept;
    [[nodiscard]] bool AssembleResidentClusterSceneBvh(
        const WorldSceneSpecification& Scene,
        bool                           ForceReassemble);
    [[nodiscard]] bool EnsureSamplerResources();
    void               ReleaseSamplerResources() noexcept;
    void               RetireLiveFrameSlot(uint32_t SlotIndex, bool BlockIfBusy) noexcept;
    void               RetirePendingPrecompute(bool BlockIfBusy) noexcept;
    void               RetirePendingTransform(bool BlockIfBusy) noexcept;
    void               FlushAllAsyncDispatches() noexcept;
    void               ReleaseScreenIntermediateBuffers() noexcept;
    void               ReapRetiredDisplayImages(bool ForceDrainAll) noexcept;
    [[nodiscard]] uint64_t QueryLatestSubmittedTimelineSignal() const noexcept;

    void DispatchGpuSkyViewLut(VkCommandBuffer Cmd, const WorldSceneSpecification& Scene);
    void DispatchGpuStellarTileCull(
        VkCommandBuffer                Cmd,
        const PerspectiveCameraBasis&  Camera,
        const WorldSceneSpecification& Scene,
        uint32_t                       WidthPx,
        uint32_t                       HeightPx);
    void UploadSolarCascadeDepth(const WorldSceneSpecification& Scene);
    [[nodiscard]] bool DispatchGpuScenePrecompute(
        const WorldSceneSpecification& Scene,
        uint32_t                       UpdateMask = kPrecomputeFullMask);
    [[nodiscard]] Mathematics::Axis3D ResolveDynamicClipFocusWorld(
        const PerspectiveCameraBasis*  OptionalCamera,
        const WorldSceneSpecification& Scene) const noexcept;
    void EnsureDisplayOutputImage(uint32_t WidthPx, uint32_t HeightPx);
    [[nodiscard]] bool InitializePrimaryVisRasterPipeline();
    void ReleasePrimaryVisFramebuffer() noexcept;
    void ReleasePrimaryVisResources() noexcept;
    [[nodiscard]] bool EnsurePrimaryVisTargets(uint32_t WidthPx, uint32_t HeightPx);
    void RecordPrimaryVisRasterPass(
        VkCommandBuffer Cmd,
        uint32_t        SlotIdx,
        uint32_t        WidthPx,
        uint32_t        HeightPx,
        const float     CamOriginTanX[4],
        const float     CamRightTanY[4],
        const float     CamUpNearZ[4],
        const float     CamForwardFarZ[4]);
    // Rebuilds the GPU BVH from the per-camera monotonic cluster cut when the cut signature changes.
    void RefreshNaniteLodGeometry(
        const WorldRenderConfiguration& Config,
        const PerspectiveCameraBasis&   Camera,
        const WorldSceneSpecification&  Scene,
        bool                            AllowAsyncHysteresis);
    [[nodiscard]] bool ExecuteWorldRenderDispatch(
        const WorldRenderConfiguration& Config,
        uint32_t                        FrameIndex,
        const PerspectiveCameraBasis&   Camera,
        const WorldSceneSpecification&  Scene,
        bool                            CopyToReadbackStaging,
        bool                            CopyToDisplayImage2D,
        std::vector<uint8_t>*           OutDisplayRgba8);

    VulkanInterchange*     BoundDevice                   = nullptr;
    bool                   SequenceInitialized           = false;
    std::filesystem::path  CachedCompiledShaderDir       {};
    std::function<void()>  ActiveEventPump               {};
    ComputeDispatchEncoder DispatchEncoder               {};
    uint32_t               RadiometricProgramHandle      = UINT32_MAX;
    uint32_t               CloudLayerProgramHandle       = UINT32_MAX;
    uint32_t               HalfResIndirectProgramHandle  = UINT32_MAX;
    uint32_t               HalfResHighEndGiProgramHandle = UINT32_MAX;
    uint32_t               DenoiseProgramHandle          = UINT32_MAX;
    uint32_t               BackgroundSkyProgramHandle    = UINT32_MAX;
    uint32_t               VolumetricMediaProgramHandle  = UINT32_MAX;
    uint32_t               MotionBlurProgramHandle       = UINT32_MAX;
    uint32_t               TransmittanceLutProgramHandle = UINT32_MAX;
    uint32_t               MultiScatterLutProgramHandle  = UINT32_MAX;
    uint32_t               SkyViewLutProgramHandle       = UINT32_MAX;
    uint32_t               StellarClearProgramHandle     = UINT32_MAX;
    uint32_t               StellarCullProgramHandle      = UINT32_MAX;
    uint32_t               ShadowCascadeProgramHandle          = UINT32_MAX;
    uint32_t               HighEndBvhProgramHandle             = UINT32_MAX;
    uint32_t               HighEndFastCwbvhProgramHandle       = UINT32_MAX;
    uint32_t               ViewportPathTraceProgramHandle      = UINT32_MAX;
    uint32_t               InstanceTransformBvhProgramHandle   = UINT32_MAX;
    uint32_t               InstanceTransformTriProgramHandle   = UINT32_MAX;
    // Optional SPIR-V 1.4 VK_KHR_ray_query variants (bound ONLY when HwRtAccelerator.QueryTlas() != VK_NULL_HANDLE)
    uint32_t               RadiometricRtxProgramHandle         = UINT32_MAX;
    uint32_t               HalfResIndirectRtxProgramHandle     = UINT32_MAX;
    uint32_t               HalfResHighEndGiRtxProgramHandle    = UINT32_MAX;
    uint32_t               ShadowCascadeRtxProgramHandle       = UINT32_MAX;
    uint32_t               HighEndBvhRtxProgramHandle          = UINT32_MAX;
    uint32_t               HighEndFastCwbvhRtxProgramHandle    = UINT32_MAX;
    uint32_t               ViewportPathTraceRtxProgramHandle   = UINT32_MAX;
    bool                   EnsureShadowCascadeProgram();
    bool                   EnsureInstanceTransformPrograms();
    VkQueryPool            TimestampQueryPool                  = VK_NULL_HANDLE;

    DeviceBufferResource   UniformBuffer                       {};
    DeviceBufferResource   PrecomputeUniformBuffer             {};
    DeviceBufferResource   InstanceTransformUniformBuffer      {};
    DeviceBufferResource   TopNodeStagingBuffer                {};
    DeviceBufferResource   ResidentLocalBvhBuffer              {};
    DeviceBufferResource   ResidentLocalTriBuffer              {};
    DeviceBufferResource   SkyViewUniformBuffer                {};
    DeviceBufferResource   StellarCullUniformBuffer        {};
    DeviceBufferResource   UploadStagingBuffer             {};
    DeviceBufferResource   OutputReadbackStagingBuffer     {};
    DeviceBufferResource   BvhEntryBuffer                  {};
    DeviceBufferResource   ShadedTriangleBuffer            {};
    DeviceBufferResource   MaterialEntryBuffer             {};
    DeviceBufferResource   OutputPixelBuffer               {};
    DeviceBufferResource   SolarShadowDepthBuffer          {};
    DeviceBufferResource   AccumulationHdrBuffer           {};
    DeviceBufferResource   AtmosphericSkyViewLutBuffer     {};
    DeviceBufferResource   LunarSurfaceAtlasBuffer         {};
    DeviceBufferResource   BakedLensFlareAtlasBuffer       {};
    DeviceBufferResource   GBufPosMaskBuffer               {};
    DeviceBufferResource   GBufNormAoBuffer                {};
    DeviceBufferResource   GBufDirectBaseBuffer            {};
    DeviceBufferResource   GBufSunContribBuffer            {};
    DeviceBufferResource   GBufAlbedoBuffer                {};
    DeviceBufferResource   PingShadowAoBuffer              {};
    DeviceBufferResource   PongShadowAoBuffer              {};
    DeviceBufferResource   CloudRadiometricBuffer          {};
    DeviceBufferResource   PlanetaryCloudNoiseBuffer       {};
    DeviceBufferResource   RawCatalogStarBuffer            {};
    DeviceBufferResource   ProjectedCatalogStarBuffer      {};
    DeviceBufferResource   StellarTileBinsBuffer           {};
    DeviceBufferResource   PhotometricProfileTableBuffer   {};
    DeviceBufferResource   PhotometricLampEntryBuffer      {};
    DeviceBufferResource   PingIndirectIrradianceBuffer    {};
    DeviceBufferResource   PongIndirectIrradianceBuffer    {};
    DeviceBufferResource   PingDirectDiffuseBuffer         {};
    DeviceBufferResource   PongDirectDiffuseBuffer         {};
    DeviceBufferResource   ActiveClusterMaskBuffer         {};
    DeviceBufferResource   CockpitDisplayAtlasBuffer       {};
    std::unique_ptr<Instrumentation::VulkanInstrumentSurfaceRasterizer> InstrumentSurfaceRasterizer {};
    bool                   InstrumentRasterizerInitAttempted = false;
    DeviceBufferResource   EmissiveTriangleBuffer          {};
    DeviceBufferResource   EmissiveClusterBuffer           {};
    DeviceBufferResource   SurfelRadiosityBuffer           {};
    DeviceBufferResource   PortalPairBuffer                {};
    DeviceBufferResource   ClipInstanceRangeBuffer         {};
    // Phase 6B: Two-level tinybvh BVH8_CWBVH + SBVH + split 48 B / 64 B triangle buffers
    DeviceBufferResource   CwbvhNodeBuffer                 {};
    DeviceBufferResource   CwbvhTriBuffer                  {};
    DeviceBufferResource   CwbvhTriShadingBuffer           {};
    DeviceBufferResource   CwbvhTlasNodeBuffer             {};
    DeviceBufferResource   CwbvhTlasInstanceBuffer         {};
    DeviceBufferResource   CwbvhTlasPrimIndexBuffer        {};
    std::array<DeviceBufferResource, kLiveFrameSlots>      CwbvhTlasStagingRing {};
    std::vector<SpatialAcceleration::GpuCwbvhTlasNode32>     PendingTlasNodes       {};
    std::vector<SpatialAcceleration::GpuCwbvhTlasInstance128> PendingTlasInstances  {};
    std::vector<uint32_t>                                    PendingTlasPrimIndices {};
    bool                                                     PendingTlasGpuCopy     = false;
    // SVGF Temporal Reprojection Ping-Pong Buffers (slots 49..52)
    DeviceBufferResource   TemporalIndirectBufferA         {};
    DeviceBufferResource   TemporalIndirectBufferB         {};
    DeviceBufferResource   TemporalMomentsBufferA          {};
    DeviceBufferResource   TemporalMomentsBufferB          {};
    uint32_t               UploadedCwbvhNodeCount          = 0u;
    uint32_t               UploadedCwbvhTriCount           = 0u;
    uint32_t               UploadedCwbvhTlasNodeCount      = 0u;
    uint32_t               UploadedCwbvhInstanceCount      = 0u;
    uint32_t               UploadedCwbvhUniqueBlasCount    = 0u;
    uint64_t               CachedCwbvhBlasTableSig         = 0ull;
    uint64_t               CachedCwbvhTlasTransformSig     = 0ull;
    struct CachedCwbvhBlasEntry
    {
        uint64_t                                                            OpaqueSig = 0ull;
        uint32_t                                                            TriCount  = 0u;
        std::shared_ptr<const SpatialAcceleration::CompressedBvh8Blas>      BlasPtr   {};
    };
    std::unordered_map<const SpatialAcceleration::ClusterPyramid*, std::unique_ptr<CachedCwbvhBlasEntry>> CwbvhBlasCache {};
    std::vector<const SpatialAcceleration::CompressedBvh8Blas*> ActiveCwbvhBlasTable {};
    std::vector<uint32_t>  ActiveCwbvhNodeBases            {};
    std::vector<uint32_t>  ActiveCwbvhTriBasesFloat4       {};
    std::vector<uint32_t>  ActiveCwbvhShadingBases         {};
    std::vector<std::array<float, 4u>>                   CombinedCwbvhBvhScratch     {};
    std::vector<std::array<float, 4u>>                   CombinedCwbvhTrisScratch    {};
    std::vector<SpatialAcceleration::GpuCwbvhTriShading64> CombinedCwbvhShadingScratch {};
    SpatialAcceleration::WorldHardwareRtAccelerator      HwRtAccelerator             {};
    void SynchronizeCompressedBvh8Accelerator(const WorldSceneSpecification& Scene, bool DeferTlasUpload = false);
    void RecordPendingCwbvhTlasUpload(VkCommandBuffer Cmd, uint32_t SlotIdx, bool AppendBarrier = true);
    uint64_t               CachedCockpitDisplayAtlasGen    = 0ull;
    uint32_t               UploadedEmissiveTriCount        = 0u;
    uint32_t               UploadedEmissiveClusterCount    = 0u;
    uint32_t               UploadedSurfelCount             = 0u;
    uint32_t               UploadedPortalPairCount         = 0u;
    uint32_t               UploadedClipRangeCount          = 0u;
    uint64_t               CachedSurfelGeometrySignature   = 0ull;
    uint64_t               CachedDynamicMoveSignature      = 0ull;
    uint64_t               CachedPhotometricSignature      = 0ull;
    uint64_t               CachedEmissiveBufferSignature   = 0ull;
    uint64_t               CachedPortalBufferSignature     = 0ull;
    uint64_t               CachedClipBufferSignature       = 0ull;
    uint64_t               CachedSurfelLightSignature      = 0ull;
    uint64_t               LastEmissiveInputSignature      = 0ull;

    void SynchronizeStokesSurfelPortalBuffers(const WorldSceneSpecification& Scene, bool UpdateSurfelPool = true);
    void ReapRetiredPrimaryVisTargets(bool ForceDrainAll = false) noexcept;
    void RecordPrimaryVisLayoutInitIfNeeded(VkCommandBuffer Cmd) noexcept;

    struct RetiredStagingBufferEntry
    {
        DeviceBufferResource Buffer         {};
        uint64_t             TimelineSignal = 0ull;
    };
    DeviceImageResource    DisplayOutputImage2D            {};
    uint64_t               DisplayOutputGeneration         = 0ull;
    std::vector<RetiredDisplayImageEntry>  RetiredDisplayImages  {};
    std::vector<RetiredStagingBufferEntry> RetiredStagingBuffers {};

    // Hardware Vulkan graphics VisBuffer rasterization targets & pipeline (Phase 2B + Phase 7A)
    DeviceImageResource    PrimaryVisImage2D               {};
    DeviceImageResource    PrimaryVisDepthImage2D          {};
    PooledMemoryPool       PrimaryVisMemoryPool            {};
    bool                   PrimaryVisNeedsLayoutInit       = false;
    bool                   HiZNeedsLayoutInit              = false;
    std::vector<RetiredPrimaryVisTargets> RetiredPrimaryVisList {};
    VkFramebuffer          PrimaryVisFramebuffer           = VK_NULL_HANDLE;
    VkRenderPass           PrimaryVisRenderPass            = VK_NULL_HANDLE;
    VkRenderPass           PrimaryVisPhase2RenderPass      = VK_NULL_HANDLE;
    VkDescriptorSetLayout  PrimaryVisDescLayout            = VK_NULL_HANDLE;
    VkDescriptorPool       PrimaryVisDescPool              = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, kLiveFrameSlots> PrimaryVisDescSets {};
    VkPipelineLayout       PrimaryVisPipelineLayout        = VK_NULL_HANDLE;
    VkPipeline             PrimaryVisPipeline              = VK_NULL_HANDLE;

    // Phase 7A: Instanced Compact Cluster Pools, Reversed-Z Hi-Z Pyramid & Two-Phase GPU Indirect Rasterizer
    DeviceImageResource         HiZPyramidImage2D          {};
    std::vector<VkImageView>    HiZPyramidMipViews         {};
    uint32_t                    HiZPyramidMipCount         = 0u;
    bool                        PrevHiZValid               = false;
    float                       PrevHiZCamOriginTanX[4]    {};
    float                       PrevHiZCamRightTanY[4]     {};
    float                       PrevHiZCamUpNearZ[4]       {};
    float                       PrevHiZCamForwardFarZ[4]   {};

    uint32_t                    HiZCopyMip0ProgramHandle        = UINT32_MAX;
    uint32_t                    HiZDownsampleProgramHandle      = UINT32_MAX;
    uint32_t                    ClusterCullPhase1ProgramHandle  = UINT32_MAX;
    uint32_t                    ClusterCullFinalizeProgramHandle= UINT32_MAX;
    uint32_t                    ClusterCullPhase2ProgramHandle  = UINT32_MAX;
    VkDescriptorSetLayout       ClusterVisDescLayout            = VK_NULL_HANDLE;
    VkDescriptorPool            ClusterVisDescPool              = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, kLiveFrameSlots> ClusterVisDescSets {};
    VkPipelineLayout            ClusterVisPipelineLayout        = VK_NULL_HANDLE;
    VkPipeline                  ClusterVisPipeline              = VK_NULL_HANDLE;

    DeviceBufferResource        ClusterVertexPoolBuffer         {};
    DeviceBufferResource        ClusterIndexPoolBuffer          {};
    DeviceBufferResource        ClusterTriAttribPoolBuffer      {};
    DeviceBufferResource        ClusterHeaderPoolBuffer         {};
    DeviceBufferResource        ClusterInstanceTableBuffer      {};
    DeviceBufferResource        InstanceClusterPrefixBuffer     {};
    std::array<DeviceBufferResource, kLiveFrameSlots> ClusterInstStagingRing {};
    std::vector<uint8_t>        PendingClusterInstanceBytes     {};
    std::vector<uint32_t>       PendingClusterPrefixSums        {};
    bool                        PendingClusterInstGpuCopy       = false;
    DeviceBufferResource        ClusterCullUniformBuffer        {};
    DeviceBufferResource        HiZBuildUniformBuffer           {};
    DeviceBufferResource        Phase1IndirectCmdBuffer         {};
    DeviceBufferResource        Phase2IndirectCmdBuffer         {};
    DeviceBufferResource        VisibleClusterDrawBuffer        {};
    DeviceBufferResource        Phase2CandidateBuffer           {};
    DeviceBufferResource        IndirectCountersBuffer          {};
    DeviceBufferResource        Phase2DispatchIndirectBuffer    {};

    uint32_t                    InstancedClusterMaxDraws        = 0u;
    uint64_t                    CachedClusterPoolAssetSig       = 0ull;
    uint64_t                    CachedClusterInstanceSig        = 0ull;
    bool                        InstancedClusterVisReady        = false;
    bool                        ForceLegacyFlatVisBuffer        = false;
    float                       InstancedClusterLodMaxErrorPx   = 1.25f;
    bool                        InstancedClusterHiZEnabled      = true;
    bool                        InstancedClusterBackfaceCullEnabled = false;
    InstancedClusterVisStats    ClusterVisStats                 {};

    [[nodiscard]] bool InitializeInstancedClusterPipelines();
    void               ReleaseInstancedClusterResources() noexcept;
    void               ReleaseHiZPyramidResources() noexcept;
    [[nodiscard]] bool EnsureHiZPyramidTargets(uint32_t WidthPx, uint32_t HeightPx);
    void               SynchronizeInstancedClusterPools(const WorldSceneSpecification& Scene, bool DeferUpload = false);
    void               RecordPendingClusterInstanceUpload(VkCommandBuffer Cmd, uint32_t SlotIdx);
    void               RecordHiZPyramidBuild(VkCommandBuffer Cmd, uint32_t SlotIdx, uint32_t WidthPx, uint32_t HeightPx);
    void               RecordInstancedClusterVisTwoPhasePass(
        VkCommandBuffer Cmd,
        uint32_t        SlotIdx,
        uint32_t        WidthPx,
        uint32_t        HeightPx,
        const float     CamOriginTanX[4],
        const float     CamRightTanY[4],
        const float     CamUpNearZ[4],
        const float     CamForwardFarZ[4],
        int32_t         ForcedLodLevel,
        float           MaxLodErrorPx);
    void               RefreshClusterVisCountersFromHost() noexcept;

    VkSampler              NearestClampSampler2D           = VK_NULL_HANDLE;

    // Async timeline rings (zero AwaitTimelineTick on live interactive frames)
    std::array<AsyncLiveFrameSlot, kLiveFrameSlots> LiveFrameSlots {};
    uint32_t               LiveFrameCursor                 = 0u;
    VkCommandBuffer        PendingPrecomputeCmd            = VK_NULL_HANDLE;
    uint64_t               PendingPrecomputeSignal         = 0ull;
    VkCommandBuffer        PendingTransformCmd             = VK_NULL_HANDLE;
    uint64_t               PendingTransformSignal          = 0ull;
    uint32_t               ReservedTopNodeCount            = 0u;
    uint64_t               CachedResidentTopologySig       = 0ull;

    OrthographicShadowCascade CachedFineSunCascade         {};
    OrthographicShadowCascade CachedSunCascade             {};
    uint64_t               CachedMaterialEntriesSignature  = 0ull;
    bool                   SkyViewLutValid                 = false;
    std::array<uint8_t, 128u> LastSkyViewUniformSnapshot   {};
    Mathematics::Axis3D    ActiveClipFocusWorld            { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D    LastFineShadowFocusWorld        { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D    LastCoarseShadowFocusWorld      { 0.0f, 0.0f, 0.0f };
    bool                   ActiveClipFocusInitialized      = false;
    bool                   CascadeFocusInitialized         = false;
    Mathematics::Axis3D    LastSyncedSunDir              { 0.0f, 0.0f, 0.0f };
    uint32_t               UploadedPhotometricProfiles   = 0u;
    uint32_t               UploadedPhotometricLamps      = 0u;
    uint32_t               CoarseShadowOffsetTexels      = 0u;
    uint32_t               UploadedBvhCount              = 0u;
    uint32_t               UploadedTriangleCount         = 0u;
    uint32_t               UploadedClusterSlotCount      = 0u;
    uint32_t               UploadedMaterialCount         = 0u;
    uint32_t               UploadedCatalogStarCount      = 0u;
    bool                   SceneUploadedOnce             = false;
    NaniteViewportLodStats   NaniteLodStats              {};
    std::vector<CachedAssetClusterHierarchy> AssetClusterTreeCache   {};
    std::vector<ResidentClusterInstanceSpan> ResidentClusterInstances {};
    std::vector<TopBranchGateRule>           TopBranchGateRules    {};
    std::vector<uint32_t>  FinestClusterMaskWords        {};
    std::vector<uint32_t>  ViewportClusterMaskWords      {};
    uint64_t               MaskSliceOffsetBytes          = 256ull;
    uint64_t               CachedNaniteCutSignature      = 0u;
    uint64_t               CachedResidentTransformSig    = 0u;
    uint32_t               ResidentFinestTriangleCount   = 0u;
    bool                   ResidentClusterBvhActive      = false;
    bool                   ViewportMaskHoldsFinestOnly   = true;
    uint32_t               FrameSequenceIndex            = 0u;
    uint32_t               ProgressiveSampleCount        = 0u;
    uint32_t               LastEngineOrdinal             = UINT32_MAX;
    uint32_t               LastSurfelTierOrdinal         = UINT32_MAX;
    Mathematics::Axis3D    LastCameraOrigin              {};
    Mathematics::Axis3D    LastCameraForward             {};
    OrthonormalCameraBasis PrevMotionBlurCameraBasis     {};
    bool                   HasPrevMotionBlurCameraBasis  = false;
    bool                   TemporalHistoryFlip           = false;
    bool                   TemporalHistoryValid          = false;
    uint32_t               TemporalHistoryWidthPx        = 0u;
    uint32_t               TemporalHistoryHeightPx       = 0u;
    uint32_t               TemporalHistoryEngineIndex    = UINT32_MAX;
    uint32_t               HighEndSvgfSettleFramesRemaining = 0u;
    float                  LastDispatchMilliseconds      = 0.0f;
    float                  LastSceneSyncMilliseconds     = 0.0f;
    ViewportTimingBreakdown LastViewportTiming           {};
    UnifiedLightingSystem  UnifiedLights                 {};
    std::array<UnifiedLightModeMetrics, 5u> CachedLightModeMetrics {};

    // Adaptive 3D Surfel GI + 4-Tier Hybrid Direct + SVGF Pipeline (Engine == SurfelGi)
    std::unique_ptr<SurfelGiRenderPass>     SurfelGiPass {};
    DeviceBufferResource                    PickReadbackBuffer {}; // Tiny 2 KB host-visible buffer for 5x5 click readback
    uint32_t                                LastRenderedPickWidthPx      = 0u;
    uint32_t                                LastRenderedPickHeightPx     = 0u;
    bool                                    LastRenderedUsedSurfelGi     = false;
    bool                                    HasValidRadiometricPickGBuf  = false;
    bool                                    LegacyFlatSceneNeedsSync     = false;
    bool                                    LowVramBudgetAdapter         = true;
    std::thread                             BackgroundIsaPrewarmThread   {};
    std::atomic<bool>                       BackgroundIsaCancelRequested { false };
    std::atomic<bool>                       BackgroundIsaReady           { false };
    VkPipelineCache                         BackgroundIsaRepository      = VK_NULL_HANDLE;
    void LaunchBackgroundIsaPrewarm();
    void HarvestBackgroundIsaPrewarm(bool BlockUntilFinished) noexcept;
    [[nodiscard]] bool ExecuteSurfelGiDispatch(
        const WorldRenderConfiguration& Config,
        uint32_t                        FrameIndex,
        const PerspectiveCameraBasis&   Camera,
        const WorldSceneSpecification&  Scene,
        bool                            CopyToReadbackStaging,
        bool                            CopyToDisplayImage2D,
        std::vector<uint8_t>*           OutDisplayRgba8);
};

} // namespace Frontier::GeometricRaster
