/*============================================================================================================================================
                                                        SURFELGIRENDERPASS.CPP
============================================================================================================================================*/
// Modular Native Vulkan 3D Surfel GI Render Pass (4-Tier Deterministic Direct Lighting + 3-Step Joint SVGF + Hi-Z GTAO).

#include "Engine/GeometricRaster/SurfelGi/SurfelGiRenderPass.h"
#include "Engine/Configuration/SystemHardwareProfile.h"
#include "Engine/Constants/MathConstants.h"
#include "Engine/GeometricRaster/SurfelGi/SurfelBlueNoiseData.h"
#include "Engine/GeometricRaster/SurfelGi/SurfelLatticeSampler.h"
#include "Engine/GeometricRaster/Visibility/DepthPyramidSequence.h"
#include "Engine/MaterialSpace/Scattering/BlackbodyEmission.h"
#include "Engine/Mathematics/LinearColors.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <thread>

namespace Frontier::GeometricRaster
{
namespace
{

[[nodiscard]] inline uint64_t MixHash64(uint64_t H, uint64_t V) noexcept
{
    H ^= V + 0x9E3779B97F4A7C15ull + (H << 6u) + (H >> 2u);
    return H;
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

void RecordComputeToIndirectAndComputeBarrier(VkCommandBuffer Cmd) noexcept
{
    VkMemoryBarrier Mem {};
    Mem.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    Mem.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    Mem.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0u, 1u, &Mem, 0u, nullptr, 0u, nullptr);
}

void TransitionImagesToGeneral(VkCommandBuffer Cmd, std::span<const VkImage> Images, VkImageLayout OldLayout) noexcept
{
    const VkPipelineStageFlags OriginBarrierMask =
        (OldLayout == VK_IMAGE_LAYOUT_UNDEFINED)
            ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
            : (VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT);
    const VkAccessFlags SrcAccessMask =
        (OldLayout == VK_IMAGE_LAYOUT_UNDEFINED)
            ? 0u
            : (VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);

    std::array<VkImageMemoryBarrier, 32u> Barriers {};
    uint32_t BarrierCount = 0u;
    for (VkImage Img : Images)
    {
        if (Img == VK_NULL_HANDLE) continue;
        VkImageMemoryBarrier& B = Barriers[BarrierCount++];
        B                       = {};
        B.sType                 = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        B.srcAccessMask         = SrcAccessMask;
        B.dstAccessMask         = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        B.oldLayout             = OldLayout;
        B.newLayout             = VK_IMAGE_LAYOUT_GENERAL;
        B.srcQueueFamilyIndex   = VK_QUEUE_FAMILY_IGNORED;
        B.dstQueueFamilyIndex   = VK_QUEUE_FAMILY_IGNORED;
        B.image                 = Img;
        B.subresourceRange      = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
        if (BarrierCount == Barriers.size())
        {
            vkCmdPipelineBarrier(
                Cmd, OriginBarrierMask, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                0u, 0u, nullptr, 0u, nullptr, BarrierCount, Barriers.data());
            BarrierCount = 0u;
        }
    }
    if (BarrierCount > 0u)
    {
        vkCmdPipelineBarrier(
            Cmd, OriginBarrierMask, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0u, 0u, nullptr, 0u, nullptr, BarrierCount, Barriers.data());
    }
}

[[nodiscard]] bool SurfelTraceEnabled() noexcept
{
    static const bool Enabled = (std::getenv("FRONTIER_SURFEL_TRACE") != nullptr);
    return Enabled;
}

// Process-wide shared Surfel LOD Forest cache (keyed by deterministic 64-bit ContentHash)
// so preview renderers, level switches, and duplicate mesh instances NEVER re-bake or re-load the same asset!
std::mutex& AccessGlobalSurfelForestMutex()
{
    static std::mutex Mtx {};
    return Mtx;
}

std::unordered_map<uint64_t, std::shared_ptr<const SurfelLodForest>>& AccessGlobalSurfelForestCache()
{
    static std::unordered_map<uint64_t, std::shared_ptr<const SurfelLodForest>> Map {};
    return Map;
}

constexpr uint32_t kSurfelPackFileMagic = 0x504C5346u; // "FSLP"
constexpr uint32_t kSurfelPackFileVer   = 1u;

void TryLoadSurfelPackIntoGlobalCache(const std::filesystem::path& PackPath)
{
    std::ifstream In(PackPath, std::ios::binary);
    if (!In)
    {
        return;
    }
    uint32_t Magic = 0u, Ver = 0u, EntryCount = 0u;
    if (!In.read(reinterpret_cast<char*>(&Magic), sizeof(Magic)) ||
        !In.read(reinterpret_cast<char*>(&Ver), sizeof(Ver)) ||
        !In.read(reinterpret_cast<char*>(&EntryCount), sizeof(EntryCount)) ||
        Magic != kSurfelPackFileMagic ||
        Ver != kSurfelPackFileVer ||
        EntryCount > 4096u)
    {
        return;
    }

    std::vector<uint8_t> Blob;
    for (uint32_t I = 0u; I < EntryCount; ++I)
    {
        uint64_t Hash = 0ull;
        uint32_t ByteLen = 0u;
        if (!In.read(reinterpret_cast<char*>(&Hash), sizeof(Hash)) ||
            !In.read(reinterpret_cast<char*>(&ByteLen), sizeof(ByteLen)) ||
            ByteLen == 0u ||
            ByteLen > 128u * 1024u * 1024u)
        {
            break;
        }
        Blob.resize(ByteLen);
        if (!In.read(reinterpret_cast<char*>(Blob.data()), static_cast<std::streamsize>(ByteLen)))
        {
            break;
        }
        {
            std::lock_guard<std::mutex> Lock(AccessGlobalSurfelForestMutex());
            if (AccessGlobalSurfelForestCache().find(Hash) != AccessGlobalSurfelForestCache().end())
            {
                continue;
            }
        }
        SurfelLodForest Decoded {};
        if (DeserializeSurfelLodForest(Blob.data(), Blob.size(), Hash, Decoded) && Decoded.NodeCount > 0u)
        {
            std::lock_guard<std::mutex> Lock(AccessGlobalSurfelForestMutex());
            AccessGlobalSurfelForestCache()[Hash] = std::make_shared<SurfelLodForest>(std::move(Decoded));
        }
    }
}

void SaveSurfelPackFromHashes(
    const std::filesystem::path& PackPath,
    const std::vector<uint64_t>& UniqueHashes)
{
    std::error_code Ec {};
    if (PackPath.has_parent_path())
    {
        std::filesystem::create_directories(PackPath.parent_path(), Ec);
    }
    std::ofstream Out(PackPath, std::ios::binary | std::ios::trunc);
    if (!Out)
    {
        return;
    }
    std::vector<std::pair<uint64_t, std::shared_ptr<const SurfelLodForest>>> Snapshot;
    Snapshot.reserve(UniqueHashes.size());
    {
        std::lock_guard<std::mutex> Lock(AccessGlobalSurfelForestMutex());
        const auto& GlobalMap = AccessGlobalSurfelForestCache();
        for (uint64_t H : UniqueHashes)
        {
            auto It = GlobalMap.find(H);
            if (It != GlobalMap.end() && It->second && It->second->NodeCount > 0u)
            {
                Snapshot.emplace_back(H, It->second);
            }
        }
    }
    const uint32_t Magic = kSurfelPackFileMagic;
    const uint32_t Ver   = kSurfelPackFileVer;
    const uint32_t Count = static_cast<uint32_t>(Snapshot.size());
    Out.write(reinterpret_cast<const char*>(&Magic), sizeof(Magic));
    Out.write(reinterpret_cast<const char*>(&Ver),   sizeof(Ver));
    Out.write(reinterpret_cast<const char*>(&Count), sizeof(Count));

    std::vector<uint8_t> Bytes;
    for (const auto& [Hash, ForestPtr] : Snapshot)
    {
        Bytes.clear();
        if (!SerializeSurfelLodForest(*ForestPtr, Hash, Bytes) || Bytes.empty())
        {
            continue;
        }
        const uint32_t ByteLen = static_cast<uint32_t>(Bytes.size());
        Out.write(reinterpret_cast<const char*>(&Hash),    sizeof(Hash));
        Out.write(reinterpret_cast<const char*>(&ByteLen), sizeof(ByteLen));
        Out.write(reinterpret_cast<const char*>(Bytes.data()), static_cast<std::streamsize>(ByteLen));
    }
}

[[nodiscard]] inline ComputeSlotDescriptor MakeSurfelAccelSlot1(
    bool                       UseHardwareRt,
    VkAccelerationStructureKHR HardwareRtTopLevel,
    VkBuffer                   FallbackCwbvhNodes) noexcept
{
    if (UseHardwareRt)
    {
        ComputeSlotDescriptor Slot {};
        Slot.SlotIndex                   = 1u;
        Slot.SlotCategory                = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        Slot.AccelerationStructureHandle = HardwareRtTopLevel;
        return Slot;
    }
    return { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, FallbackCwbvhNodes, VK_WHOLE_SIZE };
}

} // namespace

SurfelGiRenderPass::~SurfelGiRenderPass()
{
    Teardown();
}

bool SurfelGiRenderPass::Initialize(
    VulkanInterchange*           Device,
    const std::filesystem::path& ShaderDir,
    std::function<void()>        EventPumpCallback)
{
    Teardown();
    if (Device == nullptr || !Device->Ready())
    {
        return false;
    }
    EventPump = std::move(EventPumpCallback);
    auto PumpEvents = [&]()
    {
        if (EventPump)
        {
            EventPump();
        }
    };
    BoundDevice = Device;
    if (!ComputeEncoder.InitializeEncoder(Device, 512u))
    {
        return false;
    }
    PumpEvents();

    // Register all modular Surfel GI SPIR-V pipelines (pumping OS window events between compiles)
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

    const std::array<VkDescriptorType, 6u> ActiveCompactBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0 uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 sSurfelGeometry
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 2 sSurfelMsme
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 3 sSurfelIrrRead (canonical IrrA)
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 4 sActiveCounters
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 5 sActiveQueue
    }};
    ProgActiveCompact = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelActiveCompact.comp.spv", ActiveCompactBindings, "ComputeEntry", 4u);
    PumpEvents();

    const std::array<VkDescriptorType, 2u> ActiveFinalizeBindings = {{
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 0 sActiveCounters
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 sIndirectArgs
    }};
    ProgActiveFinalize = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelActiveFinalize.comp.spv", ActiveFinalizeBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 19u> RadBindings = {{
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
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 12 sSurfelIrrRead (IrrA)
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 13 sSurfelIrrWrite (IrrB)
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 14 sSurfelMsme (P1)
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 15 sSurfelDepthAtlas (P2)
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 16 sSurfelGuide (P2)
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 17 sActiveCounters
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 18 sActiveQueue
    }};
    ProgRadiosityIntegrate = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelRadiosityIntegrate.comp.spv", RadBindings, "ComputeEntry", 8u);
    PumpEvents();

    const std::array<VkDescriptorType, 4u> RadCommitBindings = {{
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 0 sActiveCounters
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 sActiveQueue
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 2 sSurfelIrrScratch (IrrB)
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 3 sSurfelIrrCanonical (IrrA)
    }};
    ProgRadiosityCommit = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelRadiosityCommit.comp.spv", RadCommitBindings, "ComputeEntry", 4u);
    PumpEvents();

    const std::array<VkDescriptorType, 23u> DirectLightingBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0  uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1  CwbvhNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 2  CwbvhTris
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 3  TlasNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 4  TlasInstances
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 5  TlasPrimIndices
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 6  Materials
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 7  Luminaires
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 8  LuminaireTierMeta
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 9  LightPods
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 10 IesProfiles
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 11 sBlueNoise
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 12 tGBufPosMat
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 13 tGBufNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 14 tGBufGeomNorm
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 15 tPodAtlas
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 16 tStaticFineIrr
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 17 tStaticFineDir
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 18 tStaticCoarseIrr
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 19 tStaticCoarseDir
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 20 outRawLocalDiff
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 21 outRawLocalSpec
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 22 outSunVisRaw
    }};
    ProgDirectLighting = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelDirectLighting.comp.spv", DirectLightingBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 20u> ShadowTemporalBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0  uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1  InstMotion
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 2  tGBufPosMat
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 3  tGBufNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 4  tGBufGeomNorm
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 5  tPrevNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 6  tRawLocalDiff
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 7  tRawLocalSpec
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 8  tRawSunVis
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 9  tRawGtao
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 10 tPrevHistDiff
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 11 tPrevHistSpec
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 12 tPrevSunMoments
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 13 tPrevGtaoHist
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 14 outCurrHistDiff
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 15 outCurrHistSpec
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 16 outCurrSunMoments
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 17 outCurrGtaoHist
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 18 outSvgfDiff0
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 19 outSvgfSun0
    }};
    ProgShadowTemporal = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelShadowTemporal.comp.spv", ShadowTemporalBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 12u> SvgfAtrousBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0  uFrame
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 1  tGBufPosMat
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 2  tGBufNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 3  tGBufGeomNorm
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 4  tInDiffVar
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 5  tInSpecVis
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 6  tInSunVis
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 7  tInGtao
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 8  outDiffVar
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 9  outSpecVis
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 10 outSunVis
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 11 outGtao
    }};
    ProgSvgfAtrous = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelSvgfAtrous.comp.spv", SvgfAtrousBindings, "ComputeEntry", 16u);
    PumpEvents();

    const std::array<VkDescriptorType, 2u> DepthPyrBindings = {{
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 0 tSrcImage
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 1 outDstMip
    }};
    ProgDepthPyramid = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelDepthPyramid.comp.spv", DepthPyrBindings, "ComputeEntry", 32u);
    PumpEvents();

    const std::array<VkDescriptorType, 6u> HiZGtaoBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0 uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 sBlueNoise
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 2 tGBufNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 3 tGBufGeomNorm
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 4 tHiZDepth
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 5 outGtaoBentVis
    }};
    ProgHiZGtao = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelHiZGtao.comp.spv", HiZGtaoBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 12u> TileClassifyBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0 uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 Materials
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 2 tGBufPosMat
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 3 tGBufNormDep
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 4 sTileCounters
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 5 sTileLists
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 6 sHalfTileDirty
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 7 outNextHistGi
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 8 outDisplayRgba8
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 9 outHalfReflRadDist
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 10 outHalfReflMeta
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 11 outNextHistRefl
    }};
    ProgTileClassify = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelTileClassify.comp.spv", TileClassifyBindings, "ClassifyEntry", 16u);
    PumpEvents();

    const std::array<VkDescriptorType, 2u> TileFinalizeBindings = {{
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 0 sTileCounters
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1 sTileIndirectArgs
    }};
    ProgTileFinalize = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelTileFinalize.comp.spv", TileFinalizeBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 19u> GlossyReflBindings = {{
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
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 18 sTileLists
    }};
    ProgGlossyReflections = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelGlossyReflections.comp.spv", GlossyReflBindings, "ComputeEntry", 8u);
    PumpEvents();

    const std::array<VkDescriptorType, 13u> SpecDenoiseBindings = {{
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
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 12 sTileLists
    }};
    ProgSpecularDenoise = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelSpecularDenoise.comp.spv", SpecDenoiseBindings, "ComputeEntry", 8u);
    PumpEvents();

    const std::array<VkDescriptorType, 19u> MatteResolveBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0  uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1  Materials
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 2  InstMotion
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 3  sSurfelGeometry
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 4  sSurfelGrid
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 5  sSurfelIrrRead
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 6  sSurfelDepthAtlas
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 7  sTileLists
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 8  tGBufPosMat
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 9  tGBufNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 10 tGBufGeomNorm
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 11 tPrevNormDep
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 12 tFilteredDiff
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 13 tFilteredSpec
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 14 tHistGi
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 15 tGtaoBentVis
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 16 outNextHistGi
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 17 outDisplayRgba8
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 18 tFilteredSunVis
    }};
    ProgMatteResolve = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelGiMatteResolve.comp.spv", MatteResolveBindings, "ComputeEntry", 0u);
    PumpEvents();

    const std::array<VkDescriptorType, 27u> ResolveBindings = {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,  // 0  uFrame
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 1  CwbvhNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 2  CwbvhTris
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 3  CwbvhShading
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 4  TlasNodes
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 5  TlasInstances
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 6  TlasPrimIndices
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 7  Materials
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 8  InstMotion
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 9  sSurfelGeometry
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
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 20 tFilteredRefl
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 21 outNextHistGi
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,   // 22 outDisplayRgba8
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 23 tGtaoBentVis
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 24 sSurfelDepthAtlas
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,  // 25 sTileLists
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,   // 26 tFilteredSunVis
    }};
    ProgSpecularResolve = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelGiSpecularResolve.comp.spv", ResolveBindings, "ComputeEntry", 8u);
    PumpEvents();

    // Register Hardware RTX (VK_KHR_ray_query) variants when dedicated RT hardware is active
    HardwareRtPipelinesReady = false;
    if (Configuration::QueryActiveSystemHardwareProfile(Device).TrueHardwareRtCores)
    {
        auto VisRtxBindings = VisBindings;
        VisRtxBindings[1]   = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        auto RadRtxBindings = RadBindings;
        RadRtxBindings[1]   = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        auto DirRtxBindings = DirectLightingBindings;
        DirRtxBindings[1]   = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        auto ReflRtxBindings = GlossyReflBindings;
        ReflRtxBindings[1]   = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        auto ResRtxBindings  = ResolveBindings;
        ResRtxBindings[1]    = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;

        ProgVisibilityGBufferRtx  = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelVisibilityGBuffer_RTX.comp.spv",  VisRtxBindings,  "ComputeEntry", 0u);
        PumpEvents();
        ProgRadiosityIntegrateRtx = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelRadiosityIntegrate_RTX.comp.spv", RadRtxBindings,  "ComputeEntry", 8u);
        PumpEvents();
        ProgDirectLightingRtx     = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelDirectLighting_RTX.comp.spv",     DirRtxBindings,  "ComputeEntry", 0u);
        PumpEvents();
        ProgGlossyReflectionsRtx  = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelGlossyReflections_RTX.comp.spv",  ReflRtxBindings, "ComputeEntry", 8u);
        PumpEvents();
        ProgSpecularResolveRtx    = ComputeEncoder.RegisterProgram(ShaderDir / "SurfelGiSpecularResolve_RTX.comp.spv",  ResRtxBindings,  "ComputeEntry", 8u);
        PumpEvents();

        HardwareRtPipelinesReady =
            (ProgVisibilityGBufferRtx  != UINT32_MAX) &&
            (ProgRadiosityIntegrateRtx != UINT32_MAX) &&
            (ProgDirectLightingRtx     != UINT32_MAX) &&
            (ProgGlossyReflectionsRtx  != UINT32_MAX) &&
            (ProgSpecularResolveRtx    != UINT32_MAX);
    }

    ComputeEncoder.PersistProgramCache();

    if (ProgVisibilityGBuffer  == UINT32_MAX ||
        ProgLodTransfer        == UINT32_MAX ||
        ProgActiveCompact      == UINT32_MAX ||
        ProgActiveFinalize     == UINT32_MAX ||
        ProgRadiosityIntegrate == UINT32_MAX ||
        ProgRadiosityCommit    == UINT32_MAX ||
        ProgDirectLighting     == UINT32_MAX ||
        ProgShadowTemporal     == UINT32_MAX ||
        ProgSvgfAtrous         == UINT32_MAX ||
        ProgDepthPyramid       == UINT32_MAX ||
        ProgHiZGtao            == UINT32_MAX ||
        ProgTileClassify       == UINT32_MAX ||
        ProgTileFinalize       == UINT32_MAX ||
        ProgGlossyReflections  == UINT32_MAX ||
        ProgSpecularDenoise    == UINT32_MAX ||
        ProgMatteResolve       == UINT32_MAX ||
        ProgSpecularResolve    == UINT32_MAX)
    {
        Teardown();
        return false;
    }

    // Allocate persistent DEVICE_LOCAL VRAM pools + staging rings (pre-size SurfelGridBuffer generously so camera travel never resizes!)
    const VkBufferUsageFlags SsbUsage      = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    const VkBufferUsageFlags IndirectUsage = SsbUsage | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
    if (!EnsureDeviceBuffer(SurfelGeomBuffer,               static_cast<uint64_t>(kSurfelPoolCapacity) * 48ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelGridBuffer,               static_cast<uint64_t>(kSurfelHeaderWordCount + 2097152u) * 4ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelIrrBufferA,               static_cast<uint64_t>(kSurfelPoolCapacity) * 64ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelIrrBufferB,               static_cast<uint64_t>(kSurfelPoolCapacity) * 64ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelMsmeBuffer,               static_cast<uint64_t>(kSurfelPoolCapacity) * 32ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelDepthAtlasBuffer,         static_cast<uint64_t>(kSurfelPoolCapacity) * 256ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelGuideAtlasBuffer,         static_cast<uint64_t>(kSurfelPoolCapacity) * 144ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelTransferBuffer,           static_cast<uint64_t>(kSurfelPoolCapacity) * kSurfelTransferRecordWords * 4ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelMaterialBuffer,           256ull * sizeof(GpuSurfelMaterial80), SsbUsage) ||
        !EnsureDeviceBuffer(SurfelLuminaireBuffer,          256ull * sizeof(GpuSurfelLuminaire64), SsbUsage) ||
        !EnsureDeviceBuffer(SurfelLumTierMetaBuffer,        256ull * sizeof(uint32_t), SsbUsage) ||
        !EnsureDeviceBuffer(SurfelLightPodBuffer,           64ull * sizeof(GpuSurfelLightPod96), SsbUsage) ||
        !EnsureDeviceBuffer(SurfelIesBuffer,                16ull * 4096ull * 4ull, SsbUsage) ||
        !EnsureDeviceBuffer(SurfelBlueNoiseBuffer,          kSurfelBlueNoiseRanks.size() * sizeof(uint32_t), SsbUsage) ||
        !EnsureDeviceBuffer(SurfelInstanceMotionBuffer,     512ull * sizeof(GpuSurfelInstanceMotion32), SsbUsage) ||
        !EnsureDeviceBuffer(DummyZeroBuffer,                256ull, SsbUsage) ||
        !EnsureDeviceBuffer(ActiveSurfelCountersBuffer,     256ull, SsbUsage) ||
        !EnsureDeviceBuffer(ActiveSurfelQueueBuffer,        static_cast<uint64_t>(kSurfelPoolCapacity) * 3ull * sizeof(uint32_t), SsbUsage) ||
        !EnsureDeviceBuffer(ActiveSurfelIndirectArgsBuffer, 256ull, IndirectUsage) ||
        !EnsureDeviceBuffer(TileCountersBuffer,             256ull, SsbUsage) ||
        !EnsureDeviceBuffer(TileIndirectArgsBuffer,         256ull, IndirectUsage) ||
        !EnsurePodAtlasImage(1u, 1u) ||
        !EnsureStaticClipmapImages(16u, 16u))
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

    BlueNoiseUploaded                 = false;
    NeedsInitialPersistentBufferClear = true;
    Initialized                       = true;
    return true;
}

