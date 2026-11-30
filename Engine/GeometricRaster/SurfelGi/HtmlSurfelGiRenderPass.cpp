/*============================================================================================================================================
                                                        HTMLSURFELGIRENDERPASS.CPP
============================================================================================================================================*/
// 6-Pass Native Vulkan 3D Surfel GI Render Pass (1:1 AutoSpace HTML/WebGPU architecture).

#include "Engine/GeometricRaster/SurfelGi/HtmlSurfelGiRenderPass.h"
#include "Engine/GeometricRaster/SurfelGi/SurfelBlueNoiseData.h"
#include "Engine/GeometricRaster/SurfelGi/SurfelLatticeSampler.h"
#include "Engine/GeometricRaster/Visibility/DepthPyramidSequence.h"
#include "Engine/MaterialSpace/Scattering/BlackbodyEmission.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace Frontier::GeometricRaster
{
namespace
{

constexpr float kPiF = 3.14159265358979323846f;

[[nodiscard]] inline uint64_t MixHash64(uint64_t H, uint64_t V) noexcept
{
    H ^= V + 0x9E3779B97F4A7C15ull + (H << 6u) + (H >> 2u);
    return H;
}

[[nodiscard]] inline uint32_t FloatBits(float V) noexcept
{
    uint32_t U = 0u;
    std::memcpy(&U, &V, sizeof(U));
    return U;
}

[[nodiscard]] inline float U32BitsToFloat(uint32_t U) noexcept
{
    float V = 0.0f;
    std::memcpy(&V, &U, sizeof(V));
    return V;
}

void RecordComputeToComputeBarrier(VkCommandBuffer Cmd) noexcept
{
    VkMemoryBarrier Mem {};
    Mem.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    Mem.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    Mem.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
        0u, 1u, &Mem, 0u, nullptr, 0u, nullptr);
}

void TransitionImagesToGeneral(VkCommandBuffer Cmd, std::span<const VkImage> Images, VkImageLayout OldLayout) noexcept
{
    std::vector<VkImageMemoryBarrier> Barriers {};
    Barriers.reserve(Images.size());
    for (VkImage Img : Images)
    {
        if (Img == VK_NULL_HANDLE) continue;
        VkImageMemoryBarrier B {};
        B.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        B.srcAccessMask       = (OldLayout == VK_IMAGE_LAYOUT_UNDEFINED) ? 0u : (VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
        B.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        B.oldLayout           = OldLayout;
        B.newLayout           = VK_IMAGE_LAYOUT_GENERAL;
        B.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        B.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        B.image               = Img;
        B.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
        Barriers.push_back(B);
    }
    if (!Barriers.empty())
    {
        vkCmdPipelineBarrier(
            Cmd,
            (OldLayout == VK_IMAGE_LAYOUT_UNDEFINED) ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : (VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT),
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u, 0u, nullptr, 0u, nullptr,
            static_cast<uint32_t>(Barriers.size()), Barriers.data());
    }
}

[[nodiscard]] bool SurfelTraceEnabled() noexcept
{
    static const bool Enabled = (std::getenv("FRONTIER_SURFEL_TRACE") != nullptr);
    return Enabled;
}

} // namespace

HtmlSurfelGiRenderPass::~HtmlSurfelGiRenderPass()
{
    Teardown();
}

bool HtmlSurfelGiRenderPass::Initialize(
    VulkanInterchange*           Device,
    const std::filesystem::path& ShaderDir,
    std::function<void()>        EventPumpCallback)
{
    Teardown();
    if (Device == nullptr || !Device->Ready())
    {
        return false;
    }
    auto PumpEvents = [&]()
    {
        if (EventPumpCallback)
        {
            EventPumpCallback();
        }
    };
    BoundDevice = Device;
    if (!ComputeEncoder.InitializeEncoder(Device, 256u))
    {
        return false;
    }
    PumpEvents();

    // Register all 11 lean modular Surfel GI SPIR-V pipelines (pumping OS window events between compiles)
    const std::array<VkDescriptorType, 19u> VisBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0 uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 CwbvhNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 2 CwbvhTris
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 3 CwbvhShading
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 4 TlasNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 5 TlasInstances
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 6 TlasPrimIndices
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 7 Materials
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 8 PrimaryVisImg
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 9 ClusterVertexPool
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 10 ClusterIndexPool
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 11 ClusterTriAttribPool
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 12 ClusterHeaderPool
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 13 ClusterInstanceTable
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 14 VisibleClusterDrawTable
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 15 LegacyShadedTriangles
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 16 OutGBufPosMat
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 17 OutGBufNormDep
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 18 OutGBufGeomNorm
    }};
    ProgVisibilityGBuffer = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelVisibilityGBuffer.comp.spv", VisBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 6u> LodXferBindings = {{
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 0 sRecords
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 sIrrA
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 2 sIrrB
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 3 sSurfelMsme (P1)
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 4 sSurfelDepthAtlas (P2)
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 5 sSurfelGuide (P2)
    }};
    ProgLodTransfer = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelLodTransfer.comp.spv", LodXferBindings, "ComputeEntry", 16u);
    PumpEvents();

    const std::array<VkDescriptorType, 17u> RadBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0 uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 CwbvhNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 2 CwbvhTris
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 3 CwbvhShading
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 4 TlasNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 5 TlasInstances
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 6 TlasPrimIndices
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 7 Materials
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 8 Luminaires
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 9 IesProfiles
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 10 sSurfelGeometry
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 11 sSurfelGrid
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 12 sSurfelIrrRead
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 13 sSurfelIrrWrite
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 14 sSurfelMsme (P1)
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 15 sSurfelDepthAtlas (P2: 4x4 MSM4 radial depth)
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 16 sSurfelGuide (P2: 6x6 guided hemisphere)
    }};
    ProgRadiosityIntegrate = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelRadiosityIntegrate.comp.spv", RadBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 18u> DirShBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0 uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 CwbvhNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 2 CwbvhTris
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 3 TlasNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 4 TlasInstances
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 5 TlasPrimIndices
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 6 Materials
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 7 Luminaires
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 8 IesProfiles
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 9 InstMotion
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 10 tGBufPosMat
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 11 tGBufNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 12 tGBufGeomNorm
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 13 tPrevNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 14 tPrevRes0
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 15 tPrevRes1
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 16 outCurrRes0
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 17 outCurrRes1
    }};
    ProgDirectShadow = ComputeEncoder.RegisterProgram(ShaderDir / "EmissiveDirectShadow.comp.spv", DirShBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 16u> RestirSpatialBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0 uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 CwbvhNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 2 CwbvhTris
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 3 TlasNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 4 TlasInstances
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 5 TlasPrimIndices
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 6 Materials
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 7 Luminaires
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 8 IesProfiles
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 9 tGBufPosMat
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 10 tGBufNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 11 tGBufGeomNorm
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 12 tCurrRes0
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 13 tCurrRes1
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 14 outRawDiff
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 15 outRawSpec
    }};
    ProgRestirSpatial = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelRestirSpatial.comp.spv", RestirSpatialBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 12u> PenumbraBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0 uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 InstMotion
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 2 tGBufPosMat
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 3 tGBufNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 4 tGBufGeomNorm
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 5 tPrevNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 6 tRawDiff
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 7 tRawSpec
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 8 tHistDiff
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 9 tHistSpec
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 10 outFilteredDiff
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 11 outFilteredSpec
    }};
    ProgPenumbraFilter = ComputeEncoder.RegisterProgram(ShaderDir / "BlockerPenumbraFilter.comp.spv", PenumbraBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 2u> DepthPyrBindings = {{
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 0 tSrcImage (GBufNormDep or SrcMip)
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 1 outDstMip
    }};
    ProgDepthPyramid = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelDepthPyramid.comp.spv", DepthPyrBindings, "ComputeEntry", 32u);
    PumpEvents();

    const std::array<VkDescriptorType, 6u> HiZGtaoBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0 uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 sBlueNoise
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 2 tGBufNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 3 tGBufGeomNorm
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 4 tHiZDepth (5-mip linear view-Z pyramid)
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 5 outGtaoBentVis
    }};
    ProgHiZGtao = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelHiZGtao.comp.spv", HiZGtaoBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 18u> GlossyReflBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0 uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 CwbvhNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 2 CwbvhTris
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 3 CwbvhShading
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 4 TlasNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 5 TlasInstances
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 6 TlasPrimIndices
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 7 Materials
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 8 sSurfelGeometry
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 9 sSurfelGrid
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 10 sSurfelIrrRead
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 11 sSurfelDepthAtlas
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 12 sBlueNoise
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 13 tGBufPosMat
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 14 tGBufNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 15 tGBufGeomNorm
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 16 outHalfReflRadDist
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 17 outHalfReflMeta
    }};
    ProgGlossyReflections = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelGlossyReflections.comp.spv", GlossyReflBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 12u> SpecDenoiseBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0 uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 Materials
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 2 InstMotion
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 3 tGBufPosMat
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 4 tGBufNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 5 tGBufGeomNorm
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 6 tPrevNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 7 tHalfReflRadDist
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 8 tHalfReflMeta
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 9 tHistRefl
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 10 outNextHistRefl
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 11 outFilteredRefl
    }};
    ProgSpecularDenoise = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelSpecularDenoise.comp.spv", SpecDenoiseBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 25u> ResolveBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0 uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 CwbvhNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 2 CwbvhTris
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 3 CwbvhShading
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 4 TlasNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 5 TlasInstances
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 6 TlasPrimIndices
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 7 Materials
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 8 InstMotion
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 9 sSurfelGeometry
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 10 sSurfelGrid
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 11 sSurfelIrrRead
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 12 sBlueNoise
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 13 tGBufPosMat
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 14 tGBufNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 15 tGBufGeomNorm
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 16 tPrevNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 17 tFilteredDiff
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 18 tFilteredSpec
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 19 tHistGi
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 20 tFilteredRefl (P3)
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 21 outNextHistGi
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 22 outDisplayRgba8
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 23 tGtaoBentVis
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 24 sSurfelDepthAtlas (P2: 4x4 MSM4 radial depth)
    }};
    ProgSpecularResolve = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelGiSpecularResolve.comp.spv", ResolveBindings, "ComputeEntry", 0u);
    PumpEvents();
    ComputeEncoder.PersistProgramCache();

    if (ProgVisibilityGBuffer  == UINT32_MAX ||
        ProgLodTransfer        == UINT32_MAX ||
        ProgRadiosityIntegrate == UINT32_MAX ||
        ProgDirectShadow       == UINT32_MAX ||
        ProgRestirSpatial      == UINT32_MAX ||
        ProgPenumbraFilter     == UINT32_MAX ||
        ProgDepthPyramid       == UINT32_MAX ||
        ProgHiZGtao            == UINT32_MAX ||
        ProgGlossyReflections  == UINT32_MAX ||
        ProgSpecularDenoise    == UINT32_MAX ||
        ProgSpecularResolve    == UINT32_MAX)
    {
        Teardown();
        return false;
    }

    // Allocate persistent DEVICE_LOCAL VRAM pools + staging rings (pre-size SurfelGridBuffer generously so camera travel never hits vkDeviceWaitIdle resize!)
    const VkBufferUsageFlags SsbUsage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (!EnsureDeviceBuffer(SurfelGeomBuffer,           static_cast<uint64_t>(kSurfelPoolCapacity) * 48ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelGridBuffer,           static_cast<uint64_t>(kSurfelHeaderWordCount + 2097152u) * 4ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelIrrBufferA,           static_cast<uint64_t>(kSurfelPoolCapacity) * 64ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelIrrBufferB,           static_cast<uint64_t>(kSurfelPoolCapacity) * 64ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelMsmeBuffer,           static_cast<uint64_t>(kSurfelPoolCapacity) * 32ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelDepthAtlasBuffer,     static_cast<uint64_t>(kSurfelPoolCapacity) * 256ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelGuideAtlasBuffer,     static_cast<uint64_t>(kSurfelPoolCapacity) * 144ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelTransferBuffer,       static_cast<uint64_t>(kSurfelPoolCapacity) * kSurfelTransferRecordWords * 4ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelMaterialBuffer,       256ull * sizeof(GpuSurfelMaterial80), SsbUsage) ||
        !EnsureDeviceBuffer(SurfelLuminaireBuffer,      256ull * sizeof(GpuSurfelLuminaire64), SsbUsage) ||
        !EnsureDeviceBuffer(SurfelIesBuffer,            16ull * 4096ull * 4ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelBlueNoiseBuffer,      kSurfelBlueNoiseRanks.size() * sizeof(uint32_t), SsbUsage) ||
        !EnsureDeviceBuffer(SurfelInstanceMotionBuffer, 512ull * sizeof(GpuSurfelInstanceMotion32), SsbUsage) ||
        !EnsureDeviceBuffer(DummyZeroBuffer,            256ull, SsbUsage))
    {
        Teardown();
        return false;
    }

    for (uint32_t S = 0u; S < kStagingRingSlots; ++S)
    {
        UboRingBuffers[S]     = ComputeEncoder.AllocateHostWritableBuffer(kUboSliceStrideB * kMaxUboSlicesPerSlot, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        StagingRingBuffers[S] = ComputeEncoder.AllocateUploadStagingBuffer(kStagingRingBytes);
        if (UboRingBuffers[S].BufferHandle == VK_NULL_HANDLE || StagingRingBuffers[S].BufferHandle == VK_NULL_HANDLE)
        {
            Teardown();
            return false;
        }
    }

    BlueNoiseUploaded = false;
    Initialized       = true;
    return true;
}

