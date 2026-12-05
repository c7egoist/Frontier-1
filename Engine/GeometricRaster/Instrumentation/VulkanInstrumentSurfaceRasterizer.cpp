/*============================================================================================================================================
                                            VULKANINSTRUMENTSURFACERASTERIZER.CPP
============================================================================================================================================*/
// 🧩 Native Vulkan 1.2+ GPU rasterizer executing InstrumentPrimitiveRasterization.slang directly into the Cockpit Display Atlas

#include "Engine/GeometricRaster/Instrumentation/VulkanInstrumentSurfaceRasterizer.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace Frontier::GeometricRaster::Instrumentation
{

namespace
{

[[nodiscard]] uint64_t HashByteSpanFnv1a(std::span<const uint8_t> Bytes) noexcept
{
    uint64_t H = 14695981039346656037ull;
    const std::size_t Step = (Bytes.size() > 8192u) ? (Bytes.size() / 2048u) : 1u;
    for (std::size_t I = 0u; I < Bytes.size(); I += Step)
    {
        H = (H ^ static_cast<uint64_t>(Bytes[I])) * 1099511628211ull;
    }
    H = (H ^ static_cast<uint64_t>(Bytes.size())) * 1099511628211ull;
    return H;
}

[[nodiscard]] uint64_t AlignUp16(uint64_t Value) noexcept
{
    return (Value + 15ull) & ~15ull;
}

void RecordImageLayoutBarrier(
    VkCommandBuffer      Cmd,
    VkImage              Image,
    VkImageLayout        OldLayout,
    VkImageLayout        NewLayout,
    VkAccessFlags        SrcAccess,
    VkAccessFlags        DstAccess,
    VkPipelineStageFlags SrcStage,
    VkPipelineStageFlags DstStage) noexcept
{
    VkImageMemoryBarrier Barrier {};
    Barrier.sType                           = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    Barrier.srcAccessMask                   = SrcAccess;
    Barrier.dstAccessMask                   = DstAccess;
    Barrier.oldLayout                       = OldLayout;
    Barrier.newLayout                       = NewLayout;
    Barrier.srcQueueFamilyIndex             = VK_QUEUE_FAMILY_IGNORED;
    Barrier.dstQueueFamilyIndex             = VK_QUEUE_FAMILY_IGNORED;
    Barrier.image                           = Image;
    Barrier.subresourceRange.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
    Barrier.subresourceRange.baseMipLevel   = 0u;
    Barrier.subresourceRange.levelCount     = 1u;
    Barrier.subresourceRange.baseArrayLayer = 0u;
    Barrier.subresourceRange.layerCount     = 1u;
    vkCmdPipelineBarrier(Cmd, SrcStage, DstStage, 0u, 0u, nullptr, 0u, nullptr, 1u, &Barrier);
}

} // namespace

VulkanInstrumentSurfaceRasterizer::~VulkanInstrumentSurfaceRasterizer()
{
    Teardown();
}

bool VulkanInstrumentSurfaceRasterizer::Initialize(
    VulkanInterchange*           Device,
    const std::filesystem::path& CompiledShaderDirectory)
{
    Teardown();
    if (Device == nullptr || !Device->Ready())
    {
        return false;
    }

    const std::filesystem::path VertPath = CompiledShaderDirectory / "InstrumentPrimitiveRasterization.vert.spv";
    const std::filesystem::path FragPath = CompiledShaderDirectory / "InstrumentPrimitiveRasterization.frag.spv";
    std::error_code Ec {};
    if (!std::filesystem::exists(VertPath, Ec) || !std::filesystem::exists(FragPath, Ec))
    {
        return false;
    }

    BoundDevice        = Device;
    VkDevice VkDev     = BoundDevice->AccessDevice();

    // 1. Linear clamp sampler shared by TypefaceDistanceSheet, WaveformRingTexture, and AuxiliaryCameraTexture
    VkSamplerCreateInfo SamplerSpec {};
    SamplerSpec.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    SamplerSpec.magFilter    = VK_FILTER_LINEAR;
    SamplerSpec.minFilter    = VK_FILTER_LINEAR;
    SamplerSpec.mipmapMode   = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    SamplerSpec.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    SamplerSpec.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    SamplerSpec.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    SamplerSpec.maxLod       = 0.0f;
    if (vkCreateSampler(VkDev, &SamplerSpec, nullptr, &LinearClampSampler) != VK_SUCCESS)
    {
        Teardown();
        return false;
    }

    // 2. Descriptor set layout matching InstrumentPrimitiveRasterization.slang bindings 0..4
    std::array<VkDescriptorSetLayoutBinding, 5u> Bindings {};
    Bindings[0].binding         = 0u;
    Bindings[0].descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    Bindings[0].descriptorCount = 1u;
    Bindings[0].stageFlags      = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    Bindings[1].binding         = 1u;
    Bindings[1].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    Bindings[1].descriptorCount = 1u;
    Bindings[1].stageFlags      = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    for (uint32_t TexSlot = 2u; TexSlot <= 4u; ++TexSlot)
    {
        Bindings[TexSlot].binding         = TexSlot;
        Bindings[TexSlot].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        Bindings[TexSlot].descriptorCount = 1u;
        Bindings[TexSlot].stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT;
    }

    VkDescriptorSetLayoutCreateInfo SetLayoutSpec {};
    SetLayoutSpec.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    SetLayoutSpec.bindingCount = static_cast<uint32_t>(Bindings.size());
    SetLayoutSpec.pBindings    = Bindings.data();
    if (vkCreateDescriptorSetLayout(VkDev, &SetLayoutSpec, nullptr, &DescriptorSetLayout) != VK_SUCCESS)
    {
        Teardown();
        return false;
    }

    // 3. Descriptor pool & per-slot descriptor sets
    const std::array<VkDescriptorPoolSize, 3u> PoolSizes {{
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,         MaxDisplaySlots },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         MaxDisplaySlots },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MaxDisplaySlots * 3u },
    }};
    VkDescriptorPoolCreateInfo PoolSpec {};
    PoolSpec.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    PoolSpec.maxSets       = MaxDisplaySlots;
    PoolSpec.poolSizeCount = static_cast<uint32_t>(PoolSizes.size());
    PoolSpec.pPoolSizes    = PoolSizes.data();
    if (vkCreateDescriptorPool(VkDev, &PoolSpec, nullptr, &DescriptorPool) != VK_SUCCESS)
    {
        Teardown();
        return false;
    }

    std::array<VkDescriptorSetLayout, MaxDisplaySlots> SetLayouts {};
    SetLayouts.fill(DescriptorSetLayout);
    std::array<VkDescriptorSet, MaxDisplaySlots> AllocatedSets {};
    VkDescriptorSetAllocateInfo AllocSpec {};
    AllocSpec.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    AllocSpec.descriptorPool     = DescriptorPool;
    AllocSpec.descriptorSetCount = MaxDisplaySlots;
    AllocSpec.pSetLayouts        = SetLayouts.data();
    if (vkAllocateDescriptorSets(VkDev, &AllocSpec, AllocatedSets.data()) != VK_SUCCESS)
    {
        Teardown();
        return false;
    }
    for (uint32_t S = 0u; S < MaxDisplaySlots; ++S)
    {
        Slots[S].DescriptorSet = AllocatedSets[S];
    }

    // 4. Pipeline layout
    VkPipelineLayoutCreateInfo PipeLayoutSpec {};
    PipeLayoutSpec.sType          = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    PipeLayoutSpec.setLayoutCount = 1u;
    PipeLayoutSpec.pSetLayouts    = &DescriptorSetLayout;
    if (vkCreatePipelineLayout(VkDev, &PipeLayoutSpec, nullptr, &PipelineLayout) != VK_SUCCESS)
    {
        Teardown();
        return false;
    }

    // 5. Render pass (single RGBA8 UNORM color attachment transitioning directly to TRANSFER_SRC_OPTIMAL)
    VkAttachmentDescription ColorAtt {};
    ColorAtt.format         = VK_FORMAT_R8G8B8A8_UNORM;
    ColorAtt.samples        = VK_SAMPLE_COUNT_1_BIT;
    ColorAtt.loadOp         = VK_ATTACHMENT_LOAD_OP_CLEAR;
    ColorAtt.storeOp        = VK_ATTACHMENT_STORE_OP_STORE;
    ColorAtt.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    ColorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    ColorAtt.initialLayout  = VK_IMAGE_LAYOUT_UNDEFINED;
    ColorAtt.finalLayout    = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

    VkAttachmentReference ColorRef { 0u, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };

    VkSubpassDescription Subpass {};
    Subpass.pipelineBindPoint    = VK_PIPELINE_BIND_POINT_GRAPHICS;
    Subpass.colorAttachmentCount = 1u;
    Subpass.pColorAttachments    = &ColorRef;

    std::array<VkSubpassDependency, 2u> Deps {};
    Deps[0].srcSubpass    = VK_SUBPASS_EXTERNAL;
    Deps[0].dstSubpass    = 0u;
    Deps[0].srcStageMask  = VK_PIPELINE_STAGE_TRANSFER_BIT;
    Deps[0].dstStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    Deps[0].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    Deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    Deps[1].srcSubpass    = 0u;
    Deps[1].dstSubpass    = VK_SUBPASS_EXTERNAL;
    Deps[1].srcStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    Deps[1].dstStageMask  = VK_PIPELINE_STAGE_TRANSFER_BIT;
    Deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    Deps[1].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

    VkRenderPassCreateInfo RpSpec {};
    RpSpec.sType           = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    RpSpec.attachmentCount = 1u;
    RpSpec.pAttachments    = &ColorAtt;
    RpSpec.subpassCount    = 1u;
    RpSpec.pSubpasses      = &Subpass;
    RpSpec.dependencyCount = static_cast<uint32_t>(Deps.size());
    RpSpec.pDependencies   = Deps.data();
    if (vkCreateRenderPass(VkDev, &RpSpec, nullptr, &RenderPass) != VK_SUCCESS)
    {
        Teardown();
        return false;
    }

    // 6. Load compiled Slang SPIR-V shaders & create instanced triangle-strip SDF/MSDF graphics pipeline
    VkShaderModule VertModule = BoundDevice->LoadShaderBinary(VertPath);
    VkShaderModule FragModule = BoundDevice->LoadShaderBinary(FragPath);
    if (VertModule == VK_NULL_HANDLE || FragModule == VK_NULL_HANDLE)
    {
        if (VertModule != VK_NULL_HANDLE) vkDestroyShaderModule(VkDev, VertModule, nullptr);
        if (FragModule != VK_NULL_HANDLE) vkDestroyShaderModule(VkDev, FragModule, nullptr);
        Teardown();
        return false;
    }

    std::array<VkPipelineShaderStageCreateInfo, 2u> Stages {};
    Stages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    Stages[0].stage  = VK_SHADER_STAGE_VERTEX_BIT;
    Stages[0].module = VertModule;
    Stages[0].pName  = "VertexEntry";

    Stages[1].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    Stages[1].stage  = VK_SHADER_STAGE_FRAGMENT_BIT;
    Stages[1].module = FragModule;
    Stages[1].pName  = "FragmentEntry";

    VkPipelineVertexInputStateCreateInfo VertIn {};
    VertIn.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo InputAsm {};
    InputAsm.sType    = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    InputAsm.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;

    VkPipelineViewportStateCreateInfo ViewportState {};
    ViewportState.sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    ViewportState.viewportCount = 1u;
    ViewportState.scissorCount  = 1u;

    VkPipelineRasterizationStateCreateInfo RasterState {};
    RasterState.sType       = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    RasterState.polygonMode = VK_POLYGON_MODE_FILL;
    RasterState.cullMode    = VK_CULL_MODE_NONE;
    RasterState.frontFace   = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    RasterState.lineWidth   = 1.0f;

    VkPipelineMultisampleStateCreateInfo MsaaState {};
    MsaaState.sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    MsaaState.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState BlendAtt {};
    BlendAtt.colorWriteMask      = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    BlendAtt.blendEnable         = VK_TRUE;
    BlendAtt.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    BlendAtt.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    BlendAtt.colorBlendOp        = VK_BLEND_OP_ADD;
    BlendAtt.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    BlendAtt.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    BlendAtt.alphaBlendOp        = VK_BLEND_OP_ADD;

    VkPipelineColorBlendStateCreateInfo BlendState {};
    BlendState.sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    BlendState.attachmentCount = 1u;
    BlendState.pAttachments    = &BlendAtt;

    const std::array<VkDynamicState, 2u> DynStates { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo DynState {};
    DynState.sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    DynState.dynamicStateCount = static_cast<uint32_t>(DynStates.size());
    DynState.pDynamicStates    = DynStates.data();

    VkGraphicsPipelineCreateInfo PipeSpec {};
    PipeSpec.sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    PipeSpec.stageCount          = static_cast<uint32_t>(Stages.size());
    PipeSpec.pStages             = Stages.data();
    PipeSpec.pVertexInputState   = &VertIn;
    PipeSpec.pInputAssemblyState = &InputAsm;
    PipeSpec.pViewportState      = &ViewportState;
    PipeSpec.pRasterizationState = &RasterState;
    PipeSpec.pMultisampleState   = &MsaaState;
    PipeSpec.pColorBlendState    = &BlendState;
    PipeSpec.pDynamicState       = &DynState;
    PipeSpec.layout              = PipelineLayout;
    PipeSpec.renderPass          = RenderPass;

    const VkResult PipeRes = vkCreateGraphicsPipelines(
        VkDev,
        BoundDevice->AccessSharedPipelineCache(),
        1u,
        &PipeSpec,
        nullptr,
        &GraphicsPipeline);

    vkDestroyShaderModule(VkDev, VertModule, nullptr);
    vkDestroyShaderModule(VkDev, FragModule, nullptr);

    if (PipeRes != VK_SUCCESS)
    {
        Teardown();
        return false;
    }

    return true;
}

