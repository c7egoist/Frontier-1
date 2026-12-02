/*============================================================================================================================================
                                                             VULKANINTERCHANGE.H
============================================================================================================================================*/
// 🧩 Headless & desktop Vulkan 1.2+ device interchange using volk, Timeline Semaphores (zero fences), and SwiftShader fallback

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <volk.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace Frontier::GeometricRaster
{

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct DeviceBufferResource
{
    VkBuffer       BufferHandle = VK_NULL_HANDLE; // [-]   - Vulkan buffer object
    VkDeviceMemory MemoryHandle = VK_NULL_HANDLE; // [-]   - Bound device or host-cached memory
    uint64_t       ByteCapacity = 0ull;           // [B]   - Allocated byte size
    void*          HostAddress    = nullptr;        // [-]   - Persistently mapped pointer when host-visible
};

struct DeviceImageResource
{
    VkImage        ImageHandle  = VK_NULL_HANDLE;         // [-]   - Vulkan 2D or 3D image
    VkDeviceMemory MemoryHandle = VK_NULL_HANDLE;         // [-]   - Bound device memory
    VkImageView    ViewHandle   = VK_NULL_HANDLE;         // [-]   - 2D or 3D image view
    VkFormat       ImageFormat  = VK_FORMAT_UNDEFINED;    // [-]   - Pixel format
    uint32_t       WidthPx      = 0u;                     // [px]  - Image width
    uint32_t       HeightPx     = 0u;                     // [px]  - Image height
    uint32_t       DepthPx      = 1u;                     // [px]  - Image depth (1 for 2D, >1 for 3D volumes)
};

struct PooledImage2DRequest
{
    DeviceImageResource* Target     = nullptr;
    uint32_t             WidthPx    = 0u;
    uint32_t             HeightPx   = 0u;
    VkFormat             Format     = VK_FORMAT_UNDEFINED;
    VkImageUsageFlags    UsageMask  = 0u;
    VkImageAspectFlags   AspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    uint32_t             MipLevels  = 1u;
};

struct PooledMemoryPool
{
    std::vector<VkDeviceMemory> MemoryBlocks {};          // [-] - Sub-allocated DEVICE_LOCAL memory slabs
    uint64_t                    TotalAllocatedBytes = 0ull; // [B] - Combined bytes across slabs
};

class VulkanInterchange
{
public:
    VulkanInterchange() = default;
    ~VulkanInterchange();

    VulkanInterchange(const VulkanInterchange&)            = delete;
    VulkanInterchange& operator=(const VulkanInterchange&) = delete;

    [[nodiscard]] bool InitializeInterchange(
        const std::filesystem::path& RepositoryRootPath,
        std::string*                 OptionalDiagnostic = nullptr);

    void TeardownInterchange() noexcept;

    [[nodiscard]] bool Ready() const noexcept
    {
        return LogicalDevice != VK_NULL_HANDLE;
    }

    [[nodiscard]] VkInstance       AccessInstance() const noexcept       { return InstanceHandle; }
    [[nodiscard]] VkDevice         AccessDevice() const noexcept         { return LogicalDevice; }
    [[nodiscard]] VkPhysicalDevice AccessPhysicalDevice() const noexcept { return PhysicalAdapter; }
    [[nodiscard]] VkQueue          AccessQueue() const noexcept          { return PrimaryQueue; }
    [[nodiscard]] uint32_t         QueryQueueOrdinal() const noexcept { return QueueOrdinal; }
    [[nodiscard]] VkCommandPool    AccessCommandAllocator() const noexcept    { return PrimaryCommandAllocator; }
    [[nodiscard]] VkSemaphore      AccessTimelineSemaphore() const noexcept { return TimelineSyncHandle; }
    [[nodiscard]] std::string_view QueryAdapterName() const noexcept     { return AdapterName; }
    [[nodiscard]] uint32_t         QueryVendorId() const noexcept        { return VendorId; }
    [[nodiscard]] uint32_t         QueryDeviceId() const noexcept        { return DeviceId; }
    [[nodiscard]] bool             QueryHardwareAccelerated() const noexcept { return HardwareAccelerated; }
    [[nodiscard]] bool             QueryIsDiscreteGpu() const noexcept   { return DiscreteGpu; }
    [[nodiscard]] uint64_t         QueryDeviceLocalVramBytes() const noexcept { return DeviceLocalVramBytes; }
    [[nodiscard]] uint64_t         QueryRebarHostVisibleVramBytes() const noexcept { return RebarHostVisibleVramBytes; }
    [[nodiscard]] bool             QueryHardwareRayQuerySupported() const noexcept { return HardwareRayQuerySupported; }
    [[nodiscard]] bool             QueryUsesKhrDynamicRendering() const noexcept { return DynamicRenderingEnabled; }
    [[nodiscard]] bool             QueryUsesKhrSynchronization2() const noexcept { return Synchronization2Enabled; }
    [[nodiscard]] bool             QueryMultiDrawIndirectSupported() const noexcept { return MultiDrawIndirectEnabled; }
    [[nodiscard]] bool             QueryDrawIndirectCountSupported() const noexcept { return DrawIndirectCountEnabled; }
    [[nodiscard]] bool             QueryGeometryShaderSupported() const noexcept { return GeometryShaderEnabled; }
    void                           CmdDrawIndirectCount(
        VkCommandBuffer       CmdBuffer,
        VkBuffer              IndirectBuffer,
        VkDeviceSize          IndirectOffset,
        VkBuffer              CountBuffer,
        VkDeviceSize          CountOffset,
        uint32_t              MaxDrawCount,
        uint32_t              StrideBytes) const noexcept;
    void                           CmdDrawIndexedIndirectCount(
        VkCommandBuffer       CmdBuffer,
        VkBuffer              IndirectBuffer,
        VkDeviceSize          IndirectOffset,
        VkBuffer              CountBuffer,
        VkDeviceSize          CountOffset,
        uint32_t              MaxDrawCount,
        uint32_t              StrideBytes) const noexcept;
    [[nodiscard]] uint32_t         QueryAccelerationScratchAlignment() const noexcept { return AccelerationScratchAlignment; }
    [[nodiscard]] float            QueryTimestampPeriodNs() const noexcept { return TimestampPeriodNs; }
    [[nodiscard]] uint32_t         QueryTimestampValidBits() const noexcept { return TimestampValidBits; }
    [[nodiscard]] uint64_t         QueryBufferDeviceAddress(VkBuffer BufferHandle) const noexcept;

    [[nodiscard]] DeviceBufferResource AllocateBuffer(
        uint64_t              ByteSize,
        VkBufferUsageFlags    UsageMask,
        VkMemoryPropertyFlags RequiredProperties,
        VkMemoryPropertyFlags PreferredProperties = 0u,
        uint64_t              MinimumAlignment    = 0ull) const;

    void ReleaseBuffer(DeviceBufferResource& Resource) const noexcept;

    // Frame-safe buffer recycling. A growth path that runs while a command buffer is still being
    // recorded (engine switch, window resize, level load) cannot destroy the old VkBuffer immediately:
    // the in-flight recording still references it and the submit then latches VK_ERROR_DEVICE_LOST.
    // RetireBuffer parks the resource until the submit that could still reference it has completed on
    // the timeline, and ReclaimRetiredBuffers frees whatever has provably finished.
    void RetireBuffer(DeviceBufferResource& Resource) const noexcept;
    void ReclaimRetiredBuffers(bool ForceAll = false) const noexcept;

    [[nodiscard]] DeviceImageResource AllocateImage2D(
        uint32_t              WidthPx,
        uint32_t              HeightPx,
        VkFormat              Format,
        VkImageUsageFlags     UsageMask,
        VkImageAspectFlags    AspectMask,
        uint32_t              MipLevels = 1u) const;

    [[nodiscard]] VkImageView CreateImageView2DMip(
        VkImage               ImageHandle,
        VkFormat              Format,
        uint32_t              BaseMipLevel,
        uint32_t              LevelCount,
        VkImageAspectFlags    AspectMask = VK_IMAGE_ASPECT_COLOR_BIT) const;

    [[nodiscard]] DeviceImageResource AllocateImage3D(
        uint32_t              WidthPx,
        uint32_t              HeightPx,
        uint32_t              DepthPx,
        VkFormat              Format,
        VkImageUsageFlags     UsageMask,
        VkImageAspectFlags    AspectMask,
        uint32_t              MipLevels = 1u) const;

    [[nodiscard]] VkImageView CreateImageView3DMip(
        VkImage               ImageHandle,
        VkFormat              Format,
        uint32_t              BaseMipLevel,
        uint32_t              LevelCount,
        VkImageAspectFlags    AspectMask = VK_IMAGE_ASPECT_COLOR_BIT) const;

    void ReleaseImage2D(DeviceImageResource& Resource) const noexcept;

    [[nodiscard]] bool AllocateImage2DGroupPooled(
        std::span<const PooledImage2DRequest> Requests,
        PooledMemoryPool&                     OutPool) const;
    void ReleasePooledMemoryPool(PooledMemoryPool& Pool) const noexcept;

    [[nodiscard]] VkShaderModule LoadShaderBinary(const std::filesystem::path& SpirvFilePath) const;

    [[nodiscard]] VkCommandBuffer BeginSingleTimeCommands() const;
    void                          FreeCommandBuffer(VkCommandBuffer CmdBuffer) const noexcept;
    [[nodiscard]] uint64_t        DispatchCommandBufferAsync(VkCommandBuffer CmdBuffer);
    [[nodiscard]] bool            QueryTimelineReached(uint64_t TargetTimelineTick) const noexcept;
    [[nodiscard]] bool            AwaitTimelineTick(uint64_t TargetTimelineTick, uint64_t TimeoutNanoseconds = 5000000000ull) const noexcept;
    [[nodiscard]] uint64_t        QueryCurrentTimelineTick() const noexcept { return (NextTimelineTick > 1ull) ? (NextTimelineTick - 1ull) : 0ull; }
    [[nodiscard]] bool            QueryDeviceLost() const noexcept { return DeviceLostObserved.load(std::memory_order_relaxed); }
    void                          NotifyDeviceLost(const char* OptionalContextTag = nullptr) const noexcept;
    [[nodiscard]] VkResult        QueryLastSubmitResult() const noexcept { return LastSubmitResult.load(std::memory_order_relaxed); }
    [[nodiscard]] bool            QueryWarmPipelineCacheLoaded() const noexcept { return WarmPipelineCacheLoaded; }

    [[nodiscard]] VkPipelineCache      AccessSharedPipelineCache() const noexcept { return SharedPipelineCache; }
    [[nodiscard]] std::vector<uint8_t> ExportSharedIsaRepositoryBytes() const;
    void                               MergeExternalIsaRepository(VkPipelineCache ExternalRepository) noexcept;
    void                               PersistSharedPipelineCache() const noexcept;

private:
    void                          InitializeSharedPipelineCache() noexcept;
    [[nodiscard]] uint32_t SelectMemoryTypeIndex(uint32_t TypeFilterBits, VkMemoryPropertyFlags Properties) const noexcept;

    void*            DynamicLoaderLibrary           = nullptr;        // [-]     - dlopen handle when SwiftShader loader is used
    VkInstance       InstanceHandle                 = VK_NULL_HANDLE; // [-]     - Vulkan 1.2+ instance
    VkPhysicalDevice PhysicalAdapter                = VK_NULL_HANDLE; // [-]     - Selected GPU or SwiftShader CPU ICD
    VkDevice         LogicalDevice                  = VK_NULL_HANDLE; // [-]     - Logical device with Timeline Semaphores
    VkQueue          PrimaryQueue                   = VK_NULL_HANDLE; // [-]     - Unified graphics + compute + transfer queue
    VkCommandPool    PrimaryCommandAllocator        = VK_NULL_HANDLE; // [-]     - Resettable command buffer pool
    VkSemaphore      TimelineSyncHandle             = VK_NULL_HANDLE; // [-]     - Monotonic Vulkan Timeline Semaphore
    VkPipelineCache  SharedPipelineCache            = VK_NULL_HANDLE; // [-]     - Single device-wide persistent ISA pipeline cache
    std::filesystem::path SharedPipelineCachePath   {};               // [-]     - Driver-UUID validated cache path in OS temp directory
    mutable std::size_t   LastPersistedCacheBytes   = 0u;             // [B]     - Last persisted pipeline cache size (skips redundant HDD writes)
    bool             WarmPipelineCacheLoaded        = false;          // [-]     - True when disk ISA pipeline cache loaded on startup
    uint64_t         NextTimelineTick               = 1ull;           // [count] - Next timeline signal counter
    uint64_t         DeviceLocalVramBytes           = 0ull;           // [B]     - Sum of VK_MEMORY_HEAP_DEVICE_LOCAL_BIT heaps
    uint64_t         RebarHostVisibleVramBytes      = 0ull;           // [B]     - Largest DEVICE_LOCAL | HOST_VISIBLE BAR heap (ReBAR)
    uint32_t         VendorId                       = 0u;             // [-]     - PCI vendor ID
    uint32_t         DeviceId                       = 0u;             // [-]     - PCI device ID
    mutable std::atomic<bool>     DeviceLostObserved { false };       // [-]     - Latched true on VK_ERROR_DEVICE_LOST
    mutable std::atomic<VkResult> LastSubmitResult   { VK_SUCCESS };  // [-]     - Most recent vkQueueSubmit VkResult
    uint32_t         QueueOrdinal                   = 0u;             // [idx]   - Selected queue family index
    uint32_t         AccelerationScratchAlignment   = 256u;           // [B]     - minAccelerationStructureScratchOffsetAlignment
    float            TimestampPeriodNs              = 1.0f;           // [ns]    - Nanoseconds per GPU timestamp tick
    uint32_t         TimestampValidBits             = 0u;             // [bits]  - Queue timestamp valid bit width
    bool             UseKhrTimelineEntry            = false;          // [-]     - True when KHR extension entry points are active
    bool             HardwareAccelerated            = false;          // [-]     - True when discrete/integrated GPU is active
    bool             DiscreteGpu                    = false;          // [-]     - True when VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU
    bool             HardwareRayQuerySupported      = false;          // [-]     - True when VK_KHR_acceleration_structure + VK_KHR_ray_query active
    bool             DynamicRenderingEnabled        = false;          // [-]     - True when VK_KHR_dynamic_rendering is active
    bool             Synchronization2Enabled        = false;          // [-]     - True when VK_KHR_synchronization2 is active
    bool             MultiDrawIndirectEnabled       = false;          // [-]     - True when VkPhysicalDeviceFeatures::multiDrawIndirect is enabled
    bool             DrawIndirectCountEnabled       = false;          // [-]     - True when Vulkan 1.2 drawIndirectCount / VK_KHR_draw_indirect_count is enabled
    bool             GeometryShaderEnabled          = false;          // [-]     - True when geometryShader (fragment SV_PrimitiveID) is enabled

    struct RetiredBufferRecord
    {
        DeviceBufferResource Resource      {};      // [-]     - Buffer kept alive past the current submit
        uint64_t             AwaitTimeline = 0ull;   // [count] - Timeline value that must complete before free
    };

    // Mutable because BufferRetired* is touched from const growth paths (Ensure*Capacity).
    mutable std::vector<RetiredBufferRecord> RetiredBuffers {}; // [-] - Frames-in-flight safe recycle queue

    std::string      AdapterName                    { "Uninitialized" }; // [-]  - Physical device name
};

} // namespace Frontier::GeometricRaster