void HtmlSurfelGiRenderPass::ReleaseViewportImages() noexcept
{
    if (BoundDevice == nullptr) return;
    VkDevice Dev = BoundDevice->AccessDevice();
    for (VkImageView& MipView : HiZDepthMipViews)
    {
        if (MipView != VK_NULL_HANDLE && Dev != VK_NULL_HANDLE)
        {
            vkDestroyImageView(Dev, MipView, nullptr);
        }
        MipView = VK_NULL_HANDLE;
    }
    HiZDepthMipCount = 0u;
    BoundDevice->ReleaseImage2D(HiZDepthPyramid);
    BoundDevice->ReleaseImage2D(GtaoBentVis);
    BoundDevice->ReleaseImage2D(HalfReflRadDist);
    BoundDevice->ReleaseImage2D(HalfReflMeta);
    BoundDevice->ReleaseImage2D(FilteredRefl);
    BoundDevice->ReleaseImage2D(GBufPosMat);
    BoundDevice->ReleaseImage2D(GBufNormDepA);
    BoundDevice->ReleaseImage2D(GBufNormDepB);
    BoundDevice->ReleaseImage2D(GBufGeomNorm);
    BoundDevice->ReleaseImage2D(RestirResA0);
    BoundDevice->ReleaseImage2D(RestirResB0);
    BoundDevice->ReleaseImage2D(RestirResA1);
    BoundDevice->ReleaseImage2D(RestirResB1);
    BoundDevice->ReleaseImage2D(RawDiff);
    BoundDevice->ReleaseImage2D(RawSpec);
    BoundDevice->ReleaseImage2D(HistDiffA);
    BoundDevice->ReleaseImage2D(HistDiffB);
    BoundDevice->ReleaseImage2D(HistSpecA);
    BoundDevice->ReleaseImage2D(HistSpecB);
    BoundDevice->ReleaseImage2D(HistGiA);
    BoundDevice->ReleaseImage2D(HistGiB);
    BoundDevice->ReleaseImage2D(HistReflA);
    BoundDevice->ReleaseImage2D(HistReflB);
    BoundDevice->ReleaseImage2D(DisplayRgba8);
    BoundDevice->ReleaseImage2D(DummyVisUint);
    ViewportWidth  = 0u;
    ViewportHeight = 0u;
    ViewportImagesNeedInitTransition = true;
    HasValidPickGBuffer              = false;
}

void HtmlSurfelGiRenderPass::Teardown() noexcept
{
    if (BoundDevice != nullptr)
    {
        ReleaseViewportImages();
        BoundDevice->ReleaseBuffer(SurfelGeomBuffer);
        BoundDevice->ReleaseBuffer(SurfelGridBuffer);
        BoundDevice->ReleaseBuffer(SurfelIrrBufferA);
        BoundDevice->ReleaseBuffer(SurfelIrrBufferB);
        BoundDevice->ReleaseBuffer(SurfelMsmeBuffer);
        BoundDevice->ReleaseBuffer(SurfelDepthAtlasBuffer);
        BoundDevice->ReleaseBuffer(SurfelGuideAtlasBuffer);
        BoundDevice->ReleaseBuffer(SurfelTransferBuffer);
        BoundDevice->ReleaseBuffer(SurfelMaterialBuffer);
        BoundDevice->ReleaseBuffer(SurfelLuminaireBuffer);
        BoundDevice->ReleaseBuffer(SurfelIesBuffer);
        BoundDevice->ReleaseBuffer(SurfelBlueNoiseBuffer);
        BoundDevice->ReleaseBuffer(SurfelInstanceMotionBuffer);
        BoundDevice->ReleaseBuffer(DummyZeroBuffer);
        BoundDevice->ReleaseBuffer(PickReadbackBuffer);
        for (uint32_t S = 0u; S < kStagingRingSlots; ++S)
        {
            BoundDevice->ReleaseBuffer(UboRingBuffers[S]);
            BoundDevice->ReleaseBuffer(StagingRingBuffers[S]);
        }
    }
    ComputeEncoder.TeardownEncoder();
    PyramidForestCache.clear();
    PrevInstancePoses.clear();
    BoundDevice       = nullptr;
    Initialized       = false;
    BlueNoiseUploaded = false;
    NeedsWarmup       = true;
    HasPrevFrameHistory = false;
}

void HtmlSurfelGiRenderPass::ResetTemporalHistory() noexcept
{
    HasPrevFrameHistory       = false;
    LastCallerFrameIndex      = UINT32_MAX;
    LightBurstFramesRemaining = 0u;
}

bool HtmlSurfelGiRenderPass::EnsureDeviceBuffer(DeviceBufferResource& Buf, uint64_t MinBytes, VkBufferUsageFlags Usage)
{
    const uint64_t AlignedBytes = std::max<uint64_t>(256ull, (MinBytes + 255ull) & ~255ull);
    if (Buf.BufferHandle != VK_NULL_HANDLE && Buf.ByteCapacity >= AlignedBytes)
    {
        return true;
    }
    if (Buf.BufferHandle != VK_NULL_HANDLE)
    {
        vkDeviceWaitIdle(BoundDevice->AccessDevice());
        BoundDevice->ReleaseBuffer(Buf);
    }
    const uint64_t AllocBytes = std::max<uint64_t>(AlignedBytes, ((AlignedBytes * 3ull) / 2ull + 255ull) & ~255ull);
    Buf = ComputeEncoder.AllocateDeviceLocalBuffer(AllocBytes, Usage);
    return Buf.BufferHandle != VK_NULL_HANDLE;
}

