/*============================================================================================================================================
                                                          COMPUTEDISPATCHENCODER.CPP
============================================================================================================================================*/
// 🧩 Implementation of ComputeDispatchEncoder managing .slang SPIR-V compute pipelines, descriptor sets, and UAV barriers

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/GeometricRaster/Compute/ComputeDispatchEncoder.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>

namespace Frontier::GeometricRaster
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      LIFECYCLE
//------------------------------------------------------------------------------------------------------------------------

ComputeDispatchEncoder::~ComputeDispatchEncoder()
{
    TeardownEncoder();
}

bool ComputeDispatchEncoder::InitializeEncoder(VulkanInterchange* BoundDevice, uint32_t MaxDispatchesPerAllocator)
{
    TeardownEncoder();
    if (BoundDevice == nullptr || !BoundDevice->Ready())
    {
        return false;
    }

    DeviceInterchange = BoundDevice;
    MaxDispatchesPerAllocator = std::clamp(MaxDispatchesPerAllocator, 1u, 4096u);
    const bool EnableAccelDescriptors = BoundDevice->QueryHardwareRayQuerySupported();
    const std::array<VkDescriptorPoolSize, 7u> AllocatorCapacities {{
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,             MaxDispatchesPerAllocator * 2u },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,             MaxDispatchesPerAllocator * 64u },
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,              MaxDispatchesPerAllocator * 8u },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,     MaxDispatchesPerAllocator * 20u },
        { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,              MaxDispatchesPerAllocator * 12u },
        { VK_DESCRIPTOR_TYPE_SAMPLER,                    MaxDispatchesPerAllocator * 4u },
        { VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, MaxDispatchesPerAllocator * 2u },
    }};

    VkDescriptorPoolCreateInfo AllocatorSpec {};
    AllocatorSpec.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    AllocatorSpec.maxSets       = MaxDispatchesPerAllocator;
    AllocatorSpec.poolSizeCount = EnableAccelDescriptors ? 7u : 6u;
    AllocatorSpec.pPoolSizes    = AllocatorCapacities.data();

    ActiveDescriptorRingSlot = 0u;
    for (uint32_t RingIdx = 0u; RingIdx < kDescriptorRingSlots; ++RingIdx)
    {
        VkDescriptorPool InitialAllocator = VK_NULL_HANDLE;
        if (vkCreateDescriptorPool(DeviceInterchange->AccessDevice(), &AllocatorSpec, nullptr, &InitialAllocator) != VK_SUCCESS)
        {
            TeardownEncoder();
            return false;
        }
        DescriptorRingAllocators[RingIdx].push_back(InitialAllocator);
    }

    return true;
}

void ComputeDispatchEncoder::TeardownEncoder() noexcept
{
    if (DeviceInterchange != nullptr && DeviceInterchange->Ready())
    {
        VkDevice DeviceHandle = DeviceInterchange->AccessDevice();
        if (!DeviceInterchange->QueryDeviceLost())
        {
            vkDeviceWaitIdle(DeviceHandle);
        }
        for (RegisteredComputeProgram& Prog : Programs)
        {
            if (Prog.ComputeProgram != VK_NULL_HANDLE)
            {
                vkDestroyPipeline(DeviceHandle, Prog.ComputeProgram, nullptr);
            }
            if (Prog.ProgramLayout != VK_NULL_HANDLE)
            {
                vkDestroyPipelineLayout(DeviceHandle, Prog.ProgramLayout, nullptr);
            }
            if (Prog.SlotLayout != VK_NULL_HANDLE)
            {
                vkDestroyDescriptorSetLayout(DeviceHandle, Prog.SlotLayout, nullptr);
            }
            if (Prog.ShaderBinary != VK_NULL_HANDLE)
            {
                vkDestroyShaderModule(DeviceHandle, Prog.ShaderBinary, nullptr);
            }
        }
        Programs.clear();

        for (auto& RingVec : DescriptorRingAllocators)
        {
            for (VkDescriptorPool Allocator : RingVec)
            {
                if (Allocator != VK_NULL_HANDLE)
                {
                    vkDestroyDescriptorPool(DeviceHandle, Allocator, nullptr);
                }
            }
            RingVec.clear();
        }
        ActiveDescriptorRingSlot = 0u;

        if (!DeviceInterchange->QueryDeviceLost())
        {
            if (SlotPlaceholderSampler != VK_NULL_HANDLE)
            {
                vkDestroySampler(DeviceHandle, SlotPlaceholderSampler, nullptr);
                SlotPlaceholderSampler = VK_NULL_HANDLE;
            }
            DeviceInterchange->ReleaseImage2D(SlotPlaceholderImage);
            DeviceInterchange->ReleaseBuffer(SlotPlaceholderBuffer);
        }
        SlotPlaceholderImage  = DeviceImageResource {};
        SlotPlaceholderBuffer = DeviceBufferResource {};
    }
    DeviceInterchange = nullptr;
}

