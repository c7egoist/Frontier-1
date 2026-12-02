/*============================================================================================================================================
                                                    WORLDHARDWARERTACCELERATOR.H
============================================================================================================================================*/
// 🧩 Hardware RTX VK_KHR_acceleration_structure per-asset BLAS pool & per-frame dynamic TLAS builder for world rendering & GI

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Engine/SpatialAcceleration/CompressedBvh8Accelerator.h"

#include <span>
#include <vector>

namespace Frontier::GeometricRaster
{

struct WorldHardwareRtBlasInput
{
    const float* FlatPositionsFloat3 = nullptr; // [9 * TriangleCount] tightly packed V0,V1,V2 float3s
    uint32_t     TriangleCount       = 0u;
    bool         AllTrianglesOpaque  = true;
};

class WorldHardwareRtAccelerator
{
public:
    WorldHardwareRtAccelerator() = default;
    ~WorldHardwareRtAccelerator();

    WorldHardwareRtAccelerator(const WorldHardwareRtAccelerator&)            = delete;
    WorldHardwareRtAccelerator& operator=(const WorldHardwareRtAccelerator&) = delete;

    void ReleaseResources() noexcept;

    // Builds per-asset VK_KHR_acceleration_structure BLASes on the GPU RT builder in one batched command submission.
    [[nodiscard]] bool BuildBlasTable(
        VulkanInterchange*                        BoundDevice,
        std::span<const WorldHardwareRtBlasInput> BlasInputs);

    // Rebuilds (or records) the world TLAS matching OutTlas.TlasInstances (instanceCustomIndex == InstSlot).
    // If OptionalActiveCmd != VK_NULL_HANDLE, records the host-coherent upload + TLAS build + compute barrier inline;
    // otherwise submits and waits on the primary queue.
    [[nodiscard]] bool RebuildTopLevelFromTlasBuild(
        const SpatialAcceleration::CompressedBvh8TlasBuild& TlasBuild,
        VkCommandBuffer                                     OptionalActiveCmd = VK_NULL_HANDLE);

    [[nodiscard]] bool                       IsReady() const noexcept { return TopLevelReady && TopLevelAccel != VK_NULL_HANDLE; }
    [[nodiscard]] VkAccelerationStructureKHR QueryTopLevelHandle() const noexcept { return TopLevelAccel; }
    [[nodiscard]] uint32_t                   QueryBlasCount() const noexcept { return static_cast<uint32_t>(BlasEntries.size()); }
    [[nodiscard]] uint32_t                   QueryInstanceCount() const noexcept { return ActiveInstanceCount; }

private:
    struct ResidentBlasEntry
    {
        DeviceBufferResource       StorageBuffer {};
        VkAccelerationStructureKHR AccelHandle   = VK_NULL_HANDLE;
        VkDeviceAddress            DeviceAddress = 0ull;
        uint32_t                   TriangleCount = 0u;
    };

    VulkanInterchange*             DeviceOwner          = nullptr;
    std::vector<ResidentBlasEntry> BlasEntries          {};
    DeviceBufferResource           InstanceUploadBuffer {};
    DeviceBufferResource           TlasStorageBuffer    {};
    DeviceBufferResource           TlasScratchBuffer    {};
    VkAccelerationStructureKHR     TopLevelAccel        = VK_NULL_HANDLE;
    uint32_t                       ActiveInstanceCount  = 0u;
    bool                           TopLevelReady        = false;
};

} // namespace Frontier::GeometricRaster
