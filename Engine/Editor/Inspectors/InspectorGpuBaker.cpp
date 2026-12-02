/*============================================================================================================================================
                                                         INSPECTORGPUBAKER.CPP
============================================================================================================================================*/
// 🧩 Implementation of pure-GPU Vulkan compute Inspector & Thumbnail baker (zero-copy GPU direct ImGui images + persistent buffers)

#include "Engine/Editor/Inspectors/InspectorGpuBaker.h"
#include "Engine/GeometricRaster/Atmosphere/LunarStarfieldSequence.h"
#include "Engine/GeometricRaster/Compute/ComputeDispatchEncoder.h"
#include "Engine/GeometricRaster/Rasterization/ImGuiOverlayRasterization.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace Frontier
{

namespace
{

constexpr uint32_t kMeshThumbRenderDimPx = 256u; // [px] - 2x supersampled hardware PBR raster target (box-filtered to 128x128)

struct alignas(16) MeshThumbPushConstantsStd140
{
    float CamOriginTanHalf[4]; // xyz = local camera origin,  w = tan(fovY * 0.5)
    float CamRightNearZ[4];    // xyz = camera right basis,   w = NearZ
    float CamUpFarZ[4];        // xyz = camera up basis,      w = FarZ
    float CamForwardMinZ[4];   // xyz = camera forward basis, w = mesh BoundsMin.z
    float SpanZMatCountPad[4]; // x = BoundsSpanZ, y = bitcast(MaterialCount), z = 0, w = 0
};
static_assert(sizeof(MeshThumbPushConstantsStd140) == 80u, "MeshThumbPushConstantsStd140 must be 80 bytes.");

struct alignas(16) InspectorPreviewUniformStd140
{
    uint32_t DimensionsAndMode[4];
    float    ParamA[4];
    float    ParamB[4];
    float    ColourA[4];
    float    ColourB[4];
};
static_assert(sizeof(InspectorPreviewUniformStd140) == 80u, "InspectorPreviewUniformStd140 must be 80 bytes.");

struct alignas(16) ThumbnailSpecimenUniformStd140
{
    uint32_t DimCategoryMode[4];
    float    BaseTintAlpha[4];
    float    SurfaceParams[4];
};
static_assert(sizeof(ThumbnailSpecimenUniformStd140) == 48u, "ThumbnailSpecimenUniformStd140 must be 48 bytes.");

struct DirectGpuSurfaceEntry
{
    GeometricRaster::DeviceImageResource Image {};
    uint32_t                             WidthPx    = 0u;
    uint32_t                             HeightPx   = 0u;
    uint64_t                             Generation = 0ull;
    bool                                 InitializedLayout = false;
};

struct InspectorGpuBakerState
{
    std::mutex                                          Mutex {};
    GeometricRaster::VulkanInterchange*                 Device    = nullptr;
    GeometricRaster::ImGuiOverlayRasterization*         Presenter = nullptr;
    GeometricRaster::ComputeDispatchEncoder             Encoder {};
    uint32_t                                            ProgramHandle          = UINT32_MAX;
    uint32_t                                            ThumbnailProgramHandle = UINT32_MAX;
    GeometricRaster::DeviceBufferResource               UniformBuffer {};
    GeometricRaster::DeviceBufferResource               ThumbnailUniformBuffer {};
    GeometricRaster::DeviceBufferResource               OutputBuffer {};
    uint64_t                                            OutputCapacityBytes = 0ull;
    GeometricRaster::DeviceBufferResource               DeviceDirectScratchBuffer {};
    uint64_t                                            DeviceDirectScratchCapacity = 0ull;
    GeometricRaster::DeviceBufferResource               LunarAtlasBuffer {};
    uint64_t                                            LunarAtlasBytes = 0ull;
    uint64_t                                            LastDirectTimelineSignal = 0ull;
    VkCommandBuffer                                     LastDirectCmdBuffer      = VK_NULL_HANDLE;
    std::unordered_map<uint64_t, DirectGpuSurfaceEntry> DirectSurfaces {};

    // Pure-GPU hardware Vulkan PBR Mesh Screenshot Photographer (256x256 2x SSAA -> 128x128 Outliner icon)
    VkRenderPass                                        MeshThumbRenderPass      = VK_NULL_HANDLE;
    VkDescriptorSetLayout                               MeshThumbDescLayout      = VK_NULL_HANDLE;
    VkDescriptorPool                                    MeshThumbDescPool        = VK_NULL_HANDLE;
    VkDescriptorSet                                     MeshThumbDescSet         = VK_NULL_HANDLE;
    VkPipelineLayout                                    MeshThumbPipelineLayout  = VK_NULL_HANDLE;
    VkPipeline                                          MeshThumbBackdropPipe    = VK_NULL_HANDLE;
    VkPipeline                                          MeshThumbMeshPipe        = VK_NULL_HANDLE;
    GeometricRaster::DeviceImageResource                MeshThumbColorImg        {};
    GeometricRaster::DeviceImageResource                MeshThumbDepthImg        {};
    VkFramebuffer                                       MeshThumbFramebuffer     = VK_NULL_HANDLE;
    GeometricRaster::DeviceBufferResource               MeshThumbVertexBuf       {};
    uint64_t                                            MeshThumbVertexCapBytes  = 0ull;
    GeometricRaster::DeviceBufferResource               MeshThumbMaterialBuf     {};
    uint64_t                                            MeshThumbMaterialCapBytes= 0ull;
    GeometricRaster::DeviceBufferResource               MeshThumbReadbackBuf     {};

    std::atomic<uint64_t>                               GpuBakeCount { 0ull };
    std::atomic<uint64_t>                               DirectGpuBakeCount { 0ull };
    std::atomic<uint64_t>                               ThumbnailGpuBakeCount { 0ull };
    std::atomic<uint64_t>                               CpuFallbackCount { 0ull };
    std::atomic<uint32_t>                               LastGpuBakeMicros { 0u };
};

InspectorGpuBakerState& AccessState() noexcept
{
    static InspectorGpuBakerState State {};
    return State;
}

void WaitPendingDirectBakeLocked(InspectorGpuBakerState& S) noexcept
{
    if (S.LastDirectCmdBuffer != VK_NULL_HANDLE && S.Device != nullptr && S.Device->Ready())
    {
        if (S.LastDirectTimelineSignal != 0ull)
        {
            (void)S.Device->AwaitTimelineTick(S.LastDirectTimelineSignal, 60000000000ull);
        }
        S.Device->FreeCommandBuffer(S.LastDirectCmdBuffer);
    }
    S.LastDirectCmdBuffer      = VK_NULL_HANDLE;
    S.LastDirectTimelineSignal = 0ull;
}

void ReleaseMeshThumbResourcesLocked(InspectorGpuBakerState& S) noexcept
{
    if (S.Device != nullptr && S.Device->Ready())
    {
        VkDevice Dev = S.Device->AccessDevice();
        if (S.MeshThumbFramebuffer != VK_NULL_HANDLE)    vkDestroyFramebuffer(Dev, S.MeshThumbFramebuffer, nullptr);
        if (S.MeshThumbMeshPipe != VK_NULL_HANDLE)       vkDestroyPipeline(Dev, S.MeshThumbMeshPipe, nullptr);
        if (S.MeshThumbBackdropPipe != VK_NULL_HANDLE)   vkDestroyPipeline(Dev, S.MeshThumbBackdropPipe, nullptr);
        if (S.MeshThumbPipelineLayout != VK_NULL_HANDLE) vkDestroyPipelineLayout(Dev, S.MeshThumbPipelineLayout, nullptr);
        if (S.MeshThumbDescPool != VK_NULL_HANDLE)       vkDestroyDescriptorPool(Dev, S.MeshThumbDescPool, nullptr);
        if (S.MeshThumbDescLayout != VK_NULL_HANDLE)     vkDestroyDescriptorSetLayout(Dev, S.MeshThumbDescLayout, nullptr);
        if (S.MeshThumbRenderPass != VK_NULL_HANDLE)     vkDestroyRenderPass(Dev, S.MeshThumbRenderPass, nullptr);
        S.Device->ReleaseImage2D(S.MeshThumbColorImg);
        S.Device->ReleaseImage2D(S.MeshThumbDepthImg);
        S.Device->ReleaseBuffer(S.MeshThumbVertexBuf);
        S.Device->ReleaseBuffer(S.MeshThumbMaterialBuf);
        S.Device->ReleaseBuffer(S.MeshThumbReadbackBuf);
    }
    S.MeshThumbFramebuffer      = VK_NULL_HANDLE;
    S.MeshThumbMeshPipe         = VK_NULL_HANDLE;
    S.MeshThumbBackdropPipe     = VK_NULL_HANDLE;
    S.MeshThumbPipelineLayout   = VK_NULL_HANDLE;
    S.MeshThumbDescPool         = VK_NULL_HANDLE;
    S.MeshThumbDescSet          = VK_NULL_HANDLE;
    S.MeshThumbDescLayout       = VK_NULL_HANDLE;
    S.MeshThumbRenderPass       = VK_NULL_HANDLE;
    S.MeshThumbColorImg         = {};
    S.MeshThumbDepthImg         = {};
    S.MeshThumbVertexBuf        = {};
    S.MeshThumbVertexCapBytes   = 0ull;
    S.MeshThumbMaterialBuf      = {};
    S.MeshThumbMaterialCapBytes = 0ull;
    S.MeshThumbReadbackBuf      = {};
}

bool InitializeMeshThumbPipelineLocked(InspectorGpuBakerState& S, const std::filesystem::path& ShaderDirectory)
{
    if (S.Device == nullptr || !S.Device->Ready())
    {
        return false;
    }
    const std::filesystem::path BgVertPath   = ShaderDirectory / "MeshThumbnailPbrBackdrop.vert.spv";
    const std::filesystem::path BgFragPath   = ShaderDirectory / "MeshThumbnailPbrBackdrop.frag.spv";
    const std::filesystem::path MeshVertPath = ShaderDirectory / "MeshThumbnailPbrMesh.vert.spv";
    const std::filesystem::path MeshFragPath = ShaderDirectory / "MeshThumbnailPbrMesh.frag.spv";
    if (!std::filesystem::exists(BgVertPath) || !std::filesystem::exists(BgFragPath) ||
        !std::filesystem::exists(MeshVertPath) || !std::filesystem::exists(MeshFragPath))
    {
        return false;
    }

    VkDevice Dev = S.Device->AccessDevice();
    VkShaderModule BgVert   = S.Device->LoadShaderBinary(BgVertPath);
    VkShaderModule BgFrag   = S.Device->LoadShaderBinary(BgFragPath);
    VkShaderModule MeshVert = S.Device->LoadShaderBinary(MeshVertPath);
    VkShaderModule MeshFrag = S.Device->LoadShaderBinary(MeshFragPath);
    auto CleanupMods = [&]() {
        if (BgVert != VK_NULL_HANDLE)   vkDestroyShaderModule(Dev, BgVert, nullptr);
        if (BgFrag != VK_NULL_HANDLE)   vkDestroyShaderModule(Dev, BgFrag, nullptr);
        if (MeshVert != VK_NULL_HANDLE) vkDestroyShaderModule(Dev, MeshVert, nullptr);
        if (MeshFrag != VK_NULL_HANDLE) vkDestroyShaderModule(Dev, MeshFrag, nullptr);
    };
    if (BgVert == VK_NULL_HANDLE || BgFrag == VK_NULL_HANDLE ||
        MeshVert == VK_NULL_HANDLE || MeshFrag == VK_NULL_HANDLE)
    {
        CleanupMods();
        return false;
    }

    // 1. RenderPass: R8G8B8A8_UNORM color (final TRANSFER_SRC_OPTIMAL for readback) + D32_SFLOAT depth
    VkAttachmentDescription ColorAtt {};
    ColorAtt.format         = VK_FORMAT_R8G8B8A8_UNORM;
    ColorAtt.samples        = VK_SAMPLE_COUNT_1_BIT;
    ColorAtt.loadOp         = VK_ATTACHMENT_LOAD_OP_CLEAR;
    ColorAtt.storeOp        = VK_ATTACHMENT_STORE_OP_STORE;
    ColorAtt.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    ColorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    ColorAtt.initialLayout  = VK_IMAGE_LAYOUT_UNDEFINED;
    ColorAtt.finalLayout    = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

    VkAttachmentDescription DepthAtt {};
    DepthAtt.format         = VK_FORMAT_D32_SFLOAT;
    DepthAtt.samples        = VK_SAMPLE_COUNT_1_BIT;
    DepthAtt.loadOp         = VK_ATTACHMENT_LOAD_OP_CLEAR;
    DepthAtt.storeOp        = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    DepthAtt.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    DepthAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    DepthAtt.initialLayout  = VK_IMAGE_LAYOUT_UNDEFINED;
    DepthAtt.finalLayout    = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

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
    Deps[0].srcStageMask  = VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    Deps[0].dstStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    Deps[0].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    Deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    Deps[1].srcSubpass    = 0u;
    Deps[1].dstSubpass    = VK_SUBPASS_EXTERNAL;
    Deps[1].srcStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    Deps[1].dstStageMask  = VK_PIPELINE_STAGE_TRANSFER_BIT;
    Deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    Deps[1].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

    const std::array<VkAttachmentDescription, 2u> Atts {{ ColorAtt, DepthAtt }};
    VkRenderPassCreateInfo RpInfo {};
    RpInfo.sType           = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    RpInfo.attachmentCount = static_cast<uint32_t>(Atts.size());
    RpInfo.pAttachments    = Atts.data();
    RpInfo.subpassCount    = 1u;
    RpInfo.pSubpasses      = &Subpass;
    RpInfo.dependencyCount = static_cast<uint32_t>(Deps.size());
    RpInfo.pDependencies   = Deps.data();
    if (vkCreateRenderPass(Dev, &RpInfo, nullptr, &S.MeshThumbRenderPass) != VK_SUCCESS)
    {
        CleanupMods();
        ReleaseMeshThumbResourcesLocked(S);
        return false;
    }

    // 2. Descriptor set layout & pool (binding 0: Vertices SSBO, binding 1: Materials SSBO)
    std::array<VkDescriptorSetLayoutBinding, 2u> Bindings {};
    Bindings[0].binding         = 0u;
    Bindings[0].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    Bindings[0].descriptorCount = 1u;
    Bindings[0].stageFlags      = VK_SHADER_STAGE_VERTEX_BIT;
    Bindings[1].binding         = 1u;
    Bindings[1].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    Bindings[1].descriptorCount = 1u;
    Bindings[1].stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo DslInfo {};
    DslInfo.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    DslInfo.bindingCount = static_cast<uint32_t>(Bindings.size());
    DslInfo.pBindings    = Bindings.data();
    if (vkCreateDescriptorSetLayout(Dev, &DslInfo, nullptr, &S.MeshThumbDescLayout) != VK_SUCCESS)
    {
        CleanupMods();
        ReleaseMeshThumbResourcesLocked(S);
        return false;
    }

    VkDescriptorPoolSize PoolSize { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2u };
    VkDescriptorPoolCreateInfo PoolInfo {};
    PoolInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    PoolInfo.maxSets       = 1u;
    PoolInfo.poolSizeCount = 1u;
    PoolInfo.pPoolSizes    = &PoolSize;
    if (vkCreateDescriptorPool(Dev, &PoolInfo, nullptr, &S.MeshThumbDescPool) != VK_SUCCESS)
    {
        CleanupMods();
        ReleaseMeshThumbResourcesLocked(S);
        return false;
    }

    VkDescriptorSetAllocateInfo AllocInfo {};
    AllocInfo.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    AllocInfo.descriptorPool     = S.MeshThumbDescPool;
    AllocInfo.descriptorSetCount = 1u;
    AllocInfo.pSetLayouts        = &S.MeshThumbDescLayout;
    if (vkAllocateDescriptorSets(Dev, &AllocInfo, &S.MeshThumbDescSet) != VK_SUCCESS)
    {
        CleanupMods();
        ReleaseMeshThumbResourcesLocked(S);
        return false;
    }

    VkPushConstantRange PushRange {};
    PushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    PushRange.offset     = 0u;
    PushRange.size       = sizeof(MeshThumbPushConstantsStd140);

    VkPipelineLayoutCreateInfo PlInfo {};
    PlInfo.sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    PlInfo.setLayoutCount         = 1u;
    PlInfo.pSetLayouts            = &S.MeshThumbDescLayout;
    PlInfo.pushConstantRangeCount = 1u;
    PlInfo.pPushConstantRanges    = &PushRange;
    if (vkCreatePipelineLayout(Dev, &PlInfo, nullptr, &S.MeshThumbPipelineLayout) != VK_SUCCESS)
    {
        CleanupMods();
        ReleaseMeshThumbResourcesLocked(S);
        return false;
    }

    // 3. Common pipeline fixed-function state
    VkPipelineVertexInputStateCreateInfo ViState {};
    ViState.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo IaState {};
    IaState.sType    = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    IaState.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkViewport Vp { 0.0f, 0.0f, static_cast<float>(kMeshThumbRenderDimPx), static_cast<float>(kMeshThumbRenderDimPx), 0.0f, 1.0f };
    VkRect2D   Sc { { 0, 0 }, { kMeshThumbRenderDimPx, kMeshThumbRenderDimPx } };
    VkPipelineViewportStateCreateInfo VpState {};
    VpState.sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    VpState.viewportCount = 1u;
    VpState.pViewports    = &Vp;
    VpState.scissorCount  = 1u;
    VpState.pScissors     = &Sc;

    VkPipelineRasterizationStateCreateInfo RasState {};
    RasState.sType       = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    RasState.polygonMode = VK_POLYGON_MODE_FILL;
    RasState.cullMode    = VK_CULL_MODE_NONE;
    RasState.frontFace   = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    RasState.lineWidth   = 1.0f;

    VkPipelineMultisampleStateCreateInfo MsState {};
    MsState.sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    MsState.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState BlendAtt {};
    BlendAtt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                              VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo BlendState {};
    BlendState.sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    BlendState.attachmentCount = 1u;
    BlendState.pAttachments    = &BlendAtt;

    // 3a. Backdrop Pipeline (depth test/write disabled)
    std::array<VkPipelineShaderStageCreateInfo, 2u> BgStages {};
    BgStages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    BgStages[0].stage  = VK_SHADER_STAGE_VERTEX_BIT;
    BgStages[0].module = BgVert;
    BgStages[0].pName  = "MeshThumbBackdropVertexEntry";
    BgStages[1].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    BgStages[1].stage  = VK_SHADER_STAGE_FRAGMENT_BIT;
    BgStages[1].module = BgFrag;
    BgStages[1].pName  = "MeshThumbBackdropFragmentEntry";

    VkPipelineDepthStencilStateCreateInfo BgDepth {};
    BgDepth.sType            = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    BgDepth.depthTestEnable  = VK_FALSE;
    BgDepth.depthWriteEnable = VK_FALSE;
    BgDepth.depthCompareOp   = VK_COMPARE_OP_ALWAYS;

    VkGraphicsPipelineCreateInfo BgPipeInfo {};
    BgPipeInfo.sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    BgPipeInfo.stageCount          = static_cast<uint32_t>(BgStages.size());
    BgPipeInfo.pStages             = BgStages.data();
    BgPipeInfo.pVertexInputState   = &ViState;
    BgPipeInfo.pInputAssemblyState = &IaState;
    BgPipeInfo.pViewportState      = &VpState;
    BgPipeInfo.pRasterizationState = &RasState;
    BgPipeInfo.pMultisampleState   = &MsState;
    BgPipeInfo.pDepthStencilState  = &BgDepth;
    BgPipeInfo.pColorBlendState    = &BlendState;
    BgPipeInfo.layout              = S.MeshThumbPipelineLayout;
    BgPipeInfo.renderPass          = S.MeshThumbRenderPass;
    BgPipeInfo.subpass             = 0u;
    if (vkCreateGraphicsPipelines(Dev, VK_NULL_HANDLE, 1u, &BgPipeInfo, nullptr, &S.MeshThumbBackdropPipe) != VK_SUCCESS)
    {
        CleanupMods();
        ReleaseMeshThumbResourcesLocked(S);
        return false;
    }

    // 3b. OpenPBR Mesh Pipeline (standard LESS depth test + depth write)
    std::array<VkPipelineShaderStageCreateInfo, 2u> MeshStages {};
    MeshStages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    MeshStages[0].stage  = VK_SHADER_STAGE_VERTEX_BIT;
    MeshStages[0].module = MeshVert;
    MeshStages[0].pName  = "MeshThumbVertexEntry";
    MeshStages[1].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    MeshStages[1].stage  = VK_SHADER_STAGE_FRAGMENT_BIT;
    MeshStages[1].module = MeshFrag;
    MeshStages[1].pName  = "MeshThumbFragmentEntry";

    VkPipelineDepthStencilStateCreateInfo MeshDepth {};
    MeshDepth.sType            = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    MeshDepth.depthTestEnable  = VK_TRUE;
    MeshDepth.depthWriteEnable = VK_TRUE;
    MeshDepth.depthCompareOp   = VK_COMPARE_OP_LESS;

    VkGraphicsPipelineCreateInfo MeshPipeInfo = BgPipeInfo;
    MeshPipeInfo.stageCount         = static_cast<uint32_t>(MeshStages.size());
    MeshPipeInfo.pStages            = MeshStages.data();
    MeshPipeInfo.pDepthStencilState = &MeshDepth;
    if (vkCreateGraphicsPipelines(Dev, VK_NULL_HANDLE, 1u, &MeshPipeInfo, nullptr, &S.MeshThumbMeshPipe) != VK_SUCCESS)
    {
        CleanupMods();
        ReleaseMeshThumbResourcesLocked(S);
        return false;
    }
    CleanupMods();

    // 4. Offscreen 256x256 RGBA8 + D32 attachments, framebuffer, and host-visible readback staging buffer
    S.MeshThumbColorImg = S.Device->AllocateImage2D(
        kMeshThumbRenderDimPx,
        kMeshThumbRenderDimPx,
        VK_FORMAT_R8G8B8A8_UNORM,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT);
    S.MeshThumbDepthImg = S.Device->AllocateImage2D(
        kMeshThumbRenderDimPx,
        kMeshThumbRenderDimPx,
        VK_FORMAT_D32_SFLOAT,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
        VK_IMAGE_ASPECT_DEPTH_BIT);
    S.MeshThumbReadbackBuf = S.Encoder.AllocateReadbackStagingBuffer(
        static_cast<uint64_t>(kMeshThumbRenderDimPx) * kMeshThumbRenderDimPx * 4ull,
        VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    if (S.MeshThumbColorImg.ImageHandle == VK_NULL_HANDLE ||
        S.MeshThumbDepthImg.ImageHandle == VK_NULL_HANDLE ||
        S.MeshThumbReadbackBuf.BufferHandle == VK_NULL_HANDLE)
    {
        ReleaseMeshThumbResourcesLocked(S);
        return false;
    }

    const std::array<VkImageView, 2u> Views {{ S.MeshThumbColorImg.ViewHandle, S.MeshThumbDepthImg.ViewHandle }};
    VkFramebufferCreateInfo FbInfo {};
    FbInfo.sType           = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    FbInfo.renderPass      = S.MeshThumbRenderPass;
    FbInfo.attachmentCount = static_cast<uint32_t>(Views.size());
    FbInfo.pAttachments    = Views.data();
    FbInfo.width           = kMeshThumbRenderDimPx;
    FbInfo.height          = kMeshThumbRenderDimPx;
    FbInfo.layers          = 1u;
    if (vkCreateFramebuffer(Dev, &FbInfo, nullptr, &S.MeshThumbFramebuffer) != VK_SUCCESS)
    {
        ReleaseMeshThumbResourcesLocked(S);
        return false;
    }
    return true;
}

void ReleaseStateResourcesLocked(InspectorGpuBakerState& S) noexcept
{
    WaitPendingDirectBakeLocked(S);
    ReleaseMeshThumbResourcesLocked(S);
    if (S.Device != nullptr && S.Device->Ready())
    {
        for (auto& [Id, Entry] : S.DirectSurfaces)
        {
            (void)Id;
            S.Device->ReleaseImage2D(Entry.Image);
        }
        S.Device->ReleaseBuffer(S.UniformBuffer);
        S.Device->ReleaseBuffer(S.ThumbnailUniformBuffer);
        S.Device->ReleaseBuffer(S.OutputBuffer);
        S.Device->ReleaseBuffer(S.DeviceDirectScratchBuffer);
        S.Device->ReleaseBuffer(S.LunarAtlasBuffer);
    }
    S.DirectSurfaces.clear();
    S.UniformBuffer               = {};
    S.ThumbnailUniformBuffer      = {};
    S.OutputBuffer                = {};
    S.OutputCapacityBytes         = 0ull;
    S.DeviceDirectScratchBuffer   = {};
    S.DeviceDirectScratchCapacity = 0ull;
    S.LunarAtlasBuffer            = {};
    S.LunarAtlasBytes             = 0ull;
}

bool EnsureLunarAtlasBufferLocked(InspectorGpuBakerState& S)
{
    if (S.LunarAtlasBuffer.BufferHandle != VK_NULL_HANDLE && S.LunarAtlasBytes > 0ull)
    {
        return true;
    }
    if (S.Device == nullptr || !S.Device->Ready())
    {
        return false;
    }
    const auto& AtlasRgba = GeometricRaster::LunarStarfieldSequence::QueryLunarSurfaceAtlasRgba8();
    const uint64_t Bytes  = static_cast<uint64_t>(AtlasRgba.size());
    if (Bytes < 4ull)
    {
        return false;
    }
    S.LunarAtlasBuffer = S.Encoder.AllocateHostWritableBuffer(Bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (S.LunarAtlasBuffer.BufferHandle == VK_NULL_HANDLE || S.LunarAtlasBuffer.HostAddress == nullptr)
    {
        S.Device->ReleaseBuffer(S.LunarAtlasBuffer);
        S.LunarAtlasBuffer = {};
        S.LunarAtlasBytes  = 0ull;
        return false;
    }
    std::memcpy(S.LunarAtlasBuffer.HostAddress, AtlasRgba.data(), static_cast<std::size_t>(Bytes));
    S.LunarAtlasBytes = Bytes;
    return true;
}

void SyncDirectHookLocked(InspectorGpuBakerState& S)
{
    if (S.Device != nullptr && S.Device->Ready() && S.ProgramHandle != UINT32_MAX && S.Presenter != nullptr)
    {
        InspectorPreviewSurface::AssignGpuDirectBakeHook(
            [](uint64_t SurfaceId, const InspectorGpuBakeSpec& Spec, uint32_t W, uint32_t H, uint64_t& OutHandle) -> bool
            {
                return InspectorGpuBaker::DispatchBakeDirectToImage(SurfaceId, Spec, W, H, OutHandle);
            },
            [](uint64_t SurfaceId)
            {
                InspectorGpuBaker::ReleaseDirectSurface(SurfaceId);
            });
    }
    else
    {
        InspectorPreviewSurface::ClearGpuDirectBakeHook();
    }
}

} // namespace

bool InspectorGpuBaker::AttachDevice(
    GeometricRaster::VulkanInterchange* Device,
    const std::filesystem::path&        ShaderDirectory)
{
    DetachDevice();
    if (Device == nullptr || !Device->Ready())
    {
        return false;
    }

    auto& S = AccessState();
    std::lock_guard<std::mutex> Lock(S.Mutex);

    const std::filesystem::path SpvPath = ShaderDirectory / "InspectorPreviewCompute.comp.spv";
    if (!std::filesystem::exists(SpvPath))
    {
        return false;
    }

    if (!S.Encoder.InitializeEncoder(Device))
    {
        return false;
    }

    const std::array<VkDescriptorType, 3u> PreviewSlotTypes {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
    }};
    S.ProgramHandle = S.Encoder.RegisterProgram(SpvPath, PreviewSlotTypes, "ComputeEntry");
    if (S.ProgramHandle == UINT32_MAX)
    {
        S.Encoder.TeardownEncoder();
        return false;
    }

    const std::array<VkDescriptorType, 2u> ThumbSlotTypes {{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
    }};
    const std::filesystem::path ThumbSpvPath = ShaderDirectory / "ThumbnailSpecimenCompute.comp.spv";
    if (std::filesystem::exists(ThumbSpvPath))
    {
        S.ThumbnailProgramHandle = S.Encoder.RegisterProgram(ThumbSpvPath, ThumbSlotTypes, "ComputeEntry");
    }

    S.UniformBuffer = S.Encoder.AllocateHostWritableBuffer(sizeof(InspectorPreviewUniformStd140), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    S.ThumbnailUniformBuffer = S.Encoder.AllocateHostWritableBuffer(sizeof(ThumbnailSpecimenUniformStd140), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    if (S.UniformBuffer.BufferHandle == VK_NULL_HANDLE)
    {
        ReleaseStateResourcesLocked(S);
        S.Encoder.TeardownEncoder();
        S.ProgramHandle          = UINT32_MAX;
        S.ThumbnailProgramHandle = UINT32_MAX;
        return false;
    }

    S.Device = Device;

    InspectorPreviewSurface::AssignGpuBakeHook(
        [](const InspectorGpuBakeSpec& Spec, uint32_t WidthPx, uint32_t HeightPx, std::vector<uint8_t>& OutRgba8) -> bool
        {
            return InspectorGpuBaker::DispatchBake(Spec, WidthPx, HeightPx, OutRgba8);
        });
    SyncDirectHookLocked(S);

    if (S.ThumbnailProgramHandle != UINT32_MAX && S.ThumbnailUniformBuffer.BufferHandle != VK_NULL_HANDLE)
    {
        ThumbnailSheetRepository::AssignGpuThumbnailBaker(
            [](const ThumbnailSheetRepository::ThumbnailGpuBakeDesc& Desc, uint32_t DimPx, std::vector<uint8_t>& OutRgba8) -> bool
            {
                return InspectorGpuBaker::DispatchThumbnailBake(Desc, DimPx, OutRgba8);
            });
    }
    if (InitializeMeshThumbPipelineLocked(S, ShaderDirectory))
    {
        ThumbnailSheetRepository::AssignGpuMeshThumbnailBaker(
            [](const ThumbnailSheetRepository::ThumbnailMeshSnapshotDesc& Desc, uint32_t DimPx, std::vector<uint8_t>& OutRgba8) -> bool
            {
                return InspectorGpuBaker::DispatchMeshThumbnailBake(Desc, DimPx, OutRgba8);
            });
    }
    return true;
}

void InspectorGpuBaker::DetachDevice() noexcept
{
    InspectorPreviewSurface::ClearGpuDirectBakeHook();
    InspectorPreviewSurface::ClearGpuBakeHook();
    ThumbnailSheetRepository::ClearGpuThumbnailBaker();
    ThumbnailSheetRepository::ClearGpuMeshThumbnailBaker();
    auto& S = AccessState();
    std::lock_guard<std::mutex> Lock(S.Mutex);
    ReleaseStateResourcesLocked(S);
    if (S.ProgramHandle != UINT32_MAX || S.ThumbnailProgramHandle != UINT32_MAX)
    {
        S.Encoder.TeardownEncoder();
        S.ProgramHandle          = UINT32_MAX;
        S.ThumbnailProgramHandle = UINT32_MAX;
    }
    S.Device = nullptr;
}

void InspectorGpuBaker::AttachImGuiPresenter(GeometricRaster::ImGuiOverlayRasterization* Presenter) noexcept
{
    auto& S = AccessState();
    std::lock_guard<std::mutex> Lock(S.Mutex);
    S.Presenter = Presenter;
    SyncDirectHookLocked(S);
}

void InspectorGpuBaker::DetachImGuiPresenter() noexcept
{
    InspectorPreviewSurface::ClearGpuDirectBakeHook();
    auto& S = AccessState();
    std::lock_guard<std::mutex> Lock(S.Mutex);
    WaitPendingDirectBakeLocked(S);
    if (S.Device != nullptr && S.Device->Ready())
    {
        for (auto& [Id, Entry] : S.DirectSurfaces)
        {
            (void)Id;
            S.Device->ReleaseImage2D(Entry.Image);
        }
    }
    S.DirectSurfaces.clear();
    S.Presenter = nullptr;
}

bool InspectorGpuBaker::QueryReady() noexcept
{
    auto& S = AccessState();
    std::lock_guard<std::mutex> Lock(S.Mutex);
    return S.Device != nullptr && S.Device->Ready() && S.ProgramHandle != UINT32_MAX;
}

bool InspectorGpuBaker::QueryDirectImageReady() noexcept
{
    auto& S = AccessState();
    std::lock_guard<std::mutex> Lock(S.Mutex);
    return S.Device != nullptr && S.Device->Ready() && S.ProgramHandle != UINT32_MAX && S.Presenter != nullptr;
}

bool InspectorGpuBaker::QueryThumbnailBakerReady() noexcept
{
    auto& S = AccessState();
    std::lock_guard<std::mutex> Lock(S.Mutex);
    return S.Device != nullptr && S.Device->Ready() && S.ThumbnailProgramHandle != UINT32_MAX;
}

bool InspectorGpuBaker::QueryMeshThumbnailBakerReady() noexcept
{
    auto& S = AccessState();
    std::lock_guard<std::mutex> Lock(S.Mutex);
    return S.Device != nullptr && S.Device->Ready() && S.MeshThumbMeshPipe != VK_NULL_HANDLE;
}

void InspectorGpuBaker::ReleaseDirectSurface(uint64_t SurfaceId) noexcept
{
    auto& S = AccessState();
    std::lock_guard<std::mutex> Lock(S.Mutex);
    auto It = S.DirectSurfaces.find(SurfaceId);
    if (It == S.DirectSurfaces.end())
    {
        return;
    }
    WaitPendingDirectBakeLocked(S);
    if (S.Device != nullptr && S.Device->Ready())
    {
        S.Device->ReleaseImage2D(It->second.Image);
    }
    S.DirectSurfaces.erase(It);
}

bool InspectorGpuBaker::DispatchBakeDirectToImage(
    uint64_t                    SurfaceId,
    const InspectorGpuBakeSpec& Spec,
    uint32_t                    WidthPx,
    uint32_t                    HeightPx,
    uint64_t&                   OutNativeTexHandle)
{
    OutNativeTexHandle = 0ull;
    if (SurfaceId == 0ull || WidthPx == 0u || HeightPx == 0u)
    {
        return false;
    }

    auto& S = AccessState();
    std::lock_guard<std::mutex> Lock(S.Mutex);
    if (S.Device == nullptr || !S.Device->Ready() || S.ProgramHandle == UINT32_MAX || S.Presenter == nullptr ||
        S.UniformBuffer.HostAddress == nullptr)
    {
        return false;
    }

    const auto T0 = std::chrono::steady_clock::now();
    // Ensure previous direct bake finished with the shared scratch buffer (no global vkDeviceWaitIdle!)
    WaitPendingDirectBakeLocked(S);

    const uint64_t OutBytes = static_cast<uint64_t>(WidthPx) * HeightPx * 4ull;
    if (S.DeviceDirectScratchBuffer.BufferHandle == VK_NULL_HANDLE || S.DeviceDirectScratchCapacity < OutBytes)
    {
        S.Device->ReleaseBuffer(S.DeviceDirectScratchBuffer);
        const uint64_t AllocBytes = std::max<uint64_t>(OutBytes, 512ull * 512ull * 4ull);
        S.DeviceDirectScratchBuffer = S.Encoder.AllocateDeviceLocalBuffer(
            AllocBytes,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        S.DeviceDirectScratchCapacity = (S.DeviceDirectScratchBuffer.BufferHandle != VK_NULL_HANDLE) ? AllocBytes : 0ull;
    }
    if (S.DeviceDirectScratchBuffer.BufferHandle == VK_NULL_HANDLE)
    {
        return false;
    }

    DirectGpuSurfaceEntry& Entry = S.DirectSurfaces[SurfaceId];
    if (Entry.Image.ImageHandle == VK_NULL_HANDLE || Entry.WidthPx != WidthPx || Entry.HeightPx != HeightPx)
    {
        S.Device->ReleaseImage2D(Entry.Image);
        Entry.Image = S.Device->AllocateImage2D(
            WidthPx,
            HeightPx,
            VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT);
        if (Entry.Image.ImageHandle == VK_NULL_HANDLE || Entry.Image.ViewHandle == VK_NULL_HANDLE)
        {
            return false;
        }
        Entry.WidthPx           = WidthPx;
        Entry.HeightPx          = HeightPx;
        Entry.InitializedLayout = false;
        ++Entry.Generation;
    }

    InspectorPreviewUniformStd140 Uni {};
    Uni.DimensionsAndMode[0] = WidthPx;
    Uni.DimensionsAndMode[1] = HeightPx;
    Uni.DimensionsAndMode[2] = static_cast<uint32_t>(Spec.Mode);
    Uni.DimensionsAndMode[3] = Spec.Flags;
    for (uint32_t I = 0u; I < 4u; ++I)
    {
        Uni.ParamA[I]  = Spec.ParamA[I];
        Uni.ParamB[I]  = Spec.ParamB[I];
        Uni.ColourA[I] = Spec.ColourA[I];
        Uni.ColourB[I] = Spec.ColourB[I];
    }
    std::memcpy(S.UniformBuffer.HostAddress, &Uni, sizeof(Uni));

    if (!EnsureLunarAtlasBufferLocked(S))
    {
        return false;
    }

    S.Encoder.ResetTransientDescriptors();
    VkCommandBuffer Cmd = S.Device->BeginSingleTimeCommands();
    if (Cmd == VK_NULL_HANDLE)
    {
        return false;
    }

    const std::array<GeometricRaster::ComputeSlotDescriptor, 3u> Slots {{
        { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, S.UniformBuffer.BufferHandle,             sizeof(InspectorPreviewUniformStd140) },
        { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, S.DeviceDirectScratchBuffer.BufferHandle, OutBytes },
        { 2u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, S.LunarAtlasBuffer.BufferHandle,          S.LunarAtlasBytes },
    }};
    const uint32_t GX = (WidthPx + 7u) / 8u;
    const uint32_t GY = (HeightPx + 7u) / 8u;
    if (!S.Encoder.EncodeComputeDispatch(Cmd, S.ProgramHandle, Slots, GX, GY, 1u))
    {
        S.Device->FreeCommandBuffer(Cmd);
        return false;
    }

    // Pure GPU-to-GPU barrier + copy into sampled VkImage (ZERO CPU readback, ZERO memcpy!)
    VkBufferMemoryBarrier BufBarrier {};
    BufBarrier.sType               = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    BufBarrier.srcAccessMask       = VK_ACCESS_SHADER_WRITE_BIT;
    BufBarrier.dstAccessMask       = VK_ACCESS_TRANSFER_READ_BIT;
    BufBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    BufBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    BufBarrier.buffer              = S.DeviceDirectScratchBuffer.BufferHandle;
    BufBarrier.offset              = 0ull;
    BufBarrier.size                = OutBytes;

    VkImageMemoryBarrier ImgToDst {};
    ImgToDst.sType                           = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    ImgToDst.oldLayout                       = Entry.InitializedLayout ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
    ImgToDst.newLayout                       = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    ImgToDst.srcQueueFamilyIndex             = VK_QUEUE_FAMILY_IGNORED;
    ImgToDst.dstQueueFamilyIndex             = VK_QUEUE_FAMILY_IGNORED;
    ImgToDst.image                           = Entry.Image.ImageHandle;
    ImgToDst.subresourceRange                = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
    ImgToDst.srcAccessMask                   = Entry.InitializedLayout ? static_cast<VkAccessFlags>(VK_ACCESS_SHADER_READ_BIT) : static_cast<VkAccessFlags>(0u);
    ImgToDst.dstAccessMask                   = VK_ACCESS_TRANSFER_WRITE_BIT;

    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | (Entry.InitializedLayout ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT),
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        0u,
        0u, nullptr,
        1u, &BufBarrier,
        1u, &ImgToDst);

    VkBufferImageCopy CopyRegion {};
    CopyRegion.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u };
    CopyRegion.imageExtent      = { WidthPx, HeightPx, 1u };
    vkCmdCopyBufferToImage(
        Cmd,
        S.DeviceDirectScratchBuffer.BufferHandle,
        Entry.Image.ImageHandle,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1u,
        &CopyRegion);

    VkImageMemoryBarrier ImgToRead {};
    ImgToRead.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    ImgToRead.oldLayout           = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    ImgToRead.newLayout           = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    ImgToRead.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    ImgToRead.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    ImgToRead.image               = Entry.Image.ImageHandle;
    ImgToRead.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
    ImgToRead.srcAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT;
    ImgToRead.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        0u,
        0u, nullptr,
        0u, nullptr,
        1u, &ImgToRead);

    // Async GPU submission on the same queue before ImGui's renderpass — ZERO host wait stall!
    S.LastDirectTimelineSignal = S.Device->DispatchCommandBufferAsync(Cmd);
    S.LastDirectCmdBuffer      = Cmd;
    Entry.InitializedLayout    = true;

    const uint64_t ExternalKey = 0x494E535000000000ull | (SurfaceId & 0xFFFFFFFFull);
    OutNativeTexHandle = S.Presenter->RegisterOrUpdateExternalImage(ExternalKey, Entry.Generation, Entry.Image.ViewHandle);
    if (OutNativeTexHandle == 0ull)
    {
        return false;
    }

    const auto ElapsedUs = static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - T0).count());
    S.LastGpuBakeMicros.store(ElapsedUs, std::memory_order_relaxed);
    S.GpuBakeCount.fetch_add(1ull, std::memory_order_relaxed);
    S.DirectGpuBakeCount.fetch_add(1ull, std::memory_order_relaxed);
    return true;
}

