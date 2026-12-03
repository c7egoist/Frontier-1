/*============================================================================================================================================
                                            VULKANINSTRUMENTSURFACERASTERIZER.H
============================================================================================================================================*/
// 🧩 Native Vulkan 1.2+ GPU rasterizer executing InstrumentPrimitiveRasterization.slang directly into the Cockpit Display Atlas

#pragma once

#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>

namespace Frontier::GeometricRaster::Instrumentation
{

// Executes InstrumentPrimitiveRasterization.vert.spv + .frag.spv (1 instanced draw call per cockpit display)
// into persistent offscreen RGBA8 VkImages and GPU-copies straight into CockpitDisplayAtlasBuffer (zero CPU pixel loop).
class VulkanInstrumentSurfaceRasterizer
{
public:
    static constexpr uint32_t MaxDisplaySlots = 2u; // Slot 0 = Center-Console Tablet HMI, Slot 1 = Instrument Cluster

    VulkanInstrumentSurfaceRasterizer() = default;
    ~VulkanInstrumentSurfaceRasterizer();

    VulkanInstrumentSurfaceRasterizer(const VulkanInstrumentSurfaceRasterizer&)            = delete;
    VulkanInstrumentSurfaceRasterizer& operator=(const VulkanInstrumentSurfaceRasterizer&) = delete;

    [[nodiscard]] bool Initialize(
        VulkanInterchange*           Device,
        const std::filesystem::path& CompiledShaderDirectory);

    void Teardown() noexcept;

    [[nodiscard]] bool QueryReady() const noexcept
    {
        return BoundDevice != nullptr && BoundDevice->Ready() && GraphicsPipeline != VK_NULL_HANDLE;
    }

    // Renders PrimitiveBuffer on GPU via InstrumentPrimitiveRasterization.slang and copies GPU-to-GPU into DestinationAtlasBuffer
    // at byte offset (AtlasTexelOffset * sizeof(uint32_t)).
    [[nodiscard]] bool RasterizeSlotToAtlasBuffer(
        uint32_t                                                       SlotIndex,
        const Components::Instrumentation::InstrumentPrimitiveBuffer&  PrimitiveBuffer,
        const Components::Instrumentation::ProceduralTypefaceSheet&    TypefaceSheet,
        std::span<const uint8_t>                                       WaveformRgba8,
        uint32_t                                                       WaveformWidthPx,
        uint32_t                                                       WaveformHeightPx,
        std::span<const uint8_t>                                       AuxCameraRgba8,
        uint32_t                                                       AuxCameraWidthPx,
        uint32_t                                                       AuxCameraHeightPx,
        const Components::Instrumentation::RgbaColor&                  ClearColor,
        float                                                          ElapsedSeconds,
        VkBuffer                                                       DestinationAtlasBuffer,
        uint32_t                                                       AtlasTexelOffset);

private:
    struct alignas(16) GpuSurfaceUniformBlock
    {
        float SurfaceDimensions[4] {}; // x=W, y=H, z=1/W, w=1/H
        float TypefaceSheetMeta[4] {}; // x=SheetW, y=SheetH, z=DistanceRangePx, w=ElapsedSeconds
    };
    static_assert(sizeof(GpuSurfaceUniformBlock) == 32u, "GpuSurfaceUniformBlock must equal 32 bytes.");

    struct SlotResources
    {
        DeviceImageResource  TargetImage       {};
        VkFramebuffer        TargetFramebuffer = VK_NULL_HANDLE;
        VkDescriptorSet      DescriptorSet     = VK_NULL_HANDLE;
        DeviceBufferResource UniformBuffer     {};
        DeviceBufferResource PrimitiveBuffer   {};
        DeviceImageResource  WaveformImage     {};
        DeviceImageResource  AuxCameraImage    {};
        DeviceBufferResource TextureStaging    {};
        uint64_t             LastWaveformHash  = 0ull;
        uint64_t             LastAuxHash       = 0ull;
        bool                 WaveformBound     = false;
        bool                 AuxBound          = false;
    };

    [[nodiscard]] bool EnsureSlotTarget(SlotResources& Slot, uint32_t WidthPx, uint32_t HeightPx);
    [[nodiscard]] bool EnsureHostBuffer(
        DeviceBufferResource& Buffer,
        uint64_t              MinimumBytes,
        VkBufferUsageFlags    UsageMask);
    [[nodiscard]] bool UploadRgba8Image(
        VkCommandBuffer          Cmd,
        DeviceImageResource&     Image,
        DeviceBufferResource&    StagingBuffer,
        uint64_t                 StagingOffsetBytes,
        std::span<const uint8_t> RgbaBytes,
        uint32_t                 WidthPx,
        uint32_t                 HeightPx);
    void UpdateSlotDescriptorSet(SlotResources& Slot);

    VulkanInterchange*                   BoundDevice          = nullptr;
    VkDescriptorSetLayout                DescriptorSetLayout  = VK_NULL_HANDLE;
    VkDescriptorPool                     DescriptorPool       = VK_NULL_HANDLE;
    VkPipelineLayout                     PipelineLayout       = VK_NULL_HANDLE;
    VkRenderPass                         RenderPass           = VK_NULL_HANDLE;
    VkPipeline                           GraphicsPipeline     = VK_NULL_HANDLE;
    VkSampler                            LinearClampSampler   = VK_NULL_HANDLE;
    DeviceImageResource                  TypefaceImage        {};
    DeviceBufferResource                 TypefaceStaging      {};
    uint64_t                             CachedTypefaceHash   = 0ull;
    uint32_t                             CachedTypefaceWidth  = 0u;
    uint32_t                             CachedTypefaceHeight = 0u;
    std::array<SlotResources, MaxDisplaySlots> Slots          {};
};

} // namespace Frontier::GeometricRaster::Instrumentation