bool HtmlSurfelGiRenderPass::EnsureViewportImages(uint32_t WidthPx, uint32_t HeightPx)
{
    if (WidthPx == ViewportWidth && HeightPx == ViewportHeight && DisplayRgba8.ImageHandle != VK_NULL_HANDLE)
    {
        return true;
    }
    vkDeviceWaitIdle(BoundDevice->AccessDevice());
    ReleaseViewportImages();

    const VkImageUsageFlags ImgUsage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    GBufPosMat   = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R32G32B32A32_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    GBufNormDepA = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R32G32B32A32_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    GBufNormDepB = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R32G32B32A32_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    GBufGeomNorm = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    RestirResA0  = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R32G32B32A32_UINT,   ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    RestirResB0  = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R32G32B32A32_UINT,   ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    RestirResA1  = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    RestirResB1  = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    RawDiff      = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    RawSpec      = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    HistDiffA    = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    HistDiffB    = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    HistSpecA    = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    HistSpecB    = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    HistGiA      = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    HistGiB      = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    HistReflA    = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    HistReflB    = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    DisplayRgba8    = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R8G8B8A8_UNORM,      ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    DummyVisUint    = BoundDevice->AllocateImage2D(1u,      1u,       VK_FORMAT_R32_UINT,            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    GtaoBentVis     = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    const uint32_t HalfW = std::max(1u, (WidthPx  + 1u) >> 1u);
    const uint32_t HalfH = std::max(1u, (HeightPx + 1u) >> 1u);
    HalfReflRadDist = BoundDevice->AllocateImage2D(HalfW,   HalfH,    VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    HalfReflMeta    = BoundDevice->AllocateImage2D(HalfW,   HalfH,    VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    FilteredRefl    = BoundDevice->AllocateImage2D(WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT);

    uint32_t MipCount = 1u;
    uint32_t Dim = std::max(WidthPx, HeightPx);
    while (Dim > 1u && MipCount < 5u)
    {
        Dim >>= 1u;
        ++MipCount;
    }
    HiZDepthPyramid = BoundDevice->AllocateImage2D(
        WidthPx, HeightPx, VK_FORMAT_R32_SFLOAT,
        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT, MipCount);
    HiZDepthMipCount = MipCount;
    for (uint32_t M = 0u; M < MipCount; ++M)
    {
        HiZDepthMipViews[M] = BoundDevice->CreateImageView2DMip(
            HiZDepthPyramid.ImageHandle, VK_FORMAT_R32_SFLOAT, M, 1u, VK_IMAGE_ASPECT_COLOR_BIT);
        if (HiZDepthMipViews[M] == VK_NULL_HANDLE)
        {
            ReleaseViewportImages();
            return false;
        }
    }

    if (DisplayRgba8.ImageHandle == VK_NULL_HANDLE || GBufPosMat.ImageHandle == VK_NULL_HANDLE ||
        RestirResA0.ImageHandle  == VK_NULL_HANDLE || RestirResB1.ImageHandle == VK_NULL_HANDLE ||
        DummyVisUint.ImageHandle == VK_NULL_HANDLE || GtaoBentVis.ImageHandle == VK_NULL_HANDLE ||
        HalfReflRadDist.ImageHandle == VK_NULL_HANDLE || HalfReflMeta.ImageHandle == VK_NULL_HANDLE ||
        FilteredRefl.ImageHandle == VK_NULL_HANDLE || HiZDepthPyramid.ImageHandle == VK_NULL_HANDLE)
    {
        ReleaseViewportImages();
        return false;
    }
    ViewportWidth  = WidthPx;
    ViewportHeight = HeightPx;
    ViewportImagesNeedInitTransition = true;
    HasPrevFrameHistory = false;
    return true;
}

void HtmlSurfelGiRenderPass::StageCopyToDevice(
    VkCommandBuffer Cmd, uint32_t RingSlot, VkBuffer Dst, uint64_t DstOffset, const void* Src, uint64_t Bytes)
{
    if (Bytes == 0ull || Src == nullptr || Dst == VK_NULL_HANDLE) return;
    auto& Staging = StagingRingBuffers[RingSlot];
    uint64_t& Cursor = StagingCursor[RingSlot];
    Cursor = (Cursor + 15ull) & ~15ull;
    if (Cursor + Bytes > Staging.ByteCapacity || Staging.HostAddress == nullptr)
    {
        return;
    }
    std::memcpy(static_cast<uint8_t*>(Staging.HostAddress) + Cursor, Src, Bytes);
    VkBufferCopy Region {};
    Region.srcOffset = Cursor;
    Region.dstOffset = DstOffset;
    Region.size      = Bytes;
    vkCmdCopyBuffer(Cmd, Staging.BufferHandle, Dst, 1u, &Region);
    Cursor += Bytes;
}

void HtmlSurfelGiRenderPass::RebuildSceneFieldIfNeeded(
    const WorldSceneSpecification& Scene, float BaseSpacingM, bool& OutRebuilt)
{
    OutRebuilt = false;
    uint64_t TopoSig = 14695981039346656037ull;
    TopoSig = MixHash64(TopoSig, Scene.ClusterInstances.size());
    TopoSig = MixHash64(TopoSig, FloatBits(BaseSpacingM));
    for (const auto& Inst : Scene.ClusterInstances)
    {
        TopoSig = MixHash64(TopoSig, reinterpret_cast<uintptr_t>(Inst.PyramidAsset));
        TopoSig = MixHash64(TopoSig, Inst.TransparentGlass ? 1ull : 0ull);
        if (Inst.PyramidAsset != nullptr)
        {
            TopoSig = MixHash64(TopoSig, Inst.PyramidAsset->Triangles.size());
        }
    }

    if (TopoSig == CachedSceneTopologySig && std::abs(BaseSpacingM - CachedBaseSpacingM) < 1.0e-4f)
    {
        return;
    }

    CachedSceneTopologySig = TopoSig;
    CachedBaseSpacingM     = BaseSpacingM;
    OutRebuilt             = true;

    std::vector<SurfelForestEntry> Entries {};
    Entries.reserve(Scene.ClusterInstances.size());

    for (uint32_t Idx = 0u; Idx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++Idx)
    {
        const auto& Inst = Scene.ClusterInstances[Idx];
        if (Inst.PyramidAsset == nullptr || Inst.TransparentGlass) continue;

        const float Sx = Inst.UniformScale * Inst.NonUniformScale.X;
        const float Sy = Inst.UniformScale * Inst.NonUniformScale.Y;
        const float Sz = Inst.UniformScale * Inst.NonUniformScale.Z;
        const float MaxS = std::max({ std::abs(Sx), std::abs(Sy), std::abs(Sz), 1.0e-4f });
        const SurfelLatticeParams Params = SelectAdaptiveLatticeParamsForBounds(*Inst.PyramidAsset, MaxS, BaseSpacingM);
        const float LocalSpacing = std::max(0.02f, Params.FinestSpacingM / MaxS);

        std::shared_ptr<const SurfelLodForest> ForestPtr {};
        auto It = PyramidForestCache.find(Inst.PyramidAsset);
        if (It != PyramidForestCache.end() &&
            std::abs(It->second.SpacingM - LocalSpacing) < 1.0e-3f &&
            It->second.DefaultMat == Inst.MaterialSlot)
        {
            ForestPtr = It->second.Forest;
        }
        else
        {
            const float    MaxSpacingM = 16.0f / MaxS;
            const uint64_t ContentHash = ComputeSurfelLodContentHash(
                *Inst.PyramidAsset, Inst.MaterialSlot, LocalSpacing, Params.RadiusRatio, Params.MaxPerVoxel, MaxSpacingM);
            char CacheName[40] {};
            std::snprintf(CacheName, sizeof(CacheName), "%016llx.fslh", static_cast<unsigned long long>(ContentHash));
            const std::filesystem::path BakedPath = std::filesystem::path(".cache") / "SurfelLodBaked" / CacheName;

            std::shared_ptr<SurfelLodForest> Built {};
            SurfelLodForest LoadedForest {};
            if (LoadSurfelLodForestFromFile(BakedPath, ContentHash, LoadedForest) && LoadedForest.NodeCount > 0u)
            {
                ++BakedLodCacheHits;
                Built = std::make_shared<SurfelLodForest>(std::move(LoadedForest));
            }
            else
            {
                ++BakedLodCacheMisses;
                auto Leaves = GenerateLatticeSurfelsForPyramid(
                    *Inst.PyramidAsset, Scene.MaterialRegister, Inst.MaterialSlot, LocalSpacing, Params.MaxPerVoxel);
                if (!Leaves.empty())
                {
                    std::vector<SurfelLodBuildObject> BuildObjs {};
                    BuildObjs.push_back(SurfelLodBuildObject {
                        static_cast<uint16_t>(Idx & 0xFFFFu),
                        std::move(Leaves),
                        LocalSpacing,
                        Params.RadiusRatio,
                        Params.MaxPerVoxel,
                    });
                    Built = std::make_shared<SurfelLodForest>(BuildSurfelLodForest(BuildObjs, MaxSpacingM));
                    (void)SaveSurfelLodForestToFile(BakedPath, *Built, ContentHash);
                }
            }

            if (Built && Built->NodeCount > 0u)
            {
                CachedPyramidForest EntryCache {};
                EntryCache.SpacingM   = LocalSpacing;
                EntryCache.DefaultMat = Inst.MaterialSlot;
                EntryCache.Forest     = Built;
                if (!Inst.PyramidAsset->Positions.empty())
                {
                    float Mn[3] = {  1.0e30f,  1.0e30f,  1.0e30f };
                    float Mx[3] = { -1.0e30f, -1.0e30f, -1.0e30f };
                    for (const auto& V : Inst.PyramidAsset->Positions)
                    {
                        Mn[0] = std::min(Mn[0], V.X); Mn[1] = std::min(Mn[1], V.Y); Mn[2] = std::min(Mn[2], V.Z);
                        Mx[0] = std::max(Mx[0], V.X); Mx[1] = std::max(Mx[1], V.Y); Mx[2] = std::max(Mx[2], V.Z);
                    }
                    std::memcpy(EntryCache.LocalMin, Mn, sizeof(Mn));
                    std::memcpy(EntryCache.LocalMax, Mx, sizeof(Mx));
                }
                else
                {
                    EntryCache.LocalMin[0] = -Inst.LocalHalfExtents.X; EntryCache.LocalMin[1] = -Inst.LocalHalfExtents.Y; EntryCache.LocalMin[2] = -Inst.LocalHalfExtents.Z;
                    EntryCache.LocalMax[0] =  Inst.LocalHalfExtents.X; EntryCache.LocalMax[1] =  Inst.LocalHalfExtents.Y; EntryCache.LocalMax[2] =  Inst.LocalHalfExtents.Z;
                }
                PyramidForestCache[Inst.PyramidAsset] = std::move(EntryCache);
                ForestPtr = std::move(Built);
            }
        }

        if (!ForestPtr || ForestPtr->NodeCount == 0u) continue;

        SurfelForestEntry Entry {};
        Entry.Forest = std::move(ForestPtr);
        Entry.Pose   = SurfelInstancePose {
            Idx,
            Inst.WorldTranslation,
            { Sx, Sy, Sz },
            Inst.RotationZDegrees * (kPiF / 180.0f),
            Inst.MaterialSlot,
            Inst.VisibilityEnabled,
        };
        Entry.ErrorScale = 1.0f;
        Entry.IsDynamic  = (Idx == 0u);
        Entries.push_back(std::move(Entry));
    }

    Field.Initialize(std::move(Entries), Scene.MaterialRegister, kSurfelPoolCapacity);
    NeedsWarmup          = true;
    HasPrevFrameHistory  = false;
    SurfelIrrLatestIsB   = 0u;
    InternalFrameCounter = 0u;
    PrevInstancePoses.clear();
}

void HtmlSurfelGiRenderPass::UploadMaterialsAndLuminairesIfNeeded(
    VkCommandBuffer Cmd, uint32_t RingSlot, const WorldSceneSpecification& Scene, bool Force,
    bool& OutLightsChanged, bool& OutLumTopologyChanged)
{
    OutLightsChanged      = false;
    OutLumTopologyChanged = false;

    // 1. Materials signature & upload (80 B/material)
    const uint32_t MatSlotCount = Scene.MaterialRegister.QuerySlotCount();
    uint64_t MatSig = MixHash64(0x517CC1B727220A95ull, MatSlotCount);
    for (uint32_t I = 0u; I < MatSlotCount; ++I)
    {
        const auto& M = Scene.MaterialRegister.InspectAuthoredMaterial(static_cast<uint16_t>(I));
        MatSig = MixHash64(MatSig, FloatBits(M.Diffuse.BaseColor.R));
        MatSig = MixHash64(MatSig, FloatBits(M.Diffuse.BaseColor.G));
        MatSig = MixHash64(MatSig, FloatBits(M.Diffuse.BaseColor.B));
        MatSig = MixHash64(MatSig, FloatBits(M.Specular.Roughness));
        MatSig = MixHash64(MatSig, FloatBits(M.Specular.Metalness));
        MatSig = MixHash64(MatSig, FloatBits(M.PorosityLight.EmissionLuminanceNits));
        MatSig = MixHash64(MatSig, FloatBits(M.PorosityLight.BlackbodyTemperatureKelvin));
    }

    if (Force || MatSig != CachedMaterialSig)
    {
        CachedMaterialSig = MatSig;
        const uint32_t MatCount = std::max<uint32_t>(1u, MatSlotCount);
        std::vector<GpuSurfelMaterial80> PackedMats(MatCount);
        for (uint32_t I = 0u; I < MatSlotCount; ++I)
        {
            const auto& M = Scene.MaterialRegister.InspectAuthoredMaterial(static_cast<uint16_t>(I));
            auto& G = PackedMats[I];
            G.AlbedoRoughness[0]  = M.Diffuse.BaseColor.R * M.Diffuse.BaseWeight;
            G.AlbedoRoughness[1]  = M.Diffuse.BaseColor.G * M.Diffuse.BaseWeight;
            G.AlbedoRoughness[2]  = M.Diffuse.BaseColor.B * M.Diffuse.BaseWeight;
            G.AlbedoRoughness[3]  = M.Specular.Roughness;
            G.MetalCoatSpecIor[0] = M.Specular.Metalness;
            G.MetalCoatSpecIor[1] = M.Clearcoat.CoatWeight;
            G.MetalCoatSpecIor[2] = M.Clearcoat.CoatRoughness;
            G.MetalCoatSpecIor[3] = M.Specular.DielectricIOR;

            const auto Emit = MaterialSpace::Scattering::EvaluatePlanckianBlackbodyRadiance(M.PorosityLight);
            G.EmissiveRadiancePad[0] = Emit.R;
            G.EmissiveRadiancePad[1] = Emit.G;
            G.EmissiveRadiancePad[2] = Emit.B;
            G.EmissiveRadiancePad[3] = M.Specular.SpecularWeight;

            uint32_t Flags = 0u;
            if (M.Transmission.TransmissionWeight > 0.35f && M.Transmission.ThinWalledSlab) Flags |= 1u;
            G.TransmissionFlags[0] = M.Transmission.TransmissionWeight;
            G.TransmissionFlags[1] = U32BitsToFloat(Flags);
            G.TransmissionFlags[2] = M.Diffuse.DiffuseRoughness;
            G.TransmissionFlags[3] = M.Clearcoat.CoatIOR;
        }
        (void)EnsureDeviceBuffer(SurfelMaterialBuffer, PackedMats.size() * sizeof(GpuSurfelMaterial80), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        StageCopyToDevice(Cmd, RingSlot, SurfelMaterialBuffer.BufferHandle, 0ull, PackedMats.data(), PackedMats.size() * sizeof(GpuSurfelMaterial80));
        UploadedMatCount = MatCount;
        if (!Force)
        {
            Field.RefreshAllGeometry(Scene.MaterialRegister);
        }
    }

    // 2. Luminaires + IES profiles signature & upload (complete hash incl. all light params & emissive mesh transforms!)
    std::vector<uint8_t> EmissiveMatMask(MatSlotCount, 0u);
    bool AnyEmissiveMat = false;
    for (uint32_t I = 0u; I < MatSlotCount; ++I)
    {
        const auto& M = Scene.MaterialRegister.InspectAuthoredMaterial(static_cast<uint16_t>(I));
        const auto Emit = MaterialSpace::Scattering::EvaluatePlanckianBlackbodyRadiance(M.PorosityLight);
        if (Emit.R * 0.2126f + Emit.G * 0.7152f + Emit.B * 0.0722f > 0.15f)
        {
            EmissiveMatMask[I] = 1u;
            AnyEmissiveMat     = true;
        }
    }

    uint64_t LumSig = MixHash64(0x9E3779B97F4A7C15ull, Scene.AreaLights.size());
    LumSig = MixHash64(LumSig, Scene.PhotometricRadiators.size());
    LumSig = MixHash64(LumSig, Scene.PointLights.size());
    LumSig = MixHash64(LumSig, Scene.PhotometricProfiles.size());
    LumSig = MixHash64(LumSig, Scene.StaticLightGeneration);
    LumSig = MixHash64(LumSig, Scene.DynamicLightGeneration);
    LumSig = MixHash64(LumSig, CachedMaterialSig);

    // Hash full directional sun parameters
    LumSig = MixHash64(LumSig, FloatBits(Scene.Sun.SolarIrradiance.R));
    LumSig = MixHash64(LumSig, FloatBits(Scene.Sun.SolarIrradiance.G));
    LumSig = MixHash64(LumSig, FloatBits(Scene.Sun.SolarIrradiance.B));
    LumSig = MixHash64(LumSig, FloatBits(Scene.Sun.DirectionToSun.X));
    LumSig = MixHash64(LumSig, FloatBits(Scene.Sun.DirectionToSun.Y));
    LumSig = MixHash64(LumSig, FloatBits(Scene.Sun.DirectionToSun.Z));
    LumSig = MixHash64(LumSig, FloatBits(Scene.Sun.SunAngularRadiusRadians));

    // Hash full AreaQuad parameters
    for (const auto& Q : Scene.AreaLights)
    {
        LumSig = MixHash64(LumSig, FloatBits(Q.CenterWorld.X));
        LumSig = MixHash64(LumSig, FloatBits(Q.CenterWorld.Y));
        LumSig = MixHash64(LumSig, FloatBits(Q.CenterWorld.Z));
        LumSig = MixHash64(LumSig, FloatBits(Q.RightTangent.X));
        LumSig = MixHash64(LumSig, FloatBits(Q.RightTangent.Y));
        LumSig = MixHash64(LumSig, FloatBits(Q.RightTangent.Z));
        LumSig = MixHash64(LumSig, FloatBits(Q.UpBitangent.X));
        LumSig = MixHash64(LumSig, FloatBits(Q.UpBitangent.Y));
        LumSig = MixHash64(LumSig, FloatBits(Q.UpBitangent.Z));
        LumSig = MixHash64(LumSig, FloatBits(Q.HalfWidthMeters));
        LumSig = MixHash64(LumSig, FloatBits(Q.HalfHeightMeters));
        LumSig = MixHash64(LumSig, FloatBits(Q.EmittedRadiance.R));
        LumSig = MixHash64(LumSig, FloatBits(Q.EmittedRadiance.G));
        LumSig = MixHash64(LumSig, FloatBits(Q.EmittedRadiance.B));
        LumSig = MixHash64(LumSig, Q.TwoSidedEmission ? 1ull : 0ull);
    }

    // Hash full Photometric IES parameters
    for (const auto& Ies : Scene.PhotometricRadiators)
    {
        LumSig = MixHash64(LumSig, FloatBits(Ies.PositionWorld.X));
        LumSig = MixHash64(LumSig, FloatBits(Ies.PositionWorld.Y));
        LumSig = MixHash64(LumSig, FloatBits(Ies.PositionWorld.Z));
        LumSig = MixHash64(LumSig, FloatBits(Ies.BeamAxis.X));
        LumSig = MixHash64(LumSig, FloatBits(Ies.BeamAxis.Y));
        LumSig = MixHash64(LumSig, FloatBits(Ies.BeamAxis.Z));
        LumSig = MixHash64(LumSig, FloatBits(Ies.ZeroAzimuthAxis.X));
        LumSig = MixHash64(LumSig, FloatBits(Ies.ZeroAzimuthAxis.Y));
        LumSig = MixHash64(LumSig, FloatBits(Ies.ZeroAzimuthAxis.Z));
        LumSig = MixHash64(LumSig, FloatBits(Ies.PeakIntensityRgb.R));
        LumSig = MixHash64(LumSig, FloatBits(Ies.PeakIntensityRgb.G));
        LumSig = MixHash64(LumSig, FloatBits(Ies.PeakIntensityRgb.B));
        LumSig = MixHash64(LumSig, FloatBits(Ies.RadiusMeters));
        LumSig = MixHash64(LumSig, FloatBits(Ies.RangeMeters));
        LumSig = MixHash64(LumSig, Ies.ProfileOrdinal);
    }

    // Hash full PointLight parameters
    for (const auto& Pt : Scene.PointLights)
    {
        LumSig = MixHash64(LumSig, FloatBits(Pt.PositionWorld.X));
        LumSig = MixHash64(LumSig, FloatBits(Pt.PositionWorld.Y));
        LumSig = MixHash64(LumSig, FloatBits(Pt.PositionWorld.Z));
        LumSig = MixHash64(LumSig, FloatBits(Pt.Color.R));
        LumSig = MixHash64(LumSig, FloatBits(Pt.Color.G));
        LumSig = MixHash64(LumSig, FloatBits(Pt.Color.B));
        LumSig = MixHash64(LumSig, FloatBits(Pt.Intensity));
        LumSig = MixHash64(LumSig, FloatBits(Pt.RadiusMeters));
        LumSig = MixHash64(LumSig, FloatBits(Pt.RangeMeters));
    }

    // Hash all emissive ClusterInstances transforms so gizmo-dragging emissive meshes/orbs updates lighting immediately!
    if (AnyEmissiveMat)
    {
        for (uint32_t Idx = 0u; Idx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++Idx)
        {
            const auto& Inst = Scene.ClusterInstances[Idx];
            if (Inst.PyramidAsset == nullptr) continue;
            bool IsEmissiveInst = (Inst.MaterialSlot < MatSlotCount && EmissiveMatMask[Inst.MaterialSlot] != 0u);
            if (!IsEmissiveInst)
            {
                const auto& Pyr = *Inst.PyramidAsset;
                const uint32_t FinestCount = (Pyr.FinestClusterCount > 0u)
                    ? std::min<uint32_t>(Pyr.FinestClusterCount, static_cast<uint32_t>(Pyr.Clusters.size()))
                    : static_cast<uint32_t>(Pyr.Clusters.size());
                for (uint32_t C = 0u; C < FinestCount && !IsEmissiveInst; ++C)
                {
                    const auto& Cl = Pyr.Clusters[C];
                    if (Cl.HierarchyLevel != 0u || Cl.TriangleCount == 0u) continue;
                    for (uint32_t K = 0u; K < Cl.TriangleCount; ++K)
                    {
                        const uint32_t TriIdx = Cl.TriangleStartOffset + K;
                        if (TriIdx >= Pyr.Triangles.size()) break;
                        const uint16_t MatSlot = (Pyr.Triangles[TriIdx].MaterialOrdinal != 0u)
                            ? Pyr.Triangles[TriIdx].MaterialOrdinal
                            : Inst.MaterialSlot;
                        if (MatSlot < MatSlotCount && EmissiveMatMask[MatSlot] != 0u)
                        {
                            IsEmissiveInst = true;
                            break;
                        }
                    }
                }
            }
            if (IsEmissiveInst)
            {
                const bool EmVisible = Inst.VisibilityEnabled && (Inst.UniformScale > 1.0e-4f);
                LumSig = MixHash64(LumSig, Idx);
                LumSig = MixHash64(LumSig, EmVisible ? 1ull : 0ull);
                LumSig = MixHash64(LumSig, Inst.MaterialSlot);
                LumSig = MixHash64(LumSig, FloatBits(Inst.UniformScale));
                LumSig = MixHash64(LumSig, FloatBits(Inst.WorldTranslation.X));
                LumSig = MixHash64(LumSig, FloatBits(Inst.WorldTranslation.Y));
                LumSig = MixHash64(LumSig, FloatBits(Inst.WorldTranslation.Z));
                LumSig = MixHash64(LumSig, FloatBits(Inst.RotationZDegrees));
                LumSig = MixHash64(LumSig, FloatBits(Inst.UniformScale));
                LumSig = MixHash64(LumSig, FloatBits(Inst.NonUniformScale.X));
                LumSig = MixHash64(LumSig, FloatBits(Inst.NonUniformScale.Y));
                LumSig = MixHash64(LumSig, FloatBits(Inst.NonUniformScale.Z));
            }
        }
    }

    if (Force || LumSig != CachedLuminaireSig)
    {
        CachedLuminaireSig = LumSig;
        OutLightsChanged   = !Force;
        PackedSurfelLuminaires Packed = PackUnifiedSurfelLuminaires(Scene);
        const bool FluxStepChanged =
            !Force && (CachedTotalLumFlux >= 0.0f) &&
            ((CachedTotalLumFlux > 1.0e-3f && Packed.TotalFluxPower < CachedTotalLumFlux * 0.65f) ||
             (Packed.TotalFluxPower > std::max(0.10f, CachedTotalLumFlux * 1.50f)) ||
             (CachedTotalLumFlux > 1.0e-3f && Packed.TotalFluxPower <= 1.0e-3f));
        OutLumTopologyChanged =
            !Force &&
            (((CachedLumTopologySig != 0ull) && (Packed.TopologyHash != CachedLumTopologySig)) || FluxStepChanged);
        CachedLumTopologySig  = Packed.TopologyHash;
        CachedTotalLumFlux    = Packed.TotalFluxPower;
        UploadedLumCount      = static_cast<uint32_t>(Packed.Luminaires.size());
        UploadedIesCount      = Packed.IesCount;

        if (Packed.Luminaires.empty()) Packed.Luminaires.emplace_back();
        (void)EnsureDeviceBuffer(SurfelLuminaireBuffer, Packed.Luminaires.size() * sizeof(GpuSurfelLuminaire64), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        StageCopyToDevice(Cmd, RingSlot, SurfelLuminaireBuffer.BufferHandle, 0ull, Packed.Luminaires.data(), Packed.Luminaires.size() * sizeof(GpuSurfelLuminaire64));

        (void)EnsureDeviceBuffer(SurfelIesBuffer, Packed.IesProfiles.size() * sizeof(float), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        StageCopyToDevice(Cmd, RingSlot, SurfelIesBuffer.BufferHandle, 0ull, Packed.IesProfiles.data(), Packed.IesProfiles.size() * sizeof(float));
    }
}

bool HtmlSurfelGiRenderPass::RecordSurfelGiFrame(
    VkCommandBuffer                 Cmd,
    uint32_t                        FrameSlot,
    const WorldRenderConfiguration& Config,
    uint32_t                        CallerFrameIndex,
    const PerspectiveCameraBasis&   Camera,
    const WorldSceneSpecification&  Scene,
    const SurfelGiExternalBindings& Ext,
    VkQueryPool                     TimestampPool,
    uint32_t                        TimestampBaseSlot)
{
    if (!Initialized || BoundDevice == nullptr || Cmd == VK_NULL_HANDLE)
    {
        return false;
    }

    const uint32_t W = std::max<uint32_t>(1u, Camera.ViewportWidthPx);
    const uint32_t H = std::max<uint32_t>(1u, Camera.ViewportHeightPx);
    if (!EnsureViewportImages(W, H))
    {
        return false;
    }

    const uint32_t RingSlot = FrameSlot % kStagingRingSlots;
    StagingCursor[RingSlot] = 0ull;
    ComputeEncoder.SelectDescriptorRingSlot(FrameSlot % 4u);
    ComputeEncoder.ResetTransientDescriptors();

    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, TimestampPool, TimestampBaseSlot + 0u);
    }

    // 1. One-time STBN blue-noise + dummy zero buffer upload
    if (!BlueNoiseUploaded)
    {
        StageCopyToDevice(Cmd, RingSlot, SurfelBlueNoiseBuffer.BufferHandle, 0ull, kSurfelBlueNoiseRanks.data(), kSurfelBlueNoiseRanks.size() * sizeof(uint32_t));
        const std::array<uint32_t, 64u> ZeroWords {};
        StageCopyToDevice(Cmd, RingSlot, DummyZeroBuffer.BufferHandle, 0ull, ZeroWords.data(), sizeof(ZeroWords));
        BlueNoiseUploaded = true;
    }

    // 2. Initial viewport image layout transition to GENERAL (including ReSTIR reservoirs & all 5 Hi-Z Depth Pyramid mips!)
    if (ViewportImagesNeedInitTransition)
    {
        const std::array<VkImage, 24u> AllImgs = {{
            GBufPosMat.ImageHandle, GBufNormDepA.ImageHandle, GBufNormDepB.ImageHandle, GBufGeomNorm.ImageHandle,
            RestirResA0.ImageHandle, RestirResB0.ImageHandle, RestirResA1.ImageHandle, RestirResB1.ImageHandle,
            RawDiff.ImageHandle, RawSpec.ImageHandle, HistDiffA.ImageHandle, HistDiffB.ImageHandle,
            HistSpecA.ImageHandle, HistSpecB.ImageHandle, HistGiA.ImageHandle, HistGiB.ImageHandle,
            HistReflA.ImageHandle, HistReflB.ImageHandle, DisplayRgba8.ImageHandle, DummyVisUint.ImageHandle,
            GtaoBentVis.ImageHandle, HalfReflRadDist.ImageHandle, HalfReflMeta.ImageHandle, FilteredRefl.ImageHandle,
        }};
        TransitionImagesToGeneral(Cmd, AllImgs, VK_IMAGE_LAYOUT_UNDEFINED);

        if (HiZDepthPyramid.ImageHandle != VK_NULL_HANDLE && HiZDepthMipCount > 0u)
        {
            VkImageMemoryBarrier HiZBar {};
            HiZBar.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            HiZBar.srcAccessMask       = 0u;
            HiZBar.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            HiZBar.oldLayout           = VK_IMAGE_LAYOUT_UNDEFINED;
            HiZBar.newLayout           = VK_IMAGE_LAYOUT_GENERAL;
            HiZBar.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            HiZBar.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            HiZBar.image               = HiZDepthPyramid.ImageHandle;
            HiZBar.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, HiZDepthMipCount, 0u, 1u };
            vkCmdPipelineBarrier(
                Cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                0u, 0u, nullptr, 0u, nullptr, 1u, &HiZBar);
        }
        ViewportImagesNeedInitTransition = false;
    }

    // 3. Build / sync Surfel LOD forests, materials, luminaires & rigid-body poses
    const float BaseSpacingM = std::clamp(Config.SurfelBaseSpacingM, 0.10f, 0.60f);
    bool FieldRebuilt       = false;
    bool LightsChanged      = false;
    bool LumTopologyChanged = false;
    RebuildSceneFieldIfNeeded(Scene, BaseSpacingM, FieldRebuilt);
    UploadMaterialsAndLuminairesIfNeeded(Cmd, RingSlot, Scene, FieldRebuilt, LightsChanged, LumTopologyChanged);

    // Build per-instance pose & motion records (Z-up yaw + translation) reusing persistent scratch vectors
    const uint32_t InstCount = std::max<uint32_t>(1u, static_cast<uint32_t>(Scene.ClusterInstances.size()));
    ScratchCurrPoses.resize(Scene.ClusterInstances.size());
    ScratchMotionRecs.assign(InstCount, GpuSurfelInstanceMotion32 {});
    auto& CurrPoses  = ScratchCurrPoses;
    auto& MotionRecs = ScratchMotionRecs;
    bool AnyInstanceMoved = false;

    for (uint32_t I = 0u; I < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++I)
    {
        const auto& Inst = Scene.ClusterInstances[I];
        const float YawRad = Inst.RotationZDegrees * (kPiF / 180.0f);
        CurrPoses[I] = SurfelInstancePose {
            I,
            Inst.WorldTranslation,
            { Inst.UniformScale * Inst.NonUniformScale.X, Inst.UniformScale * Inst.NonUniformScale.Y, Inst.UniformScale * Inst.NonUniformScale.Z },
            YawRad,
            Inst.MaterialSlot,
            Inst.VisibilityEnabled,
        };
        const bool HasPrev = (I < PrevInstancePoses.size());
        const auto PrevP   = HasPrev ? PrevInstancePoses[I] : CurrPoses[I];
        if (HasPrev && (std::abs(PrevP.WorldTranslation.X - CurrPoses[I].WorldTranslation.X) > 1.0e-5f ||
                        std::abs(PrevP.WorldTranslation.Y - CurrPoses[I].WorldTranslation.Y) > 1.0e-5f ||
                        std::abs(PrevP.WorldTranslation.Z - CurrPoses[I].WorldTranslation.Z) > 1.0e-5f ||
                        std::abs(PrevP.YawRadians - YawRad) > 1.0e-5f))
        {
            AnyInstanceMoved = true;
        }
        MotionRecs[I].CurrTransAndYaw[0] = Inst.WorldTranslation.X;
        MotionRecs[I].CurrTransAndYaw[1] = Inst.WorldTranslation.Y;
        MotionRecs[I].CurrTransAndYaw[2] = Inst.WorldTranslation.Z;
        MotionRecs[I].CurrTransAndYaw[3] = YawRad;
        MotionRecs[I].PrevTransAndYaw[0] = PrevP.WorldTranslation.X;
        MotionRecs[I].PrevTransAndYaw[1] = PrevP.WorldTranslation.Y;
        MotionRecs[I].PrevTransAndYaw[2] = PrevP.WorldTranslation.Z;
        MotionRecs[I].PrevTransAndYaw[3] = PrevP.YawRadians;
    }
    PrevInstancePoses = CurrPoses;
    UploadedInstCount = InstCount;
    (void)EnsureDeviceBuffer(SurfelInstanceMotionBuffer, MotionRecs.size() * sizeof(GpuSurfelInstanceMotion32), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    StageCopyToDevice(Cmd, RingSlot, SurfelInstanceMotionBuffer.BufferHandle, 0ull, MotionRecs.data(), MotionRecs.size() * sizeof(GpuSurfelInstanceMotion32));

    // 4. Update Toroidal Clipmap Residency & stage delta uploads
    SurfelResidencyDelta Delta {};
    const bool HasDelta = Field.Update(
        Camera.CameraOrigin,
        std::clamp(Config.SurfelLodDetail, 0.25f, 2.0f),
        Config.SurfelFreezeRadiosity && !NeedsWarmup,
        FieldRebuilt || NeedsWarmup,
        CurrPoses,
        Scene.MaterialRegister,
        Delta);

    if (HasDelta)
    {
        ActiveClipmapOrigins = Delta.Origins;
        if (Delta.HasGeometryDelta && !Delta.GeometryF32.empty())
        {
            StageCopyToDevice(
                Cmd, RingSlot, SurfelGeomBuffer.BufferHandle,
                static_cast<uint64_t>(Delta.GeometryMinSlot) * 48ull,
                Delta.GeometryF32.data(), Delta.GeometryF32.size() * sizeof(float));
        }
        if (Delta.GridTotalWords > 0u)
        {
            const uint64_t NeedBytes = static_cast<uint64_t>(Delta.GridTotalWords) * sizeof(uint32_t);
            if (NeedBytes > SurfelGridBuffer.ByteCapacity)
            {
                (void)EnsureDeviceBuffer(SurfelGridBuffer, NeedBytes + NeedBytes / 2ull + 262144ull, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
            }
            for (const auto& Slice : Delta.GridUploads)
            {
                if (!Slice.Data.empty())
                {
                    StageCopyToDevice(
                        Cmd, RingSlot, SurfelGridBuffer.BufferHandle,
                        static_cast<uint64_t>(Slice.WordOffset) * sizeof(uint32_t),
                        Slice.Data.data(), Slice.Data.size() * sizeof(uint32_t));
                }
            }
        }
        if (Delta.TransferCount > 0u && !Delta.TransferWords.empty())
        {
            StageCopyToDevice(
                Cmd, RingSlot, SurfelTransferBuffer.BufferHandle, 0ull,
                Delta.TransferWords.data(), Delta.TransferWords.size() * sizeof(uint32_t));
        }
    }

    RecordComputeToComputeBarrier(Cmd);

    // 5. Build Camera Basis + SameFrameParityRepeat check
    const OrthonormalCameraBasis Basis = ComputeCameraBasis(Camera);
    const float Aspect = static_cast<float>(W) / static_cast<float>(H);
    const float TanY   = std::tan(0.5f * Camera.VerticalFovRadians);
    const float TanX   = TanY * Aspect;

    const float CamOriginTanX[4]  = { Camera.CameraOrigin.X, Camera.CameraOrigin.Y, Camera.CameraOrigin.Z, TanX };
    const float CamRightTanY[4]   = { Basis.RightAxis.X,     Basis.RightAxis.Y,     Basis.RightAxis.Z,     TanY };
    const float CamUpNearZ[4]     = { Basis.UpAxis.X,        Basis.UpAxis.Y,        Basis.UpAxis.Z,        Camera.NearClipMeters };
    const float CamForwardFarZ[4] = { Basis.ForwardAxis.X,   Basis.ForwardAxis.Y,   Basis.ForwardAxis.Z,   Camera.FarClipMeters };

    const bool ExactSameCamera =
        (std::memcmp(CamOriginTanX,  PrevCamOriginTanX,  sizeof(CamOriginTanX))  == 0) &&
        (std::memcmp(CamRightTanY,   PrevCamRightTanY,   sizeof(CamRightTanY))   == 0) &&
        (std::memcmp(CamUpNearZ,     PrevCamUpNearZ,     sizeof(CamUpNearZ))     == 0) &&
        (std::memcmp(CamForwardFarZ, PrevCamForwardFarZ, sizeof(CamForwardFarZ)) == 0);
    const bool SameFrameParityRepeat = (!NeedsWarmup && !FieldRebuilt && !AnyInstanceMoved && !LightsChanged &&
                                        ExactSameCamera &&
                                        CallerFrameIndex == LastCallerFrameIndex &&
                                        Config.SurfelGiRenderMode == LastRenderMode &&
                                        Config.DebugChannel == LastDebugChannel &&
                                        Config.SelectedClusterInstanceIndex == LastSelectedInstanceIdx &&
                                        HasPrevFrameHistory);
    if (!HasPrevFrameHistory || Config.SurfelGiRenderMode != LastRenderMode || Config.DebugChannel != LastDebugChannel)
    {
        std::memcpy(PrevCamOriginTanX,  CamOriginTanX,  sizeof(CamOriginTanX));
        std::memcpy(PrevCamRightTanY,   CamRightTanY,   sizeof(CamRightTanY));
        std::memcpy(PrevCamUpNearZ,     CamUpNearZ,     sizeof(CamUpNearZ));
        std::memcpy(PrevCamForwardFarZ, CamForwardFarZ, sizeof(CamForwardFarZ));
    }

    const bool AnyDynamicEvent = LightsChanged || AnyInstanceMoved;
    if (AnyDynamicEvent)
    {
        // Short 8-frame settle tail instead of 14 frames so surfel radiosity & ReSTIR settle quickly.
        LightBurstFramesRemaining = 8u;
    }

    // Precompute tight screen-space AABB for the selected cluster instance so Pass 6's
    // outline dilation skips ~85-97% of the screen in O(1) with pixel-identical silhouettes.
    uint32_t OutlineMinXY = 0u;
    uint32_t OutlineMaxXY = ((W > 0u ? (W - 1u) : 0u) & 0xFFFFu) | (((H > 0u ? (H - 1u) : 0u) & 0xFFFFu) << 16u);
    if (Config.SelectedClusterInstanceIndex != 0xFFFFFFFFu &&
        Config.SelectedClusterInstanceIndex < Scene.ClusterInstances.size())
    {
        const auto& SelInst = Scene.ClusterInstances[Config.SelectedClusterInstanceIndex];
        if (SelInst.VisibilityEnabled && SelInst.PyramidAsset != nullptr)
        {
            const auto CacheIt = PyramidForestCache.find(SelInst.PyramidAsset);
            if (CacheIt != PyramidForestCache.end())
            {
                const float Sx   = std::max(1.0e-4f, SelInst.UniformScale * SelInst.NonUniformScale.X);
                const float Sy   = std::max(1.0e-4f, SelInst.UniformScale * SelInst.NonUniformScale.Y);
                const float Sz   = std::max(1.0e-4f, SelInst.UniformScale * SelInst.NonUniformScale.Z);
                const float YawR = SelInst.RotationZDegrees * (kPiF / 180.0f);
                const float CosY = std::cos(YawR);
                const float SinY = std::sin(YawR);
                const float* Mn  = CacheIt->second.LocalMin;
                const float* Mx  = CacheIt->second.LocalMax;
                float ScMinX = static_cast<float>(W), ScMinY = static_cast<float>(H);
                float ScMaxX = -1.0f,                 ScMaxY = -1.0f;
                bool AllInFront = true;
                for (int Corner = 0; Corner < 8; ++Corner)
                {
                    const float Lx = ((Corner & 1) ? Mx[0] : Mn[0]) * Sx;
                    const float Ly = ((Corner & 2) ? Mx[1] : Mn[1]) * Sy;
                    const float Lz = ((Corner & 4) ? Mx[2] : Mn[2]) * Sz;
                    const float Wx = SelInst.WorldTranslation.X + (CosY * Lx - SinY * Ly);
                    const float Wy = SelInst.WorldTranslation.Y + (SinY * Lx + CosY * Ly);
                    const float Wz = SelInst.WorldTranslation.Z + Lz;
                    const float Rx = Wx - Camera.CameraOrigin.X;
                    const float Ry = Wy - Camera.CameraOrigin.Y;
                    const float Rz = Wz - Camera.CameraOrigin.Z;
                    const float Vz = Rx * Basis.ForwardAxis.X + Ry * Basis.ForwardAxis.Y + Rz * Basis.ForwardAxis.Z;
                    if (Vz <= std::max(0.05f, Camera.NearClipMeters))
                    {
                        AllInFront = false;
                        break;
                    }
                    const float Vx   = Rx * Basis.RightAxis.X + Ry * Basis.RightAxis.Y + Rz * Basis.RightAxis.Z;
                    const float Vy   = Rx * Basis.UpAxis.X    + Ry * Basis.UpAxis.Y    + Rz * Basis.UpAxis.Z;
                    const float NdcX = Vx / (Vz * std::max(1.0e-5f, TanX));
                    const float NdcY = Vy / (Vz * std::max(1.0e-5f, TanY));
                    const float PxX  = (NdcX * 0.5f + 0.5f) * static_cast<float>(W) - 0.5f;
                    const float PxY  = (0.5f - NdcY * 0.5f) * static_cast<float>(H) - 0.5f;
                    ScMinX = std::min(ScMinX, PxX);
                    ScMinY = std::min(ScMinY, PxY);
                    ScMaxX = std::max(ScMaxX, PxX);
                    ScMaxY = std::max(ScMaxY, PxY);
                }
                if (AllInFront)
                {
                    const float Pad = std::clamp(Config.SelectionOutlineWidthPx, 1.0f, 3.0f) + 5.0f;
                    const int32_t X0 = std::clamp(static_cast<int32_t>(std::floor(ScMinX - Pad)), 0, static_cast<int32_t>(W) - 1);
                    const int32_t Y0 = std::clamp(static_cast<int32_t>(std::floor(ScMinY - Pad)), 0, static_cast<int32_t>(H) - 1);
                    const int32_t X1 = std::clamp(static_cast<int32_t>(std::ceil(ScMaxX + Pad)),  0, static_cast<int32_t>(W) - 1);
                    const int32_t Y1 = std::clamp(static_cast<int32_t>(std::ceil(ScMaxY + Pad)),  0, static_cast<int32_t>(H) - 1);
                    if (X0 > X1 || Y0 > Y1)
                    {
                        // Selected object is completely off-screen
                        OutlineMinXY = (W & 0xFFFFu) | ((H & 0xFFFFu) << 16u);
                        OutlineMaxXY = 0u;
                    }
                    else
                    {
                        OutlineMinXY = (static_cast<uint32_t>(X0) & 0xFFFFu) | ((static_cast<uint32_t>(Y0) & 0xFFFFu) << 16u);
                        OutlineMaxXY = (static_cast<uint32_t>(X1) & 0xFFFFu) | ((static_cast<uint32_t>(Y1) & 0xFFFFu) << 16u);
                    }
                }
            }
        }
    }

    const bool IsHardwareGpu = BoundDevice->QueryHardwareAccelerated();
    const uint32_t WarmupPasses = NeedsWarmup
        ? (IsHardwareGpu ? std::clamp(Config.SurfelWarmupBounces, 2u, 12u) : 4u)
        : 0u;
    const float RaysPerSurfel = IsHardwareGpu
        ? ((Config.SurfelGiTier == SurfelGiQualityTier::HighFullDynamic) ? 3.0f : 2.0f)
        : 2.0f;
    const bool DynamicActive = Config.SurfelDynamicSceneMode || AnyDynamicEvent || (LightBurstFramesRemaining > 0u);
    const bool RunHiZGtao    = Config.HiZGtaoEnabled || Config.DebugChannel == 28u || Config.DebugChannel == 29u || Config.DebugChannel == 9u;
    LastFrameHiZGtaoActive   = RunHiZGtao;

    // Helper to write a UBO slice and return its byte offset
    uint32_t NextUboSlice = 0u;
    auto WriteUboSlice = [&](uint32_t FrameIdxVal, float WarmupFlagVal, bool EnablePrevHist) -> uint64_t
    {
        const uint32_t SliceIdx = std::min(NextUboSlice++, kMaxUboSlicesPerSlot - 1u);
        const uint64_t OffsetB  = static_cast<uint64_t>(SliceIdx) * kUboSliceStrideB;

        GpuSurfelGiFrameUniforms U {};
        std::memcpy(U.CamOriginTanX,      CamOriginTanX,      sizeof(CamOriginTanX));
        std::memcpy(U.CamRightTanY,       CamRightTanY,       sizeof(CamRightTanY));
        std::memcpy(U.CamUpNearZ,         CamUpNearZ,         sizeof(CamUpNearZ));
        std::memcpy(U.CamForwardFarZ,     CamForwardFarZ,     sizeof(CamForwardFarZ));
        std::memcpy(U.PrevCamOriginTanX,  PrevCamOriginTanX,  sizeof(PrevCamOriginTanX));
        std::memcpy(U.PrevCamRightTanY,   PrevCamRightTanY,   sizeof(PrevCamRightTanY));
        std::memcpy(U.PrevCamUpNearZ,     PrevCamUpNearZ,     sizeof(PrevCamUpNearZ));
        std::memcpy(U.PrevCamForwardFarZ, PrevCamForwardFarZ, sizeof(PrevCamForwardFarZ));

        U.ViewportAndFrame[0] = W;
        U.ViewportAndFrame[1] = H;
        U.ViewportAndFrame[2] = FrameIdxVal;
        U.ViewportAndFrame[3] = std::min<uint32_t>(Config.SurfelGiRenderMode, 8u);

        U.SceneMeta[0] = Ext.CwbvhTlasNodeCount;
        U.SceneMeta[1] = UploadedLumCount;
        U.SceneMeta[2] = Field.QueryHighWater();
        U.SceneMeta[3] = UploadedIesCount;

        U.GridAndVisMeta[0] = kSurfelHeaderWordCount;
        U.GridAndVisMeta[1] = Ext.VisBufferMode;
        U.GridAndVisMeta[2] = UploadedMatCount;
        U.GridAndVisMeta[3] = UploadedInstCount;

        // Sky zenith/ground + 1.38x AgX Studio Neutral exposure calibration
        U.SkyTopAndExposure[0] = Scene.SkyRadiance.R;
        U.SkyTopAndExposure[1] = Scene.SkyRadiance.G;
        U.SkyTopAndExposure[2] = Scene.SkyRadiance.B;
        U.SkyTopAndExposure[3] = std::clamp(Config.ExposureGain, 0.0625f, 16.0f) * 1.38f;

        const bool UseSurfelCacheOnlyRefl =
            !Config.ReflectionsEnabled ||
            (Config.SurfelReflectionMethod == SurfelReflectionMode::SurfelCacheFast) ||
            (Config.ReflectionSource == SpecularReflectionSource::SkyEnvironment);
        const bool UseFullResBvhDirectRefl =
            !UseSurfelCacheOnlyRefl &&
            (Config.SurfelReflectionMethod == SurfelReflectionMode::BvhDirectFullRes);

        uint32_t FlagsMask = 0u;
        if (Config.ReflectionsEnabled)       FlagsMask |= 2u;
        if (Config.SurfelContactRayEnabled)  FlagsMask |= 4u;
        if (EnablePrevHist)                  FlagsMask |= 8u;
        if (DynamicActive)                   FlagsMask |= 16u;
        if (WarmupFlagVal > 0.5f)            FlagsMask |= 32u;
        if (LumTopologyChanged)              FlagsMask |= 64u;
        if (LightsChanged)                   FlagsMask |= 128u;
        if (AnyInstanceMoved)                FlagsMask |= 256u;
        if (UseFullResBvhDirectRefl)         FlagsMask |= 512u;
        if (UseSurfelCacheOnlyRefl)          FlagsMask |= 1024u;

        U.SkyGroundAndFlags[0] = Scene.SkyRadiance.R * 0.35f;
        U.SkyGroundAndFlags[1] = Scene.SkyRadiance.G * 0.35f;
        U.SkyGroundAndFlags[2] = Scene.SkyRadiance.B * 0.35f;
        U.SkyGroundAndFlags[3] = static_cast<float>(FlagsMask);

        U.QualityKnobs[0] = std::clamp(Config.SurfelGiIntensity,        0.0f, 2.5f);
        U.QualityKnobs[1] = std::clamp(Config.SurfelShadowSoftness,     0.2f, 2.5f);
        U.QualityKnobs[2] = std::clamp(Config.SurfelReflectionStrength, 0.0f, 2.0f);
        U.QualityKnobs[3] = std::clamp(Config.SurfelSplitRatio,         0.05f, 0.95f);

        U.GiTraceKnobs[0] = RaysPerSurfel;
        U.GiTraceKnobs[1] = std::clamp(Config.SurfelMaxTraceDistanceM,  4.0f, 120.0f);
        U.GiTraceKnobs[2] = 0.42f; // Coplanar spatial diffusion blend
        U.GiTraceKnobs[3] = std::clamp(Config.SurfelContactRayRangeM,   0.0f, 1.5f);

        U.ClipmapMeta[0] = kSurfelClipmapBaseCellSizeM;
        U.ClipmapMeta[1] = 1.0f / kSurfelClipmapBaseCellSizeM;
        U.ClipmapMeta[2] = static_cast<float>(InternalFrameCounter) * (1.0f / 60.0f);
        U.ClipmapMeta[3] = WarmupFlagVal;

        U.PostProcessParams[0] = std::clamp(Config.PostProcessSaturation, 0.0f, 2.0f);
        U.PostProcessParams[1] = std::clamp(Config.PostProcessContrast,   0.5f, 2.0f);
        U.PostProcessParams[2] = std::clamp(Config.PostProcessVignette,   0.0f, 1.0f);
        U.PostProcessParams[3] = std::clamp(Config.SkyFillGain,           0.0f, 3.0f);

        for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
        {
            U.ClipmapOrigin[L][0] = ActiveClipmapOrigins[L * 4u + 0u];
            U.ClipmapOrigin[L][1] = ActiveClipmapOrigins[L * 4u + 1u];
            U.ClipmapOrigin[L][2] = ActiveClipmapOrigins[L * 4u + 2u];
            U.ClipmapOrigin[L][3] = 0;
        }

        U.HiZGtaoParams[0] = std::clamp(Config.HiZGtaoStrength, 0.0f, 2.5f);
        U.HiZGtaoParams[1] = std::clamp(Config.HiZGtaoSearchRadiusM, 0.25f, 3.0f);
        U.HiZGtaoParams[2] = static_cast<float>(std::clamp(Config.HiZGtaoSliceCount, 2u, 8u));
        U.HiZGtaoParams[3] = static_cast<float>(std::clamp(Config.HiZGtaoStepsPerSide, 2u, 8u));

        U.DebugAndGtaoMeta[0] = Config.DebugChannel;
        U.DebugAndGtaoMeta[1] = RunHiZGtao ? 1u : 0u;
        U.DebugAndGtaoMeta[2] = HiZDepthMipCount;
        U.DebugAndGtaoMeta[3] = std::min<uint32_t>(Config.QualityTier, 4u);

        U.SelectionOutlineMeta[0]  = Config.SelectedClusterInstanceIndex;
        U.SelectionOutlineMeta[1]  = FloatBits(std::clamp(Config.SelectionOutlineWidthPx, 1.0f, 3.0f));
        U.SelectionOutlineMeta[2]  = OutlineMinXY;
        U.SelectionOutlineMeta[3]  = OutlineMaxXY;
        U.SelectionOutlineColor[0] = std::max(0.0f, Config.SelectionOutlineColor.X);
        U.SelectionOutlineColor[1] = std::max(0.0f, Config.SelectionOutlineColor.Y);
        U.SelectionOutlineColor[2] = std::max(0.0f, Config.SelectionOutlineColor.Z);
        U.SelectionOutlineColor[3] = 0.0f;

        std::memcpy(static_cast<uint8_t*>(UboRingBuffers[RingSlot].HostAddress) + OffsetB, &U, sizeof(U));
        return OffsetB;
    };

    const VkBuffer UboBuf     = UboRingBuffers[RingSlot].BufferHandle;
    const VkBuffer SafeDummy  = DummyZeroBuffer.BufferHandle;
    const auto BufOrDummy     = [&](VkBuffer B) noexcept { return (B != VK_NULL_HANDLE) ? B : SafeDummy; };
    const uint32_t Gx8        = (W + 7u) / 8u;
    const uint32_t Gy8        = (H + 7u) / 8u;

    const bool InstantLightFlush = LumTopologyChanged && !NeedsWarmup;
    const bool UseHistPrev = SameFrameParityRepeat
        ? LastUsedHistPrev
        : (!InstantLightFlush && HasPrevFrameHistory && (Config.SurfelGiRenderMode == LastRenderMode) && (Config.DebugChannel == LastDebugChannel));
    const uint32_t LiveFrameIdx = SameFrameParityRepeat ? LastLiveFrameIdx : InternalFrameCounter;
    const uint64_t MainUboOff = WriteUboSlice(LiveFrameIdx, DynamicActive ? -1.0f : 0.0f, UseHistPrev);

    // Select ping-pong screen history views
    const VkImageView CurrNormDepView  = (ScreenHistPing == 0u) ? GBufNormDepA.ViewHandle : GBufNormDepB.ViewHandle;
    const VkImageView PrevNormDepView  = (ScreenHistPing == 0u) ? GBufNormDepB.ViewHandle : GBufNormDepA.ViewHandle;
    const VkImageView CurrHistDiffView = (ScreenHistPing == 0u) ? HistDiffA.ViewHandle    : HistDiffB.ViewHandle;
    const VkImageView PrevHistDiffView = (ScreenHistPing == 0u) ? HistDiffB.ViewHandle    : HistDiffA.ViewHandle;
    const VkImageView CurrHistSpecView = (ScreenHistPing == 0u) ? HistSpecA.ViewHandle    : HistSpecB.ViewHandle;
    const VkImageView PrevHistSpecView = (ScreenHistPing == 0u) ? HistSpecB.ViewHandle    : HistSpecA.ViewHandle;
    const VkImageView CurrHistGiView   = (ScreenHistPing == 0u) ? HistGiA.ViewHandle      : HistGiB.ViewHandle;
    const VkImageView PrevHistGiView   = (ScreenHistPing == 0u) ? HistGiB.ViewHandle      : HistGiA.ViewHandle;
    const VkImageView CurrHistReflView   = (ScreenHistPing == 0u) ? HistReflA.ViewHandle    : HistReflB.ViewHandle;
    const VkImageView PrevHistReflView   = (ScreenHistPing == 0u) ? HistReflB.ViewHandle    : HistReflA.ViewHandle;
    const VkImageView CurrRestirRes0View = (ScreenHistPing == 0u) ? RestirResA0.ViewHandle  : RestirResB0.ViewHandle;
    const VkImageView PrevRestirRes0View = (ScreenHistPing == 0u) ? RestirResB0.ViewHandle  : RestirResA0.ViewHandle;
    const VkImageView CurrRestirRes1View = (ScreenHistPing == 0u) ? RestirResA1.ViewHandle  : RestirResB1.ViewHandle;
    const VkImageView PrevRestirRes1View = (ScreenHistPing == 0u) ? RestirResB1.ViewHandle  : RestirResA1.ViewHandle;

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 1: Primary Visibility & G-Buffer Synthesis (CWBVH8 / Phase7A / LegacyFlat)
    //--------------------------------------------------------------------------------------------------------------------
    {
        const VkImageView VisImgView = (Ext.PrimaryVisImageView != VK_NULL_HANDLE) ? Ext.PrimaryVisImageView : DummyVisUint.ViewHandle;
        const std::array<ComputeSlotDescriptor, 19u> Slots = {{
            { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
            { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhNodes),              VK_WHOLE_SIZE },
            { 2u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTris),               VK_WHOLE_SIZE },
            { 3u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTriShading),         VK_WHOLE_SIZE },
            { 4u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasNodes),          VK_WHOLE_SIZE },
            { 5u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasInstances),      VK_WHOLE_SIZE },
            { 6u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasPrimIndices),    VK_WHOLE_SIZE },
            { 7u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMaterialBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 8u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, VisImgView,  VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 9u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.ClusterVertexPool),       VK_WHOLE_SIZE },
            { 10u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.ClusterIndexPool),        VK_WHOLE_SIZE },
            { 11u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.ClusterTriAttribPool),    VK_WHOLE_SIZE },
            { 12u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.ClusterHeaderPool),       VK_WHOLE_SIZE },
            { 13u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.ClusterInstanceTable),    VK_WHOLE_SIZE },
            { 14u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.VisibleClusterDrawTable), VK_WHOLE_SIZE },
            { 15u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.LegacyShadedTriangles),   VK_WHOLE_SIZE },
            { 16u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,   VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 17u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 18u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgVisibilityGBuffer, Slots, Gx8, Gy8, 1u)) return false;
        RecordComputeToComputeBarrier(Cmd);
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 1u);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 2a: Adaptive Surfel LOD Radiance Inheritance (only when residency delta added surfels!)
    //--------------------------------------------------------------------------------------------------------------------
    if (HasDelta && Delta.TransferCount > 0u && !NeedsWarmup)
    {
        const struct { uint32_t Count; uint32_t LatestIsB; uint32_t P0; uint32_t P1; } Push { Delta.TransferCount, SurfelIrrLatestIsB, 0u, 0u };
        const std::array<ComputeSlotDescriptor, 6u> Slots = {{
            { 0u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelTransferBuffer.BufferHandle,   VK_WHOLE_SIZE },
            { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIrrBufferA.BufferHandle,       VK_WHOLE_SIZE },
            { 2u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIrrBufferB.BufferHandle,       VK_WHOLE_SIZE },
            { 3u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMsmeBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 4u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelDepthAtlasBuffer.BufferHandle, VK_WHOLE_SIZE },
            { 5u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGuideAtlasBuffer.BufferHandle, VK_WHOLE_SIZE },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgLodTransfer, Slots, (Delta.TransferCount + 63u) / 64u, 1u, 1u, &Push, sizeof(Push))) return false;
        RecordComputeToComputeBarrier(Cmd);
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 2u);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 2b: 3D Surfel Multi-Bounce Radiosity Integration (skipped completely when Frozen or SameFrameParityRepeat -> 0 ms!)
    //--------------------------------------------------------------------------------------------------------------------
    const uint32_t HighWater = Field.QueryHighWater();
    const bool SkipRadiosity = (HighWater == 0u) ||
                               (Config.SurfelFreezeRadiosity && !NeedsWarmup) ||
                               SameFrameParityRepeat;
    LastFrameRadiosityFrozen = SkipRadiosity;

    auto DispatchSurfelRadiosityPass = [&](uint64_t UboOff) -> bool
    {
        const VkBuffer ReadIrr  = (SurfelIrrLatestIsB == 0u) ? SurfelIrrBufferA.BufferHandle : SurfelIrrBufferB.BufferHandle;
        const VkBuffer WriteIrr = (SurfelIrrLatestIsB == 0u) ? SurfelIrrBufferB.BufferHandle : SurfelIrrBufferA.BufferHandle;
        const std::array<ComputeSlotDescriptor, 17u> Slots = {{
            { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), UboOff },
            { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhNodes),            VK_WHOLE_SIZE },
            { 2u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTris),             VK_WHOLE_SIZE },
            { 3u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTriShading),       VK_WHOLE_SIZE },
            { 4u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasNodes),        VK_WHOLE_SIZE },
            { 5u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasInstances),    VK_WHOLE_SIZE },
            { 6u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasPrimIndices),  VK_WHOLE_SIZE },
            { 7u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMaterialBuffer.BufferHandle,     VK_WHOLE_SIZE },
            { 8u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelLuminaireBuffer.BufferHandle,    VK_WHOLE_SIZE },
            { 9u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIesBuffer.BufferHandle,          VK_WHOLE_SIZE },
            { 10u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGeomBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 11u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGridBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 12u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ReadIrr,                               VK_WHOLE_SIZE },
            { 13u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, WriteIrr,                              VK_WHOLE_SIZE },
            { 14u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMsmeBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 15u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelDepthAtlasBuffer.BufferHandle,   VK_WHOLE_SIZE },
            { 16u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGuideAtlasBuffer.BufferHandle,   VK_WHOLE_SIZE },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgRadiosityIntegrate, Slots, (HighWater + 63u) / 64u, 1u, 1u)) return false;
        SurfelIrrLatestIsB ^= 1u;
        RecordComputeToComputeBarrier(Cmd);
        return true;
    };

    if (!SkipRadiosity)
    {
        if (NeedsWarmup)
        {
            vkCmdFillBuffer(Cmd, SurfelMsmeBuffer.BufferHandle, 0ull, VK_WHOLE_SIZE, 0u);
            vkCmdFillBuffer(Cmd, SurfelDepthAtlasBuffer.BufferHandle, 0ull, VK_WHOLE_SIZE, 0x3F800000u); // float 1.0f unoccluded horizon
            vkCmdFillBuffer(Cmd, SurfelGuideAtlasBuffer.BufferHandle, 0ull, VK_WHOLE_SIZE, 0x3DCCCCCDu); // float 0.1f uniform prior
            RecordComputeToComputeBarrier(Cmd);
            for (uint32_t B = 0u; B < WarmupPasses; ++B)
            {
                const uint64_t WarmUboOff = WriteUboSlice(B, 1.0f, false);
                if (!DispatchSurfelRadiosityPass(WarmUboOff)) return false;
            }
            NeedsWarmup = false;
            if (SurfelTraceEnabled())
            {
                std::fprintf(stderr, "[SurfelGI] Warmup complete: %u surfels (HW=%u), %u lums, %u IES, %u bounces\n",
                             Field.QueryResidentCount(), HighWater, UploadedLumCount, UploadedIesCount, WarmupPasses);
            }
        }
        else if (InstantLightFlush)
        {
            // Instant 1-frame light-switch clearance: Pass 0 clears IndL0=0 and computes exact new DirectNeeIrr,
            // Pass 1 computes clean 1st bounce from the updated radiosity (0.00% ghost energy from turned-off lights!).
            for (uint32_t B = 0u; B < 2u; ++B)
            {
                const uint64_t ReseedUboOff = WriteUboSlice(B, 1.0f, false);
                if (!DispatchSurfelRadiosityPass(ReseedUboOff)) return false;
            }
        }
        else
        {
            if (!DispatchSurfelRadiosityPass(MainUboOff)) return false;
        }
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 3u);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 3a: Lean 1-Ray Luminaire ReSTIR-DI Initial RIS + Clamped Temporal Reuse (with LightsJumped Flush)
    //--------------------------------------------------------------------------------------------------------------------
    {
        const std::array<ComputeSlotDescriptor, 18u> Slots = {{
            { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
            { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhNodes),              VK_WHOLE_SIZE },
            { 2u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTris),               VK_WHOLE_SIZE },
            { 3u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasNodes),          VK_WHOLE_SIZE },
            { 4u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasInstances),      VK_WHOLE_SIZE },
            { 5u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasPrimIndices),    VK_WHOLE_SIZE },
            { 6u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMaterialBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 7u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelLuminaireBuffer.BufferHandle,      VK_WHOLE_SIZE },
            { 8u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIesBuffer.BufferHandle,            VK_WHOLE_SIZE },
            { 9u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelInstanceMotionBuffer.BufferHandle, VK_WHOLE_SIZE },
            { 10u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,   VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 11u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 12u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 13u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 14u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevRestirRes0View,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 15u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevRestirRes1View,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 16u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrRestirRes0View,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 17u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrRestirRes1View,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgDirectShadow, Slots, Gx8, Gy8, 1u)) return false;
        RecordComputeToComputeBarrier(Cmd);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 3b: Luminaire ReSTIR-DI 3-Tap Coplanar Pairwise-MIS Spatial Reuse + Conditional Edge Visibility + Direct Shade
    //--------------------------------------------------------------------------------------------------------------------
    {
        const std::array<ComputeSlotDescriptor, 16u> Slots = {{
            { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
            { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhNodes),           VK_WHOLE_SIZE },
            { 2u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTris),            VK_WHOLE_SIZE },
            { 3u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasNodes),       VK_WHOLE_SIZE },
            { 4u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasInstances),   VK_WHOLE_SIZE },
            { 5u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasPrimIndices), VK_WHOLE_SIZE },
            { 6u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMaterialBuffer.BufferHandle,    VK_WHOLE_SIZE },
            { 7u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelLuminaireBuffer.BufferHandle,   VK_WHOLE_SIZE },
            { 8u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIesBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 9u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,   VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 10u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 11u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 12u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrRestirRes0View,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 13u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrRestirRes1View,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 14u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, RawDiff.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 15u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, RawSpec.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgRestirSpatial, Slots, Gx8, Gy8, 1u)) return false;
        RecordComputeToComputeBarrier(Cmd);
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 4u);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 4: Contact-Hardening 5x5 Coplanar Penumbra Filter + Clip-W Temporal Reprojection
    //--------------------------------------------------------------------------------------------------------------------
    {
        const std::array<ComputeSlotDescriptor, 12u> Slots = {{
            { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
            { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelInstanceMotionBuffer.BufferHandle, VK_WHOLE_SIZE },
            { 2u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,   VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 3u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 4u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 5u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 6u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, RawDiff.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 7u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, RawSpec.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 8u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevHistDiffView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 9u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevHistSpecView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 10u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrHistDiffView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 11u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrHistSpecView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgPenumbraFilter, Slots, Gx8, Gy8, 1u)) return false;
        RecordComputeToComputeBarrier(Cmd);
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 5u);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 4a + 4b: 5-Mip Linear View-Z Hi-Z Pyramid + Horizon-Based Hi-Z GTAO (Occlusion + World Bent Normals)
    //--------------------------------------------------------------------------------------------------------------------
    if (RunHiZGtao && HiZDepthMipCount > 0u)
    {
        struct DepthPyramidPush
        {
            uint32_t DstWidth  = 0u;
            uint32_t DstHeight = 0u;
            uint32_t SrcWidth  = 0u;
            uint32_t SrcHeight = 0u;
            uint32_t PassMode  = 0u;
            uint32_t Pad0      = 0u;
            uint32_t Pad1      = 0u;
            uint32_t Pad2      = 0u;
        };

        // Mip 0: copy linear forward view-Z from GBufNormDep.w
        {
            const DepthPyramidPush Push { W, H, W, H, 0u, 0u, 0u, 0u };
            const std::array<ComputeSlotDescriptor, 2u> Slots = {{
                { 0u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,     VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 1u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, 0ull, 0ull, HiZDepthMipViews[0], VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            }};
            if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgDepthPyramid, Slots, Gx8, Gy8, 1u, &Push, sizeof(Push))) return false;
            RecordComputeToComputeBarrier(Cmd);
        }

        // Mips 1..4: 2x2 XeGTAO weighted-closest downsample
        uint32_t SrcW = W;
        uint32_t SrcH = H;
        for (uint32_t M = 1u; M < HiZDepthMipCount; ++M)
        {
            const uint32_t DstW = std::max(1u, SrcW >> 1u);
            const uint32_t DstH = std::max(1u, SrcH >> 1u);
            const DepthPyramidPush Push { DstW, DstH, SrcW, SrcH, 1u, 0u, 0u, 0u };
            const std::array<ComputeSlotDescriptor, 2u> Slots = {{
                { 0u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_NULL_HANDLE, 0ull, 0ull, HiZDepthMipViews[M - 1u], VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 1u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, 0ull, 0ull, HiZDepthMipViews[M],      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            }};
            if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgDepthPyramid, Slots, (DstW + 7u) / 8u, (DstH + 7u) / 8u, 1u, &Push, sizeof(Push))) return false;
            RecordComputeToComputeBarrier(Cmd);
            SrcW = DstW;
            SrcH = DstH;
        }

        // Pass 4b: Horizon-based Hi-Z GTAO + World Bent Normals
        {
            const std::array<ComputeSlotDescriptor, 6u> Slots = {{
                { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
                { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelBlueNoiseBuffer.BufferHandle, VK_WHOLE_SIZE },
                { 2u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,            VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 3u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle,    VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 4u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, HiZDepthPyramid.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 5u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GtaoBentVis.ViewHandle,     VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            }};
            if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgHiZGtao, Slots, Gx8, Gy8, 1u)) return false;
            RecordComputeToComputeBarrier(Cmd);
        }
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 6u);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 4c + 4d (P3): Reflections (Mode 0: Half-Res RIS + Denoise | Mode 1: Full-Res Direct BVH | Mode 2: 0-Ray GI Fast)
    //--------------------------------------------------------------------------------------------------------------------
    const uint32_t EffModeForRefl = (Config.DebugChannel >= 30u && Config.DebugChannel <= 37u)
        ? (Config.DebugChannel - 29u)
        : std::min<uint32_t>(Config.SurfelGiRenderMode, 8u);
    const bool PureNonReflDbg = (Config.DebugChannel >= 1u && Config.DebugChannel <= 10u) ||
                                (Config.DebugChannel == 28u || Config.DebugChannel == 29u);
    const bool UseSurfelCacheOnlyRefl =
        !Config.ReflectionsEnabled ||
        (Config.SurfelReflectionMethod == SurfelReflectionMode::SurfelCacheFast) ||
        (Config.ReflectionSource == SpecularReflectionSource::SkyEnvironment);
    const bool UseFullResBvhDirectRefl =
        !UseSurfelCacheOnlyRefl &&
        (Config.SurfelReflectionMethod == SurfelReflectionMode::BvhDirectFullRes);
    const bool NeedGlossyRefl = !PureNonReflDbg && !UseSurfelCacheOnlyRefl &&
                                (EffModeForRefl == 0u || EffModeForRefl == 4u || EffModeForRefl == 5u || EffModeForRefl == 7u ||
                                 Config.DebugChannel == 11u);
    const VkBuffer LatestIrrForRefl = (SurfelIrrLatestIsB == 0u) ? SurfelIrrBufferA.BufferHandle : SurfelIrrBufferB.BufferHandle;

    if (NeedGlossyRefl)
    {
        const uint32_t HalfW   = std::max(1u, (W + 1u) >> 1u);
        const uint32_t HalfH   = std::max(1u, (H + 1u) >> 1u);
        const uint32_t HalfGx8 = (HalfW + 7u) / 8u;
        const uint32_t HalfGy8 = (HalfH + 7u) / 8u;

        // Pass 4c: Half-Res RIS (Mode 0 -> HalfReflRadDist) OR Full-Res Direct BVH (Mode 1 -> FilteredRefl directly!)
        {
            const VkImageView ReflOutView = UseFullResBvhDirectRefl ? FilteredRefl.ViewHandle : HalfReflRadDist.ViewHandle;
            const uint32_t    ReflGx8     = UseFullResBvhDirectRefl ? Gx8 : HalfGx8;
            const uint32_t    ReflGy8     = UseFullResBvhDirectRefl ? Gy8 : HalfGy8;
            const std::array<ComputeSlotDescriptor, 18u> Slots = {{
                { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
                { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhNodes),              VK_WHOLE_SIZE },
                { 2u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTris),               VK_WHOLE_SIZE },
                { 3u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTriShading),         VK_WHOLE_SIZE },
                { 4u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasNodes),          VK_WHOLE_SIZE },
                { 5u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasInstances),      VK_WHOLE_SIZE },
                { 6u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasPrimIndices),    VK_WHOLE_SIZE },
                { 7u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMaterialBuffer.BufferHandle,       VK_WHOLE_SIZE },
                { 8u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGeomBuffer.BufferHandle,           VK_WHOLE_SIZE },
                { 9u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGridBuffer.BufferHandle,           VK_WHOLE_SIZE },
                { 10u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, LatestIrrForRefl,                        VK_WHOLE_SIZE },
                { 11u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelDepthAtlasBuffer.BufferHandle,     VK_WHOLE_SIZE },
                { 12u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelBlueNoiseBuffer.BufferHandle,      VK_WHOLE_SIZE },
                { 13u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 14u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,            VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 15u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle,    VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 16u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, ReflOutView,                VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 17u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, HalfReflMeta.ViewHandle,    VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            }};
            if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgGlossyReflections, Slots, ReflGx8, ReflGy8, 1u)) return false;
            RecordComputeToComputeBarrier(Cmd);
        }

        // Pass 4d: Full-Res Blue-Noise BRDF Spatial-Temporal Filter + Bilateral Cleanup (only for Half-Res RIS Mode 0!)
        if (!UseFullResBvhDirectRefl)
        {
            const std::array<ComputeSlotDescriptor, 12u> Slots = {{
                { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
                { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMaterialBuffer.BufferHandle,       VK_WHOLE_SIZE },
                { 2u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelInstanceMotionBuffer.BufferHandle, VK_WHOLE_SIZE },
                { 3u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 4u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,            VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 5u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle,    VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 6u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevNormDepView,            VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 7u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, HalfReflRadDist.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 8u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, HalfReflMeta.ViewHandle,    VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 9u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevHistReflView,           VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 10u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrHistReflView,           VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 11u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, FilteredRefl.ViewHandle,    VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            }};
            if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgSpecularDenoise, Slots, Gx8, Gy8, 1u)) return false;
            RecordComputeToComputeBarrier(Cmd);
        }
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 5 + 6: 3D Surfel SH1 Gather + Hi-Z GTAO + Filtered Reflections + Viewport Debug Modes + AgX Studio Neutral
    //--------------------------------------------------------------------------------------------------------------------
    {
        const VkBuffer    LatestIrr = LatestIrrForRefl;
        const VkImageView DstView   = (Ext.ExternalOutputView != VK_NULL_HANDLE) ? Ext.ExternalOutputView : DisplayRgba8.ViewHandle;
        const std::array<ComputeSlotDescriptor, 25u> Slots = {{
            { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
            { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhNodes),              VK_WHOLE_SIZE },
            { 2u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTris),               VK_WHOLE_SIZE },
            { 3u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTriShading),         VK_WHOLE_SIZE },
            { 4u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasNodes),          VK_WHOLE_SIZE },
            { 5u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasInstances),      VK_WHOLE_SIZE },
            { 6u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasPrimIndices),    VK_WHOLE_SIZE },
            { 7u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMaterialBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 8u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelInstanceMotionBuffer.BufferHandle, VK_WHOLE_SIZE },
            { 9u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGeomBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 10u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGridBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 11u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, LatestIrr,                               VK_WHOLE_SIZE },
            { 12u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelBlueNoiseBuffer.BufferHandle,      VK_WHOLE_SIZE },
            { 13u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,   VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 14u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 15u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 16u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 17u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrHistDiffView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 18u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrHistSpecView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 19u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevHistGiView,          VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 20u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, FilteredRefl.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 21u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrHistGiView,          VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 22u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, DstView,                 VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 23u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GtaoBentVis.ViewHandle,  VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 24u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelDepthAtlasBuffer.BufferHandle,     VK_WHOLE_SIZE },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgSpecularResolve, Slots, Gx8, Gy8, 1u)) return false;
        RecordComputeToComputeBarrier(Cmd);
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 7u);
    }

    // Track exact G-buffer ping index written by this frame before advancing ScreenHistPing!
    LastWrittenNormDepPing  = ScreenHistPing;
    HasValidPickGBuffer     = true;
    LastSelectedInstanceIdx = Config.SelectedClusterInstanceIndex;

    // Advance temporal state unless this is an exact same-frame parity repeat
    if (!SameFrameParityRepeat)
    {
        std::memcpy(PrevCamOriginTanX,  CamOriginTanX,  sizeof(CamOriginTanX));
        std::memcpy(PrevCamRightTanY,   CamRightTanY,   sizeof(CamRightTanY));
        std::memcpy(PrevCamUpNearZ,     CamUpNearZ,     sizeof(CamUpNearZ));
        std::memcpy(PrevCamForwardFarZ, CamForwardFarZ, sizeof(CamForwardFarZ));
        ScreenHistPing      ^= 1u;
        HasPrevFrameHistory  = true;
        LastCallerFrameIndex = CallerFrameIndex;
        LastLiveFrameIdx     = LiveFrameIdx;
        LastUsedHistPrev     = UseHistPrev;
        LastRenderMode       = Config.SurfelGiRenderMode;
        LastDebugChannel     = Config.DebugChannel;
        ++InternalFrameCounter;
        if (LightBurstFramesRemaining > 0u)
        {
            --LightBurstFramesRemaining;
        }
    }

    return true;
}