bool InspectorGpuBaker::DispatchBake(
    const InspectorGpuBakeSpec& Spec,
    uint32_t                    WidthPx,
    uint32_t                    HeightPx,
    std::vector<uint8_t>&       OutRgba8)
{
    if (WidthPx == 0u || HeightPx == 0u)
    {
        return false;
    }

    auto& S = AccessState();
    std::lock_guard<std::mutex> Lock(S.Mutex);
    if (S.Device == nullptr || !S.Device->Ready() || S.ProgramHandle == UINT32_MAX)
    {
        S.CpuFallbackCount.fetch_add(1ull, std::memory_order_relaxed);
        return false;
    }

    const auto T0 = std::chrono::steady_clock::now();
    const uint64_t OutBytes = static_cast<uint64_t>(WidthPx) * HeightPx * 4ull;
    if (S.OutputBuffer.BufferHandle == VK_NULL_HANDLE || S.OutputCapacityBytes < OutBytes)
    {
        S.Device->ReleaseBuffer(S.OutputBuffer);
        const uint64_t AllocBytes = std::max<uint64_t>(OutBytes, 512ull * 512ull * 4ull);
        S.OutputBuffer = S.Encoder.AllocateReadbackStagingBuffer(AllocBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        S.OutputCapacityBytes = (S.OutputBuffer.BufferHandle != VK_NULL_HANDLE) ? AllocBytes : 0ull;
    }
    if (S.OutputBuffer.BufferHandle == VK_NULL_HANDLE || S.UniformBuffer.HostAddress == nullptr)
    {
        S.CpuFallbackCount.fetch_add(1ull, std::memory_order_relaxed);
        return false;
    }

    InspectorPreviewUniformStd140 Uni {};
    Uni.DimensionsAndMode[0] = WidthPx;
    Uni.DimensionsAndMode[1] = HeightPx;
    Uni.DimensionsAndMode[2] = static_cast<uint32_t>(Spec.Mode);
    Uni.DimensionsAndMode[3] = Spec.Flags;
    for (uint32_t I = 0u; I < 4u; ++I)
    {
        Uni.ParamA[I]  = Spec.ParamA[I];
        Uni.ParamB[I]  = Spec.ParamB[I];
        Uni.ColourA[I] = Spec.ColourA[I];
        Uni.ColourB[I] = Spec.ColourB[I];
    }
    std::memcpy(S.UniformBuffer.HostAddress, &Uni, sizeof(Uni));

    if (!EnsureLunarAtlasBufferLocked(S))
    {
        S.CpuFallbackCount.fetch_add(1ull, std::memory_order_relaxed);
        return false;
    }

    bool Ok = false;
    S.Encoder.ResetTransientDescriptors();
    VkCommandBuffer Cmd = S.Device->BeginSingleTimeCommands();
    if (Cmd != VK_NULL_HANDLE)
    {
        const std::array<GeometricRaster::ComputeSlotDescriptor, 3u> Slots {{
            { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, S.UniformBuffer.BufferHandle, sizeof(InspectorPreviewUniformStd140) },
            { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, S.OutputBuffer.BufferHandle,  OutBytes },
            { 2u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, S.LunarAtlasBuffer.BufferHandle, S.LunarAtlasBytes },
        }};
        const uint32_t GX = (WidthPx + 7u) / 8u;
        const uint32_t GY = (HeightPx + 7u) / 8u;
        if (S.Encoder.EncodeComputeDispatch(Cmd, S.ProgramHandle, Slots, GX, GY, 1u))
        {
            VkMemoryBarrier Barrier {};
            Barrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
            Barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            Barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            vkCmdPipelineBarrier(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0u, 1u, &Barrier, 0u, nullptr, 0u, nullptr);
            const uint64_t SyncPoint = S.Device->DispatchCommandBufferAsync(Cmd);
            Ok = S.Device->AwaitTimelineTick(SyncPoint, 60000000000ull);
        }
        S.Device->FreeCommandBuffer(Cmd);
    }

    if (Ok && S.OutputBuffer.HostAddress != nullptr)
    {
        OutRgba8.resize(static_cast<std::size_t>(OutBytes));
        std::memcpy(OutRgba8.data(), S.OutputBuffer.HostAddress, static_cast<std::size_t>(OutBytes));
        const auto ElapsedUs = static_cast<uint32_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - T0).count());
        S.LastGpuBakeMicros.store(ElapsedUs, std::memory_order_relaxed);
        S.GpuBakeCount.fetch_add(1ull, std::memory_order_relaxed);
        return true;
    }

    S.CpuFallbackCount.fetch_add(1ull, std::memory_order_relaxed);
    return false;
}

