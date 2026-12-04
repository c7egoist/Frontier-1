/*============================================================================================================================================
                                                    WORLDHARDWARERTACCELERATOR.H
============================================================================================================================================*/
// 🧩 Compacted per-asset GPU BLAS + dynamic GPU TLAS manager (VK_KHR_acceleration_structure + VK_KHR_ray_query)
//    aligned 1:1 with CompressedBvh8Accelerator's instance & GpuCwbvhTriShading64 primitive indices.
//    Active strictly when SystemHardwareProfile::TrueHardwareRayQuery == true (never on GTX / Pascal / CPU ICD).

#pragma once

#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Engine/SpatialAcceleration/CompressedBvh8Accelerator.h"

#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

namespace Frontier::SpatialAcceleration
{

// Instance visibility / shadow cull masks encoded into VkAccelerationStructureInstanceKHR::mask:
inline constexpr uint32_t kHwRtMaskVisibleAny        = 0x01u; // Closest-hit primary/GI/reflection rays
inline constexpr uint32_t kHwRtMaskOpaqueShadow      = 0x02u; // Fast opaque shadow AnyHit rays
inline constexpr uint32_t kHwRtMaskThinGlassShadow   = 0x04u; // Automotive thin-glass shadow rays

class WorldHardwareRtAccelerator
{
public:
    WorldHardwareRtAccelerator() = default;
    ~WorldHardwareRtAccelerator() noexcept;

    WorldHardwareRtAccelerator(const WorldHardwareRtAccelerator&)            = delete;
    WorldHardwareRtAccelerator& operator=(const WorldHardwareRtAccelerator&) = delete;

    [[nodiscard]] bool Initialize(GeometricRaster::VulkanInterchange& Device) noexcept;
    void               Teardown() noexcept;
    void               PurgeSceneResidency() noexcept;

    // Synchronizes compacted per-asset GPU BLASes + dynamic GPU TLAS aligned 1:1 with TlasInstances!
    [[nodiscard]] bool SynchronizeScene(
        std::span<const ClusterPyramid* const>        UniqueAssets,
        std::span<const GpuCwbvhTlasInstance128>      BuiltTlasInstances,
        std::span<const uint32_t>                     InstanceBlasOrdinals,
        uint64_t                                      BlasTableSig,
        uint64_t                                      TlasTransformSig,
        uint64_t                                      MaterialOpaqueSig,
        const std::vector<uint8_t>*                   MaterialOpaqueFlags);

    [[nodiscard]] bool                       QueryActive() const noexcept    { return EnabledForTrueRtx; }
    [[nodiscard]] bool                       QueryTlasReady() const noexcept { return EnabledForTrueRtx && TopLevelAccel != VK_NULL_HANDLE; }
    [[nodiscard]] VkAccelerationStructureKHR AccessTlas() const noexcept     { return TopLevelAccel; }
    [[nodiscard]] uint64_t                   QueryCompactedBlasBytes() const noexcept { return TotalCompactedBlasBytes; }

private:
    struct CachedGpuBlas
    {
        VkAccelerationStructureKHR            Handle        = VK_NULL_HANDLE;
        GeometricRaster::DeviceBufferResource StorageBuffer {};
        uint64_t                              DeviceAddress = 0ull;
        uint64_t                              ByteSize      = 0ull;
        uint32_t                              TriangleCount = 0u;
    };

    struct RetiredTlasEntry
    {
        uint64_t                              SafeTick       = 0ull;
        VkAccelerationStructureKHR            Handle         = VK_NULL_HANDLE;
        GeometricRaster::DeviceBufferResource StorageBuffer  {};
        GeometricRaster::DeviceBufferResource InstanceBuffer {};
        GeometricRaster::DeviceBufferResource ScratchBuffer  {};
    };

    [[nodiscard]] bool BuildCompactedGpuBlasForPyramid(
        const ClusterPyramid&       Pyramid,
        const std::vector<uint8_t>* MaterialOpaqueFlags,
        CachedGpuBlas&              OutBlas);

    void ReapRetiredTlas(bool ForceAll) noexcept;

    GeometricRaster::VulkanInterchange*           BoundDevice             = nullptr;
    bool                                          EnabledForTrueRtx       = false;
    uint64_t                                      CachedBlasTableSig      = 0ull;
    uint64_t                                      CachedTlasTransformSig  = 0ull;
    uint64_t                                      TotalCompactedBlasBytes = 0ull;

    std::unordered_map<uint64_t, CachedGpuBlas>   BlasByContentHash       {};
    std::vector<uint64_t>                         ActiveBlasAddresses     {};

    VkAccelerationStructureKHR                    TopLevelAccel           = VK_NULL_HANDLE;
    GeometricRaster::DeviceBufferResource         TopLevelStorageBuffer   {};
    GeometricRaster::DeviceBufferResource         TopLevelInstanceBuffer  {};
    GeometricRaster::DeviceBufferResource         TopLevelScratchBuffer   {};
    std::vector<RetiredTlasEntry>                 RetiredTlasList         {};
};

} // namespace Frontier::SpatialAcceleration