void ComputeDispatchEncoder::EnsureSlotPlaceholders() const noexcept
{
    if (DeviceInterchange == nullptr || !DeviceInterchange->Ready())
    {
        return;
    }

    if (SlotPlaceholderBuffer.BufferHandle == VK_NULL_HANDLE)
    {
        SlotPlaceholderBuffer = AllocateDeviceLocalBuffer(
            256ull,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    }

    if (SlotPlaceholderImage.ImageHandle == VK_NULL_HANDLE)
    {
        SlotPlaceholderImage = DeviceInterchange->AllocateImage2D(
            1u,
            1u,
            VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT,
            1u);
        if (SlotPlaceholderImage.ImageHandle != VK_NULL_HANDLE && SlotPlaceholderImage.ViewHandle == VK_NULL_HANDLE)
        {
            SlotPlaceholderImage.ViewHandle = DeviceInterchange->CreateImageView2DMip(
                SlotPlaceholderImage.ImageHandle,
                SlotPlaceholderImage.ImageFormat,
                0u,
                1u,
                VK_IMAGE_ASPECT_COLOR_BIT);
        }
    }

    if (SlotPlaceholderSampler == VK_NULL_HANDLE && DeviceInterchange->AccessDevice() != VK_NULL_HANDLE)
    {
        VkSamplerCreateInfo SamplerSpec {};
        SamplerSpec.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        SamplerSpec.magFilter    = VK_FILTER_NEAREST;
        SamplerSpec.minFilter    = VK_FILTER_NEAREST;
        SamplerSpec.mipmapMode   = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        SamplerSpec.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        SamplerSpec.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        SamplerSpec.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        SamplerSpec.maxLod       = 0.0f;
        (void)vkCreateSampler(DeviceInterchange->AccessDevice(), &SamplerSpec, nullptr, &SlotPlaceholderSampler);
    }
}

VkBuffer ComputeDispatchEncoder::ResolveSlotBuffer(const ComputeSlotDescriptor& Slot) const noexcept
{
    if (Slot.BufferHandle != VK_NULL_HANDLE)
    {
        return Slot.BufferHandle;
    }
    EnsureSlotPlaceholders();
    return SlotPlaceholderBuffer.BufferHandle;
}

//------------------------------------------------------------------------------------------------------------------------
//                                           PROGRAM REGISTRATION & DISPATCH
//------------------------------------------------------------------------------------------------------------------------

uint32_t ComputeDispatchEncoder::RegisterProgram(
    const std::filesystem::path&      SpirvPath,
    std::span<const VkDescriptorType> SlotCategories,
    const char*                       EntryPointName,
    uint32_t                          PushConstantBytes)
{
    if (DeviceInterchange == nullptr || !DeviceInterchange->Ready())
    {
        return UINT32_MAX;
    }

    VkDevice DeviceHandle = DeviceInterchange->AccessDevice();
    RegisteredComputeProgram Prog {};
    Prog.ShaderBinary = DeviceInterchange->LoadShaderBinary(SpirvPath);
    if (Prog.ShaderBinary == VK_NULL_HANDLE)
    {
        return UINT32_MAX;
    }

    std::vector<VkDescriptorSetLayoutBinding> SlotDefinitions(SlotCategories.size());
    for (std::size_t Idx = 0u; Idx < SlotCategories.size(); ++Idx)
    {
        SlotDefinitions[Idx].binding            = static_cast<uint32_t>(Idx);
        SlotDefinitions[Idx].descriptorType     = SlotCategories[Idx];
        SlotDefinitions[Idx].descriptorCount    = 1u;
        SlotDefinitions[Idx].stageFlags         = VK_SHADER_STAGE_COMPUTE_BIT;
        SlotDefinitions[Idx].pImmutableSamplers = nullptr;
    }

    VkDescriptorSetLayoutCreateInfo SlotLayoutSpec {};
    SlotLayoutSpec.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    SlotLayoutSpec.bindingCount = static_cast<uint32_t>(SlotDefinitions.size());
    SlotLayoutSpec.pBindings    = SlotDefinitions.data();
    if (vkCreateDescriptorSetLayout(DeviceHandle, &SlotLayoutSpec, nullptr, &Prog.SlotLayout) != VK_SUCCESS)
    {
        vkDestroyShaderModule(DeviceHandle, Prog.ShaderBinary, nullptr);
        return UINT32_MAX;
    }

    VkPushConstantRange PushRange {};
    PushRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    PushRange.offset     = 0u;
    PushRange.size       = PushConstantBytes;

    VkPipelineLayoutCreateInfo ProgramLayoutSpec {};
    ProgramLayoutSpec.sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    ProgramLayoutSpec.setLayoutCount         = 1u;
    ProgramLayoutSpec.pSetLayouts            = &Prog.SlotLayout;
    ProgramLayoutSpec.pushConstantRangeCount = (PushConstantBytes > 0u) ? 1u : 0u;
    ProgramLayoutSpec.pPushConstantRanges    = (PushConstantBytes > 0u) ? &PushRange : nullptr;
    if (vkCreatePipelineLayout(DeviceHandle, &ProgramLayoutSpec, nullptr, &Prog.ProgramLayout) != VK_SUCCESS)
    {
        vkDestroyDescriptorSetLayout(DeviceHandle, Prog.SlotLayout, nullptr);
        vkDestroyShaderModule(DeviceHandle, Prog.ShaderBinary, nullptr);
        return UINT32_MAX;
    }

    VkComputePipelineCreateInfo PipeCreate {};
    PipeCreate.sType              = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    PipeCreate.stage.sType        = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    PipeCreate.stage.stage        = VK_SHADER_STAGE_COMPUTE_BIT;
    PipeCreate.stage.module       = Prog.ShaderBinary;
    PipeCreate.stage.pName        = EntryPointName;
    PipeCreate.layout             = Prog.ProgramLayout;

    const VkPipelineCache SharedCache = DeviceInterchange->AccessSharedPipelineCache();
    if (vkCreateComputePipelines(DeviceHandle, SharedCache, 1u, &PipeCreate, nullptr, &Prog.ComputeProgram) != VK_SUCCESS)
    {
        vkDestroyPipelineLayout(DeviceHandle, Prog.ProgramLayout, nullptr);
        vkDestroyDescriptorSetLayout(DeviceHandle, Prog.SlotLayout, nullptr);
        vkDestroyShaderModule(DeviceHandle, Prog.ShaderBinary, nullptr);
        return UINT32_MAX;
    }

    Prog.SlotCount = static_cast<uint32_t>(SlotCategories.size());
    const uint32_t AssignedIndex = static_cast<uint32_t>(Programs.size());
    Programs.push_back(Prog);
    return AssignedIndex;
}

void ComputeDispatchEncoder::PersistProgramCache() const noexcept
{
    if (DeviceInterchange != nullptr)
    {
        DeviceInterchange->PersistSharedPipelineCache();
    }
}

void ComputeDispatchEncoder::SelectDescriptorRingSlot(uint32_t RingSlot) noexcept
{
    ActiveDescriptorRingSlot = RingSlot % kDescriptorRingSlots;
}

void ComputeDispatchEncoder::ResetTransientDescriptors() noexcept
{
    if (DeviceInterchange != nullptr)
    {
        const VkDevice DeviceHandle = DeviceInterchange->AccessDevice();
        for (VkDescriptorPool Allocator : DescriptorRingAllocators[ActiveDescriptorRingSlot])
        {
            if (Allocator != VK_NULL_HANDLE)
            {
                vkResetDescriptorPool(DeviceHandle, Allocator, 0u);
            }
        }
    }
}

bool ComputeDispatchEncoder::EncodeComputeDispatch(
    VkCommandBuffer                        CmdBuffer,
    uint32_t                               ProgramHandle,
    std::span<const ComputeSlotDescriptor> Slots,
    uint32_t                               GroupCountX,
    uint32_t                               GroupCountY,
    uint32_t                               GroupCountZ,
    const void*                            PushData,
    uint32_t                               PushBytes,
    bool                                   AppendPostBarrier)
{
    if (DeviceInterchange == nullptr || ProgramHandle >= Programs.size() || GroupCountX == 0u)
    {
        return false;
    }

    VkDevice DeviceHandle = DeviceInterchange->AccessDevice();
    const RegisteredComputeProgram& Prog = Programs[ProgramHandle];

    VkDescriptorSetAllocateInfo AllocSpec {};
    AllocSpec.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    AllocSpec.descriptorSetCount = 1u;
    AllocSpec.pSetLayouts        = &Prog.SlotLayout;

    auto& ActiveAllocators = DescriptorRingAllocators[ActiveDescriptorRingSlot];
    VkDescriptorSet DescSet = VK_NULL_HANDLE;
    for (VkDescriptorPool Allocator : ActiveAllocators)
    {
        AllocSpec.descriptorPool = Allocator;
        const VkResult AllocStatus = vkAllocateDescriptorSets(DeviceHandle, &AllocSpec, &DescSet);
        if (AllocStatus == VK_SUCCESS)
        {
            break;
        }
        if (AllocStatus != VK_ERROR_OUT_OF_POOL_MEMORY && AllocStatus != VK_ERROR_FRAGMENTED_POOL)
        {
            return false;
        }
    }
    if (DescSet == VK_NULL_HANDLE)
    {
        if (ActiveAllocators.size() >= 64u)
        {
            return false;
        }
        const bool EnableAccelDescriptors = DeviceInterchange->QueryHardwareRayQuerySupported();
        const std::array<VkDescriptorPoolSize, 7u> AllocatorSizes {{
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,             MaxDispatchesPerAllocator * 2u },
            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,             MaxDispatchesPerAllocator * 64u },
            { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,              MaxDispatchesPerAllocator * 8u },
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,     MaxDispatchesPerAllocator * 20u },
            { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,              MaxDispatchesPerAllocator * 12u },
            { VK_DESCRIPTOR_TYPE_SAMPLER,                    MaxDispatchesPerAllocator * 4u },
            { VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, MaxDispatchesPerAllocator * 2u },
        }};
        VkDescriptorPoolCreateInfo AllocatorSpecNew {};
        AllocatorSpecNew.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        AllocatorSpecNew.maxSets       = MaxDispatchesPerAllocator;
        AllocatorSpecNew.poolSizeCount = EnableAccelDescriptors ? 7u : 6u;
        AllocatorSpecNew.pPoolSizes    = AllocatorSizes.data();
        VkDescriptorPool NewAllocator = VK_NULL_HANDLE;
        if (vkCreateDescriptorPool(DeviceHandle, &AllocatorSpecNew, nullptr, &NewAllocator) != VK_SUCCESS)
        {
            return false;
        }
        AllocSpec.descriptorPool = NewAllocator;
        if (vkAllocateDescriptorSets(DeviceHandle, &AllocSpec, &DescSet) != VK_SUCCESS)
        {
            vkDestroyDescriptorPool(DeviceHandle, NewAllocator, nullptr);
            return false;
        }
        ActiveAllocators.push_back(NewAllocator);
    }

    constexpr std::size_t kInlineSlotCapacity = 64u;
    std::array<VkDescriptorBufferInfo,                       kInlineSlotCapacity> InlineBufSpecs {};
    std::array<VkDescriptorImageInfo,                        kInlineSlotCapacity> InlineImgSpecs {};
    std::array<VkWriteDescriptorSetAccelerationStructureKHR, kInlineSlotCapacity> InlineAsSpecs  {};
    std::array<VkWriteDescriptorSet,                         kInlineSlotCapacity> InlineWrites   {};
    std::vector<VkDescriptorBufferInfo>                       OverflowBufSpecs {};
    std::vector<VkDescriptorImageInfo>                        OverflowImgSpecs {};
    std::vector<VkWriteDescriptorSetAccelerationStructureKHR> OverflowAsSpecs  {};
    std::vector<VkWriteDescriptorSet>                         OverflowWrites   {};

    VkDescriptorBufferInfo*                       BufSpecs = InlineBufSpecs.data();
    VkDescriptorImageInfo*                        ImgSpecs = InlineImgSpecs.data();
    VkWriteDescriptorSetAccelerationStructureKHR* AsSpecs  = InlineAsSpecs.data();
    VkWriteDescriptorSet*                         Writes   = InlineWrites.data();
    if (Slots.size() > kInlineSlotCapacity)
    {
        OverflowBufSpecs.resize(Slots.size());
        OverflowImgSpecs.resize(Slots.size());
        OverflowAsSpecs.resize(Slots.size());
        OverflowWrites.resize(Slots.size());
        BufSpecs = OverflowBufSpecs.data();
        ImgSpecs = OverflowImgSpecs.data();
        AsSpecs  = OverflowAsSpecs.data();
        Writes   = OverflowWrites.data();
    }

    for (std::size_t Idx = 0u; Idx < Slots.size(); ++Idx)
    {
        Writes[Idx].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        Writes[Idx].dstSet          = DescSet;
        Writes[Idx].dstBinding      = Slots[Idx].SlotIndex;
        Writes[Idx].descriptorCount = 1u;
        Writes[Idx].descriptorType  = Slots[Idx].SlotCategory;

        if (Slots[Idx].SlotCategory == VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR)
        {
            AsSpecs[Idx].sType                      = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
            AsSpecs[Idx].accelerationStructureCount = 1u;
            AsSpecs[Idx].pAccelerationStructures    = &Slots[Idx].AccelerationStructureHandle;
            Writes[Idx].pNext                       = &AsSpecs[Idx];
        }
        else if (Slots[Idx].SlotCategory == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE ||
                 Slots[Idx].SlotCategory == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER ||
                 Slots[Idx].SlotCategory == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE ||
                 Slots[Idx].SlotCategory == VK_DESCRIPTOR_TYPE_SAMPLER)
        {
            if (Slots[Idx].ImageViewHandle == VK_NULL_HANDLE)
            {
                EnsureSlotPlaceholders();
            }
            ImgSpecs[Idx].sampler     = (Slots[Idx].SamplerHandle != VK_NULL_HANDLE)
                                            ? Slots[Idx].SamplerHandle
                                            : SlotPlaceholderSampler;
            ImgSpecs[Idx].imageView   = (Slots[Idx].ImageViewHandle != VK_NULL_HANDLE)
                                            ? Slots[Idx].ImageViewHandle
                                            : SlotPlaceholderImage.ViewHandle;
            // A substituted placeholder always advertises GENERAL, which is legal to read from both
            // sampled and storage descriptors and therefore never trips a layout mismatch.
            ImgSpecs[Idx].imageLayout = (Slots[Idx].ImageViewHandle != VK_NULL_HANDLE)
                                            ? Slots[Idx].ImageLayout
                                            : VK_IMAGE_LAYOUT_GENERAL;
            Writes[Idx].pImageInfo    = &ImgSpecs[Idx];
        }
        else
        {
            const VkBuffer SlotBuffer = ResolveSlotBuffer(Slots[Idx]);
            const bool     Substituted = (SlotBuffer != Slots[Idx].BufferHandle);
            BufSpecs[Idx].buffer    = SlotBuffer;
            BufSpecs[Idx].offset    = Substituted ? 0ull : Slots[Idx].OffsetBytes;
            BufSpecs[Idx].range     = Substituted ? VK_WHOLE_SIZE : Slots[Idx].ByteRange;
            Writes[Idx].pBufferInfo = &BufSpecs[Idx];
        }
    }

    vkUpdateDescriptorSets(DeviceHandle, static_cast<uint32_t>(Slots.size()), Writes, 0u, nullptr);

    vkCmdBindPipeline(CmdBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, Prog.ComputeProgram);
    vkCmdBindDescriptorSets(CmdBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, Prog.ProgramLayout, 0u, 1u, &DescSet, 0u, nullptr);
    if (PushData != nullptr && PushBytes > 0u)
    {
        vkCmdPushConstants(CmdBuffer, Prog.ProgramLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0u, PushBytes, PushData);
    }
    vkCmdDispatch(CmdBuffer, GroupCountX, GroupCountY, GroupCountZ);

    if (AppendPostBarrier)
    {
        VkMemoryBarrier ComputeToShaderBarrier {};
        ComputeToShaderBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        ComputeToShaderBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        ComputeToShaderBarrier.dstAccessMask =
            VK_ACCESS_SHADER_READ_BIT |
            VK_ACCESS_SHADER_WRITE_BIT |
            VK_ACCESS_TRANSFER_READ_BIT |
            VK_ACCESS_INDIRECT_COMMAND_READ_BIT;

        vkCmdPipelineBarrier(
            CmdBuffer,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                VK_PIPELINE_STAGE_TRANSFER_BIT |
                VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
            0u,
            1u,
            &ComputeToShaderBarrier,
            0u,
            nullptr,
            0u,
            nullptr);
    }

    return true;
}