void SurfelGiRenderPass::RetireLazyHalfReflPoolDeferred(uint64_t SafeTick) noexcept
{
    if (HalfReflRadDist.ImageHandle == VK_NULL_HANDLE &&
        HalfReflMeta.ImageHandle    == VK_NULL_HANDLE &&
        HistReflA.ImageHandle       == VK_NULL_HANDLE &&
        HistReflB.ImageHandle       == VK_NULL_HANDLE &&
        HalfReflPool.MemoryBlocks.empty())
    {
        return;
    }
    RetiredImagePoolEntry Entry {};
    Entry.SafeTimelineTick = SafeTick;
    Entry.Images           = { HalfReflRadDist, HalfReflMeta, HistReflA, HistReflB };
    Entry.MemoryPool       = std::move(HalfReflPool);
    HalfReflRadDist        = {};
    HalfReflMeta           = {};
    HistReflA              = {};
    HistReflB              = {};
    HalfReflPool           = {};
    HalfReflImagesNeedInitTransition = false;
    RetiredImagePools.push_back(std::move(Entry));
}

void SurfelGiRenderPass::RetireLightingAtlasImagesDeferred(uint64_t SafeTick, bool RetirePod, bool RetireClipmap) noexcept
{
    if (RetirePod && (PodAtlasImage.ImageHandle != VK_NULL_HANDLE || !PodAtlasPool.MemoryBlocks.empty()))
    {
        RetiredImagePoolEntry Entry {};
        Entry.SafeTimelineTick = SafeTick;
        Entry.Images           = { PodAtlasImage };
        Entry.MemoryPool       = std::move(PodAtlasPool);
        PodAtlasImage          = {};
        PodAtlasPool           = {};
        PodAtlasNeedsInit      = true;
        RetiredImagePools.push_back(std::move(Entry));
    }

    if (RetireClipmap && (StaticFineIrrImage.ImageHandle != VK_NULL_HANDLE || !StaticClipmapPool.MemoryBlocks.empty()))
    {
        RetiredImagePoolEntry Entry {};
        Entry.SafeTimelineTick = SafeTick;
        Entry.Images           = { StaticFineIrrImage, StaticFineDirImage, StaticCoarseIrrImage, StaticCoarseDirImage };
        Entry.MemoryPool       = std::move(StaticClipmapPool);
        StaticFineIrrImage     = {};
        StaticFineDirImage     = {};
        StaticCoarseIrrImage   = {};
        StaticCoarseDirImage   = {};
        StaticClipmapPool      = {};
        StaticClipmapNeedsInit = true;
        RetiredImagePools.push_back(std::move(Entry));
    }
}

void SurfelGiRenderPass::RetireViewportImagesDeferred(uint64_t SafeTick) noexcept
{
    RetireLazyHalfReflPoolDeferred(SafeTick);

    if (DisplayRgba8.ImageHandle == VK_NULL_HANDLE && CoreViewportPool.MemoryBlocks.empty() && HiZDepthMipCount == 0u)
    {
        ViewportWidth  = 0u;
        ViewportHeight = 0u;
        ViewportImagesNeedInitTransition = true;
        HasValidPickGBuffer              = false;
        return;
    }

    RetiredImagePoolEntry Entry {};
    Entry.SafeTimelineTick = SafeTick;
    for (VkImageView& MipView : HiZDepthMipViews)
    {
        if (MipView != VK_NULL_HANDLE)
        {
            Entry.ExtraViews.push_back(MipView);
            MipView = VK_NULL_HANDLE;
        }
    }
    HiZDepthMipCount = 0u;

    Entry.Images = {
        HiZDepthPyramid, GtaoBentVis, FilteredRefl, GBufPosMat, GBufNormDepA, GBufNormDepB, GBufGeomNorm,
        RawDiff, RawSpec, SunVisRaw,
        HistDiffA, HistDiffB, HistSpecA, HistSpecB,
        SunMomentsA, SunMomentsB, GtaoHistA, GtaoHistB,
        SvgfDiffA, SvgfSpecA, SvgfSunA, SvgfGtaoA,
        HistGiA, HistGiB, DisplayRgba8, DummyVisUint, DummyReflRgba16f,
    };
    Entry.MemoryPool = std::move(CoreViewportPool);

    HiZDepthPyramid  = {};
    GtaoBentVis      = {};
    FilteredRefl     = {};
    GBufPosMat       = {};
    GBufNormDepA     = {};
    GBufNormDepB     = {};
    GBufGeomNorm     = {};
    RawDiff          = {};
    RawSpec          = {};
    SunVisRaw        = {};
    HistDiffA        = {};
    HistDiffB        = {};
    HistSpecA        = {};
    HistSpecB        = {};
    SunMomentsA      = {};
    SunMomentsB      = {};
    GtaoHistA        = {};
    GtaoHistB        = {};
    SvgfDiffA        = {};
    SvgfSpecA        = {};
    SvgfSunA         = {};
    SvgfGtaoA        = {};
    HistGiA          = {};
    HistGiB          = {};
    DisplayRgba8     = {};
    DummyVisUint     = {};
    DummyReflRgba16f = {};
    CoreViewportPool = {};

    RetiredImagePools.push_back(std::move(Entry));
    ViewportWidth  = 0u;
    ViewportHeight = 0u;
    ViewportImagesNeedInitTransition = true;
    HasValidPickGBuffer              = false;
}

void SurfelGiRenderPass::ReapRetiredResources(bool ForceWaitAll) noexcept
{
    if (BoundDevice == nullptr)
    {
        return;
    }

    if (ForceWaitAll)
    {
        if (!BoundDevice->QueryDeviceLost())
        {
            const uint64_t LatestTick = BoundDevice->QueryCurrentTimelineTick();
            if (LatestTick > 0ull)
            {
                (void)BoundDevice->AwaitTimelineTick(LatestTick, 5000000000ull);
            }
        }
        for (DeviceBufferResource& PendingBuf : PendingCurrentCmdStaging)
        {
            BoundDevice->ReleaseBuffer(PendingBuf);
        }
        PendingCurrentCmdStaging.clear();
    }

    // Reap retired buffers whose GPU timeline tick has completed
    for (std::size_t I = 0u; I < RetiredBuffers.size();)
    {
        const bool ReadyToFree = ForceWaitAll ||
                                 (RetiredBuffers[I].SafeTimelineTick == 0ull) ||
                                 BoundDevice->QueryTimelineReached(RetiredBuffers[I].SafeTimelineTick);
        if (ReadyToFree)
        {
            BoundDevice->ReleaseBuffer(RetiredBuffers[I].Buffer);
            RetiredBuffers[I] = RetiredBuffers.back();
            RetiredBuffers.pop_back();
        }
        else
        {
            ++I;
        }
    }

    // Reap retired pooled image bundles (destroy extra mip views & images BEFORE freeing pooled VkDeviceMemory slabs!)
    VkDevice Dev = BoundDevice->AccessDevice();
    for (std::size_t I = 0u; I < RetiredImagePools.size();)
    {
        const bool ReadyToFree = ForceWaitAll ||
                                 (RetiredImagePools[I].SafeTimelineTick == 0ull) ||
                                 BoundDevice->QueryTimelineReached(RetiredImagePools[I].SafeTimelineTick);
        if (ReadyToFree)
        {
            for (VkImageView View : RetiredImagePools[I].ExtraViews)
            {
                if (View != VK_NULL_HANDLE && Dev != VK_NULL_HANDLE)
                {
                    vkDestroyImageView(Dev, View, nullptr);
                }
            }
            for (DeviceImageResource& Img : RetiredImagePools[I].Images)
            {
                BoundDevice->ReleaseImage2D(Img);
            }
            BoundDevice->ReleasePooledMemoryPool(RetiredImagePools[I].MemoryPool);
            RetiredImagePools[I] = std::move(RetiredImagePools.back());
            RetiredImagePools.pop_back();
        }
        else
        {
            ++I;
        }
    }
}

void SurfelGiRenderPass::NotifySubmittedTick(uint64_t SubmittedTimelineTick) noexcept
{
    if (PendingCurrentCmdStaging.empty())
    {
        return;
    }
    const uint64_t TagTick = (SubmittedTimelineTick > 0ull)
        ? SubmittedTimelineTick
        : ((BoundDevice != nullptr) ? BoundDevice->QueryCurrentTimelineTick() : 0ull);
    for (DeviceBufferResource& Buf : PendingCurrentCmdStaging)
    {
        RetiredBuffers.push_back(RetiredBufferEntry { Buf, TagTick });
    }
    PendingCurrentCmdStaging.clear();
}

void SurfelGiRenderPass::ReleaseTransientViewportTargets(bool EvictLightingAtlases) noexcept
{
    if (BoundDevice == nullptr)
    {
        return;
    }
    const uint64_t CurTick = BoundDevice->QueryCurrentTimelineTick();
    RetireViewportImagesDeferred(CurTick);
    if (EvictLightingAtlases)
    {
        RetireLightingAtlasImagesDeferred(CurTick, true, true);
        PriorPodAtlasSignature64      = 0ull;
        PriorStaticClipmapSignature64 = 0ull;
        StaticClipmapActive           = false;
        UploadedPodCount              = 0u;
        CachedLuminaireSig            = 0ull;
        CachedLumTopologySig          = 0ull;
        BoundDevice->ReleaseBuffer(TileListsBuffer);
        BoundDevice->ReleaseBuffer(HalfTileDirtyBuffer);
    }
    ReapRetiredResources(true);
    HasPrevFrameHistory  = false;
    LastCallerFrameIndex = UINT32_MAX;
}

void SurfelGiRenderPass::ResetSceneAssetCaches() noexcept
{
    PyramidForestCache.clear();
    PyramidMaterialSummaries.clear();
    PrevInstancePoses.clear();
    CachedStaticClipmapSourcesYUp.clear();
    Field                             = {};
    CachedSceneTopologySig            = 0ull;
    CachedMaterialSig                 = 0ull;
    CachedLuminaireSig                = 0ull;
    CachedLumTopologySig              = 0ull;
    PriorPodAtlasSignature64          = 0ull;
    PriorStaticClipmapSignature64     = 0ull;
    StaticClipmapActive               = false;
    UploadedPodCount                  = 0u;
    NeedsInitialPersistentBufferClear = true;
    NeedsWarmup                       = true;
    HasPrevFrameHistory               = false;
    LastCallerFrameIndex              = UINT32_MAX;
    HasValidPickGBuffer               = false;
}

void SurfelGiRenderPass::Teardown() noexcept
{
    if (BoundDevice != nullptr)
    {
        const uint64_t CurTick = BoundDevice->QueryCurrentTimelineTick();
        RetireViewportImagesDeferred(CurTick);
        RetireLightingAtlasImagesDeferred(CurTick, true, true);
        ReapRetiredResources(true);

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
        BoundDevice->ReleaseBuffer(SurfelLumTierMetaBuffer);
        BoundDevice->ReleaseBuffer(SurfelLightPodBuffer);
        BoundDevice->ReleaseBuffer(SurfelIesBuffer);
        BoundDevice->ReleaseBuffer(SurfelBlueNoiseBuffer);
        BoundDevice->ReleaseBuffer(SurfelInstanceMotionBuffer);
        BoundDevice->ReleaseBuffer(DummyZeroBuffer);
        BoundDevice->ReleaseBuffer(ActiveSurfelCountersBuffer);
        BoundDevice->ReleaseBuffer(ActiveSurfelQueueBuffer);
        BoundDevice->ReleaseBuffer(ActiveSurfelIndirectArgsBuffer);
        BoundDevice->ReleaseBuffer(TileCountersBuffer);
        BoundDevice->ReleaseBuffer(TileListsBuffer);
        BoundDevice->ReleaseBuffer(HalfTileDirtyBuffer);
        BoundDevice->ReleaseBuffer(TileIndirectArgsBuffer);
        BoundDevice->ReleaseBuffer(PickReadbackBuffer);
        for (uint32_t S = 0u; S < kStagingRingSlots; ++S)
        {
            BoundDevice->ReleaseBuffer(UboRingBuffers[S]);
            BoundDevice->ReleaseBuffer(StagingRingBuffers[S]);
        }
    }
    ComputeEncoder.TeardownEncoder();
    PyramidForestCache.clear();
    PyramidMaterialSummaries.clear();
    PrevInstancePoses.clear();
    CachedStaticClipmapSourcesYUp.clear();
    StaticClipmap                     = {};
    PriorStaticClipmapSignature64     = 0ull;
    PriorPodAtlasSignature64          = 0ull;
    StaticClipmapActive               = false;
    UploadedPodCount                  = 0u;
    BoundDevice                       = nullptr;
    Initialized                       = false;
    HardwareRtPipelinesReady          = false;
    ProgVisibilityGBufferRtx          = UINT32_MAX;
    ProgRadiosityIntegrateRtx         = UINT32_MAX;
    ProgDirectLightingRtx             = UINT32_MAX;
    ProgGlossyReflectionsRtx          = UINT32_MAX;
    ProgSpecularResolveRtx            = UINT32_MAX;
    BlueNoiseUploaded                 = false;
    NeedsInitialPersistentBufferClear = true;
    NeedsWarmup                       = true;
    HasPrevFrameHistory               = false;
    ShadowSettleFramesRemaining       = 0u;
}

void SurfelGiRenderPass::ResetTemporalHistory() noexcept
{
    HasPrevFrameHistory         = false;
    LastCallerFrameIndex        = UINT32_MAX;
    LightBurstFramesRemaining   = 0u;
    ShadowSettleFramesRemaining = 0u;
}

bool SurfelGiRenderPass::EnsureDeviceBuffer(DeviceBufferResource& Buf, uint64_t MinBytes, VkBufferUsageFlags Usage)
{
    const uint64_t AlignedBytes = std::max<uint64_t>(256ull, (MinBytes + 255ull) & ~255ull);
    if (Buf.BufferHandle != VK_NULL_HANDLE && Buf.ByteCapacity >= AlignedBytes)
    {
        return true;
    }
    if (Buf.BufferHandle != VK_NULL_HANDLE)
    {
        // Zero mid-frame vkDeviceWaitIdle — retire old buffer lazily after current in-flight timeline tick!
        RetiredBuffers.push_back(RetiredBufferEntry { Buf, BoundDevice->QueryCurrentTimelineTick() });
        Buf = {};
    }
    const uint64_t AllocBytes = std::max<uint64_t>(AlignedBytes, ((AlignedBytes * 3ull) / 2ull + 255ull) & ~255ull);
    Buf = ComputeEncoder.AllocateDeviceLocalBuffer(AllocBytes, Usage);
    return Buf.BufferHandle != VK_NULL_HANDLE;
}

bool SurfelGiRenderPass::EnsureLazyHalfReflPool(uint32_t WidthPx, uint32_t HeightPx)
{
    if (HalfReflRadDist.ImageHandle != VK_NULL_HANDLE &&
        HalfReflMeta.ImageHandle    != VK_NULL_HANDLE &&
        HistReflA.ImageHandle       != VK_NULL_HANDLE &&
        HistReflB.ImageHandle       != VK_NULL_HANDLE)
    {
        return true;
    }
    RetireLazyHalfReflPoolDeferred(BoundDevice->QueryCurrentTimelineTick());

    const uint32_t HalfW = std::max(1u, (WidthPx  + 1u) >> 1u);
    const uint32_t HalfH = std::max(1u, (HeightPx + 1u) >> 1u);
    const VkImageUsageFlags ImgUsage =
        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

    const std::array<PooledImage2DRequest, 4u> Reqs = {{
        { &HalfReflRadDist, HalfW,   HalfH,    VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT, 1u },
        { &HalfReflMeta,    HalfW,   HalfH,    VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT, 1u },
        { &HistReflA,       WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT, 1u },
        { &HistReflB,       WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage, VK_IMAGE_ASPECT_COLOR_BIT, 1u },
    }};
    if (!BoundDevice->AllocateImage2DGroupPooled(Reqs, HalfReflPool))
    {
        RetireLazyHalfReflPoolDeferred(0ull);
        return false;
    }
    HalfReflImagesNeedInitTransition = true;
    return true;
}

