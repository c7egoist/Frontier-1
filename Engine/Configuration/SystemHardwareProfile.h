/*============================================================================================================================================
                                                        SYSTEMHARDWAREPROFILE.H
============================================================================================================================================*/
// 🧩 Cross-platform CPU core/thread topology, NVMe/SSD/HDD storage medium, RAM, and Vulkan GPU/RTX tier capability profiler

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include <cstdint>
#include <filesystem>
#include <string>

namespace Frontier::GeometricRaster
{
class VulkanInterchange;
}

namespace Frontier::Configuration
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class StorageMediumKind : uint8_t
{
    Unknown       = 0u,
    RotationalHdd = 1u,
    SataSsd       = 2u,
    NvmeSsd       = 3u,
};

enum class GpuCapabilityTier : uint8_t
{
    SoftwareOrCpu         = 0u, // [-] - CPU / SwiftShader fallback
    IntegratedGpu         = 1u, // [-] - Shared-memory iGPU
    DiscreteLowVramGtx    = 2u, // [-] - Discrete GPU < 6 GiB VRAM without RT cores (e.g. GTX 1650 SUPER 4 GB)
    DiscreteMidHighGtx    = 3u, // [-] - Discrete GPU >= 6 GiB VRAM without RT cores (e.g. GTX 1070/1080/1660 Ti)
    DiscreteHardwareRtx   = 4u, // [-] - True hardware RT cores (RTX / RDNA2+ / Arc) with < 10 GiB VRAM
    EnthusiastHardwareRtx = 5u, // [-] - True hardware RT cores with >= 10 GiB VRAM (RTX 3080/4070Ti/4080/4090+)
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct SystemHardwareProfile
{
    // CPU & System Memory
    uint32_t          PhysicalCoreCount            = 1u;   // [cores]   - Physical processor cores (excluding SMT siblings)
    uint32_t          LogicalThreadCount           = 1u;   // [threads] - Hardware logical threads (including SMT/HT)
    uint64_t          SystemRamBytes               = 0ull; // [B]       - Total installed physical RAM

    // Storage Medium
    StorageMediumKind StorageKind                  = StorageMediumKind::Unknown;
    bool              PreferSequentialBakePack     = false; // [-] - True on HDD to avoid multi-file random seek penalties

    // GPU & Raytracing Capabilities
    GpuCapabilityTier GpuTier                      = GpuCapabilityTier::SoftwareOrCpu;
    std::string       AdapterName                  {};
    uint32_t          VendorId                     = 0u;
    uint32_t          DeviceId                     = 0u;
    uint64_t          DeviceLocalVramBytes         = 0ull; // [B] - Total DEVICE_LOCAL heap bytes
    uint64_t          RebarHostVisibleVramBytes    = 0ull; // [B] - DEVICE_LOCAL | HOST_VISIBLE BAR size (ReBAR >= 256 MiB)
    bool              HardwareGpu                  = false;
    bool              DiscreteGpu                  = false;
    bool              DriverExposesRayQuery        = false; // [-] - VK_KHR_acceleration_structure + VK_KHR_ray_query present
    bool              TrueHardwareRtCores          = false; // [-] - Dedicated RT silicon (excludes emulated Pascal/GTX 16xx)

    // Derived Automatic Scaling Budgets
    uint32_t          RecommendedBakeWorkerThreads = 1u;   // [threads] - Parallel CPU lanes for CWBVH8 & Surfel LOD baking
    uint32_t          RecommendedDiskIoThreads     = 1u;   // [threads] - Concurrent disk cache reader/writer lanes
    bool              StrictVramPoolEviction       = true; // [-]       - Evict inactive engine pools on switch (< 6 GiB VRAM)
    bool              UseCompactFp16Intermediates  = true; // [-]       - Prefer half-float / compact G-Buffer & SVGF targets
    uint32_t          DefaultRenderEngineOrdinal   = 2u;   // [idx]     - Recommended startup WorldRenderEngine ordinal
    uint32_t          DefaultQualityTier           = 3u;   // [1..4]    - Recommended startup quality tier
    uint64_t          MaxSafeHighEndTracePixels    = 0ull; // [px]      - Auto internal pixel cap for High-End GI TDR safety

    [[nodiscard]] std::string FormatSummaryLine() const;
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       OPERATIONS
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] const char* QueryStorageMediumLabel(StorageMediumKind Kind) noexcept;
[[nodiscard]] const char* QueryGpuCapabilityTierLabel(GpuCapabilityTier Tier) noexcept;

// Probes OS CPU/RAM/Storage capabilities and combines them with optional Vulkan adapter capabilities.
[[nodiscard]] SystemHardwareProfile ProbeSystemHardwareProfile(
    const GeometricRaster::VulkanInterchange* OptionalDevice = nullptr,
    const std::filesystem::path&              CacheProbePath = {});

// Accesses or updates the process-wide cached SystemHardwareProfile singleton.
[[nodiscard]] const SystemHardwareProfile& QueryActiveSystemHardwareProfile(
    const GeometricRaster::VulkanInterchange* OptionalDevice = nullptr,
    const std::filesystem::path&              CacheProbePath = {});

// Resolves a deterministic, CWD-independent disk cache root directory for baked rendering artifacts (.cwbvh8, .fslh, packs).
[[nodiscard]] std::filesystem::path ResolvePersistentRenderCacheDirectory(
    const std::filesystem::path& HintPath = {});

} // namespace Frontier::Configuration