bool ComputeDispatchEncoder::EncodeComputeDispatchIndirect(
    VkCommandBuffer                        CmdBuffer,
    uint32_t                               ProgramHandle,
    std::span<const ComputeSlotDescriptor> Slots,
    VkBuffer                               IndirectBufferHandle,
    uint64_t                               IndirectOffsetBytes,
    const void*                            PushData,
    uint32_t                               PushBytes,
    bool                                   AppendPostBarrier)
{
    if (DeviceInterchange == nullptr ||
        ProgramHandle >= Programs.size() ||
        IndirectBufferHandle == VK_NULL_HANDLE)
    {
        return false;
    }

    VkDevice DeviceHandle = DeviceInterchange->AccessDevice();
    const RegisteredComputeProgram& Prog = Programs[ProgramHandle];

    VkDescriptorSetAllocateInfo AllocSpec {};
    AllocSpec.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    AllocSpec.descriptorSetCount = 1u;
    AllocSpec.pSetLayouts        = &Prog.SlotLayout;

    auto& ActiveAllocators = DescriptorRingAllocators[ActiveDescriptorRingSlot];
    VkDescriptorSet DescSet = VK_NULL_HANDLE;
    for (VkDescriptorPool Allocator : ActiveAllocators)
    {
        AllocSpec.descriptorPool = Allocator;
        const VkResult AllocStatus = vkAllocateDescriptorSets(DeviceHandle, &AllocSpec, &DescSet);
        if (AllocStatus == VK_SUCCESS)
        {
            break;
        }
        if (AllocStatus != VK_ERROR_OUT_OF_POOL_MEMORY && AllocStatus != VK_ERROR_FRAGMENTED_POOL)
        {
            return false;
        }
    }
    if (DescSet == VK_NULL_HANDLE)
    {
        if (ActiveAllocators.size() >= 64u)
        {
            return false;
        }
        const bool EnableAccelDescriptors = DeviceInterchange->QueryHardwareRayQuerySupported();
        const std::array<VkDescriptorPoolSize, 7u> AllocatorSizes {{
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,             MaxDispatchesPerAllocator * 2u },
            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,             MaxDispatchesPerAllocator * 64u },
            { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,              MaxDispatchesPerAllocator * 8u },
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,     MaxDispatchesPerAllocator * 20u },
            { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,              MaxDispatchesPerAllocator * 12u },
            { VK_DESCRIPTOR_TYPE_SAMPLER,                    MaxDispatchesPerAllocator * 4u },
            { VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, MaxDispatchesPerAllocator * 2u },
        }};
        VkDescriptorPoolCreateInfo AllocatorSpecNew {};
        AllocatorSpecNew.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        AllocatorSpecNew.maxSets       = MaxDispatchesPerAllocator;
        AllocatorSpecNew.poolSizeCount = EnableAccelDescriptors ? 7u : 6u;
        AllocatorSpecNew.pPoolSizes    = AllocatorSizes.data();
        VkDescriptorPool NewAllocator = VK_NULL_HANDLE;
        if (vkCreateDescriptorPool(DeviceHandle, &AllocatorSpecNew, nullptr, &NewAllocator) != VK_SUCCESS)
        {
            return false;
        }
        AllocSpec.descriptorPool = NewAllocator;
        if (vkAllocateDescriptorSets(DeviceHandle, &AllocSpec, &DescSet) != VK_SUCCESS)
        {
            vkDestroyDescriptorPool(DeviceHandle, NewAllocator, nullptr);
            return false;
        }
        ActiveAllocators.push_back(NewAllocator);
    }

    constexpr std::size_t kInlineSlotCapacity = 64u;
    std::array<VkDescriptorBufferInfo,                       kInlineSlotCapacity> InlineBufSpecs {};
    std::array<VkDescriptorImageInfo,                        kInlineSlotCapacity> InlineImgSpecs {};
    std::array<VkWriteDescriptorSetAccelerationStructureKHR, kInlineSlotCapacity> InlineAsSpecs  {};
    std::array<VkWriteDescriptorSet,                         kInlineSlotCapacity> InlineWrites   {};
    std::vector<VkDescriptorBufferInfo>                       OverflowBufSpecs {};
    std::vector<VkDescriptorImageInfo>                        OverflowImgSpecs {};
    std::vector<VkWriteDescriptorSetAccelerationStructureKHR> OverflowAsSpecs  {};
    std::vector<VkWriteDescriptorSet>                         OverflowWrites   {};

    VkDescriptorBufferInfo*                       BufSpecs = InlineBufSpecs.data();
    VkDescriptorImageInfo*                        ImgSpecs = InlineImgSpecs.data();
    VkWriteDescriptorSetAccelerationStructureKHR* AsSpecs  = InlineAsSpecs.data();
    VkWriteDescriptorSet*                         Writes   = InlineWrites.data();
    if (Slots.size() > kInlineSlotCapacity)
    {
        OverflowBufSpecs.resize(Slots.size());
        OverflowImgSpecs.resize(Slots.size());
        OverflowAsSpecs.resize(Slots.size());
        OverflowWrites.resize(Slots.size());
        BufSpecs = OverflowBufSpecs.data();
        ImgSpecs = OverflowImgSpecs.data();
        AsSpecs  = OverflowAsSpecs.data();
        Writes   = OverflowWrites.data();
    }

    for (std::size_t Idx = 0u; Idx < Slots.size(); ++Idx)
    {
        Writes[Idx].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        Writes[Idx].dstSet          = DescSet;
        Writes[Idx].dstBinding      = Slots[Idx].SlotIndex;
        Writes[Idx].descriptorCount = 1u;
        Writes[Idx].descriptorType  = Slots[Idx].SlotCategory;

        if (Slots[Idx].SlotCategory == VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR)
        {
            AsSpecs[Idx].sType                      = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
            AsSpecs[Idx].accelerationStructureCount = 1u;
            AsSpecs[Idx].pAccelerationStructures    = &Slots[Idx].AccelerationStructureHandle;
            Writes[Idx].pNext                       = &AsSpecs[Idx];
        }
        else if (Slots[Idx].SlotCategory == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE ||
                 Slots[Idx].SlotCategory == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER ||
                 Slots[Idx].SlotCategory == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE ||
                 Slots[Idx].SlotCategory == VK_DESCRIPTOR_TYPE_SAMPLER)
        {
            if (Slots[Idx].ImageViewHandle == VK_NULL_HANDLE)
            {
                EnsureSlotPlaceholders();
            }
            ImgSpecs[Idx].sampler     = (Slots[Idx].SamplerHandle != VK_NULL_HANDLE)
                                            ? Slots[Idx].SamplerHandle
                                            : SlotPlaceholderSampler;
            ImgSpecs[Idx].imageView   = (Slots[Idx].ImageViewHandle != VK_NULL_HANDLE)
                                            ? Slots[Idx].ImageViewHandle
                                            : SlotPlaceholderImage.ViewHandle;
            // A substituted placeholder always advertises GENERAL, which is legal to read from both
            // sampled and storage descriptors and therefore never trips a layout mismatch.
            ImgSpecs[Idx].imageLayout = (Slots[Idx].ImageViewHandle != VK_NULL_HANDLE)
                                            ? Slots[Idx].ImageLayout
                                            : VK_IMAGE_LAYOUT_GENERAL;
            Writes[Idx].pImageInfo    = &ImgSpecs[Idx];
        }
        else
        {
            const VkBuffer SlotBuffer = ResolveSlotBuffer(Slots[Idx]);
            const bool     Substituted = (SlotBuffer != Slots[Idx].BufferHandle);
            BufSpecs[Idx].buffer    = SlotBuffer;
            BufSpecs[Idx].offset    = Substituted ? 0ull : Slots[Idx].OffsetBytes;
            BufSpecs[Idx].range     = Substituted ? VK_WHOLE_SIZE : Slots[Idx].ByteRange;
            Writes[Idx].pBufferInfo = &BufSpecs[Idx];
        }
    }

    vkUpdateDescriptorSets(DeviceHandle, static_cast<uint32_t>(Slots.size()), Writes, 0u, nullptr);

    vkCmdBindPipeline(CmdBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, Prog.ComputeProgram);
    vkCmdBindDescriptorSets(CmdBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, Prog.ProgramLayout, 0u, 1u, &DescSet, 0u, nullptr);
    if (PushData != nullptr && PushBytes > 0u)
    {
        vkCmdPushConstants(CmdBuffer, Prog.ProgramLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0u, PushBytes, PushData);
    }
    vkCmdDispatchIndirect(CmdBuffer, IndirectBufferHandle, IndirectOffsetBytes);

    if (AppendPostBarrier)
    {
        VkMemoryBarrier ComputeToShaderBarrier {};
        ComputeToShaderBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        ComputeToShaderBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        ComputeToShaderBarrier.dstAccessMask =
            VK_ACCESS_SHADER_READ_BIT |
            VK_ACCESS_SHADER_WRITE_BIT |
            VK_ACCESS_TRANSFER_READ_BIT;

        vkCmdPipelineBarrier(
            CmdBuffer,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                VK_PIPELINE_STAGE_TRANSFER_BIT,
            0u,
            1u,
            &ComputeToShaderBarrier,
            0u,
            nullptr,
            0u,
            nullptr);
    }

    return true;
}