void VulkanInstrumentSurfaceRasterizer::Teardown() noexcept
{
    if (BoundDevice != nullptr && BoundDevice->Ready())
    {
        BoundDevice->WaitQueueIdleSafe();
        VkDevice VkDev = BoundDevice->AccessDevice();

        for (SlotResources& Slot : Slots)
        {
            if (Slot.TargetFramebuffer != VK_NULL_HANDLE)
            {
                vkDestroyFramebuffer(VkDev, Slot.TargetFramebuffer, nullptr);
                Slot.TargetFramebuffer = VK_NULL_HANDLE;
            }
            BoundDevice->ReleaseImage2D(Slot.TargetImage);
            BoundDevice->ReleaseImage2D(Slot.WaveformImage);
            BoundDevice->ReleaseImage2D(Slot.AuxCameraImage);
            BoundDevice->ReleaseBuffer(Slot.UniformBuffer);
            BoundDevice->ReleaseBuffer(Slot.PrimitiveBuffer);
            BoundDevice->ReleaseBuffer(Slot.TextureStaging);
            Slot.DescriptorSet    = VK_NULL_HANDLE;
            Slot.LastWaveformHash = 0ull;
            Slot.LastAuxHash      = 0ull;
            Slot.WaveformBound    = false;
            Slot.AuxBound         = false;
        }

        BoundDevice->ReleaseImage2D(TypefaceImage);
        BoundDevice->ReleaseBuffer(TypefaceStaging);
        CachedTypefaceHash   = 0ull;
        CachedTypefaceWidth  = 0u;
        CachedTypefaceHeight = 0u;

        if (GraphicsPipeline != VK_NULL_HANDLE)
        {
            vkDestroyPipeline(VkDev, GraphicsPipeline, nullptr);
            GraphicsPipeline = VK_NULL_HANDLE;
        }
        if (RenderPass != VK_NULL_HANDLE)
        {
            vkDestroyRenderPass(VkDev, RenderPass, nullptr);
            RenderPass = VK_NULL_HANDLE;
        }
        if (PipelineLayout != VK_NULL_HANDLE)
        {
            vkDestroyPipelineLayout(VkDev, PipelineLayout, nullptr);
            PipelineLayout = VK_NULL_HANDLE;
        }
        if (DescriptorPool != VK_NULL_HANDLE)
        {
            vkDestroyDescriptorPool(VkDev, DescriptorPool, nullptr);
            DescriptorPool = VK_NULL_HANDLE;
        }
        if (DescriptorSetLayout != VK_NULL_HANDLE)
        {
            vkDestroyDescriptorSetLayout(VkDev, DescriptorSetLayout, nullptr);
            DescriptorSetLayout = VK_NULL_HANDLE;
        }
        if (LinearClampSampler != VK_NULL_HANDLE)
        {
            vkDestroySampler(VkDev, LinearClampSampler, nullptr);
            LinearClampSampler = VK_NULL_HANDLE;
        }
    }
    BoundDevice = nullptr;
}