bool HtmlSurfelGiRenderPass::PickObjectAtPixel(
    uint32_t                             PixelX,
    uint32_t                             PixelY,
    GpuViewportPickResult&               OutResult,
    const std::function<bool(uint32_t)>& IsSelectableInstance)
{
    OutResult = {};
    if (!Initialized || BoundDevice == nullptr || !HasValidPickGBuffer ||
        ViewportWidth == 0u || ViewportHeight == 0u ||
        GBufPosMat.ImageHandle == VK_NULL_HANDLE)
    {
        return false;
    }

    const VkImage NormDepImg = (LastWrittenNormDepPing == 0u)
        ? GBufNormDepA.ImageHandle
        : GBufNormDepB.ImageHandle;
    if (NormDepImg == VK_NULL_HANDLE)
    {
        return false;
    }

    const auto StartClock = std::chrono::steady_clock::now();

    // Persistent 2 KB host-visible readback buffer (25 pixels * 16 B * 2 images = 800 B)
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

    const uint32_t ClampedX = std::min(PixelX, ViewportWidth - 1u);
    const uint32_t ClampedY = std::min(PixelY, ViewportHeight - 1u);
    const int32_t  MinX     = std::max(0, static_cast<int32_t>(ClampedX) - 2);
    const int32_t  MinY     = std::max(0, static_cast<int32_t>(ClampedY) - 2);
    const int32_t  MaxX     = std::min(static_cast<int32_t>(ViewportWidth) - 1, static_cast<int32_t>(ClampedX) + 2);
    const int32_t  MaxY     = std::min(static_cast<int32_t>(ViewportHeight) - 1, static_cast<int32_t>(ClampedY) + 2);
    const uint32_t PatchW   = static_cast<uint32_t>(MaxX - MinX + 1);
    const uint32_t PatchH   = static_cast<uint32_t>(MaxY - MinY + 1);
    const uint64_t PosBytes = static_cast<uint64_t>(PatchW) * PatchH * 16ull;

    VkCommandBuffer Cmd = BoundDevice->BeginSingleTimeCommands();
    if (Cmd == VK_NULL_HANDLE)
    {
        return false;
    }

    VkImageMemoryBarrier PreBarriers[2] {};
    const VkImage SrcImgs[2] = { GBufPosMat.ImageHandle, NormDepImg };
    for (int I = 0; I < 2; ++I)
    {
        PreBarriers[I].sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        PreBarriers[I].srcAccessMask       = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
        PreBarriers[I].dstAccessMask       = VK_ACCESS_TRANSFER_READ_BIT;
        PreBarriers[I].oldLayout           = VK_IMAGE_LAYOUT_GENERAL;
        PreBarriers[I].newLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        PreBarriers[I].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        PreBarriers[I].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        PreBarriers[I].image               = SrcImgs[I];
        PreBarriers[I].subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
    }
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        0u, 0u, nullptr, 0u, nullptr, 2u, PreBarriers);

    VkBufferImageCopy CopyPos {};
    CopyPos.bufferOffset      = 0ull;
    CopyPos.imageSubresource  = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u };
    CopyPos.imageOffset       = { MinX, MinY, 0 };
    CopyPos.imageExtent       = { PatchW, PatchH, 1u };
    vkCmdCopyImageToBuffer(Cmd, GBufPosMat.ImageHandle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           PickReadbackBuffer.BufferHandle, 1u, &CopyPos);

    VkBufferImageCopy CopyNormDep {};
    CopyNormDep.bufferOffset     = PosBytes;
    CopyNormDep.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u };
    CopyNormDep.imageOffset      = { MinX, MinY, 0 };
    CopyNormDep.imageExtent      = { PatchW, PatchH, 1u };
    vkCmdCopyImageToBuffer(Cmd, NormDepImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           PickReadbackBuffer.BufferHandle, 1u, &CopyNormDep);

    VkImageMemoryBarrier PostBarriers[2] {};
    for (int I = 0; I < 2; ++I)
    {
        PostBarriers[I].sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        PostBarriers[I].srcAccessMask       = VK_ACCESS_TRANSFER_READ_BIT;
        PostBarriers[I].dstAccessMask       = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
        PostBarriers[I].oldLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        PostBarriers[I].newLayout           = VK_IMAGE_LAYOUT_GENERAL;
        PostBarriers[I].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        PostBarriers[I].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        PostBarriers[I].image               = SrcImgs[I];
        PostBarriers[I].subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
    }
    VkMemoryBarrier HostBarrier {};
    HostBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    HostBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    HostBarrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_HOST_BIT,
        0u, 1u, &HostBarrier, 0u, nullptr, 2u, PostBarriers);

    const uint64_t Tick = BoundDevice->DispatchCommandBufferAsync(Cmd);
    const bool Ok = BoundDevice->AwaitTimelineTick(Tick, 10000000000ull);
    BoundDevice->FreeCommandBuffer(Cmd);
    if (!Ok)
    {
        return false;
    }

    const auto* PosSamples     = static_cast<const float*>(PickReadbackBuffer.HostAddress);
    const auto* NormDepSamples = reinterpret_cast<const float*>(
        static_cast<const uint8_t*>(PickReadbackBuffer.HostAddress) + PosBytes);

    auto DecodeSample = [&](uint32_t LocalX, uint32_t LocalY, uint32_t& OutInst, float& OutDep, float OutPos[3]) -> bool
    {
        const uint32_t Idx = LocalY * PatchW + LocalX;
        const float Dep = NormDepSamples[Idx * 4u + 3u];
        if (!(Dep > 0.0f && Dep < 1.0e5f))
        {
            return false;
        }
        uint32_t PackedMeta = 0u;
        std::memcpy(&PackedMeta, &PosSamples[Idx * 4u + 3u], sizeof(uint32_t));
        OutInst   = (PackedMeta >> 16u) & 0xFFFFu;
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
        // Unreal/Blender-style 5x5 spiral tolerance for 1-px thin props (only when center pixel missed selectable objects)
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

void HtmlSurfelGiRenderPass::PopulateTimingFromTimestamps(
    const uint64_t*          Timestamps,
    uint32_t                 SlotCount,
    float                    TimestampPeriodNs,
    ViewportTimingBreakdown& OutTiming) const noexcept
{
    if (Timestamps == nullptr || SlotCount < 8u || TimestampPeriodNs <= 0.0f) return;
    const double ScaleMs = static_cast<double>(TimestampPeriodNs) * 1.0e-6;
    auto DeltaMs = [&](uint32_t A, uint32_t B) noexcept -> float
    {
        return (Timestamps[B] >= Timestamps[A])
            ? static_cast<float>(static_cast<double>(Timestamps[B] - Timestamps[A]) * ScaleMs)
            : 0.0f;
    };

    OutTiming.SurfelGiVisGBufferMs      = DeltaMs(0u, 1u);
    OutTiming.SurfelGiLodTransferMs     = DeltaMs(1u, 2u);
    OutTiming.SurfelGiRadiosityMs       = LastFrameRadiosityFrozen ? 0.0f : DeltaMs(2u, 3u);
    OutTiming.SurfelGiDirectShadowMs    = DeltaMs(3u, 4u);
    OutTiming.SurfelGiPenumbraFilterMs  = DeltaMs(4u, 5u);
    OutTiming.SurfelGiHiZGtaoMs         = LastFrameHiZGtaoActive ? DeltaMs(5u, 6u) : 0.0f;
    OutTiming.SurfelGiSpecularResolveMs = DeltaMs(6u, 7u);
    OutTiming.GpuSkyLutMs               = OutTiming.SurfelGiRadiosityMs;
    OutTiming.GpuCloudsMs               = OutTiming.SurfelGiHiZGtaoMs;
    OutTiming.GpuPrimaryTraceMs         = OutTiming.SurfelGiVisGBufferMs + OutTiming.SurfelGiDirectShadowMs;
    OutTiming.GpuDenoiseMs              = OutTiming.SurfelGiPenumbraFilterMs + OutTiming.SurfelGiSpecularResolveMs;
    OutTiming.GpuTotalPassMs            = DeltaMs(0u, 7u);
}

} // namespace Frontier::GeometricRaster