bool InspectorGpuBaker::DispatchThumbnailBake(
    const ThumbnailSheetRepository::ThumbnailGpuBakeDesc& Desc,
    uint32_t                                              DimPx,
    std::vector<uint8_t>&                                 OutRgba8)
{
    if (DimPx == 0u)
    {
        return false;
    }

    auto& S = AccessState();
    std::lock_guard<std::mutex> Lock(S.Mutex);
    if (S.Device == nullptr || !S.Device->Ready() || S.ThumbnailProgramHandle == UINT32_MAX ||
        S.ThumbnailUniformBuffer.HostAddress == nullptr)
    {
        return false;
    }

    const uint64_t OutBytes = static_cast<uint64_t>(DimPx) * DimPx * 4ull;
    if (S.OutputBuffer.BufferHandle == VK_NULL_HANDLE || S.OutputCapacityBytes < OutBytes)
    {
        S.Device->ReleaseBuffer(S.OutputBuffer);
        const uint64_t AllocBytes = std::max<uint64_t>(OutBytes, 512ull * 512ull * 4ull);
        S.OutputBuffer = S.Encoder.AllocateReadbackStagingBuffer(AllocBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        S.OutputCapacityBytes = (S.OutputBuffer.BufferHandle != VK_NULL_HANDLE) ? AllocBytes : 0ull;
    }
    if (S.OutputBuffer.BufferHandle == VK_NULL_HANDLE)
    {
        return false;
    }

    ThumbnailSpecimenUniformStd140 Uni {};
    Uni.DimCategoryMode[0] = DimPx;
    Uni.DimCategoryMode[1] = DimPx;
    Uni.DimCategoryMode[2] = static_cast<uint32_t>(Desc.Category);
    Uni.DimCategoryMode[3] = Desc.SubMode;
    Uni.BaseTintAlpha[0]   = static_cast<float>(Desc.Tint.Red)   / 255.0f;
    Uni.BaseTintAlpha[1]   = static_cast<float>(Desc.Tint.Green) / 255.0f;
    Uni.BaseTintAlpha[2]   = static_cast<float>(Desc.Tint.Blue)  / 255.0f;
    Uni.BaseTintAlpha[3]   = Desc.Metallic;
    Uni.SurfaceParams[0]   = Desc.Roughness;
    Uni.SurfaceParams[1]   = Desc.Clearcoat;
    Uni.SurfaceParams[2]   = Desc.Transmission;
    Uni.SurfaceParams[3]   = Desc.Emission;
    std::memcpy(S.ThumbnailUniformBuffer.HostAddress, &Uni, sizeof(Uni));

    bool Ok = false;
    S.Encoder.ResetTransientDescriptors();
    VkCommandBuffer Cmd = S.Device->BeginSingleTimeCommands();
    if (Cmd != VK_NULL_HANDLE)
    {
        const std::array<GeometricRaster::ComputeSlotDescriptor, 2u> Slots {{
            { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, S.ThumbnailUniformBuffer.BufferHandle, sizeof(ThumbnailSpecimenUniformStd140) },
            { 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, S.OutputBuffer.BufferHandle,           OutBytes },
        }};
        const uint32_t GX = (DimPx + 7u) / 8u;
        const uint32_t GY = (DimPx + 7u) / 8u;
        if (S.Encoder.EncodeComputeDispatch(Cmd, S.ThumbnailProgramHandle, Slots, GX, GY, 1u))
        {
            VkMemoryBarrier Barrier {};
            Barrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
            Barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            Barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            vkCmdPipelineBarrier(Cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0u, 1u, &Barrier, 0u, nullptr, 0u, nullptr);
            const uint64_t SyncPoint = S.Device->DispatchCommandBufferAsync(Cmd);
            Ok = S.Device->AwaitTimelineTick(SyncPoint, 60000000000ull);
        }
        S.Device->FreeCommandBuffer(Cmd);
    }

    if (Ok && S.OutputBuffer.HostAddress != nullptr)
    {
        OutRgba8.resize(static_cast<std::size_t>(OutBytes));
        std::memcpy(OutRgba8.data(), S.OutputBuffer.HostAddress, static_cast<std::size_t>(OutBytes));
        S.ThumbnailGpuBakeCount.fetch_add(1ull, std::memory_order_relaxed);
        return true;
    }
    return false;
}

bool InspectorGpuBaker::DispatchMeshThumbnailBake(
    const ThumbnailSheetRepository::ThumbnailMeshSnapshotDesc& Desc,
    uint32_t                                                   DimPx,
    std::vector<uint8_t>&                                      OutRgba8)
{
    if (DimPx == 0u || Desc.Vertices.empty() || Desc.Materials.empty())
    {
        return false;
    }

    auto& S = AccessState();
    std::lock_guard<std::mutex> Lock(S.Mutex);
    if (S.Device == nullptr || !S.Device->Ready() ||
        S.MeshThumbMeshPipe == VK_NULL_HANDLE || S.MeshThumbBackdropPipe == VK_NULL_HANDLE ||
        S.MeshThumbFramebuffer == VK_NULL_HANDLE || S.MeshThumbReadbackBuf.HostAddress == nullptr)
    {
        return false;
    }

    const uint64_t VertBytes = static_cast<uint64_t>(Desc.Vertices.size()) * sizeof(ThumbnailSheetRepository::ThumbnailMeshVertex);
    const uint64_t MatBytes  = static_cast<uint64_t>(Desc.Materials.size()) * sizeof(ThumbnailSheetRepository::ThumbnailMeshMaterial);

    if (S.MeshThumbVertexBuf.BufferHandle == VK_NULL_HANDLE || S.MeshThumbVertexCapBytes < VertBytes)
    {
        S.Device->ReleaseBuffer(S.MeshThumbVertexBuf);
        const uint64_t AllocBytes = std::max<uint64_t>(VertBytes, 262144ull);
        S.MeshThumbVertexBuf      = S.Encoder.AllocateHostWritableBuffer(AllocBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        S.MeshThumbVertexCapBytes = (S.MeshThumbVertexBuf.BufferHandle != VK_NULL_HANDLE) ? AllocBytes : 0ull;
    }
    if (S.MeshThumbMaterialBuf.BufferHandle == VK_NULL_HANDLE || S.MeshThumbMaterialCapBytes < MatBytes)
    {
        S.Device->ReleaseBuffer(S.MeshThumbMaterialBuf);
        const uint64_t AllocBytes   = std::max<uint64_t>(MatBytes, 4096ull);
        S.MeshThumbMaterialBuf      = S.Encoder.AllocateHostWritableBuffer(AllocBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        S.MeshThumbMaterialCapBytes = (S.MeshThumbMaterialBuf.BufferHandle != VK_NULL_HANDLE) ? AllocBytes : 0ull;
    }
    if (S.MeshThumbVertexBuf.HostAddress == nullptr || S.MeshThumbMaterialBuf.HostAddress == nullptr)
    {
        return false;
    }

    std::memcpy(S.MeshThumbVertexBuf.HostAddress, Desc.Vertices.data(), static_cast<std::size_t>(VertBytes));
    std::memcpy(S.MeshThumbMaterialBuf.HostAddress, Desc.Materials.data(), static_cast<std::size_t>(MatBytes));

    // Update descriptor set bindings 0 (Vertices) & 1 (Materials)
    VkDescriptorBufferInfo VertInfo { S.MeshThumbVertexBuf.BufferHandle, 0ull, VertBytes };
    VkDescriptorBufferInfo MatInfo  { S.MeshThumbMaterialBuf.BufferHandle, 0ull, MatBytes };
    std::array<VkWriteDescriptorSet, 2u> Writes {};
    Writes[0].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    Writes[0].dstSet          = S.MeshThumbDescSet;
    Writes[0].dstBinding      = 0u;
    Writes[0].descriptorCount = 1u;
    Writes[0].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    Writes[0].pBufferInfo     = &VertInfo;
    Writes[1].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    Writes[1].dstSet          = S.MeshThumbDescSet;
    Writes[1].dstBinding      = 1u;
    Writes[1].descriptorCount = 1u;
    Writes[1].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    Writes[1].pBufferInfo     = &MatInfo;
    vkUpdateDescriptorSets(S.Device->AccessDevice(), static_cast<uint32_t>(Writes.size()), Writes.data(), 0u, nullptr);

    // Solve tight vertex-projected perspective camera fit (centered in screen Right/Up!) from Frontier's 3/4 studio angle
    const float DirLen = std::sqrt(0.62f * 0.62f + 0.70f * 0.70f + 0.36f * 0.36f);
    const float FromX  =  0.62f / DirLen;
    const float FromY  = -0.70f / DirLen;
    const float FromZ  =  0.36f / DirLen;

    const float FwdX = -FromX;
    const float FwdY = -FromY;
    const float FwdZ = -FromZ;

    // Right = normalize(cross(Fwd, WorldUp(0,0,1))) = normalize(FwdY, -FwdX, 0)
    const float RLen   = std::max(1.0e-5f, std::hypot(FwdY, -FwdX));
    const float RightX =  FwdY / RLen;
    const float RightY = -FwdX / RLen;
    const float RightZ =  0.0f;

    // Up = cross(Right, Fwd)
    const float UpX = RightY * FwdZ - RightZ * FwdY;
    const float UpY = RightZ * FwdX - RightX * FwdZ;
    const float UpZ = RightX * FwdY - RightY * FwdX;

    // First pass over strided actual mesh vertices: compute tight screen-plane bounding center
    const float AabbCx = 0.5f * (Desc.BoundsMin[0] + Desc.BoundsMax[0]);
    const float AabbCy = 0.5f * (Desc.BoundsMin[1] + Desc.BoundsMax[1]);
    const float AabbCz = 0.5f * (Desc.BoundsMin[2] + Desc.BoundsMax[2]);
    const float Ex     = std::max(0.01f, Desc.BoundsMax[0] - Desc.BoundsMin[0]);
    const float Ey     = std::max(0.01f, Desc.BoundsMax[1] - Desc.BoundsMin[1]);
    const float Ez     = std::max(0.01f, Desc.BoundsMax[2] - Desc.BoundsMin[2]);

    const std::size_t VCount = Desc.Vertices.size();
    const std::size_t Step   = std::max<std::size_t>(1u, VCount / 2048u);
    float MinPr =  1.0e9f, MaxPr = -1.0e9f;
    float MinPu =  1.0e9f, MaxPu = -1.0e9f;
    float MinPf =  1.0e9f, MaxPf = -1.0e9f;
    for (std::size_t I = 0u; I < VCount; I += Step)
    {
        const auto& V  = Desc.Vertices[I];
        const float Dx = V.PosX - AabbCx;
        const float Dy = V.PosY - AabbCy;
        const float Dz = V.PosZ - AabbCz;
        const float Pr = Dx * RightX + Dy * RightY + Dz * RightZ;
        const float Pu = Dx * UpX    + Dy * UpY    + Dz * UpZ;
        const float Pf = Dx * FwdX   + Dy * FwdY   + Dz * FwdZ;
        MinPr = std::min(MinPr, Pr); MaxPr = std::max(MaxPr, Pr);
        MinPu = std::min(MinPu, Pu); MaxPu = std::max(MaxPu, Pu);
        MinPf = std::min(MinPf, Pf); MaxPf = std::max(MaxPf, Pf);
    }
    const float ShiftR = 0.5f * (MinPr + MaxPr);
    const float ShiftU = 0.5f * (MinPu + MaxPu);
    const float ShiftF = 0.5f * (MinPf + MaxPf);
    const float Cx = AabbCx + RightX * ShiftR + UpX * ShiftU + FwdX * ShiftF;
    const float Cy = AabbCy + RightY * ShiftR + UpY * ShiftU + FwdY * ShiftF;
    const float Cz = AabbCz + RightZ * ShiftR + UpZ * ShiftU + FwdZ * ShiftF;

    constexpr float FovRad     = 34.0f * (3.14159265359f / 180.0f);
    const float     TanHalf    = std::tan(FovRad * 0.5f);
    constexpr float FillFactor = 0.88f;

    float ReqDist  = 0.10f;
    float MinFront =  1.0e9f;
    float MaxBack  = -1.0e9f;
    for (std::size_t I = 0u; I < VCount; I += Step)
    {
        const auto& V  = Desc.Vertices[I];
        const float Px = V.PosX - Cx;
        const float Py = V.PosY - Cy;
        const float Pz = V.PosZ - Cz;
        const float Rx = std::fabs(Px * RightX + Py * RightY + Pz * RightZ);
        const float Ry = std::fabs(Px * UpX    + Py * UpY    + Pz * UpZ);
        const float Rz = Px * FwdX + Py * FwdY + Pz * FwdZ;

        const float FitX = Rx / (TanHalf * FillFactor) - Rz;
        const float FitY = Ry / (TanHalf * FillFactor) - Rz;
        ReqDist  = std::max({ ReqDist, FitX, FitY });
        MinFront = std::min(MinFront, Rz);
        MaxBack  = std::max(MaxBack, Rz);
    }

    const float CamX  = Cx + FromX * ReqDist;
    const float CamY  = Cy + FromY * ReqDist;
    const float CamZ  = Cz + FromZ * ReqDist;
    const float NearZ = std::max(0.005f, (ReqDist + MinFront) * 0.35f);
    const float FarZ  = std::max(NearZ + 1.0f, (ReqDist + MaxBack) * 2.25f + std::sqrt(Ex * Ex + Ey * Ey + Ez * Ez));

    MeshThumbPushConstantsStd140 Pc {};
    Pc.CamOriginTanHalf[0] = CamX;
    Pc.CamOriginTanHalf[1] = CamY;
    Pc.CamOriginTanHalf[2] = CamZ;
    Pc.CamOriginTanHalf[3] = TanHalf;
    Pc.CamRightNearZ[0]    = RightX;
    Pc.CamRightNearZ[1]    = RightY;
    Pc.CamRightNearZ[2]    = RightZ;
    Pc.CamRightNearZ[3]    = NearZ;
    Pc.CamUpFarZ[0]        = UpX;
    Pc.CamUpFarZ[1]        = UpY;
    Pc.CamUpFarZ[2]        = UpZ;
    Pc.CamUpFarZ[3]        = FarZ;
    Pc.CamForwardMinZ[0]   = FwdX;
    Pc.CamForwardMinZ[1]   = FwdY;
    Pc.CamForwardMinZ[2]   = FwdZ;
    Pc.CamForwardMinZ[3]   = Desc.BoundsMin[2];
    const uint32_t MatCnt  = static_cast<uint32_t>(Desc.Materials.size());
    float MatCntFloat      = 0.0f;
    std::memcpy(&MatCntFloat, &MatCnt, sizeof(uint32_t));
    Pc.SpanZMatCountPad[0] = Ez;
    Pc.SpanZMatCountPad[1] = MatCntFloat;
    Pc.SpanZMatCountPad[2] = 0.0f;
    Pc.SpanZMatCountPad[3] = 0.0f;

    bool Ok = false;
    VkCommandBuffer Cmd = S.Device->BeginSingleTimeCommands();
    if (Cmd != VK_NULL_HANDLE)
    {
        std::array<VkClearValue, 2u> Clears {};
        Clears[0].color        = { { 0.08f, 0.09f, 0.11f, 1.0f } };
        Clears[1].depthStencil = { 1.0f, 0u };

        VkRenderPassBeginInfo RpBegin {};
        RpBegin.sType             = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        RpBegin.renderPass        = S.MeshThumbRenderPass;
        RpBegin.framebuffer       = S.MeshThumbFramebuffer;
        RpBegin.renderArea.offset = { 0, 0 };
        RpBegin.renderArea.extent = { kMeshThumbRenderDimPx, kMeshThumbRenderDimPx };
        RpBegin.clearValueCount   = static_cast<uint32_t>(Clears.size());
        RpBegin.pClearValues      = Clears.data();

        vkCmdBeginRenderPass(Cmd, &RpBegin, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindDescriptorSets(
            Cmd,
            VK_PIPELINE_BIND_POINT_GRAPHICS,
            S.MeshThumbPipelineLayout,
            0u,
            1u,
            &S.MeshThumbDescSet,
            0u,
            nullptr);
        vkCmdPushConstants(
            Cmd,
            S.MeshThumbPipelineLayout,
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
            0u,
            sizeof(Pc),
            &Pc);

        // 1. Dark studio backdrop
        vkCmdBindPipeline(Cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, S.MeshThumbBackdropPipe);
        vkCmdDraw(Cmd, 3u, 1u, 0u, 0u);

        // 2. Real PBR mesh triangles
        vkCmdBindPipeline(Cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, S.MeshThumbMeshPipe);
        vkCmdDraw(Cmd, static_cast<uint32_t>(Desc.Vertices.size()), 1u, 0u, 0u);

        vkCmdEndRenderPass(Cmd);

        // Copy 256x256 color image (already transitioned to TRANSFER_SRC_OPTIMAL by RenderPass) to staging buffer
        VkBufferImageCopy Region {};
        Region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        Region.imageSubresource.layerCount = 1u;
        Region.imageExtent                 = { kMeshThumbRenderDimPx, kMeshThumbRenderDimPx, 1u };
        vkCmdCopyImageToBuffer(
            Cmd,
            S.MeshThumbColorImg.ImageHandle,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            S.MeshThumbReadbackBuf.BufferHandle,
            1u,
            &Region);

        VkMemoryBarrier HostBarrier {};
        HostBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        HostBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        HostBarrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_HOST_BIT,
            0u,
            1u,
            &HostBarrier,
            0u,
            nullptr,
            0u,
            nullptr);

        const uint64_t SyncPoint = S.Device->DispatchCommandBufferAsync(Cmd);
        Ok = S.Device->AwaitTimelineTick(SyncPoint, 60000000000ull);
        S.Device->FreeCommandBuffer(Cmd);
    }

    if (!Ok)
    {
        return false;
    }

    // Box-downsample 256x256 -> DimPx x DimPx (2x2 linear-light SSAA resolve for crisp anti-aliased edges)
    const uint8_t* Src = static_cast<const uint8_t*>(S.MeshThumbReadbackBuf.HostAddress);
    OutRgba8.resize(static_cast<std::size_t>(DimPx) * DimPx * 4u);

    auto SrgbByteToLin = [](uint8_t V) noexcept -> float {
        const float S01 = static_cast<float>(V) * (1.0f / 255.0f);
        return (S01 <= 0.04045f) ? (S01 / 12.92f) : std::pow((S01 + 0.055f) / 1.055f, 2.4f);
    };
    auto LinToSrgbByte = [](float L) noexcept -> uint8_t {
        const float C = std::clamp(L, 0.0f, 1.0f);
        const float S01 = (C <= 0.0031308f) ? (C * 12.92f) : (1.055f * std::pow(C, 1.0f / 2.4f) - 0.055f);
        return static_cast<uint8_t>(std::clamp(S01 * 255.0f + 0.5f, 0.0f, 255.0f));
    };

    if (DimPx * 2u == kMeshThumbRenderDimPx)
    {
        for (uint32_t Y = 0u; Y < DimPx; ++Y)
        {
            for (uint32_t X = 0u; X < DimPx; ++X)
            {
                float SumR = 0.0f;
                float SumG = 0.0f;
                float SumB = 0.0f;
                for (uint32_t Dy = 0u; Dy < 2u; ++Dy)
                {
                    const uint32_t Sy = Y * 2u + Dy;
                    for (uint32_t Dx = 0u; Dx < 2u; ++Dx)
                    {
                        const uint32_t Sx = X * 2u + Dx;
                        const std::size_t Off = (static_cast<std::size_t>(Sy) * kMeshThumbRenderDimPx + Sx) * 4u;
                        SumR += SrgbByteToLin(Src[Off + 0u]);
                        SumG += SrgbByteToLin(Src[Off + 1u]);
                        SumB += SrgbByteToLin(Src[Off + 2u]);
                    }
                }
                const std::size_t DstOff = (static_cast<std::size_t>(Y) * DimPx + X) * 4u;
                OutRgba8[DstOff + 0u] = LinToSrgbByte(SumR * 0.25f);
                OutRgba8[DstOff + 1u] = LinToSrgbByte(SumG * 0.25f);
                OutRgba8[DstOff + 2u] = LinToSrgbByte(SumB * 0.25f);
                OutRgba8[DstOff + 3u] = 255u;
            }
        }
    }
    else
    {
        for (uint32_t Y = 0u; Y < DimPx; ++Y)
        {
            const uint32_t Sy = std::min(kMeshThumbRenderDimPx - 1u, (Y * kMeshThumbRenderDimPx) / DimPx);
            for (uint32_t X = 0u; X < DimPx; ++X)
            {
                const uint32_t Sx = std::min(kMeshThumbRenderDimPx - 1u, (X * kMeshThumbRenderDimPx) / DimPx);
                const std::size_t SrcOff = (static_cast<std::size_t>(Sy) * kMeshThumbRenderDimPx + Sx) * 4u;
                const std::size_t DstOff = (static_cast<std::size_t>(Y) * DimPx + X) * 4u;
                OutRgba8[DstOff + 0u] = Src[SrcOff + 0u];
                OutRgba8[DstOff + 1u] = Src[SrcOff + 1u];
                OutRgba8[DstOff + 2u] = Src[SrcOff + 2u];
                OutRgba8[DstOff + 3u] = 255u;
            }
        }
    }

    S.ThumbnailGpuBakeCount.fetch_add(1ull, std::memory_order_relaxed);
    return true;
}

uint64_t InspectorGpuBaker::QueryGpuBakeCount() noexcept
{
    return AccessState().GpuBakeCount.load(std::memory_order_relaxed);
}

uint64_t InspectorGpuBaker::QueryDirectGpuBakeCount() noexcept
{
    return AccessState().DirectGpuBakeCount.load(std::memory_order_relaxed);
}

uint64_t InspectorGpuBaker::QueryThumbnailGpuBakeCount() noexcept
{
    return AccessState().ThumbnailGpuBakeCount.load(std::memory_order_relaxed);
}

uint64_t InspectorGpuBaker::QueryCpuFallbackCount() noexcept
{
    return AccessState().CpuFallbackCount.load(std::memory_order_relaxed);
}

float InspectorGpuBaker::QueryLastGpuBakeMs() noexcept
{
    return static_cast<float>(AccessState().LastGpuBakeMicros.load(std::memory_order_relaxed)) * 0.001f;
}

} // namespace Frontier