DeviceBufferResource ComputeDispatchEncoder::AllocateHostWritableBuffer(
    uint64_t           ByteSize,
    VkBufferUsageFlags UsageMask) const
{
    if (DeviceInterchange == nullptr)
    {
        return {};
    }
    return DeviceInterchange->AllocateBuffer(
        ByteSize,
        UsageMask | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
}

DeviceBufferResource ComputeDispatchEncoder::AllocateDeviceLocalBuffer(
    uint64_t           ByteSize,
    VkBufferUsageFlags UsageMask) const
{
    if (DeviceInterchange == nullptr)
    {
        return {};
    }
    return DeviceInterchange->AllocateBuffer(
        ByteSize,
        UsageMask | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
}

DeviceBufferResource ComputeDispatchEncoder::AllocateReadbackStagingBuffer(
    uint64_t           ByteSize,
    VkBufferUsageFlags UsageMask) const
{
    if (DeviceInterchange == nullptr)
    {
        return {};
    }
    return DeviceInterchange->AllocateBuffer(
        ByteSize,
        UsageMask | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
}

DeviceBufferResource ComputeDispatchEncoder::AllocateUploadStagingBuffer(uint64_t ByteSize) const
{
    if (DeviceInterchange == nullptr)
    {
        return {};
    }
    return DeviceInterchange->AllocateBuffer(
        ByteSize,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
}

} // namespace Frontier::GeometricRaster