bool SurfelGiRenderPass::EnsurePodAtlasImage(uint32_t WidthPx, uint32_t HeightPx)
{
    const uint32_t SafeW = std::max(1u, WidthPx);
    const uint32_t SafeH = std::max(1u, HeightPx);
    if (PodAtlasImage.ImageHandle != VK_NULL_HANDLE &&
        PodAtlasImage.WidthPx == SafeW &&
        PodAtlasImage.HeightPx == SafeH)
    {
        return true;
    }
    RetireLightingAtlasImagesDeferred(BoundDevice->QueryCurrentTimelineTick(), true, false);

    const VkImageUsageFlags Usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const std::array<PooledImage2DRequest, 1u> Reqs = {{
        { &PodAtlasImage, SafeW, SafeH, VK_FORMAT_R32G32B32A32_SFLOAT, Usage, VK_IMAGE_ASPECT_COLOR_BIT, 1u },
    }};
    if (!BoundDevice->AllocateImage2DGroupPooled(Reqs, PodAtlasPool))
    {
        RetireLightingAtlasImagesDeferred(0ull, true, false);
        return false;
    }
    PodAtlasNeedsInit = true;
    return true;
}

bool SurfelGiRenderPass::EnsureStaticClipmapImages(uint32_t FineRes, uint32_t CoarseRes)
{
    const uint32_t SafeF = std::max(1u, FineRes);
    const uint32_t SafeC = std::max(1u, CoarseRes);
    if (StaticFineIrrImage.ImageHandle != VK_NULL_HANDLE &&
        StaticFineIrrImage.WidthPx == SafeF &&
        StaticCoarseIrrImage.WidthPx == SafeC)
    {
        return true;
    }
    RetireLightingAtlasImagesDeferred(BoundDevice->QueryCurrentTimelineTick(), false, true);

    const VkImageUsageFlags Usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const std::array<PooledImage2DRequest, 4u> Reqs = {{
        { &StaticFineIrrImage,   SafeF, SafeF, VK_FORMAT_R32G32B32A32_SFLOAT, Usage, VK_IMAGE_ASPECT_COLOR_BIT, 1u },
        { &StaticFineDirImage,   SafeF, SafeF, VK_FORMAT_R32G32B32A32_SFLOAT, Usage, VK_IMAGE_ASPECT_COLOR_BIT, 1u },
        { &StaticCoarseIrrImage, SafeC, SafeC, VK_FORMAT_R32G32B32A32_SFLOAT, Usage, VK_IMAGE_ASPECT_COLOR_BIT, 1u },
        { &StaticCoarseDirImage, SafeC, SafeC, VK_FORMAT_R32G32B32A32_SFLOAT, Usage, VK_IMAGE_ASPECT_COLOR_BIT, 1u },
    }};
    if (!BoundDevice->AllocateImage2DGroupPooled(Reqs, StaticClipmapPool))
    {
        RetireLightingAtlasImagesDeferred(0ull, false, true);
        return false;
    }
    StaticClipmapNeedsInit = true;
    return true;
}

bool SurfelGiRenderPass::EnsureViewportImages(
    uint32_t WidthPx, uint32_t HeightPx, bool NeedHalfReflPool)
{
    const bool CoreMatches = (WidthPx == ViewportWidth && HeightPx == ViewportHeight && DisplayRgba8.ImageHandle != VK_NULL_HANDLE);
    if (!CoreMatches)
    {
        // Zero mid-frame vkDeviceWaitIdle + single-slab pooled VkDeviceMemory allocation!
        RetireViewportImagesDeferred(BoundDevice->QueryCurrentTimelineTick());

        uint32_t MipCount = 1u;
        uint32_t Dim = std::max(WidthPx, HeightPx);
        while (Dim > 1u && MipCount < 5u)
        {
            Dim >>= 1u;
            ++MipCount;
        }

        const VkImageUsageFlags ImgUsage =
            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        const VkImageUsageFlags MinimalUsage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;

        const std::array<PooledImage2DRequest, 27u> CoreReqs = {{
            { &GBufPosMat,       WidthPx, HeightPx, VK_FORMAT_R32G32B32A32_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &GBufNormDepA,     WidthPx, HeightPx, VK_FORMAT_R32G32B32A32_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &GBufNormDepB,     WidthPx, HeightPx, VK_FORMAT_R32G32B32A32_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &GBufGeomNorm,     WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &RawDiff,          WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &RawSpec,          WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &SunVisRaw,        WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &HistDiffA,        WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &HistDiffB,        WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &HistSpecA,        WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &HistSpecB,        WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &SunMomentsA,      WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &SunMomentsB,      WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &GtaoHistA,        WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &GtaoHistB,        WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &SvgfDiffA,        WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &SvgfSpecA,        WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &SvgfSunA,         WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &SvgfGtaoA,        WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &HistGiA,          WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &HistGiB,          WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &DisplayRgba8,     WidthPx, HeightPx, VK_FORMAT_R8G8B8A8_UNORM,      ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &DummyVisUint,     1u,      1u,       VK_FORMAT_R32_UINT,            MinimalUsage, VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &DummyReflRgba16f, 1u,      1u,       VK_FORMAT_R16G16B16A16_SFLOAT, MinimalUsage, VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &GtaoBentVis,      WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &FilteredRefl,     WidthPx, HeightPx, VK_FORMAT_R16G16B16A16_SFLOAT, ImgUsage,     VK_IMAGE_ASPECT_COLOR_BIT, 1u },
            { &HiZDepthPyramid,  WidthPx, HeightPx, VK_FORMAT_R32_SFLOAT,          MinimalUsage, VK_IMAGE_ASPECT_COLOR_BIT, MipCount },
        }};

        if (!BoundDevice->AllocateImage2DGroupPooled(CoreReqs, CoreViewportPool))
        {
            RetireViewportImagesDeferred(0ull);
            return false;
        }

        HiZDepthMipCount = MipCount;
        for (uint32_t M = 0u; M < MipCount; ++M)
        {
            HiZDepthMipViews[M] = BoundDevice->CreateImageView2DMip(
                HiZDepthPyramid.ImageHandle, VK_FORMAT_R32_SFLOAT, M, 1u, VK_IMAGE_ASPECT_COLOR_BIT);
            if (HiZDepthMipViews[M] == VK_NULL_HANDLE)
            {
                RetireViewportImagesDeferred(0ull);
                return false;
            }
        }

        // Ensure viewport-sized 8x8 tile classification buffers
        const uint32_t FullTileCols = (WidthPx  + 7u) / 8u;
        const uint32_t FullTileRows = (HeightPx + 7u) / 8u;
        const uint64_t MaxFullTiles = std::max<uint64_t>(1ull, static_cast<uint64_t>(FullTileCols) * FullTileRows);
        const uint32_t HalfW        = std::max(1u, (WidthPx  + 1u) >> 1u);
        const uint32_t HalfH        = std::max(1u, (HeightPx + 1u) >> 1u);
        const uint64_t MaxHalfTiles = std::max<uint64_t>(1ull, static_cast<uint64_t>((HalfW + 7u) / 8u) * ((HalfH + 7u) / 8u));
        const VkBufferUsageFlags SsbUsage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;

        if (!EnsureDeviceBuffer(TileListsBuffer,     MaxFullTiles * 4ull * sizeof(uint32_t), SsbUsage) ||
            !EnsureDeviceBuffer(HalfTileDirtyBuffer, MaxHalfTiles * sizeof(uint32_t),        SsbUsage))
        {
            RetireViewportImagesDeferred(0ull);
            return false;
        }

        ViewportWidth                    = WidthPx;
        ViewportHeight                   = HeightPx;
        ViewportImagesNeedInitTransition = true;
        HasPrevFrameHistory              = false;
    }

    // Lazy pool: only allocate half-res reflection memory when glossy half-res RIS mode is active!
    if (NeedHalfReflPool && !EnsureLazyHalfReflPool(WidthPx, HeightPx))
    {
        return false;
    }
    return true;
}

void SurfelGiRenderPass::StageCopyToDevice(
    VkCommandBuffer Cmd, uint32_t RingSlot, VkBuffer Dst, uint64_t DstOffset, const void* Src, uint64_t Bytes)
{
    if (Bytes == 0ull || Src == nullptr || Dst == VK_NULL_HANDLE) return;
    auto& Staging = StagingRingBuffers[RingSlot];
    uint64_t& Cursor = StagingCursor[RingSlot];
    Cursor = (Cursor + 15ull) & ~15ull;

    if (Staging.HostAddress != nullptr && Cursor + Bytes <= Staging.ByteCapacity)
    {
        std::memcpy(static_cast<uint8_t*>(Staging.HostAddress) + Cursor, Src, Bytes);
        VkBufferCopy Region {};
        Region.srcOffset = Cursor;
        Region.dstOffset = DstOffset;
        Region.size      = Bytes;
        vkCmdCopyBuffer(Cmd, Staging.BufferHandle, Dst, 1u, &Region);
        Cursor += Bytes;
        return;
    }

    // Explicit dynamic staging overflow buffer instead of silently dropping GPU uploads!
    const uint64_t OverflowBytes = std::max<uint64_t>(256ull, (Bytes + 255ull) & ~255ull);
    DeviceBufferResource Overflow = ComputeEncoder.AllocateUploadStagingBuffer(OverflowBytes);
    if (Overflow.BufferHandle == VK_NULL_HANDLE || Overflow.HostAddress == nullptr)
    {
        std::fprintf(stderr, "[SurfelGI] ERROR: Failed to allocate %llu-byte overflow staging buffer!\n",
                     static_cast<unsigned long long>(OverflowBytes));
        return;
    }
    std::memcpy(Overflow.HostAddress, Src, Bytes);
    VkBufferCopy Region {};
    Region.srcOffset = 0ull;
    Region.dstOffset = DstOffset;
    Region.size      = Bytes;
    vkCmdCopyBuffer(Cmd, Overflow.BufferHandle, Dst, 1u, &Region);
    PendingCurrentCmdStaging.push_back(Overflow);
}

void SurfelGiRenderPass::StageCopyToImage2D(
    VkCommandBuffer Cmd,
    uint32_t        RingSlot,
    VkImage         DstImage,
    uint32_t        WidthPx,
    uint32_t        HeightPx,
    const void*     SrcData,
    uint64_t        Bytes,
    bool            IsInitialUndefined)
{
    if (DstImage == VK_NULL_HANDLE || SrcData == nullptr || Bytes == 0ull || WidthPx == 0u || HeightPx == 0u)
    {
        return;
    }

    auto& Staging = StagingRingBuffers[RingSlot];
    uint64_t& Cursor = StagingCursor[RingSlot];
    Cursor = (Cursor + 15ull) & ~15ull;

    VkBuffer SrcBuf = VK_NULL_HANDLE;
    uint64_t SrcOff = 0ull;
    if (Staging.HostAddress != nullptr && Cursor + Bytes <= Staging.ByteCapacity)
    {
        std::memcpy(static_cast<uint8_t*>(Staging.HostAddress) + Cursor, SrcData, Bytes);
        SrcBuf = Staging.BufferHandle;
        SrcOff = Cursor;
        Cursor += Bytes;
    }
    else
    {
        const uint64_t OverflowBytes = std::max<uint64_t>(256ull, (Bytes + 255ull) & ~255ull);
        DeviceBufferResource Overflow = ComputeEncoder.AllocateUploadStagingBuffer(OverflowBytes);
        if (Overflow.BufferHandle == VK_NULL_HANDLE || Overflow.HostAddress == nullptr)
        {
            return;
        }
        std::memcpy(Overflow.HostAddress, SrcData, Bytes);
        SrcBuf = Overflow.BufferHandle;
        SrcOff = 0ull;
        PendingCurrentCmdStaging.push_back(Overflow);
    }

    VkImageMemoryBarrier PreBar {};
    PreBar.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    PreBar.srcAccessMask       = IsInitialUndefined ? VkAccessFlags{ 0u } : VkAccessFlags{ VK_ACCESS_SHADER_READ_BIT };
    PreBar.dstAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT;
    PreBar.oldLayout           = IsInitialUndefined ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL;
    PreBar.newLayout           = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    PreBar.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    PreBar.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    PreBar.image               = DstImage;
    PreBar.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
    vkCmdPipelineBarrier(
        Cmd,
        IsInitialUndefined ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        0u, 0u, nullptr, 0u, nullptr, 1u, &PreBar);

    VkBufferImageCopy CopyRegion {};
    CopyRegion.bufferOffset      = SrcOff;
    CopyRegion.bufferRowLength   = 0u;
    CopyRegion.bufferImageHeight = 0u;
    CopyRegion.imageSubresource  = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u };
    CopyRegion.imageOffset       = { 0, 0, 0 };
    CopyRegion.imageExtent       = { WidthPx, HeightPx, 1u };
    vkCmdCopyBufferToImage(Cmd, SrcBuf, DstImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &CopyRegion);

    VkImageMemoryBarrier PostBar {};
    PostBar.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    PostBar.srcAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT;
    PostBar.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT;
    PostBar.oldLayout           = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    PostBar.newLayout           = VK_IMAGE_LAYOUT_GENERAL;
    PostBar.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    PostBar.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    PostBar.image               = DstImage;
    PostBar.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0u, 0u, nullptr, 0u, nullptr, 1u, &PostBar);
}

void SurfelGiRenderPass::ClearPersistentSurfelStateIfNeeded(VkCommandBuffer Cmd) noexcept
{
    if (!NeedsInitialPersistentBufferClear)
    {
        return;
    }
    vkCmdFillBuffer(Cmd, SurfelIrrBufferA.BufferHandle,       0ull, VK_WHOLE_SIZE, 0u);
    vkCmdFillBuffer(Cmd, SurfelIrrBufferB.BufferHandle,       0ull, VK_WHOLE_SIZE, 0u);
    vkCmdFillBuffer(Cmd, SurfelMsmeBuffer.BufferHandle,       0ull, VK_WHOLE_SIZE, 0u);
    vkCmdFillBuffer(Cmd, SurfelDepthAtlasBuffer.BufferHandle, 0ull, VK_WHOLE_SIZE, 0x3F800000u); // float 1.0f unoccluded horizon
    vkCmdFillBuffer(Cmd, SurfelGuideAtlasBuffer.BufferHandle, 0ull, VK_WHOLE_SIZE, 0x3DCCCCCDu); // float 0.1f uniform prior
    RecordComputeToComputeBarrier(Cmd);
    NeedsInitialPersistentBufferClear = false;
}

bool SurfelGiRenderPass::RecordRadiositySweepIndirect(
    VkCommandBuffer                 Cmd,
    VkBuffer                        UboBuf,
    uint64_t                        UboOff,
    uint32_t                        HighWater,
    const SurfelGiExternalBindings& Ext)
{
    if (HighWater == 0u)
    {
        return true;
    }

    const VkBuffer SafeDummy = DummyZeroBuffer.BufferHandle;
    const auto BufOrDummy    = [&](VkBuffer B) noexcept { return (B != VK_NULL_HANDLE) ? B : SafeDummy; };
    const uint32_t QueueStride = kSurfelPoolCapacity;

    // 2b.0 Zero active counters + compact active surfels into coherent Std (<=2 rays) & Hi (3..8 rays) queues!
    vkCmdFillBuffer(Cmd, ActiveSurfelCountersBuffer.BufferHandle, 0ull, 16ull, 0u);
    RecordComputeToComputeBarrier(Cmd);

    {
        const uint32_t CompactPush = QueueStride;
        const std::array<ComputeSlotDescriptor, 6u> CompactSlots = {{
            { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), UboOff },
            { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGeomBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 2u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMsmeBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 3u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIrrBufferA.BufferHandle,           VK_WHOLE_SIZE },
            { 4u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ActiveSurfelCountersBuffer.BufferHandle, VK_WHOLE_SIZE },
            { 5u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ActiveSurfelQueueBuffer.BufferHandle,    VK_WHOLE_SIZE },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(
                Cmd, ProgActiveCompact, CompactSlots, (HighWater + 63u) / 64u, 1u, 1u, &CompactPush, sizeof(CompactPush), false))
        {
            return false;
        }
        RecordComputeToComputeBarrier(Cmd);
    }

    // 2b.1 Build 3 VkDispatchIndirectCommand structs (Std, Hi, Commit)
    {
        const std::array<ComputeSlotDescriptor, 2u> FinalizeSlots = {{
            { 0u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ActiveSurfelCountersBuffer.BufferHandle,     VK_WHOLE_SIZE },
            { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ActiveSurfelIndirectArgsBuffer.BufferHandle, VK_WHOLE_SIZE },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgActiveFinalize, FinalizeSlots, 1u, 1u, 1u, nullptr, 0u, false))
        {
            return false;
        }
        RecordComputeToIndirectAndComputeBarrier(Cmd);
    }

    // 2b.2 Coherent Indirect Radiosity Integration: Std queue (<=2 rays) + Hi queue (3..8 rays)
    // Both queues read canonical IrrA and write disjoint active surfel indices to scratch IrrB!
    {
        const std::array<ComputeSlotDescriptor, 19u> RadSlots = {{
            { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), UboOff },
            { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhNodes),              VK_WHOLE_SIZE },
            { 2u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTris),               VK_WHOLE_SIZE },
            { 3u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTriShading),         VK_WHOLE_SIZE },
            { 4u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasNodes),          VK_WHOLE_SIZE },
            { 5u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasInstances),      VK_WHOLE_SIZE },
            { 6u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasPrimIndices),    VK_WHOLE_SIZE },
            { 7u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMaterialBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 8u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelLuminaireBuffer.BufferHandle,      VK_WHOLE_SIZE },
            { 9u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIesBuffer.BufferHandle,            VK_WHOLE_SIZE },
            { 10u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGeomBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 11u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGridBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 12u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIrrBufferA.BufferHandle,           VK_WHOLE_SIZE },
            { 13u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIrrBufferB.BufferHandle,           VK_WHOLE_SIZE },
            { 14u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMsmeBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 15u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelDepthAtlasBuffer.BufferHandle,     VK_WHOLE_SIZE },
            { 16u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGuideAtlasBuffer.BufferHandle,     VK_WHOLE_SIZE },
            { 17u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ActiveSurfelCountersBuffer.BufferHandle, VK_WHOLE_SIZE },
            { 18u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ActiveSurfelQueueBuffer.BufferHandle,    VK_WHOLE_SIZE },
        }};

        const struct { uint32_t QueueSlot; uint32_t Stride; } StdPush { 0u, QueueStride };
        const struct { uint32_t QueueSlot; uint32_t Stride; } HiPush  { 1u, QueueStride };

        if (!ComputeEncoder.EncodeComputeDispatchIndirect(
                Cmd, ProgRadiosityIntegrate, RadSlots, ActiveSurfelIndirectArgsBuffer.BufferHandle, 0ull, &StdPush, sizeof(StdPush), false))
        {
            return false;
        }
        if (!ComputeEncoder.EncodeComputeDispatchIndirect(
                Cmd, ProgRadiosityIntegrate, RadSlots, ActiveSurfelIndirectArgsBuffer.BufferHandle, 12ull, &HiPush, sizeof(HiPush), false))
        {
            return false;
        }
        RecordComputeToIndirectAndComputeBarrier(Cmd);
    }

    // 2b.3 Active-Only Commit: copy ONLY updated surfels from scratch IrrB -> canonical IrrA!
    {
        const uint32_t CommitPush = QueueStride;
        const std::array<ComputeSlotDescriptor, 4u> CommitSlots = {{
            { 0u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ActiveSurfelCountersBuffer.BufferHandle, VK_WHOLE_SIZE },
            { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ActiveSurfelQueueBuffer.BufferHandle,    VK_WHOLE_SIZE },
            { 2u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIrrBufferB.BufferHandle,           VK_WHOLE_SIZE },
            { 3u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIrrBufferA.BufferHandle,           VK_WHOLE_SIZE },
        }};
        if (!ComputeEncoder.EncodeComputeDispatchIndirect(
                Cmd, ProgRadiosityCommit, CommitSlots, ActiveSurfelIndirectArgsBuffer.BufferHandle, 24ull, &CommitPush, sizeof(CommitPush), false))
        {
            return false;
        }
        RecordComputeToComputeBarrier(Cmd);
    }

    return true;
}