bool VulkanInstrumentSurfaceRasterizer::EnsureSlotTarget(SlotResources& Slot, uint32_t WidthPx, uint32_t HeightPx)
{
    if (Slot.TargetImage.ImageHandle != VK_NULL_HANDLE &&
        Slot.TargetFramebuffer != VK_NULL_HANDLE &&
        Slot.TargetImage.WidthPx == WidthPx &&
        Slot.TargetImage.HeightPx == HeightPx)
    {
        return true;
    }

    BoundDevice->WaitQueueIdleSafe();
    VkDevice VkDev = BoundDevice->AccessDevice();
    if (Slot.TargetFramebuffer != VK_NULL_HANDLE)
    {
        vkDestroyFramebuffer(VkDev, Slot.TargetFramebuffer, nullptr);
        Slot.TargetFramebuffer = VK_NULL_HANDLE;
    }
    BoundDevice->ReleaseImage2D(Slot.TargetImage);

    Slot.TargetImage = BoundDevice->AllocateImage2D(
        WidthPx,
        HeightPx,
        VK_FORMAT_R8G8B8A8_UNORM,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT);
    if (Slot.TargetImage.ImageHandle == VK_NULL_HANDLE || Slot.TargetImage.ViewHandle == VK_NULL_HANDLE)
    {
        return false;
    }

    VkFramebufferCreateInfo FbSpec {};
    FbSpec.sType           = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    FbSpec.renderPass      = RenderPass;
    FbSpec.attachmentCount = 1u;
    FbSpec.pAttachments    = &Slot.TargetImage.ViewHandle;
    FbSpec.width           = WidthPx;
    FbSpec.height          = HeightPx;
    FbSpec.layers          = 1u;
    return vkCreateFramebuffer(VkDev, &FbSpec, nullptr, &Slot.TargetFramebuffer) == VK_SUCCESS;
}