void SurfelGiRenderPass::PopulateSharedSceneUniforms(
    GpuSurfelGiFrameUniforms&       U,
    const WorldRenderConfiguration& Configuration,
    const WorldSceneSpecification&  Scene,
    uint32_t                        TlasEntryCount,
    uint32_t                        HighWaterCount,
    uint32_t                        VisBufferMode,
    uint32_t                        InstanceCount,
    float                           RaysPerSurfelCount,
    float                           TimeSeconds,
    float                           WarmupModeSelector,
    uint32_t                        PackedModeMask) const noexcept
{
    U.SceneMeta[0] = TlasEntryCount;
    U.SceneMeta[1] = UploadedLumCount;
    U.SceneMeta[2] = HighWaterCount;
    U.SceneMeta[3] = UploadedIesCount;

    U.GridAndVisMeta[0] = kSurfelHeaderWordCount;
    U.GridAndVisMeta[1] = VisBufferMode;
    U.GridAndVisMeta[2] = UploadedMatCount;
    U.GridAndVisMeta[3] = InstanceCount;

    U.SkyTopAndExposure[0] = Scene.SkyRadiance.R;
    U.SkyTopAndExposure[1] = Scene.SkyRadiance.G;
    U.SkyTopAndExposure[2] = Scene.SkyRadiance.B;
    U.SkyTopAndExposure[3] = std::clamp(Configuration.ExposureGain, 0.0625f, 16.0f) * 1.38f;

    U.SkyGroundAndFlags[0] = Scene.SkyRadiance.R * 0.35f;
    U.SkyGroundAndFlags[1] = Scene.SkyRadiance.G * 0.35f;
    U.SkyGroundAndFlags[2] = Scene.SkyRadiance.B * 0.35f;
    U.SkyGroundAndFlags[3] = static_cast<float>(PackedModeMask);

    U.QualityKnobs[0] = std::clamp(Configuration.SurfelGiIntensity,        0.0f, 2.5f);
    U.QualityKnobs[1] = std::clamp(Configuration.SurfelShadowSoftness,     0.2f, 2.5f);
    U.QualityKnobs[2] = std::clamp(Configuration.SurfelReflectionStrength, 0.0f, 2.0f);
    U.QualityKnobs[3] = std::clamp(Configuration.SurfelSplitRatio,         0.05f, 0.95f);

    U.GiTraceKnobs[0] = RaysPerSurfelCount;
    U.GiTraceKnobs[1] = std::clamp(Configuration.SurfelMaxTraceDistanceM,  4.0f, 120.0f);
    U.GiTraceKnobs[2] = 0.42f;
    U.GiTraceKnobs[3] = std::clamp(Configuration.SurfelContactRayRangeM,   0.0f, 1.5f);

    U.ClipmapMeta[0] = kSurfelClipmapBaseCellSizeM;
    U.ClipmapMeta[1] = 1.0f / kSurfelClipmapBaseCellSizeM;
    U.ClipmapMeta[2] = TimeSeconds;
    U.ClipmapMeta[3] = WarmupModeSelector;

    U.PostProcessParams[0] = std::clamp(Configuration.PostProcessSaturation, 0.0f, 2.0f);
    U.PostProcessParams[1] = std::clamp(Configuration.PostProcessContrast,   0.5f, 2.0f);
    U.PostProcessParams[2] = std::clamp(Configuration.PostProcessVignette,   0.0f, 1.0f);
    U.PostProcessParams[3] = std::clamp(Configuration.SkyFillGain,           0.0f, 3.0f);

    for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
    {
        U.ClipmapOrigin[L][0] = ActiveClipmapOrigins[L * 4u + 0u];
        U.ClipmapOrigin[L][1] = ActiveClipmapOrigins[L * 4u + 1u];
        U.ClipmapOrigin[L][2] = ActiveClipmapOrigins[L * 4u + 2u];
        U.ClipmapOrigin[L][3] = 0;
    }

    const float SunLen = std::sqrt(
        Scene.Sun.DirectionToSun.X * Scene.Sun.DirectionToSun.X +
        Scene.Sun.DirectionToSun.Y * Scene.Sun.DirectionToSun.Y +
        Scene.Sun.DirectionToSun.Z * Scene.Sun.DirectionToSun.Z);
    const float InvSunLen = (SunLen > 1.0e-5f) ? (1.0f / SunLen) : 0.0f;
    U.SunDirAndRadius[0]      = Scene.Sun.DirectionToSun.X * InvSunLen;
    U.SunDirAndRadius[1]      = Scene.Sun.DirectionToSun.Y * InvSunLen;
    U.SunDirAndRadius[2]      = Scene.Sun.DirectionToSun.Z * InvSunLen;
    U.SunDirAndRadius[3]      = std::clamp(Scene.Sun.SunAngularRadiusRadians, 0.002f, 0.12f);
    U.SunIrradianceAndMode[0] = std::max(0.0f, Scene.Sun.SolarIrradiance.R);
    U.SunIrradianceAndMode[1] = std::max(0.0f, Scene.Sun.SolarIrradiance.G);
    U.SunIrradianceAndMode[2] = std::max(0.0f, Scene.Sun.SolarIrradiance.B);

    const uint32_t DirectModeBits = static_cast<uint32_t>(Configuration.SurfelDirectLighting) & 3u;
    const bool     FourTierActive = (Configuration.SurfelDirectLighting == SurfelDirectLightingMode::HybridFourTier);
    const uint32_t PodBits        = (FourTierActive ? std::min<uint32_t>(UploadedPodCount, 64u) : 0u) << 4u;
    const bool     ClipmapReady   = StaticClipmapActive && FourTierActive && StaticClipmap.QueryInitialized();
    const uint32_t ClipBit        = ClipmapReady ? (1u << 12u) : 0u;
    const uint32_t SunBit         = ((Scene.Sun.SolarIrradiance.R + Scene.Sun.SolarIrradiance.G + Scene.Sun.SolarIrradiance.B) > 1.0e-5f) ? (1u << 13u) : 0u;
    const uint32_t BaseLocalBudget =
        (Configuration.SurfelGiTier == SurfelGiQualityTier::LowStaticBaked && UploadedLumCount > 16u) ? 2u : 4u;
    const uint32_t EffectiveLocalBudget = std::clamp<uint32_t>(
        std::max(BaseLocalBudget, Configuration.EmissiveShadowRayBudget), 1u, 4u);
    const uint32_t RayBudgetBits  = EffectiveLocalBudget << 16u;
    U.SunIrradianceAndMode[3]     = std::bit_cast<float>(DirectModeBits | PodBits | ClipBit | SunBit | RayBudgetBits);

    if (ClipmapReady)
    {
        const auto& Fine   = StaticClipmap.InspectFineCascade();
        const auto& Coarse = StaticClipmap.InspectCoarseCascade();
        const uint32_t PackedClipRes = (Fine.Resolution & 0xFFFFu) | ((Coarse.Resolution & 0xFFFFu) << 16u);
        U.ClipmapFineParams[0]    = Fine.CenterWorldX;
        U.ClipmapFineParams[1]    = Fine.CenterWorldZ;
        U.ClipmapFineParams[2]    = Fine.HalfSpanMeters;
        U.ClipmapFineParams[3]    = std::bit_cast<float>(PackedClipRes);
        U.ClipmapCoarseAndGate[0] = Coarse.CenterWorldX;
        U.ClipmapCoarseAndGate[1] = Coarse.CenterWorldZ;
        U.ClipmapCoarseAndGate[2] = Coarse.HalfSpanMeters;
        U.ClipmapCoarseAndGate[3] = 7.5f;
    }
    else
    {
        U.ClipmapFineParams[0]    = 0.0f;
        U.ClipmapFineParams[1]    = 0.0f;
        U.ClipmapFineParams[2]    = 0.0f;
        U.ClipmapFineParams[3]    = std::bit_cast<float>(1u | (1u << 16u));
        U.ClipmapCoarseAndGate[0] = 0.0f;
        U.ClipmapCoarseAndGate[1] = 0.0f;
        U.ClipmapCoarseAndGate[2] = 0.0f;
        U.ClipmapCoarseAndGate[3] = 0.0f;
    }
}