bool VulkanInstrumentSurfaceRasterizer::EnsureHostBuffer(
    DeviceBufferResource& Buffer,
    uint64_t              MinimumBytes,
    VkBufferUsageFlags    UsageMask)
{
    const uint64_t SafeBytes = std::max<uint64_t>(64ull, MinimumBytes);
    if (Buffer.BufferHandle != VK_NULL_HANDLE && Buffer.ByteCapacity >= SafeBytes && Buffer.HostAddress != nullptr)
    {
        return true;
    }
    if (Buffer.BufferHandle != VK_NULL_HANDLE)
    {
        BoundDevice->WaitQueueIdleSafe();
        BoundDevice->ReleaseBuffer(Buffer);
    }
    const uint64_t PaddedBytes = std::max<uint64_t>(SafeBytes, (SafeBytes * 5ull) / 4ull);
    Buffer = BoundDevice->AllocateBuffer(
        PaddedBytes,
        UsageMask,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    return Buffer.BufferHandle != VK_NULL_HANDLE && Buffer.HostAddress != nullptr;
}

bool VulkanInstrumentSurfaceRasterizer::UploadRgba8Image(
    VkCommandBuffer          Cmd,
    DeviceImageResource&     Image,
    DeviceBufferResource&    StagingBuffer,
    uint64_t                 StagingOffsetBytes,
    std::span<const uint8_t> RgbaBytes,
    uint32_t                 WidthPx,
    uint32_t                 HeightPx)
{
    const uint64_t RequiredBytes = static_cast<uint64_t>(WidthPx) * HeightPx * 4ull;
    if (RgbaBytes.size() < RequiredBytes || StagingBuffer.HostAddress == nullptr)
    {
        return false;
    }
    if (Image.ImageHandle == VK_NULL_HANDLE || Image.WidthPx != WidthPx || Image.HeightPx != HeightPx)
    {
        BoundDevice->ReleaseImage2D(Image);
        Image = BoundDevice->AllocateImage2D(
            WidthPx,
            HeightPx,
            VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT);
        if (Image.ImageHandle == VK_NULL_HANDLE || Image.ViewHandle == VK_NULL_HANDLE)
        {
            return false;
        }
    }

    std::memcpy(
        static_cast<uint8_t*>(StagingBuffer.HostAddress) + StagingOffsetBytes,
        RgbaBytes.data(),
        static_cast<std::size_t>(RequiredBytes));

    RecordImageLayoutBarrier(
        Cmd,
        Image.ImageHandle,
        VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        0u,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT);

    VkBufferImageCopy Copy {};
    Copy.bufferOffset                    = StagingOffsetBytes;
    Copy.imageSubresource.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
    Copy.imageSubresource.mipLevel       = 0u;
    Copy.imageSubresource.baseArrayLayer = 0u;
    Copy.imageSubresource.layerCount     = 1u;
    Copy.imageExtent                     = { WidthPx, HeightPx, 1u };
    vkCmdCopyBufferToImage(Cmd, StagingBuffer.BufferHandle, Image.ImageHandle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &Copy);

    RecordImageLayoutBarrier(
        Cmd,
        Image.ImageHandle,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_ACCESS_SHADER_READ_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

    return true;
}

void VulkanInstrumentSurfaceRasterizer::UpdateSlotDescriptorSet(SlotResources& Slot)
{
    VkDescriptorBufferInfo UniformInfo { Slot.UniformBuffer.BufferHandle, 0ull, sizeof(GpuSurfaceUniformBlock) };
    VkDescriptorBufferInfo PrimInfo    { Slot.PrimitiveBuffer.BufferHandle, 0ull, VK_WHOLE_SIZE };
    VkDescriptorImageInfo  TypefaceInfo { LinearClampSampler, TypefaceImage.ViewHandle, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo  WaveInfo     { LinearClampSampler, Slot.WaveformImage.ViewHandle, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo  AuxInfo      { LinearClampSampler, Slot.AuxCameraImage.ViewHandle, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };

    std::array<VkWriteDescriptorSet, 5u> Writes {};
    Writes[0].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    Writes[0].dstSet          = Slot.DescriptorSet;
    Writes[0].dstBinding      = 0u;
    Writes[0].descriptorCount = 1u;
    Writes[0].descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    Writes[0].pBufferInfo     = &UniformInfo;

    Writes[1].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    Writes[1].dstSet          = Slot.DescriptorSet;
    Writes[1].dstBinding      = 1u;
    Writes[1].descriptorCount = 1u;
    Writes[1].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    Writes[1].pBufferInfo     = &PrimInfo;

    Writes[2].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    Writes[2].dstSet          = Slot.DescriptorSet;
    Writes[2].dstBinding      = 2u;
    Writes[2].descriptorCount = 1u;
    Writes[2].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    Writes[2].pImageInfo      = &TypefaceInfo;

    Writes[3].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    Writes[3].dstSet          = Slot.DescriptorSet;
    Writes[3].dstBinding      = 3u;
    Writes[3].descriptorCount = 1u;
    Writes[3].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    Writes[3].pImageInfo      = &WaveInfo;

    Writes[4].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    Writes[4].dstSet          = Slot.DescriptorSet;
    Writes[4].dstBinding      = 4u;
    Writes[4].descriptorCount = 1u;
    Writes[4].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    Writes[4].pImageInfo      = &AuxInfo;

    vkUpdateDescriptorSets(BoundDevice->AccessDevice(), static_cast<uint32_t>(Writes.size()), Writes.data(), 0u, nullptr);
}

bool VulkanInstrumentSurfaceRasterizer::RasterizeSlotToAtlasBuffer(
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
    VkBuffer                                                      DestinationAtlasBuffer,
    uint32_t                                                      AtlasTexelOffset)
{
    if (!QueryReady() || SlotIndex >= MaxDisplaySlots || DestinationAtlasBuffer == VK_NULL_HANDLE)
    {
        return false;
    }

    const uint32_t WidthPx  = PrimitiveBuffer.QueryWidthPx();
    const uint32_t HeightPx = PrimitiveBuffer.QueryHeightPx();
    if (WidthPx == 0u || HeightPx == 0u || !TypefaceSheet.QueryInitialized())
    {
        return false;
    }

    SlotResources& Slot = Slots[SlotIndex];
    if (!EnsureSlotTarget(Slot, WidthPx, HeightPx))
    {
        return false;
    }

    // Prepare uniform & primitive SSBO buffers
    if (!EnsureHostBuffer(Slot.UniformBuffer, sizeof(GpuSurfaceUniformBlock), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT))
    {
        return false;
    }

    const auto Entries = PrimitiveBuffer.InspectEntries();
    const uint32_t InstanceCount = static_cast<uint32_t>(Entries.size());
    const uint64_t PrimBytes = std::max<uint64_t>(
        sizeof(Components::Instrumentation::InstrumentPrimitiveEntry),
        static_cast<uint64_t>(Entries.size()) * sizeof(Components::Instrumentation::InstrumentPrimitiveEntry));
    if (!EnsureHostBuffer(Slot.PrimitiveBuffer, PrimBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT))
    {
        return false;
    }

    GpuSurfaceUniformBlock UniformData {};
    UniformData.SurfaceDimensions[0] = static_cast<float>(WidthPx);
    UniformData.SurfaceDimensions[1] = static_cast<float>(HeightPx);
    UniformData.SurfaceDimensions[2] = 1.0f / static_cast<float>(WidthPx);
    UniformData.SurfaceDimensions[3] = 1.0f / static_cast<float>(HeightPx);
    UniformData.TypefaceSheetMeta[0] = static_cast<float>(TypefaceSheet.QueryActiveSheetWidthPx());
    UniformData.TypefaceSheetMeta[1] = static_cast<float>(TypefaceSheet.QueryActiveSheetHeightPx());
    UniformData.TypefaceSheetMeta[2] = Components::Instrumentation::ProceduralTypefaceSheet::DistanceRangePx;
    UniformData.TypefaceSheetMeta[3] = ElapsedSeconds;
    std::memcpy(Slot.UniformBuffer.HostAddress, &UniformData, sizeof(UniformData));

    if (InstanceCount > 0u)
    {
        std::memcpy(
            Slot.PrimitiveBuffer.HostAddress,
            Entries.data(),
            static_cast<std::size_t>(Entries.size()) * sizeof(Components::Instrumentation::InstrumentPrimitiveEntry));
    }

    // Prepare fallback 1x1 black transparent RGBA8 pixel when waveform or aux feed is absent
    static constexpr std::array<uint8_t, 4u> FallbackPixel { 0u, 0u, 0u, 0u };
    const bool HasWaveform = (WaveformWidthPx > 0u && WaveformHeightPx > 0u &&
                              WaveformRgba8.size() >= static_cast<std::size_t>(WaveformWidthPx) * WaveformHeightPx * 4u);
    const std::span<const uint8_t> EffectiveWave = HasWaveform ? WaveformRgba8 : std::span<const uint8_t>(FallbackPixel);
    const uint32_t EffWaveW = HasWaveform ? WaveformWidthPx : 1u;
    const uint32_t EffWaveH = HasWaveform ? WaveformHeightPx : 1u;

    const bool HasAux = (AuxCameraWidthPx > 0u && AuxCameraHeightPx > 0u &&
                         AuxCameraRgba8.size() >= static_cast<std::size_t>(AuxCameraWidthPx) * AuxCameraHeightPx * 4u);
    const std::span<const uint8_t> EffectiveAux = HasAux ? AuxCameraRgba8 : std::span<const uint8_t>(FallbackPixel);
    const uint32_t EffAuxW = HasAux ? AuxCameraWidthPx : 1u;
    const uint32_t EffAuxH = HasAux ? AuxCameraHeightPx : 1u;

    const auto     TypefaceBytes = TypefaceSheet.InspectRgba8Texels();
    const uint32_t TfW           = TypefaceSheet.QueryActiveSheetWidthPx();
    const uint32_t TfH           = TypefaceSheet.QueryActiveSheetHeightPx();
    const uint64_t TfHash        = HashByteSpanFnv1a(TypefaceBytes);
    const bool     UploadTf      = (TypefaceImage.ImageHandle == VK_NULL_HANDLE) ||
                                   (TfHash != CachedTypefaceHash) ||
                                   (TfW != CachedTypefaceWidth) ||
                                   (TfH != CachedTypefaceHeight);

    const uint64_t WaveHash   = HashByteSpanFnv1a(EffectiveWave);
    const bool     UploadWave = !Slot.WaveformBound ||
                                (Slot.WaveformImage.ImageHandle == VK_NULL_HANDLE) ||
                                (Slot.WaveformImage.WidthPx != EffWaveW) ||
                                (Slot.WaveformImage.HeightPx != EffWaveH) ||
                                (WaveHash != Slot.LastWaveformHash);

    const uint64_t AuxHash   = HashByteSpanFnv1a(EffectiveAux);
    const bool     UploadAux = !Slot.AuxBound ||
                               (Slot.AuxCameraImage.ImageHandle == VK_NULL_HANDLE) ||
                               (Slot.AuxCameraImage.WidthPx != EffAuxW) ||
                               (Slot.AuxCameraImage.HeightPx != EffAuxH) ||
                               (AuxHash != Slot.LastAuxHash);

    // Wait idle only if an image needs to be destroyed & recreated at a new resolution
    const bool RecreatingAnyImage =
        (UploadTf && TypefaceImage.ImageHandle != VK_NULL_HANDLE && (TypefaceImage.WidthPx != TfW || TypefaceImage.HeightPx != TfH)) ||
        (UploadWave && Slot.WaveformImage.ImageHandle != VK_NULL_HANDLE && (Slot.WaveformImage.WidthPx != EffWaveW || Slot.WaveformImage.HeightPx != EffWaveH)) ||
        (UploadAux && Slot.AuxCameraImage.ImageHandle != VK_NULL_HANDLE && (Slot.AuxCameraImage.WidthPx != EffAuxW || Slot.AuxCameraImage.HeightPx != EffAuxH));
    if (RecreatingAnyImage)
    {
        BoundDevice->WaitQueueIdleSafe();
    }

    const uint64_t WaveBytes = static_cast<uint64_t>(EffWaveW) * EffWaveH * 4ull;
    const uint64_t AuxBytes  = static_cast<uint64_t>(EffAuxW) * EffAuxH * 4ull;
    const uint64_t AuxOff    = AlignUp16(WaveBytes);
    if (UploadWave || UploadAux)
    {
        if (!EnsureHostBuffer(Slot.TextureStaging, AuxOff + AuxBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT))
        {
            return false;
        }
    }
    if (UploadTf)
    {
        const uint64_t TfBytes = static_cast<uint64_t>(TfW) * TfH * 4ull;
        if (!EnsureHostBuffer(TypefaceStaging, TfBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT))
        {
            return false;
        }
    }

    VkCommandBuffer Cmd = BoundDevice->BeginSingleTimeCommands();
    if (Cmd == VK_NULL_HANDLE)
    {
        return false;
    }

    if (UploadTf)
    {
        if (!UploadRgba8Image(Cmd, TypefaceImage, TypefaceStaging, 0ull, TypefaceBytes, TfW, TfH))
        {
            vkEndCommandBuffer(Cmd);
            BoundDevice->FreeCommandBuffer(Cmd);
            return false;
        }
        CachedTypefaceHash   = TfHash;
        CachedTypefaceWidth  = TfW;
        CachedTypefaceHeight = TfH;
    }
    if (UploadWave)
    {
        if (!UploadRgba8Image(Cmd, Slot.WaveformImage, Slot.TextureStaging, 0ull, EffectiveWave, EffWaveW, EffWaveH))
        {
            vkEndCommandBuffer(Cmd);
            BoundDevice->FreeCommandBuffer(Cmd);
            return false;
        }
        Slot.LastWaveformHash = WaveHash;
        Slot.WaveformBound    = true;
    }
    if (UploadAux)
    {
        if (!UploadRgba8Image(Cmd, Slot.AuxCameraImage, Slot.TextureStaging, AuxOff, EffectiveAux, EffAuxW, EffAuxH))
        {
            vkEndCommandBuffer(Cmd);
            BoundDevice->FreeCommandBuffer(Cmd);
            return false;
        }
        Slot.LastAuxHash = AuxHash;
        Slot.AuxBound    = true;
    }

    // Update descriptors before rendering
    UpdateSlotDescriptorSet(Slot);

    // Begin render pass (clears target and transitions to TRANSFER_SRC_OPTIMAL on end)
    VkClearValue ClearVal {};
    ClearVal.color.float32[0] = ClearColor.Red;
    ClearVal.color.float32[1] = ClearColor.Green;
    ClearVal.color.float32[2] = ClearColor.Blue;
    ClearVal.color.float32[3] = ClearColor.Alpha;

    VkRenderPassBeginInfo RpBegin {};
    RpBegin.sType             = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    RpBegin.renderPass        = RenderPass;
    RpBegin.framebuffer       = Slot.TargetFramebuffer;
    RpBegin.renderArea.offset = { 0, 0 };
    RpBegin.renderArea.extent = { WidthPx, HeightPx };
    RpBegin.clearValueCount   = 1u;
    RpBegin.pClearValues      = &ClearVal;

    vkCmdBeginRenderPass(Cmd, &RpBegin, VK_SUBPASS_CONTENTS_INLINE);

    if (InstanceCount > 0u)
    {
        vkCmdBindPipeline(Cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, GraphicsPipeline);
        vkCmdBindDescriptorSets(Cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, PipelineLayout, 0u, 1u, &Slot.DescriptorSet, 0u, nullptr);

        VkViewport Viewport {};
        Viewport.x        = 0.0f;
        Viewport.y        = 0.0f;
        Viewport.width    = static_cast<float>(WidthPx);
        Viewport.height   = static_cast<float>(HeightPx);
        Viewport.minDepth = 0.0f;
        Viewport.maxDepth = 1.0f;
        vkCmdSetViewport(Cmd, 0u, 1u, &Viewport);

        VkRect2D Scissor { { 0, 0 }, { WidthPx, HeightPx } };
        vkCmdSetScissor(Cmd, 0u, 1u, &Scissor);

        vkCmdDraw(Cmd, 4u, InstanceCount, 0u, 0u);
    }

    vkCmdEndRenderPass(Cmd);

    // GPU-to-GPU copy straight into CockpitDisplayAtlasBuffer at AtlasTexelOffset * 4
    VkBufferImageCopy CopyToAtlas {};
    CopyToAtlas.bufferOffset                    = static_cast<VkDeviceSize>(AtlasTexelOffset) * sizeof(uint32_t);
    CopyToAtlas.imageSubresource.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
    CopyToAtlas.imageSubresource.mipLevel       = 0u;
    CopyToAtlas.imageSubresource.baseArrayLayer = 0u;
    CopyToAtlas.imageSubresource.layerCount     = 1u;
    CopyToAtlas.imageExtent                     = { WidthPx, HeightPx, 1u };
    vkCmdCopyImageToBuffer(
        Cmd,
        Slot.TargetImage.ImageHandle,
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        DestinationAtlasBuffer,
        1u,
        &CopyToAtlas);

    VkBufferMemoryBarrier AtlasBarrier {};
    AtlasBarrier.sType               = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    AtlasBarrier.srcAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT;
    AtlasBarrier.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT;
    AtlasBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    AtlasBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    AtlasBarrier.buffer              = DestinationAtlasBuffer;
    AtlasBarrier.offset              = static_cast<VkDeviceSize>(AtlasTexelOffset) * sizeof(uint32_t);
    AtlasBarrier.size                = static_cast<VkDeviceSize>(WidthPx) * HeightPx * sizeof(uint32_t);
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0u,
        0u,
        nullptr,
        1u,
        &AtlasBarrier,
        0u,
        nullptr);

    const uint64_t Tick = BoundDevice->DispatchCommandBufferAsync(Cmd);
    const bool Ok       = BoundDevice->AwaitTimelineTick(Tick);
    BoundDevice->FreeCommandBuffer(Cmd);
    return Ok;
}

} // namespace Frontier::GeometricRaster::Instrumentation