void SurfelGiRenderPass::RebuildSceneFieldIfNeeded(
    const WorldSceneSpecification& Scene, float BaseSpacingM, bool& OutRebuilt)
{
    OutRebuilt = false;
    uint64_t TopoSig = 14695981039346656037ull;
    TopoSig = MixHash64(TopoSig, Scene.ClusterInstances.size());
    TopoSig = MixHash64(TopoSig, std::bit_cast<uint32_t>(BaseSpacingM));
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

    const auto& HwProfile = Configuration::QueryActiveSystemHardwareProfile(BoundDevice);
    const std::filesystem::path CacheRootDir =
        Configuration::ResolvePersistentRenderCacheDirectory() / "SurfelLodBaked";

    struct InstanceForestRef
    {
        uint32_t InstIdx     = 0u;
        uint64_t ContentHash = 0ull;
        float    Sx          = 1.0f;
        float    Sy          = 1.0f;
        float    Sz          = 1.0f;
    };

    struct UniqueForestBakeJob
    {
        const SpatialAcceleration::ClusterPyramid* Pyramid      = nullptr;
        uint64_t                                   ContentHash  = 0ull;
        uint32_t                                   FirstInst    = 0u;
        uint32_t                                   DefaultMat   = 0u;
        float                                      LocalSpacing = 0.24f;
        float                                      RadiusRatio  = 2.26f;
        uint32_t                                   MaxPerVoxel  = 3u;
        float                                      MaxSpacingM  = 16.0f;
        std::size_t                                TriCount     = 0u;
    };

    std::vector<InstanceForestRef>   InstanceRefs {};
    InstanceRefs.reserve(Scene.ClusterInstances.size());
    std::vector<UniqueForestBakeJob> UniqueJobs {};
    std::vector<uint64_t>            SceneUniqueHashes {};
    std::unordered_map<uint64_t, std::size_t> SeenHashes {};

    for (uint32_t Idx = 0u; Idx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++Idx)
    {
        const auto& Inst = Scene.ClusterInstances[Idx];
        if (Inst.PyramidAsset == nullptr || Inst.TransparentGlass)
        {
            continue;
        }
        const float Sx = Inst.UniformScale * Inst.NonUniformScale.X;
        const float Sy = Inst.UniformScale * Inst.NonUniformScale.Y;
        const float Sz = Inst.UniformScale * Inst.NonUniformScale.Z;
        const float MaxS = std::max({ std::abs(Sx), std::abs(Sy), std::abs(Sz), 1.0e-4f });
        const SurfelLatticeParams Params = SelectAdaptiveLatticeParamsForBounds(*Inst.PyramidAsset, MaxS, BaseSpacingM);
        const float LocalSpacing = std::max(0.02f, Params.FinestSpacingM / MaxS);
        const float MaxSpacingM  = 16.0f / MaxS;

        bool UsesDefaultMat = false;
        for (const auto& Tri : Inst.PyramidAsset->Triangles)
        {
            if (Tri.MaterialOrdinal == 0u)
            {
                UsesDefaultMat = true;
                break;
            }
        }
        const uint32_t EffectiveMatForBake = UsesDefaultMat ? Inst.MaterialSlot : 0u;
        const uint64_t ContentHash = ComputeSurfelLodContentHash(
            *Inst.PyramidAsset, EffectiveMatForBake, LocalSpacing, Params.RadiusRatio, Params.MaxPerVoxel, MaxSpacingM);

        InstanceRefs.push_back(InstanceForestRef { Idx, ContentHash, Sx, Sy, Sz });
        if (SeenHashes.emplace(ContentHash, UniqueJobs.size()).second)
        {
            SceneUniqueHashes.push_back(ContentHash);
            UniqueJobs.push_back(UniqueForestBakeJob {
                Inst.PyramidAsset,
                ContentHash,
                Idx,
                EffectiveMatForBake,
                LocalSpacing,
                Params.RadiusRatio,
                Params.MaxPerVoxel,
                MaxSpacingM,
                Inst.PyramidAsset->Triangles.size(),
            });
        }
    }

    // Deterministic ASLR-invariant pack signature: hash pure geometry ContentHashes (never raw heap pointers!)
    // so sequential .fslhpack files hit 100% across application launches on HDD & SSD.
    uint64_t DeterministicPackSig = 14695981039346656037ull;
    DeterministicPackSig = MixHash64(DeterministicPackSig, std::bit_cast<uint32_t>(BaseSpacingM));
    DeterministicPackSig = MixHash64(DeterministicPackSig, SceneUniqueHashes.size());
    for (const uint64_t UniqueHash : SceneUniqueHashes)
    {
        DeterministicPackSig = MixHash64(DeterministicPackSig, UniqueHash);
    }
    char PackFileName[48] {};
    std::snprintf(PackFileName, sizeof(PackFileName), "scene_%016llx.fslhpack", static_cast<unsigned long long>(DeterministicPackSig));
    const std::filesystem::path ScenePackPath = CacheRootDir / PackFileName;
    if (HwProfile.PreferSequentialBakePack)
    {
        TryLoadSurfelPackIntoGlobalCache(ScenePackPath);
    }

    std::vector<UniqueForestBakeJob> MissingJobs {};
    {
        std::lock_guard<std::mutex> Lock(AccessGlobalSurfelForestMutex());
        const auto& GlobalMap = AccessGlobalSurfelForestCache();
        for (const UniqueForestBakeJob& Job : UniqueJobs)
        {
            if (GlobalMap.find(Job.ContentHash) != GlobalMap.end())
            {
                ++BakedLodCacheHits;
            }
            else
            {
                MissingJobs.push_back(Job);
            }
        }
    }

    bool BakedNewColdAssets = false;
    if (!MissingJobs.empty())
    {
        std::sort(MissingJobs.begin(), MissingJobs.end(), [](const UniqueForestBakeJob& A, const UniqueForestBakeJob& B)
        {
            return A.TriCount > B.TriCount;
        });

        const uint32_t WorkerCount = std::min<uint32_t>(
            std::max(1u, HwProfile.RecommendedBakeWorkerThreads),
            static_cast<uint32_t>(MissingJobs.size()));
        std::atomic<std::size_t> NextJobIdx      { 0u };
        std::atomic<uint32_t>    DiskHitCounter  { 0u };
        std::atomic<uint32_t>    ColdMissCounter { 0u };
        std::atomic<uint32_t>    FinishedWorkers { 0u };
        std::mutex               SerialDiskIoMtx {};

        auto WorkerFn = [&]()
        {
            for (;;)
            {
                const std::size_t J = NextJobIdx.fetch_add(1u, std::memory_order_relaxed);
                if (J >= MissingJobs.size())
                {
                    break;
                }
                const UniqueForestBakeJob& Job = MissingJobs[J];

                char CacheName[40] {};
                std::snprintf(CacheName, sizeof(CacheName), "%016llx.fslh", static_cast<unsigned long long>(Job.ContentHash));
                const std::filesystem::path BakedPath = CacheRootDir / CacheName;

                std::shared_ptr<SurfelLodForest> Built {};
                SurfelLodForest LoadedForest {};
                bool LoadedFromDisk = false;
                if (HwProfile.PreferSequentialBakePack)
                {
                    std::lock_guard<std::mutex> IoLock(SerialDiskIoMtx);
                    LoadedFromDisk = LoadSurfelLodForestFromFile(BakedPath, Job.ContentHash, LoadedForest) && LoadedForest.NodeCount > 0u;
                }
                else
                {
                    LoadedFromDisk = LoadSurfelLodForestFromFile(BakedPath, Job.ContentHash, LoadedForest) && LoadedForest.NodeCount > 0u;
                }

                if (LoadedFromDisk)
                {
                    DiskHitCounter.fetch_add(1u, std::memory_order_relaxed);
                    Built = std::make_shared<SurfelLodForest>(std::move(LoadedForest));
                }
                else
                {
                    ColdMissCounter.fetch_add(1u, std::memory_order_relaxed);
                    auto Leaves = GenerateLatticeSurfelsForPyramid(
                        *Job.Pyramid, Scene.MaterialRegister, Job.DefaultMat, Job.LocalSpacing, Job.MaxPerVoxel);
                    if (!Leaves.empty())
                    {
                        std::vector<SurfelLodBuildObject> BuildObjs {};
                        BuildObjs.push_back(SurfelLodBuildObject {
                            static_cast<uint16_t>(Job.FirstInst & 0xFFFFu),
                            std::move(Leaves),
                            Job.LocalSpacing,
                            Job.RadiusRatio,
                            Job.MaxPerVoxel,
                        });
                        Built = std::make_shared<SurfelLodForest>(BuildSurfelLodForest(BuildObjs, Job.MaxSpacingM));
                        if (!HwProfile.PreferSequentialBakePack)
                        {
                            (void)SaveSurfelLodForestToFile(BakedPath, *Built, Job.ContentHash);
                        }
                    }
                }

                if (Built && Built->NodeCount > 0u)
                {
                    std::lock_guard<std::mutex> Lock(AccessGlobalSurfelForestMutex());
                    AccessGlobalSurfelForestCache()[Job.ContentHash] = std::move(Built);
                }
            }
            FinishedWorkers.fetch_add(1u, std::memory_order_release);
        };

        if (WorkerCount <= 1u)
        {
            WorkerFn();
            if (EventPump) EventPump();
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
                if (EventPump)
                {
                    EventPump();
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
            }
            for (std::thread& Th : Threads)
            {
                if (Th.joinable())
                {
                    Th.join();
                }
            }
        }

        BakedLodCacheHits   += DiskHitCounter.load(std::memory_order_relaxed);
        BakedLodCacheMisses += ColdMissCounter.load(std::memory_order_relaxed);
        BakedNewColdAssets   = (ColdMissCounter.load(std::memory_order_relaxed) > 0u);
    }

    if (HwProfile.PreferSequentialBakePack && (BakedNewColdAssets || !std::filesystem::exists(ScenePackPath)))
    {
        SaveSurfelPackFromHashes(ScenePackPath, SceneUniqueHashes);
        std::error_code PruneEc {};
        std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> PackFiles {};
        for (const auto& DirEnt : std::filesystem::directory_iterator(CacheRootDir, PruneEc))
        {
            if (!PruneEc && DirEnt.is_regular_file(PruneEc) && DirEnt.path().extension() == ".fslhpack")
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

    std::vector<SurfelForestEntry> Entries {};
    Entries.reserve(InstanceRefs.size());
    {
        std::lock_guard<std::mutex> Lock(AccessGlobalSurfelForestMutex());
        const auto& GlobalMap = AccessGlobalSurfelForestCache();
        for (const InstanceForestRef& Ref : InstanceRefs)
        {
            auto It = GlobalMap.find(Ref.ContentHash);
            if (It == GlobalMap.end() || !It->second || It->second->NodeCount == 0u)
            {
                continue;
            }
            const auto& Inst = Scene.ClusterInstances[Ref.InstIdx];
            if (Inst.PyramidAsset != nullptr && PyramidForestCache.find(Inst.PyramidAsset) == PyramidForestCache.end())
            {
                CachedPyramidForest BoundsEntry {};
                BoundsEntry.SpacingM   = 0.24f;
                BoundsEntry.DefaultMat = Inst.MaterialSlot;
                BoundsEntry.Forest     = It->second;
                if (!Inst.PyramidAsset->Positions.empty())
                {
                    float Mn[3] = {  1.0e30f,  1.0e30f,  1.0e30f };
                    float Mx[3] = { -1.0e30f, -1.0e30f, -1.0e30f };
                    for (const auto& V : Inst.PyramidAsset->Positions)
                    {
                        Mn[0] = std::min(Mn[0], V.X); Mn[1] = std::min(Mn[1], V.Y); Mn[2] = std::min(Mn[2], V.Z);
                        Mx[0] = std::max(Mx[0], V.X); Mx[1] = std::max(Mx[1], V.Y); Mx[2] = std::max(Mx[2], V.Z);
                    }
                    std::memcpy(BoundsEntry.LocalMin, Mn, sizeof(Mn));
                    std::memcpy(BoundsEntry.LocalMax, Mx, sizeof(Mx));
                }
                else
                {
                    BoundsEntry.LocalMin[0] = -Inst.LocalHalfExtents.X; BoundsEntry.LocalMin[1] = -Inst.LocalHalfExtents.Y; BoundsEntry.LocalMin[2] = -Inst.LocalHalfExtents.Z;
                    BoundsEntry.LocalMax[0] =  Inst.LocalHalfExtents.X; BoundsEntry.LocalMax[1] =  Inst.LocalHalfExtents.Y; BoundsEntry.LocalMax[2] =  Inst.LocalHalfExtents.Z;
                }
                PyramidForestCache.emplace(Inst.PyramidAsset, std::move(BoundsEntry));
            }

            SurfelForestEntry Entry {};
            Entry.Forest = It->second;
            Entry.Pose   = SurfelInstancePose {
                Ref.InstIdx,
                Inst.WorldTranslation,
                { Ref.Sx, Ref.Sy, Ref.Sz },
                Inst.RotationZDegrees * Constants::DegToRadFloat,
                { Inst.RotationXDegrees, Inst.RotationYDegrees, Inst.RotationZDegrees },
                Inst.MaterialSlot,
                Inst.VisibilityEnabled,
            };
            Entry.ErrorScale = 1.0f;
            Entry.IsDynamic  = (Ref.InstIdx == 0u) || (Inst.AnalyticalShapeCode == 2u);
            Entries.push_back(std::move(Entry));
        }
    }

    Field.Initialize(std::move(Entries), Scene.MaterialRegister, kSurfelPoolCapacity);
    NeedsWarmup                       = true;
    NeedsInitialPersistentBufferClear = true;
    HasPrevFrameHistory               = false;
    InternalFrameCounter              = 0u;
    PrevInstancePoses.clear();
}

void SurfelGiRenderPass::UploadMaterialsAndLuminairesIfNeeded(
    VkCommandBuffer                 Cmd,
    uint32_t                        RingSlot,
    const WorldRenderConfiguration& Config,
    const PerspectiveCameraBasis&   Camera,
    const WorldSceneSpecification&  Scene,
    bool                            Force,
    bool&                           OutLightsChanged,
    bool&                           OutLumTopologyChanged,
    bool&                           OutSunMoved)
{
    OutLightsChanged      = false;
    OutLumTopologyChanged = false;
    OutSunMoved           = false;

    // 1. Materials signature & upload (80 B/material)
    const uint32_t MatSlotCount = Scene.MaterialRegister.QuerySlotCount();
    uint64_t MatSig = MixHash64(0x517CC1B727220A95ull, MatSlotCount);
    for (uint32_t I = 0u; I < MatSlotCount; ++I)
    {
        const auto& M = Scene.MaterialRegister.InspectAuthoredMaterial(static_cast<uint16_t>(I));
        MatSig = MixHash64(MatSig, std::bit_cast<uint32_t>(M.Diffuse.BaseColor.R));
        MatSig = MixHash64(MatSig, std::bit_cast<uint32_t>(M.Diffuse.BaseColor.G));
        MatSig = MixHash64(MatSig, std::bit_cast<uint32_t>(M.Diffuse.BaseColor.B));
        MatSig = MixHash64(MatSig, std::bit_cast<uint32_t>(M.Specular.Roughness));
        MatSig = MixHash64(MatSig, std::bit_cast<uint32_t>(M.Specular.Metalness));
        MatSig = MixHash64(MatSig, std::bit_cast<uint32_t>(M.PorosityLight.EmissionLuminanceNits));
        MatSig = MixHash64(MatSig, std::bit_cast<uint32_t>(M.PorosityLight.BlackbodyTemperatureKelvin));
    }

    if (Force || MatSig != CachedMaterialSig)
    {
        CachedMaterialSig = MatSig;
        const uint32_t MatCount = std::max<uint32_t>(1u, MatSlotCount);
        MaterialUploadScratch.assign(MatCount, GpuSurfelMaterial80 {});
        auto& PackedMats = MaterialUploadScratch;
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

            const auto BlackbodyRad = MaterialSpace::Scattering::EvaluatePlanckianBlackbodyRadiance(M.PorosityLight);
            G.EmissiveRadiancePad[0] = BlackbodyRad.R;
            G.EmissiveRadiancePad[1] = BlackbodyRad.G;
            G.EmissiveRadiancePad[2] = BlackbodyRad.B;
            G.EmissiveRadiancePad[3] = M.Specular.SpecularWeight;

            uint32_t MatMaskBits = 0u;
            if (M.Transmission.TransmissionWeight > 0.35f && M.Transmission.ThinWalledSlab) MatMaskBits |= 1u;
            G.TransmissionFlags[0] = M.Transmission.TransmissionWeight;
            G.TransmissionFlags[1] = std::bit_cast<float>(MatMaskBits);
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

    // 2. Separate Sun signature for instant SunVis temporal reset (zero sun-shadow trailing!)
    uint64_t SunSig = 0x243F6A8885A308D3ull;
    SunSig = MixHash64(SunSig, std::bit_cast<uint32_t>(Scene.Sun.SolarIrradiance.R));
    SunSig = MixHash64(SunSig, std::bit_cast<uint32_t>(Scene.Sun.SolarIrradiance.G));
    SunSig = MixHash64(SunSig, std::bit_cast<uint32_t>(Scene.Sun.SolarIrradiance.B));
    SunSig = MixHash64(SunSig, std::bit_cast<uint32_t>(Scene.Sun.DirectionToSun.X));
    SunSig = MixHash64(SunSig, std::bit_cast<uint32_t>(Scene.Sun.DirectionToSun.Y));
    SunSig = MixHash64(SunSig, std::bit_cast<uint32_t>(Scene.Sun.DirectionToSun.Z));
    SunSig = MixHash64(SunSig, std::bit_cast<uint32_t>(Scene.Sun.SunAngularRadiusRadians));
    if (!Force && CachedSunSig != 0ull && SunSig != CachedSunSig)
    {
        OutSunMoved = true;
    }
    CachedSunSig = SunSig;

    // 3. Luminaires + Tier 2 PodAtlas + Tier 3 StaticClipmap + IES profiles signature & upload
    EmissiveSlotMaskScratch.assign(MatSlotCount, 0u);
    auto& EmissiveMatMask = EmissiveSlotMaskScratch;
    bool AnyEmissiveMat = false;
    for (uint32_t I = 0u; I < MatSlotCount; ++I)
    {
        const auto& M            = Scene.MaterialRegister.InspectAuthoredMaterial(static_cast<uint16_t>(I));
        const auto  BlackbodyRad = MaterialSpace::Scattering::EvaluatePlanckianBlackbodyRadiance(M.PorosityLight);
        if (Mathematics::EvaluateRec709Luminance(BlackbodyRad.R, BlackbodyRad.G, BlackbodyRad.B) > 0.15f)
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
    LumSig = MixHash64(LumSig, SunSig);

    for (const auto& Q : Scene.AreaLights)
    {
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.CenterWorld.X));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.CenterWorld.Y));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.CenterWorld.Z));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.RightTangent.X));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.RightTangent.Y));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.RightTangent.Z));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.UpBitangent.X));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.UpBitangent.Y));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.UpBitangent.Z));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.HalfWidthMeters));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.HalfHeightMeters));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.EmittedRadiance.R));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.EmittedRadiance.G));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Q.EmittedRadiance.B));
        LumSig = MixHash64(LumSig, Q.TwoSidedEmission ? 1ull : 0ull);
        LumSig = MixHash64(LumSig, static_cast<uint64_t>(Q.Mobility));
    }

    for (const auto& Ies : Scene.PhotometricRadiators)
    {
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.PositionWorld.X));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.PositionWorld.Y));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.PositionWorld.Z));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.BeamAxis.X));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.BeamAxis.Y));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.BeamAxis.Z));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.ZeroAzimuthAxis.X));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.ZeroAzimuthAxis.Y));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.ZeroAzimuthAxis.Z));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.PeakIntensityRgb.R));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.PeakIntensityRgb.G));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.PeakIntensityRgb.B));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.RadiusMeters));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Ies.RangeMeters));
        LumSig = MixHash64(LumSig, Ies.ProfileOrdinal);
        LumSig = MixHash64(LumSig, Ies.LightRigGroupId);
        LumSig = MixHash64(LumSig, static_cast<uint64_t>(Ies.Mobility));
    }

    for (const auto& Pt : Scene.PointLights)
    {
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Pt.PositionWorld.X));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Pt.PositionWorld.Y));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Pt.PositionWorld.Z));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Pt.Color.R));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Pt.Color.G));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Pt.Color.B));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Pt.Intensity));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Pt.RadiusMeters));
        LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Pt.RangeMeters));
        LumSig = MixHash64(LumSig, static_cast<uint64_t>(Pt.Mobility));
    }

    if (AnyEmissiveMat)
    {
        uint64_t EmissiveLowBitmask = 0ull;
        for (uint32_t M = 0u; M < std::min<uint32_t>(MatSlotCount, 64u); ++M)
        {
            if (EmissiveMatMask[M] != 0u)
            {
                EmissiveLowBitmask |= (1ull << M);
            }
        }
        for (uint32_t Idx = 0u; Idx < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++Idx)
        {
            const auto& Inst = Scene.ClusterInstances[Idx];
            if (Inst.PyramidAsset == nullptr) continue;
            bool EmissiveInstMatched = (Inst.MaterialSlot < MatSlotCount && EmissiveMatMask[Inst.MaterialSlot] != 0u);
            if (!EmissiveInstMatched)
            {
                const auto& Pyr = *Inst.PyramidAsset;
                const uint32_t TriTotal = static_cast<uint32_t>(Pyr.Triangles.size());
                auto& Summary = PyramidMaterialSummaries[Inst.PyramidAsset];
                if (Summary.ObservedTriangleCount != TriTotal)
                {
                    Summary = {};
                    Summary.ObservedTriangleCount = TriTotal;
                    const uint32_t FinestCount = (Pyr.FinestClusterCount > 0u)
                        ? std::min<uint32_t>(Pyr.FinestClusterCount, static_cast<uint32_t>(Pyr.Clusters.size()))
                        : static_cast<uint32_t>(Pyr.Clusters.size());
                    for (uint32_t C = 0u; C < FinestCount; ++C)
                    {
                        const auto& Cl = Pyr.Clusters[C];
                        if (Cl.HierarchyLevel != 0u || Cl.TriangleCount == 0u) continue;
                        for (uint32_t K = 0u; K < Cl.TriangleCount; ++K)
                        {
                            const uint32_t TriIdx = Cl.TriangleStartOffset + K;
                            if (TriIdx >= TriTotal) break;
                            const uint16_t TriMat = Pyr.Triangles[TriIdx].MaterialOrdinal;
                            if (TriMat == 0u) continue;
                            if (TriMat < 64u)
                            {
                                Summary.LowSlotBitmask |= (1ull << TriMat);
                            }
                            else
                            {
                                bool AlreadyListed = false;
                                for (uint16_t Existing : Summary.HighSlotOrdinals)
                                {
                                    if (Existing == TriMat) { AlreadyListed = true; break; }
                                }
                                if (!AlreadyListed) Summary.HighSlotOrdinals.push_back(TriMat);
                            }
                        }
                    }
                }
                if ((Summary.LowSlotBitmask & EmissiveLowBitmask) != 0ull)
                {
                    EmissiveInstMatched = true;
                }
                else
                {
                    for (uint16_t HighSlot : Summary.HighSlotOrdinals)
                    {
                        if (HighSlot < MatSlotCount && EmissiveMatMask[HighSlot] != 0u)
                        {
                            EmissiveInstMatched = true;
                            break;
                        }
                    }
                }
            }
            if (EmissiveInstMatched)
            {
                const bool EmVisible = Inst.VisibilityEnabled && (Inst.UniformScale > 1.0e-4f);
                LumSig = MixHash64(LumSig, Idx);
                LumSig = MixHash64(LumSig, EmVisible ? 1ull : 0ull);
                LumSig = MixHash64(LumSig, Inst.MaterialSlot);
                LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Inst.UniformScale));
                LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Inst.WorldTranslation.X));
                LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Inst.WorldTranslation.Y));
                LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Inst.WorldTranslation.Z));
                LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Inst.RotationXDegrees));
                LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Inst.RotationYDegrees));
                LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Inst.RotationZDegrees));
                LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Inst.NonUniformScale.X));
                LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Inst.NonUniformScale.Y));
                LumSig = MixHash64(LumSig, std::bit_cast<uint32_t>(Inst.NonUniformScale.Z));
            }
        }
    }

    const VkBufferUsageFlags SsbUsage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bool StaticSourcesUpdated = false;

    if (Force || LumSig != CachedLuminaireSig)
    {
        CachedLuminaireSig = LumSig;
        OutLightsChanged   = !Force;
        PackedSurfelLuminaires Packed = PackUnifiedSurfelLuminaires(Scene);
        bool PoseJumpChanged = false;
        if (!Force && PrevUploadedLuminaires.size() == Packed.Luminaires.size())
        {
            for (std::size_t Li = 0u; Li < Packed.Luminaires.size(); ++Li)
            {
                const auto& PrevL = PrevUploadedLuminaires[Li];
                const auto& CurrL = Packed.Luminaires[Li];
                const float Dx = CurrL.CenterAndCategory[0] - PrevL.CenterAndCategory[0];
                const float Dy = CurrL.CenterAndCategory[1] - PrevL.CenterAndCategory[1];
                const float Dz = CurrL.CenterAndCategory[2] - PrevL.CenterAndCategory[2];
                if (Dx * Dx + Dy * Dy + Dz * Dz > 0.35f * 0.35f)
                {
                    PoseJumpChanged = true;
                    break;
                }
            }
        }
        PrevUploadedLuminaires = Packed.Luminaires;
        const bool FluxStepChanged =
            !Force && (CachedTotalLumFlux >= 0.0f) &&
            ((CachedTotalLumFlux > 1.0e-3f && Packed.TotalFluxPower < CachedTotalLumFlux * 0.65f) ||
             (Packed.TotalFluxPower > std::max(0.10f, CachedTotalLumFlux * 1.50f)) ||
             (CachedTotalLumFlux > 1.0e-3f && Packed.TotalFluxPower <= 1.0e-3f));
        OutLumTopologyChanged =
            !Force &&
            (((CachedLumTopologySig != 0ull) && (Packed.TopologyHash != CachedLumTopologySig)) || FluxStepChanged || PoseJumpChanged);
        CachedLumTopologySig  = Packed.TopologyHash;
        CachedTotalLumFlux    = Packed.TotalFluxPower;
        UploadedLumCount      = static_cast<uint32_t>(Packed.Luminaires.size());
        UploadedIesCount      = Packed.IesCount;
        UploadedPodCount      = static_cast<uint32_t>(Packed.LightPods.size());

        if (Packed.Luminaires.empty()) Packed.Luminaires.emplace_back();
        if (Packed.LuminaireTierMeta.size() < Packed.Luminaires.size())
        {
            Packed.LuminaireTierMeta.resize(Packed.Luminaires.size(), 0xFFu);
        }
        (void)EnsureDeviceBuffer(SurfelLuminaireBuffer, Packed.Luminaires.size() * sizeof(GpuSurfelLuminaire64), SsbUsage);
        StageCopyToDevice(Cmd, RingSlot, SurfelLuminaireBuffer.BufferHandle, 0ull, Packed.Luminaires.data(), Packed.Luminaires.size() * sizeof(GpuSurfelLuminaire64));

        (void)EnsureDeviceBuffer(SurfelLumTierMetaBuffer, Packed.LuminaireTierMeta.size() * sizeof(uint32_t), SsbUsage);
        StageCopyToDevice(Cmd, RingSlot, SurfelLumTierMetaBuffer.BufferHandle, 0ull, Packed.LuminaireTierMeta.data(), Packed.LuminaireTierMeta.size() * sizeof(uint32_t));

        // Tier 2: Upload CubeGridPodAtlas descriptors + RGBA32F baked octahedral sheet ONLY when pod luminaires change
        uint64_t PodHash64 = MixHash64(0x9E3779B97F4A7C15ull, UploadedPodCount);
        for (const GpuSurfelLightPod96& PodDesc : Packed.LightPods)
        {
            const auto* RawWords = reinterpret_cast<const uint32_t*>(&PodDesc);
            for (std::size_t WIdx = 0u; WIdx < sizeof(GpuSurfelLightPod96) / sizeof(uint32_t); ++WIdx)
            {
                PodHash64 = MixHash64(PodHash64, RawWords[WIdx]);
            }
        }
        if (Packed.LightPods.empty())
        {
            Packed.LightPods.emplace_back();
        }
        const uint32_t AtlasW = std::max(1u, Packed.PodAtlasSheet.WidthPx);
        const uint32_t AtlasH = std::max(1u, Packed.PodAtlasSheet.HeightPx);
        PodHash64 = MixHash64(PodHash64, AtlasW);
        PodHash64 = MixHash64(PodHash64, AtlasH);

        if (Force || PodAtlasNeedsInit || PodHash64 != PriorPodAtlasSignature64)
        {
            PriorPodAtlasSignature64 = PodHash64;
            (void)EnsureDeviceBuffer(SurfelLightPodBuffer, Packed.LightPods.size() * sizeof(GpuSurfelLightPod96), SsbUsage);
            StageCopyToDevice(Cmd, RingSlot, SurfelLightPodBuffer.BufferHandle, 0ull, Packed.LightPods.data(), Packed.LightPods.size() * sizeof(GpuSurfelLightPod96));
            if (EnsurePodAtlasImage(AtlasW, AtlasH))
            {
                if (Packed.PodAtlasSheet.Rgba32F.size() < static_cast<std::size_t>(AtlasW) * AtlasH * 4u)
                {
                    Packed.PodAtlasSheet.Rgba32F.assign(static_cast<std::size_t>(AtlasW) * AtlasH * 4u, 0.0f);
                }
                StageCopyToImage2D(
                    Cmd, RingSlot, PodAtlasImage.ImageHandle, AtlasW, AtlasH,
                    Packed.PodAtlasSheet.Rgba32F.data(), Packed.PodAtlasSheet.Rgba32F.size() * sizeof(float), PodAtlasNeedsInit);
                PodAtlasNeedsInit = false;
            }
        }

        (void)EnsureDeviceBuffer(SurfelIesBuffer, Packed.IesProfiles.size() * sizeof(float), SsbUsage);
        StageCopyToDevice(Cmd, RingSlot, SurfelIesBuffer.BufferHandle, 0ull, Packed.IesProfiles.data(), Packed.IesProfiles.size() * sizeof(float));

        // Retain Tier 3 static clipmap sources (swizzled Z-up -> Y-up) and bump generation ONLY if static lights changed
        uint64_t StaticSourcesHash64 = MixHash64(0x517CC1B727220A95ull, Packed.StaticClipmapSourcesYUp.size());
        for (const UnifiedLightSource& Src : Packed.StaticClipmapSourcesYUp)
        {
            StaticSourcesHash64 = MixHash64(StaticSourcesHash64, Src.RigGroupId);
            StaticSourcesHash64 = MixHash64(StaticSourcesHash64, std::bit_cast<uint32_t>(Src.PositionWorld[0]));
            StaticSourcesHash64 = MixHash64(StaticSourcesHash64, std::bit_cast<uint32_t>(Src.PositionWorld[1]));
            StaticSourcesHash64 = MixHash64(StaticSourcesHash64, std::bit_cast<uint32_t>(Src.PositionWorld[2]));
            StaticSourcesHash64 = MixHash64(StaticSourcesHash64, std::bit_cast<uint32_t>(Src.ColorLinear[0]));
            StaticSourcesHash64 = MixHash64(StaticSourcesHash64, std::bit_cast<uint32_t>(Src.ColorLinear[1]));
            StaticSourcesHash64 = MixHash64(StaticSourcesHash64, std::bit_cast<uint32_t>(Src.ColorLinear[2]));
            StaticSourcesHash64 = MixHash64(StaticSourcesHash64, std::bit_cast<uint32_t>(Src.LuminousFlux));
            StaticSourcesHash64 = MixHash64(StaticSourcesHash64, std::bit_cast<uint32_t>(Src.ApertureRadiusM));
            StaticSourcesHash64 = MixHash64(StaticSourcesHash64, std::bit_cast<uint32_t>(Src.InfluenceRadiusM));
        }
        CachedStaticClipmapSourcesYUp = std::move(Packed.StaticClipmapSourcesYUp);
        StaticClipmapActive           = !CachedStaticClipmapSourcesYUp.empty();
        if (Force || StaticSourcesHash64 != PriorStaticClipmapSignature64)
        {
            PriorStaticClipmapSignature64 = StaticSourcesHash64;
            ++StaticClipmapGenCounter;
            StaticSourcesUpdated          = true;
        }
    }

    // 4. Tier 3: Automatic incremental StaticToroidalLightClipmap bake/scroll (0.000 ms O(1) return on static frames!)
    const bool UseHybridClipmap = (Config.SurfelDirectLighting == SurfelDirectLightingMode::HybridFourTier);
    if (StaticClipmapActive && UseHybridClipmap)
    {
        LightClipmapScaleConfig ScaleCfg {};
        ScaleCfg.FineResolution        = 16u;
        ScaleCfg.CoarseResolution      = 16u;
        ScaleCfg.FineHalfSpanMeters    = 10.0f;
        ScaleCfg.CoarseHalfSpanMeters  = 40.0f;
        // Convert engine Z-up CameraOrigin -> Y-up (X, Z, Y) for StaticToroidalLightClipmap XZ toroidal scrolling
        const std::array<float, 3> FocusYUp { Camera.CameraOrigin.X, Camera.CameraOrigin.Z, Camera.CameraOrigin.Y };
        const bool RebuiltOrScrolled = StaticClipmap.UpdateAutomatic(
            CachedStaticClipmapSourcesYUp,
            StaticClipmapGenCounter,
            FocusYUp,
            ScaleCfg,
            Force || StaticSourcesUpdated || StaticClipmapNeedsInit);
        if (RebuiltOrScrolled || StaticClipmapNeedsInit)
        {
            const auto& Fine   = StaticClipmap.InspectFineCascade();
            const auto& Coarse = StaticClipmap.InspectCoarseCascade();
            if (EnsureStaticClipmapImages(Fine.Resolution, Coarse.Resolution))
            {
                const bool InitFlag = StaticClipmapNeedsInit;
                StageCopyToImage2D(Cmd, RingSlot, StaticFineIrrImage.ImageHandle,   Fine.Resolution,   Fine.Resolution,
                                   Fine.TexIrradianceRgba32F.data(),   Fine.TexIrradianceRgba32F.size()   * sizeof(float), InitFlag);
                StageCopyToImage2D(Cmd, RingSlot, StaticFineDirImage.ImageHandle,   Fine.Resolution,   Fine.Resolution,
                                   Fine.TexDirectionRgba32F.data(),    Fine.TexDirectionRgba32F.size()    * sizeof(float), InitFlag);
                StageCopyToImage2D(Cmd, RingSlot, StaticCoarseIrrImage.ImageHandle, Coarse.Resolution, Coarse.Resolution,
                                   Coarse.TexIrradianceRgba32F.data(), Coarse.TexIrradianceRgba32F.size() * sizeof(float), InitFlag);
                StageCopyToImage2D(Cmd, RingSlot, StaticCoarseDirImage.ImageHandle, Coarse.Resolution, Coarse.Resolution,
                                   Coarse.TexDirectionRgba32F.data(),  Coarse.TexDirectionRgba32F.size()  * sizeof(float), InitFlag);
                StaticClipmapNeedsInit = false;
            }
        }
    }
    else if (StaticClipmapNeedsInit && StaticFineIrrImage.ImageHandle != VK_NULL_HANDLE)
    {
        // One-time zero upload so inactive clipmap textures are ALWAYS in GENERAL layout with valid zero data
        const uint32_t FRes = std::max(1u, StaticFineIrrImage.WidthPx);
        const uint32_t CRes = std::max(1u, StaticCoarseIrrImage.WidthPx);
        const std::vector<float> ZeroF(static_cast<std::size_t>(FRes) * FRes * 4u, 0.0f);
        const std::vector<float> ZeroC(static_cast<std::size_t>(CRes) * CRes * 4u, 0.0f);
        StageCopyToImage2D(Cmd, RingSlot, StaticFineIrrImage.ImageHandle,   FRes, FRes, ZeroF.data(), ZeroF.size() * sizeof(float), true);
        StageCopyToImage2D(Cmd, RingSlot, StaticFineDirImage.ImageHandle,   FRes, FRes, ZeroF.data(), ZeroF.size() * sizeof(float), true);
        StageCopyToImage2D(Cmd, RingSlot, StaticCoarseIrrImage.ImageHandle, CRes, CRes, ZeroC.data(), ZeroC.size() * sizeof(float), true);
        StageCopyToImage2D(Cmd, RingSlot, StaticCoarseDirImage.ImageHandle, CRes, CRes, ZeroC.data(), ZeroC.size() * sizeof(float), true);
        StaticClipmapNeedsInit = false;
    }

    if (PodAtlasNeedsInit && PodAtlasImage.ImageHandle != VK_NULL_HANDLE)
    {
        const uint32_t AW = std::max(1u, PodAtlasImage.WidthPx);
        const uint32_t AH = std::max(1u, PodAtlasImage.HeightPx);
        const std::vector<float> ZeroP(static_cast<std::size_t>(AW) * AH * 4u, 0.0f);
        StageCopyToImage2D(Cmd, RingSlot, PodAtlasImage.ImageHandle, AW, AH, ZeroP.data(), ZeroP.size() * sizeof(float), true);
        PodAtlasNeedsInit = false;
    }
}

void SurfelGiRenderPass::PopulateCurrentInstancePoses(const WorldSceneSpecification& Scene)
{
    ScratchCurrPoses.resize(Scene.ClusterInstances.size());
    for (uint32_t I = 0u; I < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++I)
    {
        const auto& Inst = Scene.ClusterInstances[I];
        ScratchCurrPoses[I] = SurfelInstancePose {
            I,
            Inst.WorldTranslation,
            {
                Inst.UniformScale * Inst.NonUniformScale.X,
                Inst.UniformScale * Inst.NonUniformScale.Y,
                Inst.UniformScale * Inst.NonUniformScale.Z,
            },
            Inst.RotationZDegrees * Constants::DegToRadFloat,
            { Inst.RotationXDegrees, Inst.RotationYDegrees, Inst.RotationZDegrees },
            Inst.MaterialSlot,
            Inst.VisibilityEnabled,
        };
    }
}

void SurfelGiRenderPass::UploadResidencyDeltaBuffers(
    VkCommandBuffer             Cmd,
    uint32_t                    RingSlot,
    const SurfelResidencyDelta& Delta)
{
    ActiveClipmapOrigins = Delta.Origins;
    if (Delta.GeometrySpanUpdated && Delta.GeometryFloatSpan != nullptr && Delta.GeometryFloatCount > 0u)
    {
        StageCopyToDevice(
            Cmd, RingSlot, SurfelGeomBuffer.BufferHandle,
            static_cast<uint64_t>(Delta.GeometryMinSlot) * 48ull,
            Delta.GeometryFloatSpan,
            static_cast<uint64_t>(Delta.GeometryFloatCount) * sizeof(float));
    }
    if (Delta.GridTotalWords > 0u)
    {
        const uint64_t NeedBytes = static_cast<uint64_t>(Delta.GridTotalWords) * sizeof(uint32_t);
        if (NeedBytes > SurfelGridBuffer.ByteCapacity)
        {
            (void)EnsureDeviceBuffer(
                SurfelGridBuffer,
                NeedBytes + NeedBytes / 2ull + 262144ull,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        }
        for (const auto& Slice : Delta.GridUploads)
        {
            if (Slice.WordSpan != nullptr && Slice.WordCount > 0u)
            {
                StageCopyToDevice(
                    Cmd, RingSlot, SurfelGridBuffer.BufferHandle,
                    static_cast<uint64_t>(Slice.WordOffset) * sizeof(uint32_t),
                    Slice.WordSpan,
                    static_cast<uint64_t>(Slice.WordCount) * sizeof(uint32_t));
            }
        }
    }
    if (Delta.TransferCount > 0u && !Delta.TransferWords.empty())
    {
        StageCopyToDevice(
            Cmd, RingSlot, SurfelTransferBuffer.BufferHandle, 0ull,
            Delta.TransferWords.data(),
            Delta.TransferWords.size() * sizeof(uint32_t));
    }
}

bool SurfelGiRenderPass::PrepareSceneAndRunSplitWarmupIfNeeded(
    uint32_t                        FrameSlot,
    const WorldRenderConfiguration& Config,
    const PerspectiveCameraBasis&   Camera,
    const WorldSceneSpecification&  Scene,
    const SurfelGiExternalBindings& Ext)
{
    if (!Initialized || BoundDevice == nullptr || BoundDevice->QueryDeviceLost())
    {
        return false;
    }

    ReapRetiredResources(false);
    if ((PodAtlasImage.ViewHandle == VK_NULL_HANDLE && !EnsurePodAtlasImage(1u, 1u)) ||
        (StaticFineIrrImage.ViewHandle == VK_NULL_HANDLE && !EnsureStaticClipmapImages(16u, 16u)))
    {
        return false;
    }

    const float BaseSpacingM = std::clamp(Config.SurfelBaseSpacingM, 0.10f, 0.60f);
    bool FieldRebuilt = false;
    RebuildSceneFieldIfNeeded(Scene, BaseSpacingM, FieldRebuilt);

    if (!NeedsWarmup)
    {
        return true;
    }

    const uint32_t RingSlot = FrameSlot % kStagingRingSlots;
    const uint32_t W        = std::max<uint32_t>(1u, Camera.ViewportWidthPx);
    const uint32_t H        = std::max<uint32_t>(1u, Camera.ViewportHeightPx);

    // 1. Upload blue noise, materials, luminaires, geometry, clipmap grid & clear P1/P2 state in a tiny upload submit
    VkCommandBuffer UploadCmd = BoundDevice->BeginSingleTimeCommands();
    if (UploadCmd == VK_NULL_HANDLE)
    {
        return false;
    }

    StagingCursor[RingSlot] = 0ull;
    if (!BlueNoiseUploaded)
    {
        StageCopyToDevice(UploadCmd, RingSlot, SurfelBlueNoiseBuffer.BufferHandle, 0ull, kSurfelBlueNoiseRanks.data(), kSurfelBlueNoiseRanks.size() * sizeof(uint32_t));
        const std::array<uint32_t, 64u> ZeroWords {};
        StageCopyToDevice(UploadCmd, RingSlot, DummyZeroBuffer.BufferHandle, 0ull, ZeroWords.data(), sizeof(ZeroWords));
        BlueNoiseUploaded = true;
    }

    bool DummyLightsChanged = false;
    bool DummyLumTopo       = false;
    bool DummySunMoved      = false;
    UploadMaterialsAndLuminairesIfNeeded(
        UploadCmd, RingSlot, Config, Camera, Scene, FieldRebuilt || NeedsWarmup,
        DummyLightsChanged, DummyLumTopo, DummySunMoved);

    PopulateCurrentInstancePoses(Scene);

    auto& Delta = ResidencyDeltaScratch;
    const bool HasDelta = Field.Update(
        Camera.CameraOrigin,
        std::clamp(Config.SurfelLodDetail, 0.25f, 2.0f),
        false,
        true,
        ScratchCurrPoses,
        Scene.MaterialRegister,
        Delta);
    if (HasDelta)
    {
        UploadResidencyDeltaBuffers(UploadCmd, RingSlot, Delta);
    }

    NeedsInitialPersistentBufferClear = true;
    ClearPersistentSurfelStateIfNeeded(UploadCmd);

    const uint64_t UploadTick = BoundDevice->DispatchCommandBufferAsync(UploadCmd);
    NotifySubmittedTick(UploadTick);
    const bool UploadOk = (UploadTick != 0ull) && BoundDevice->AwaitTimelineTick(UploadTick, 15000000000ull);
    BoundDevice->FreeCommandBuffer(UploadCmd);
    if (!UploadOk)
    {
        return false;
    }

    const uint32_t HighWater = Field.QueryHighWater();
    if (HighWater == 0u)
    {
        NeedsWarmup = false;
        return true;
    }

    // 2. Split WarmupPasses across SEPARATE small command-buffer submits (1 bounce/submit -> ZERO Windows 2s WDDM TDR!)
    const bool     IsHardwareGpu = BoundDevice->QueryHardwareAccelerated();
    const uint32_t WarmupPasses  = IsHardwareGpu ? std::clamp(Config.SurfelWarmupBounces, 2u, 12u) : 4u;
    const float    RaysPerSurfel = IsHardwareGpu
        ? ((Config.SurfelGiTier == SurfelGiQualityTier::HighFullDynamic) ? 3.0f : 2.0f)
        : 2.0f;

    const OrthonormalCameraBasis Basis = ComputeCameraBasis(Camera);
    const float Aspect = static_cast<float>(W) / static_cast<float>(H);
    const float TanY   = std::tan(0.5f * Camera.VerticalFovRadians);
    const float TanX   = TanY * Aspect;

    const VkBuffer UboBuf = UboRingBuffers[RingSlot].BufferHandle;
    GpuSurfelGiFrameUniforms U {};
    U.CamOriginTanX[0]  = Camera.CameraOrigin.X; U.CamOriginTanX[1]  = Camera.CameraOrigin.Y; U.CamOriginTanX[2]  = Camera.CameraOrigin.Z; U.CamOriginTanX[3]  = TanX;
    U.CamRightTanY[0]   = Basis.RightAxis.X;     U.CamRightTanY[1]   = Basis.RightAxis.Y;     U.CamRightTanY[2]   = Basis.RightAxis.Z;     U.CamRightTanY[3]   = TanY;
    U.CamUpNearZ[0]     = Basis.UpAxis.X;        U.CamUpNearZ[1]     = Basis.UpAxis.Y;        U.CamUpNearZ[2]     = Basis.UpAxis.Z;        U.CamUpNearZ[3]     = Camera.NearClipMeters;
    U.CamForwardFarZ[0] = Basis.ForwardAxis.X;   U.CamForwardFarZ[1] = Basis.ForwardAxis.Y;   U.CamForwardFarZ[2] = Basis.ForwardAxis.Z;   U.CamForwardFarZ[3] = Camera.FarClipMeters;
    U.ViewportAndFrame[0] = W;
    U.ViewportAndFrame[1] = H;
    U.ViewportAndFrame[3] = std::min<uint32_t>(Config.SurfelGiRenderMode, 8u);
    PopulateSharedSceneUniforms(
        U,
        Config,
        Scene,
        Ext.CwbvhTlasNodeCount,
        HighWater,
        Ext.VisBufferMode,
        std::max<uint32_t>(1u, static_cast<uint32_t>(Scene.ClusterInstances.size())),
        RaysPerSurfel,
        0.0f,
        1.0f,
        32u);

    for (uint32_t B = 0u; B < WarmupPasses; ++B)
    {
        if (BoundDevice->QueryDeviceLost())
        {
            return false;
        }
        U.ViewportAndFrame[2] = B;
        std::memcpy(UboRingBuffers[RingSlot].HostAddress, &U, sizeof(U));

        ComputeEncoder.SelectDescriptorRingSlot(FrameSlot % 4u);
        ComputeEncoder.ResetTransientDescriptors();

        VkCommandBuffer WarmCmd = BoundDevice->BeginSingleTimeCommands();
        if (WarmCmd == VK_NULL_HANDLE)
        {
            return false;
        }
        const bool Recorded = RecordRadiositySweepIndirect(WarmCmd, UboBuf, 0ull, HighWater, Ext);
        if (!Recorded)
        {
            BoundDevice->FreeCommandBuffer(WarmCmd);
            return false;
        }
        const uint64_t SweepTick = BoundDevice->DispatchCommandBufferAsync(WarmCmd);
        const bool SweepOk = (SweepTick != 0ull) && BoundDevice->AwaitTimelineTick(SweepTick, 15000000000ull);
        BoundDevice->FreeCommandBuffer(WarmCmd);
        if (!SweepOk)
        {
            return false;
        }
    }

    NeedsWarmup = false;
    if (SurfelTraceEnabled())
    {
        std::fprintf(stderr, "[SurfelGI] Split warmup complete: %u surfels (HW=%u), %u lums, %u IES, %u split submits\n",
                     Field.QueryResidentCount(), HighWater, UploadedLumCount, UploadedIesCount, WarmupPasses);
    }
    return true;
}

bool SurfelGiRenderPass::RecordSurfelGiFrame(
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
    if (!Initialized || BoundDevice == nullptr || Cmd == VK_NULL_HANDLE || BoundDevice->QueryDeviceLost())
    {
        return false;
    }

    // Reap any previously retired buffers/viewport pools whose GPU timeline ticks have completed
    ReapRetiredResources(false);
    if ((PodAtlasImage.ViewHandle == VK_NULL_HANDLE && !EnsurePodAtlasImage(1u, 1u)) ||
        (StaticFineIrrImage.ViewHandle == VK_NULL_HANDLE && !EnsureStaticClipmapImages(16u, 16u)))
    {
        return false;
    }

    const uint32_t W        = std::max<uint32_t>(1u, Camera.ViewportWidthPx);
    const uint32_t H        = std::max<uint32_t>(1u, Camera.ViewportHeightPx);
    const uint32_t RingSlot = FrameSlot % kStagingRingSlots;
    StagingCursor[RingSlot] = 0ull;
    ComputeEncoder.SelectDescriptorRingSlot(FrameSlot % 4u);
    ComputeEncoder.ResetTransientDescriptors();

    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, TimestampPool, TimestampBaseSlot + 0u);
    }

    // 1. One-time STBN blue-noise + dummy zero buffer upload + initial P1/P2 buffer clear
    if (!BlueNoiseUploaded)
    {
        StageCopyToDevice(Cmd, RingSlot, SurfelBlueNoiseBuffer.BufferHandle, 0ull, kSurfelBlueNoiseRanks.data(), kSurfelBlueNoiseRanks.size() * sizeof(uint32_t));
        const std::array<uint32_t, 64u> ZeroWords {};
        StageCopyToDevice(Cmd, RingSlot, DummyZeroBuffer.BufferHandle, 0ull, ZeroWords.data(), sizeof(ZeroWords));
        BlueNoiseUploaded = true;
    }
    ClearPersistentSurfelStateIfNeeded(Cmd);

    // 2. Sync Surfel LOD forests, materials, luminaires, Tier 2 CubeGridPodAtlas & Tier 3 StaticToroidalLightClipmap
    const float BaseSpacingM = std::clamp(Config.SurfelBaseSpacingM, 0.10f, 0.60f);
    bool FieldRebuilt       = false;
    bool LightsChanged      = false;
    bool LumTopologyChanged = false;
    bool SunMoved           = false;
    RebuildSceneFieldIfNeeded(Scene, BaseSpacingM, FieldRebuilt);
    UploadMaterialsAndLuminairesIfNeeded(
        Cmd, RingSlot, Config, Camera, Scene, FieldRebuilt,
        LightsChanged, LumTopologyChanged, SunMoved);

    // Determine active reflection mode for lazy half-res VRAM allocation
    const bool UseSurfelCacheOnlyRefl =
        !Config.ReflectionsEnabled ||
        (Config.SurfelReflectionMethod == SurfelReflectionMode::SurfelCacheFast) ||
        (Config.ReflectionSource == SpecularReflectionSource::SkyEnvironment);
    const bool UseFullResBvhDirectRefl =
        !UseSurfelCacheOnlyRefl &&
        (Config.SurfelReflectionMethod == SurfelReflectionMode::BvhDirectFullRes);
    const bool NeedHalfResReflPool = !UseSurfelCacheOnlyRefl && !UseFullResBvhDirectRefl;

    // 3. Ensure pooled viewport images (+ lazy HalfRefl pool only when needed!)
    if (!EnsureViewportImages(W, H, NeedHalfResReflPool))
    {
        return false;
    }

    // 4. Initial layout transitions to GENERAL for newly allocated pools
    if (ViewportImagesNeedInitTransition)
    {
        const std::array<VkImage, 26u> CoreImgs = {{
            GBufPosMat.ImageHandle, GBufNormDepA.ImageHandle, GBufNormDepB.ImageHandle, GBufGeomNorm.ImageHandle,
            RawDiff.ImageHandle, RawSpec.ImageHandle, SunVisRaw.ImageHandle,
            HistDiffA.ImageHandle, HistDiffB.ImageHandle, HistSpecA.ImageHandle, HistSpecB.ImageHandle,
            SunMomentsA.ImageHandle, SunMomentsB.ImageHandle, GtaoHistA.ImageHandle, GtaoHistB.ImageHandle,
            SvgfDiffA.ImageHandle, SvgfSpecA.ImageHandle, SvgfSunA.ImageHandle, SvgfGtaoA.ImageHandle,
            HistGiA.ImageHandle, HistGiB.ImageHandle,
            DisplayRgba8.ImageHandle, DummyVisUint.ImageHandle, DummyReflRgba16f.ImageHandle,
            GtaoBentVis.ImageHandle, FilteredRefl.ImageHandle,
        }};
        TransitionImagesToGeneral(Cmd, CoreImgs, VK_IMAGE_LAYOUT_UNDEFINED);

        // Clear GtaoBentVis to neutral (0, 0, 1, 1) once on init so disabled-GTAO frames never sample undefined texels
        const VkClearColorValue NeutralGtao = { { 0.0f, 0.0f, 1.0f, 1.0f } };
        const VkImageSubresourceRange ColorRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
        vkCmdClearColorImage(Cmd, GtaoBentVis.ImageHandle, VK_IMAGE_LAYOUT_GENERAL, &NeutralGtao, 1u, &ColorRange);
        vkCmdClearColorImage(Cmd, GtaoHistA.ImageHandle,   VK_IMAGE_LAYOUT_GENERAL, &NeutralGtao, 1u, &ColorRange);
        vkCmdClearColorImage(Cmd, GtaoHistB.ImageHandle,   VK_IMAGE_LAYOUT_GENERAL, &NeutralGtao, 1u, &ColorRange);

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

    if (HalfReflImagesNeedInitTransition)
    {
        const std::array<VkImage, 4u> HalfImgs = {{
            HalfReflRadDist.ImageHandle, HalfReflMeta.ImageHandle, HistReflA.ImageHandle, HistReflB.ImageHandle,
        }};
        TransitionImagesToGeneral(Cmd, HalfImgs, VK_IMAGE_LAYOUT_UNDEFINED);
        HalfReflImagesNeedInitTransition = false;
    }

    // 5. Build per-instance pose & motion records (Z-up yaw + translation)
    const uint32_t InstCount = std::max<uint32_t>(1u, static_cast<uint32_t>(Scene.ClusterInstances.size()));
    PopulateCurrentInstancePoses(Scene);
    ScratchMotionRecs.assign(InstCount, GpuSurfelInstanceMotion32 {});
    auto& CurrPoses  = ScratchCurrPoses;
    auto& MotionRecs = ScratchMotionRecs;
    bool AnyInstanceMoved = false;

    for (uint32_t I = 0u; I < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++I)
    {
        const auto& CurrP                = CurrPoses[I];
        const bool  PreviousPosePresent  = (I < PrevInstancePoses.size());
        const auto  PrevP                = PreviousPosePresent ? PrevInstancePoses[I] : CurrP;
        if (PreviousPosePresent &&
            (std::abs(PrevP.WorldTranslation.X - CurrP.WorldTranslation.X) > 1.0e-5f ||
             std::abs(PrevP.WorldTranslation.Y - CurrP.WorldTranslation.Y) > 1.0e-5f ||
             std::abs(PrevP.WorldTranslation.Z - CurrP.WorldTranslation.Z) > 1.0e-5f ||
             std::abs(PrevP.YawRadians - CurrP.YawRadians) > 1.0e-5f ||
             std::abs(PrevP.EulerDegrees.X - CurrP.EulerDegrees.X) > 1.0e-4f ||
             std::abs(PrevP.EulerDegrees.Y - CurrP.EulerDegrees.Y) > 1.0e-4f))
        {
            AnyInstanceMoved = true;
        }
        MotionRecs[I].CurrTransAndYaw[0] = CurrP.WorldTranslation.X;
        MotionRecs[I].CurrTransAndYaw[1] = CurrP.WorldTranslation.Y;
        MotionRecs[I].CurrTransAndYaw[2] = CurrP.WorldTranslation.Z;
        MotionRecs[I].CurrTransAndYaw[3] = CurrP.YawRadians;
        MotionRecs[I].PrevTransAndYaw[0] = PrevP.WorldTranslation.X;
        MotionRecs[I].PrevTransAndYaw[1] = PrevP.WorldTranslation.Y;
        MotionRecs[I].PrevTransAndYaw[2] = PrevP.WorldTranslation.Z;
        MotionRecs[I].PrevTransAndYaw[3] = PrevP.YawRadians;
    }
    PrevInstancePoses = CurrPoses;
    UploadedInstCount = InstCount;
    (void)EnsureDeviceBuffer(SurfelInstanceMotionBuffer, MotionRecs.size() * sizeof(GpuSurfelInstanceMotion32), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    StageCopyToDevice(Cmd, RingSlot, SurfelInstanceMotionBuffer.BufferHandle, 0ull, MotionRecs.data(), MotionRecs.size() * sizeof(GpuSurfelInstanceMotion32));

    // 6. Update Toroidal Clipmap Residency & stage delta uploads
    auto& Delta = ResidencyDeltaScratch;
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
        UploadResidencyDeltaBuffers(Cmd, RingSlot, Delta);
    }

    RecordComputeToComputeBarrier(Cmd);

    // 7. Build Camera Basis + SameFrameParityRepeat check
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

    const bool AnyDynamicEvent = LightsChanged || AnyInstanceMoved || SunMoved;
    if (AnyDynamicEvent)
    {
        LightBurstFramesRemaining   = 8u;
        ShadowSettleFramesRemaining = 6u;
    }

    // Tight screen-space AABB for selected instance outline dilation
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
                Mathematics::Axis3D SelBx {}, SelBy {}, SelBz {};
                Mathematics::EvaluateEulerZyxBasisDegrees(
                    { SelInst.RotationXDegrees, SelInst.RotationYDegrees, SelInst.RotationZDegrees },
                    SelBx, SelBy, SelBz);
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
                    const float Wx = SelInst.WorldTranslation.X + SelBx.X * Lx + SelBy.X * Ly + SelBz.X * Lz;
                    const float Wy = SelInst.WorldTranslation.Y + SelBx.Y * Lx + SelBy.Y * Ly + SelBz.Y * Lz;
                    const float Wz = SelInst.WorldTranslation.Z + SelBx.Z * Lx + SelBy.Z * Ly + SelBz.Z * Lz;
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
        if (SunMoved)                        FlagsMask |= 2048u;
        if (ShadowSettleFramesRemaining > 0u) FlagsMask |= 4096u;
        const bool HybridDirectMode = (Config.SurfelDirectLighting == SurfelDirectLightingMode::HybridFourTier);
        if (UploadedPodCount > 0u && HybridDirectMode) FlagsMask |= 8192u;
        if (StaticClipmapActive && HybridDirectMode)   FlagsMask |= 16384u;

        PopulateSharedSceneUniforms(
            U,
            Config,
            Scene,
            Ext.CwbvhTlasNodeCount,
            Field.QueryHighWater(),
            Ext.VisBufferMode,
            UploadedInstCount,
            RaysPerSurfel,
            static_cast<float>(InternalFrameCounter) * (1.0f / 60.0f),
            WarmupFlagVal,
            FlagsMask);

        U.HiZGtaoParams[0] = std::clamp(Config.HiZGtaoStrength, 0.0f, 2.5f);
        U.HiZGtaoParams[1] = std::clamp(Config.HiZGtaoSearchRadiusM, 0.25f, 3.0f);
        U.HiZGtaoParams[2] = static_cast<float>(std::clamp(Config.HiZGtaoSliceCount, 2u, 8u));
        U.HiZGtaoParams[3] = static_cast<float>(std::clamp(Config.HiZGtaoStepsPerSide, 2u, 8u));

        U.DebugAndGtaoMeta[0] = Config.DebugChannel;
        U.DebugAndGtaoMeta[1] = RunHiZGtao ? 1u : 0u;
        U.DebugAndGtaoMeta[2] = HiZDepthMipCount;
        U.DebugAndGtaoMeta[3] = std::min<uint32_t>(Config.QualityTier, 4u);

        U.SelectionOutlineMeta[0]  = Config.SelectedClusterInstanceIndex;
        U.SelectionOutlineMeta[1]  = std::bit_cast<uint32_t>(std::clamp(Config.SelectionOutlineWidthPx, 1.0f, 3.0f));
        U.SelectionOutlineMeta[2]  = OutlineMinXY;
        U.SelectionOutlineMeta[3]  = OutlineMaxXY;
        U.SelectionOutlineColor[0] = std::max(0.0f, Config.SelectionOutlineColor.X);
        U.SelectionOutlineColor[1] = std::max(0.0f, Config.SelectionOutlineColor.Y);
        U.SelectionOutlineColor[2] = std::max(0.0f, Config.SelectionOutlineColor.Z);
        U.SelectionOutlineColor[3] = static_cast<float>(UploadedPodCount);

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
    const uint64_t MainUboOff   = WriteUboSlice(LiveFrameIdx, DynamicActive ? -1.0f : 0.0f, UseHistPrev);

    const VkImageView CurrNormDepView    = (ScreenHistPing == 0u) ? GBufNormDepA.ViewHandle : GBufNormDepB.ViewHandle;
    const VkImageView PrevNormDepView    = (ScreenHistPing == 0u) ? GBufNormDepB.ViewHandle : GBufNormDepA.ViewHandle;
    const VkImageView CurrHistDiffView   = (ScreenHistPing == 0u) ? HistDiffA.ViewHandle    : HistDiffB.ViewHandle;
    const VkImageView PrevHistDiffView   = (ScreenHistPing == 0u) ? HistDiffB.ViewHandle    : HistDiffA.ViewHandle;
    const VkImageView CurrHistSpecView   = (ScreenHistPing == 0u) ? HistSpecA.ViewHandle    : HistSpecB.ViewHandle;
    const VkImageView PrevHistSpecView   = (ScreenHistPing == 0u) ? HistSpecB.ViewHandle    : HistSpecA.ViewHandle;
    const VkImageView CurrSunMomentsView = (ScreenHistPing == 0u) ? SunMomentsA.ViewHandle  : SunMomentsB.ViewHandle;
    const VkImageView PrevSunMomentsView = (ScreenHistPing == 0u) ? SunMomentsB.ViewHandle  : SunMomentsA.ViewHandle;
    const VkImageView CurrGtaoHistView   = (ScreenHistPing == 0u) ? GtaoHistA.ViewHandle    : GtaoHistB.ViewHandle;
    const VkImageView PrevGtaoHistView   = (ScreenHistPing == 0u) ? GtaoHistB.ViewHandle    : GtaoHistA.ViewHandle;
    const VkImageView CurrHistGiView     = (ScreenHistPing == 0u) ? HistGiA.ViewHandle      : HistGiB.ViewHandle;
    const VkImageView PrevHistGiView     = (ScreenHistPing == 0u) ? HistGiB.ViewHandle      : HistGiA.ViewHandle;

    const VkImageView DummyReflView    = DummyReflRgba16f.ViewHandle;
    const VkImageView HalfRadView      = (HalfReflRadDist.ViewHandle != VK_NULL_HANDLE) ? HalfReflRadDist.ViewHandle : DummyReflView;
    const VkImageView HalfMetaView     = (HalfReflMeta.ViewHandle    != VK_NULL_HANDLE) ? HalfReflMeta.ViewHandle    : DummyReflView;
    const VkImageView CurrHistReflView = (HistReflA.ViewHandle       != VK_NULL_HANDLE)
        ? ((ScreenHistPing == 0u) ? HistReflA.ViewHandle : HistReflB.ViewHandle)
        : DummyReflView;
    const VkImageView PrevHistReflView = (HistReflA.ViewHandle       != VK_NULL_HANDLE)
        ? ((ScreenHistPing == 0u) ? HistReflB.ViewHandle : HistReflA.ViewHandle)
        : DummyReflView;

    const bool UseHwRt = HardwareRtPipelinesReady && (Ext.HardwareRtTopLevel != VK_NULL_HANDLE);

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 1: Primary Visibility & G-Buffer Synthesis (Hardware RT / CWBVH8 / Phase7A / LegacyFlat)
    //--------------------------------------------------------------------------------------------------------------------
    {
        const uint32_t ActiveVisProg = UseHwRt ? ProgVisibilityGBufferRtx : ProgVisibilityGBuffer;
        const VkImageView VisImgView = (Ext.PrimaryVisImageView != VK_NULL_HANDLE) ? Ext.PrimaryVisImageView : DummyVisUint.ViewHandle;
        const std::array<ComputeSlotDescriptor, 19u> Slots = {{
            { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
            MakeSurfelAccelSlot1(UseHwRt, Ext.HardwareRtTopLevel, BufOrDummy(Ext.CwbvhNodes)),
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
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ActiveVisProg, Slots, Gx8, Gy8, 1u, nullptr, 0u, false)) return false;
        RecordComputeToComputeBarrier(Cmd);
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 1u);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 2a: Adaptive Surfel LOD Radiance Inheritance (only when residency delta added surfels; IrrA is always canonical!)
    //--------------------------------------------------------------------------------------------------------------------
    if (HasDelta && Delta.TransferCount > 0u && !NeedsWarmup)
    {
        const struct { uint32_t Count; uint32_t LatestIsB; uint32_t P0; uint32_t P1; } Push { Delta.TransferCount, 0u, 0u, 0u };
        const std::array<ComputeSlotDescriptor, 6u> Slots = {{
            { 0u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelTransferBuffer.BufferHandle,   VK_WHOLE_SIZE },
            { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIrrBufferA.BufferHandle,       VK_WHOLE_SIZE },
            { 2u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIrrBufferB.BufferHandle,       VK_WHOLE_SIZE },
            { 3u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMsmeBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 4u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelDepthAtlasBuffer.BufferHandle, VK_WHOLE_SIZE },
            { 5u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGuideAtlasBuffer.BufferHandle, VK_WHOLE_SIZE },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgLodTransfer, Slots, (Delta.TransferCount + 63u) / 64u, 1u, 1u, &Push, sizeof(Push), false)) return false;
        RecordComputeToComputeBarrier(Cmd);
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 2u);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 2b (Phase 2.1): Active-Surfel Compaction + Coherent Std/Hi Indirect Radiosity + Active-Only Commit
    //--------------------------------------------------------------------------------------------------------------------
    const uint32_t HighWater = Field.QueryHighWater();
    const bool SkipRadiosity = (HighWater == 0u) ||
                               (Config.SurfelFreezeRadiosity && !NeedsWarmup) ||
                               SameFrameParityRepeat;
    LastFrameRadiosityFrozen = SkipRadiosity;

    if (!SkipRadiosity)
    {
        if (NeedsWarmup)
        {
            // Fallback inline warmup when caller invokes RecordSurfelGiFrame directly without PrepareSceneAndRunSplitWarmupIfNeeded
            vkCmdFillBuffer(Cmd, SurfelMsmeBuffer.BufferHandle,       0ull, VK_WHOLE_SIZE, 0u);
            vkCmdFillBuffer(Cmd, SurfelDepthAtlasBuffer.BufferHandle, 0ull, VK_WHOLE_SIZE, 0x3F800000u);
            vkCmdFillBuffer(Cmd, SurfelGuideAtlasBuffer.BufferHandle, 0ull, VK_WHOLE_SIZE, 0x3DCCCCCDu);
            RecordComputeToComputeBarrier(Cmd);
            for (uint32_t B = 0u; B < WarmupPasses; ++B)
            {
                const uint64_t WarmUboOff = WriteUboSlice(B, 1.0f, false);
                if (!RecordRadiositySweepIndirect(Cmd, UboBuf, WarmUboOff, HighWater, Ext)) return false;
            }
            NeedsWarmup = false;
        }
        else if (InstantLightFlush)
        {
            const uint64_t ReseedUboOff = WriteUboSlice(0u, 1.0f, false);
            if (!RecordRadiositySweepIndirect(Cmd, UboBuf, ReseedUboOff, HighWater, Ext)) return false;
        }
        else
        {
            if (!RecordRadiositySweepIndirect(Cmd, UboBuf, MainUboOff, HighWater, Ext)) return false;
        }
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 3u);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 3: Single-Pass Deterministic 4-Tier Hybrid Direct Lighting (Tier 0 Sun + Tier 1 Top-4 + Tier 2 PodAtlas + Tier 3 StaticClipmap)
    //--------------------------------------------------------------------------------------------------------------------
    {
        const std::array<ComputeSlotDescriptor, 23u> Slots = {{
            { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
            { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhNodes),           VK_WHOLE_SIZE },
            { 2u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTris),            VK_WHOLE_SIZE },
            { 3u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasNodes),       VK_WHOLE_SIZE },
            { 4u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasInstances),   VK_WHOLE_SIZE },
            { 5u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasPrimIndices), VK_WHOLE_SIZE },
            { 6u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMaterialBuffer.BufferHandle,    VK_WHOLE_SIZE },
            { 7u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelLuminaireBuffer.BufferHandle,   VK_WHOLE_SIZE },
            { 8u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelLumTierMetaBuffer.BufferHandle, VK_WHOLE_SIZE },
            { 9u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelLightPodBuffer.BufferHandle,    VK_WHOLE_SIZE },
            { 10u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelIesBuffer.BufferHandle,         VK_WHOLE_SIZE },
            { 11u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelBlueNoiseBuffer.BufferHandle,   VK_WHOLE_SIZE },
            { 12u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 13u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,               VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 14u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle,       VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 15u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PodAtlasImage.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 16u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, StaticFineIrrImage.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 17u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, StaticFineDirImage.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 18u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, StaticCoarseIrrImage.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 19u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, StaticCoarseDirImage.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 20u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, RawDiff.ViewHandle,            VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 21u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, RawSpec.ViewHandle,            VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 22u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, SunVisRaw.ViewHandle,          VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgDirectLighting, Slots, Gx8, Gy8, 1u, nullptr, 0u, false)) return false;
        RecordComputeToComputeBarrier(Cmd);
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 4u);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 4a: 5-Mip Linear View-Z Hi-Z Pyramid + Horizon-Based Hi-Z GTAO (runs BEFORE Temporal + 3-Step SVGF!)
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

        {
            const DepthPyramidPush Push { W, H, W, H, 0u, 0u, 0u, 0u };
            const std::array<ComputeSlotDescriptor, 2u> Slots = {{
                { 0u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,     VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 1u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, 0ull, 0ull, HiZDepthMipViews[0], VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            }};
            if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgDepthPyramid, Slots, Gx8, Gy8, 1u, &Push, sizeof(Push), false)) return false;
            RecordComputeToComputeBarrier(Cmd);
        }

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
            if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgDepthPyramid, Slots, (DstW + 7u) / 8u, (DstH + 7u) / 8u, 1u, &Push, sizeof(Push), false)) return false;
            RecordComputeToComputeBarrier(Cmd);
            SrcW = DstW;
            SrcH = DstH;
        }

        {
            const std::array<ComputeSlotDescriptor, 6u> Slots = {{
                { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
                { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelBlueNoiseBuffer.BufferHandle, VK_WHOLE_SIZE },
                { 2u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,            VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 3u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle,    VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 4u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, HiZDepthPyramid.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 5u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GtaoBentVis.ViewHandle,     VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            }};
            if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgHiZGtao, Slots, Gx8, Gy8, 1u, nullptr, 0u, false)) return false;
            RecordComputeToComputeBarrier(Cmd);
        }
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 5u);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 4b: Joint Temporal Reprojection + Instant SunVis Reset + SVGF Moment/Variance Estimation
    //   Writes pristine history to CurrHist* AND Step-0 variance buffers to SvgfDiffA / SvgfSunA
    //--------------------------------------------------------------------------------------------------------------------
    {
        const std::array<ComputeSlotDescriptor, 20u> Slots = {{
            { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
            { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelInstanceMotionBuffer.BufferHandle, VK_WHOLE_SIZE },
            { 2u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,   VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 3u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 4u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 5u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 6u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, RawDiff.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 7u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, RawSpec.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 8u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, SunVisRaw.ViewHandle,    VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 9u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GtaoBentVis.ViewHandle,  VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 10u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevHistDiffView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 11u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevHistSpecView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 12u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevSunMomentsView,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 13u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevGtaoHistView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 14u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrHistDiffView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 15u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrHistSpecView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 16u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrSunMomentsView,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 17u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrGtaoHistView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 18u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, SvgfDiffA.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 19u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, SvgfSunA.ViewHandle,       VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgShadowTemporal, Slots, Gx8, Gy8, 1u, nullptr, 0u, false)) return false;
        RecordComputeToComputeBarrier(Cmd);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 4c: 3-Step Joint Edge-Stopping SVGF A-Trous Wavelet Denoiser (StepSize = 1, 2, 4 -> 17x17 receptive field)
    //   Pristine CurrHist* is NEVER overwritten! Final SVGF outputs land directly in RawDiff, RawSpec, SunVisRaw, GtaoBentVis.
    //--------------------------------------------------------------------------------------------------------------------
    {
        struct SvgfAtrousPush
        {
            int32_t  StepSize;
            uint32_t PassIndex;
            uint32_t FilterFlags;
            uint32_t Pad0;
        };
        const bool HasSunIrr =
            (Scene.Sun.SolarIrradiance.R + Scene.Sun.SolarIrradiance.G + Scene.Sun.SolarIrradiance.B) > 1.0e-5f;
        const uint32_t BaseFilterFlags = (HasSunIrr ? 1u : 0u) | (RunHiZGtao ? 2u : 0u);

        struct SvgfStepBinding
        {
            int32_t     StepSize;
            VkImageView InDiff,  InSpec,  InSun,  InGtao;
            VkImageView OutDiff, OutSpec, OutSun, OutGtao;
        };
        const std::array<SvgfStepBinding, 3u> Steps = {{
            { 1, SvgfDiffA.ViewHandle, CurrHistSpecView,     SvgfSunA.ViewHandle,  CurrGtaoHistView,
                 RawDiff.ViewHandle,   RawSpec.ViewHandle,   SunVisRaw.ViewHandle, GtaoBentVis.ViewHandle },
            { 2, RawDiff.ViewHandle,   RawSpec.ViewHandle,   SunVisRaw.ViewHandle, GtaoBentVis.ViewHandle,
                 SvgfDiffA.ViewHandle, SvgfSpecA.ViewHandle, SvgfSunA.ViewHandle,  SvgfGtaoA.ViewHandle },
            { 4, SvgfDiffA.ViewHandle, SvgfSpecA.ViewHandle, SvgfSunA.ViewHandle,  SvgfGtaoA.ViewHandle,
                 RawDiff.ViewHandle,   RawSpec.ViewHandle,   SunVisRaw.ViewHandle, GtaoBentVis.ViewHandle },
        }};

        for (uint32_t PassIdx = 0u; PassIdx < 3u; ++PassIdx)
        {
            const auto& St = Steps[PassIdx];
            const SvgfAtrousPush Push { St.StepSize, PassIdx, BaseFilterFlags, 0u };
            const std::array<ComputeSlotDescriptor, 12u> Slots = {{
                { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
                { 1u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,   VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 2u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 3u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 4u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, St.InDiff,               VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 5u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, St.InSpec,               VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 6u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, St.InSun,                VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 7u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, St.InGtao,               VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 8u,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, St.OutDiff,              VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 9u,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, St.OutSpec,              VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 10u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, St.OutSun,               VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 11u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, St.OutGtao,              VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            }};
            if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgSvgfAtrous, Slots, Gx8, Gy8, 1u, &Push, sizeof(Push), false)) return false;
            RecordComputeToComputeBarrier(Cmd);
        }
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 6u);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 4b (Phase 2.3 GIBS 2): 8x8 Screen-Tile Classification + Sky Fast-Write + Indirect Queue Finalization
    //--------------------------------------------------------------------------------------------------------------------
    const uint32_t EffModeForRefl = (Config.DebugChannel >= 30u && Config.DebugChannel <= 37u)
        ? (Config.DebugChannel - 29u)
        : std::min<uint32_t>(Config.SurfelGiRenderMode, 8u);
    const bool PureNonReflDbg = (Config.DebugChannel >= 1u && Config.DebugChannel <= 10u) ||
                                (Config.DebugChannel == 28u || Config.DebugChannel == 29u);
    const bool NeedGlossyRefl = !PureNonReflDbg && !UseSurfelCacheOnlyRefl &&
                                (EffModeForRefl == 0u || EffModeForRefl == 4u || EffModeForRefl == 5u || EffModeForRefl == 7u ||
                                 Config.DebugChannel == 11u);
    const VkImageView DstView = (Ext.ExternalOutputView != VK_NULL_HANDLE) ? Ext.ExternalOutputView : DisplayRgba8.ViewHandle;

    const uint32_t MaxFullTiles = std::max(1u, Gx8 * Gy8);
    const uint32_t HalfW        = std::max(1u, (W + 1u) >> 1u);
    const uint32_t HalfH        = std::max(1u, (H + 1u) >> 1u);
    const uint32_t HalfTileCols = std::max(1u, (HalfW + 7u) / 8u);
    const uint32_t HalfTileRows = std::max(1u, (HalfH + 7u) / 8u);
    const uint64_t HalfDirtyB   = static_cast<uint64_t>(HalfTileCols) * HalfTileRows * sizeof(uint32_t);

    vkCmdFillBuffer(Cmd, TileCountersBuffer.BufferHandle, 0ull, 16ull, 0u);
    vkCmdFillBuffer(Cmd, HalfTileDirtyBuffer.BufferHandle, 0ull, (HalfDirtyB + 3ull) & ~3ull, 0u);
    RecordComputeToComputeBarrier(Cmd);

    {
        const struct
        {
            uint32_t TileListStride;
            uint32_t HalfTileCols;
            uint32_t NeedHalfReflClear;
            uint32_t NeedReflWork;
        } ClassifyPush {
            MaxFullTiles,
            HalfTileCols,
            (NeedHalfResReflPool && NeedGlossyRefl) ? 1u : 0u,
            NeedGlossyRefl ? 1u : 0u,
        };

        const std::array<ComputeSlotDescriptor, 12u> Slots = {{
            { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
            { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMaterialBuffer.BufferHandle, VK_WHOLE_SIZE },
            { 2u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 3u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,       VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 4u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, TileCountersBuffer.BufferHandle,   VK_WHOLE_SIZE },
            { 5u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, TileListsBuffer.BufferHandle,      VK_WHOLE_SIZE },
            { 6u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, HalfTileDirtyBuffer.BufferHandle,  VK_WHOLE_SIZE },
            { 7u,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrHistGiView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 8u,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, DstView,               VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 9u,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, HalfRadView,           VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 10u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, HalfMetaView,          VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 11u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrHistReflView,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgTileClassify, Slots, Gx8, Gy8, 1u, &ClassifyPush, sizeof(ClassifyPush), false)) return false;
        RecordComputeToComputeBarrier(Cmd);
    }

    {
        const std::array<ComputeSlotDescriptor, 2u> FinalizeSlots = {{
            { 0u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, TileCountersBuffer.BufferHandle,     VK_WHOLE_SIZE },
            { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, TileIndirectArgsBuffer.BufferHandle, VK_WHOLE_SIZE },
        }};
        if (!ComputeEncoder.EncodeComputeDispatch(Cmd, ProgTileFinalize, FinalizeSlots, 1u, 1u, 1u, nullptr, 0u, false)) return false;
        RecordComputeToIndirectAndComputeBarrier(Cmd);
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 4c + 4d (Phase 2.3 Indirect): Reflections ONLY on Glossy Tiles (0 work on sky & pure-matte tiles!)
    //--------------------------------------------------------------------------------------------------------------------
    const VkBuffer CanonicalIrr = SurfelIrrBufferA.BufferHandle;
    if (NeedGlossyRefl)
    {
        // Pass 4c: Half-Res RIS (slot 3 = HalfGlossy tiles) OR Full-Res Direct BVH (slot 2 = GlossyFull tiles)
        {
            const VkImageView ReflOutView = UseFullResBvhDirectRefl ? FilteredRefl.ViewHandle : HalfRadView;
            const uint64_t    ArgsOff     = UseFullResBvhDirectRefl ? 24ull : 36ull;
            const struct { uint32_t TileListOffset; uint32_t Pad0; } TilePush {
                UseFullResBvhDirectRefl ? (2u * MaxFullTiles) : (3u * MaxFullTiles), 0u
            };
            const std::array<ComputeSlotDescriptor, 19u> Slots = {{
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
                { 10u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CanonicalIrr,                            VK_WHOLE_SIZE },
                { 11u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelDepthAtlasBuffer.BufferHandle,     VK_WHOLE_SIZE },
                { 12u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelBlueNoiseBuffer.BufferHandle,      VK_WHOLE_SIZE },
                { 13u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,   VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 14u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 15u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 16u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, ReflOutView,             VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 17u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, HalfMetaView,            VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 18u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, TileListsBuffer.BufferHandle,            VK_WHOLE_SIZE },
            }};
            if (!ComputeEncoder.EncodeComputeDispatchIndirect(
                    Cmd, ProgGlossyReflections, Slots, TileIndirectArgsBuffer.BufferHandle, ArgsOff, &TilePush, sizeof(TilePush), false))
            {
                return false;
            }
            RecordComputeToIndirectAndComputeBarrier(Cmd);
        }

        // Pass 4d: Full-Res BRDF Denoiser ONLY on GlossyFull tiles (slot 2) in Half-Res RIS Mode 0!
        if (!UseFullResBvhDirectRefl)
        {
            const struct { uint32_t TileListOffset; uint32_t Pad0; } TilePush { 2u * MaxFullTiles, 0u };
            const std::array<ComputeSlotDescriptor, 13u> Slots = {{
                { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
                { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMaterialBuffer.BufferHandle,       VK_WHOLE_SIZE },
                { 2u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelInstanceMotionBuffer.BufferHandle, VK_WHOLE_SIZE },
                { 3u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,   VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 4u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 5u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 6u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 7u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, HalfRadView,             VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 8u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, HalfMetaView,            VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 9u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevHistReflView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 10u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrHistReflView,        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 11u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, FilteredRefl.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
                { 12u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, TileListsBuffer.BufferHandle,            VK_WHOLE_SIZE },
            }};
            if (!ComputeEncoder.EncodeComputeDispatchIndirect(
                    Cmd, ProgSpecularDenoise, Slots, TileIndirectArgsBuffer.BufferHandle, 24ull, &TilePush, sizeof(TilePush), false))
            {
                return false;
            }
            RecordComputeToIndirectAndComputeBarrier(Cmd);
        }
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 5 + 6a (Lean Matte Indirect): Zero-BVH High-Occupancy Resolve on All Pure-Matte / GI-Fast 8x8 Tiles!
    //   Reads SVGF-denoised RawDiff / RawSpec / GtaoBentVis / SunVisRaw while CurrHist* stays pristine!
    //--------------------------------------------------------------------------------------------------------------------
    {
        const std::array<ComputeSlotDescriptor, 19u> MatteSlots = {{
            { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
            { 1u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMaterialBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 2u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelInstanceMotionBuffer.BufferHandle, VK_WHOLE_SIZE },
            { 3u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGeomBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 4u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGridBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 5u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CanonicalIrr,                            VK_WHOLE_SIZE },
            { 6u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelDepthAtlasBuffer.BufferHandle,     VK_WHOLE_SIZE },
            { 7u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, TileListsBuffer.BufferHandle,            VK_WHOLE_SIZE },
            { 8u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,   VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 9u,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 10u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 11u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 12u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, RawDiff.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 13u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, RawSpec.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 14u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevHistGiView,          VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 15u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GtaoBentVis.ViewHandle,  VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 16u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrHistGiView,          VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 17u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, DstView,                 VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 18u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, SunVisRaw.ViewHandle,    VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
        }};
        if (!ComputeEncoder.EncodeComputeDispatchIndirect(
                Cmd, ProgMatteResolve, MatteSlots, TileIndirectArgsBuffer.BufferHandle, 0ull, nullptr, 0u, false))
        {
            return false;
        }
    }

    //--------------------------------------------------------------------------------------------------------------------
    // PASS 5 + 6b (Complex Indirect): Full Specular/Glass/Contact/Debug Resolve on Disjoint Complex 8x8 Tiles!
    //--------------------------------------------------------------------------------------------------------------------
    {
        const uint32_t ActiveSpecResolveProg = UseHwRt ? ProgSpecularResolveRtx : ProgSpecularResolve;
        const struct { uint32_t TileListOffset; uint32_t Pad0; } ComplexPush { MaxFullTiles, 0u };
        const std::array<ComputeSlotDescriptor, 27u> Slots = {{
            { 0u,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, UboBuf, sizeof(GpuSurfelGiFrameUniforms), MainUboOff },
            MakeSurfelAccelSlot1(UseHwRt, Ext.HardwareRtTopLevel, BufOrDummy(Ext.CwbvhNodes)),
            { 2u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTris),               VK_WHOLE_SIZE },
            { 3u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTriShading),         VK_WHOLE_SIZE },
            { 4u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasNodes),          VK_WHOLE_SIZE },
            { 5u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasInstances),      VK_WHOLE_SIZE },
            { 6u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, BufOrDummy(Ext.CwbvhTlasPrimIndices),    VK_WHOLE_SIZE },
            { 7u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelMaterialBuffer.BufferHandle,       VK_WHOLE_SIZE },
            { 8u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelInstanceMotionBuffer.BufferHandle, VK_WHOLE_SIZE },
            { 9u,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGeomBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 10u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelGridBuffer.BufferHandle,           VK_WHOLE_SIZE },
            { 11u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, CanonicalIrr,                            VK_WHOLE_SIZE },
            { 12u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelBlueNoiseBuffer.BufferHandle,      VK_WHOLE_SIZE },
            { 13u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufPosMat.ViewHandle,   VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 14u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 15u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GBufGeomNorm.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 16u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevNormDepView,         VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 17u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, RawDiff.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 18u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, RawSpec.ViewHandle,      VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 19u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, PrevHistGiView,          VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 20u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, FilteredRefl.ViewHandle, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 21u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, CurrHistGiView,          VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 22u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, DstView,                 VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 23u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, GtaoBentVis.ViewHandle,  VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
            { 24u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SurfelDepthAtlasBuffer.BufferHandle,     VK_WHOLE_SIZE },
            { 25u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, TileListsBuffer.BufferHandle,            VK_WHOLE_SIZE },
            { 26u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  VK_NULL_HANDLE, 0ull, 0ull, SunVisRaw.ViewHandle,    VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL },
        }};
        if (!ComputeEncoder.EncodeComputeDispatchIndirect(
                Cmd, ActiveSpecResolveProg, Slots, TileIndirectArgsBuffer.BufferHandle, 12ull, &ComplexPush, sizeof(ComplexPush), false))
        {
            return false;
        }
        RecordComputeToComputeBarrier(Cmd);
    }
    if (TimestampPool != VK_NULL_HANDLE)
    {
        vkCmdWriteTimestamp(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, TimestampPool, TimestampBaseSlot + 7u);
    }

    LastWrittenNormDepPing  = ScreenHistPing;
    HasValidPickGBuffer     = true;
    LastSelectedInstanceIdx = Config.SelectedClusterInstanceIndex;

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
        if (ShadowSettleFramesRemaining > 0u)
        {
            --ShadowSettleFramesRemaining;
        }
    }

    return true;
}

bool SurfelGiRenderPass::PickObjectAtPixel(
    uint32_t                             PixelX,
    uint32_t                             PixelY,
    GpuViewportPickResult&               OutResult,
    const std::function<bool(uint32_t)>& IsSelectableInstance)
{
    OutResult = {};
    if (!Initialized || BoundDevice == nullptr || BoundDevice->QueryDeviceLost() || !HasValidPickGBuffer ||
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
    const bool Ok = (Tick != 0ull) && BoundDevice->AwaitTimelineTick(Tick, 10000000000ull);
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

void SurfelGiRenderPass::PopulateTimingFromTimestamps(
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
    OutTiming.SurfelGiHiZGtaoMs         = LastFrameHiZGtaoActive ? DeltaMs(4u, 5u) : 0.0f;
    OutTiming.SurfelGiPenumbraFilterMs  = DeltaMs(5u, 6u); // Joint Temporal + 3-Step SVGF A-Trous
    OutTiming.SurfelGiSpecularResolveMs = DeltaMs(6u, 7u);
    OutTiming.GpuSkyLutMs               = OutTiming.SurfelGiRadiosityMs;
    OutTiming.GpuCloudsMs               = OutTiming.SurfelGiHiZGtaoMs;
    OutTiming.GpuPrimaryTraceMs         = OutTiming.SurfelGiVisGBufferMs + OutTiming.SurfelGiDirectShadowMs;
    OutTiming.GpuDenoiseMs              = OutTiming.SurfelGiPenumbraFilterMs + OutTiming.SurfelGiSpecularResolveMs;
    OutTiming.GpuTotalPassMs            = DeltaMs(0u, 7u);
}

} // namespace Frontier::GeometricRaster
