/*============================================================================================================================================
                                                        SYSTEMHARDWAREPROFILE.H
============================================================================================================================================*/
// 🧩 Unified GPU, CPU, Storage & System RAM capability detector governing GTX/RTX acceleration paths, low-VRAM budgets,
//    multithreaded startup baking worker pools, and SSD vs rotational HDD disk cache packing.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace Frontier::GeometricRaster
{
class VulkanInterchange;
}

namespace Frontier::Configuration
{

enum class HardwareGpuTier : uint8_t
{
    SoftwareCpuIcd           = 0u, // [-] - SwiftShader / llvmpipe software ICD
    LowEndIntegratedOrBudget = 1u, // [-] - Integrated GPU or discrete < 4.5 GiB VRAM without RT cores
    MidRangeGtx              = 2u, // [-] - Discrete GTX / non-RT GPU or < 6 GiB adapter (software CWBVH8 path)
    HighEndRtx               = 3u, // [-] - True hardware RT-core GPU (RTX 20+, RDNA2+, Arc) with >= 6 GiB VRAM
};

enum class HardwareStorageClass : uint8_t
{
    Unknown       = 0u,
    RotationalHdd = 1u, // [-] - Mechanical spinning disk (incurs seek penalty -> prefer sequential .FrontierBakePack)
    SolidStateSsd = 2u, // [-] - SATA / AHCI / virtual non-rotational SSD
    NvmeSsd       = 3u, // [-] - High-queue-depth PCIe NVMe SSD
};

struct SystemHardwareProfile
{
    // GPU capabilities
    std::string          AdapterName                   { "Uninitialized" };
    uint32_t             VendorId                      = 0u;
    uint32_t             DeviceId                      = 0u;
    uint64_t             DeviceLocalVramBytes          = 0ull;
    HardwareGpuTier      GpuTier                       = HardwareGpuTier::SoftwareCpuIcd;
    bool                 HardwareAcceleratedGpu        = false;
    bool                 DriverReportsRayQuery         = false;
    bool                 TrueHardwareRayQuery          = false; // False on Pascal GTX 10xx / Turing GTX 16xx / CPU ICD!
    bool                 LowVramBudgetMode             = true;  // True when DeviceLocalVramBytes < 6 GiB or software ICD

    // CPU capabilities
    uint32_t             PhysicalCpuCores              = 1u;
    uint32_t             LogicalCpuThreads             = 1u;
    uint32_t             RecommendedBakeWorkerCount    = 1u;

    // System RAM & Storage capabilities
    uint64_t             TotalSystemRamBytes           = 0ull;
    HardwareStorageClass StorageTier                   = HardwareStorageClass::Unknown;
    bool                 PreferSequentialBakePack      = false; // True on RotationalHdd to eliminate small-file seek storms

    [[nodiscard]] static SystemHardwareProfile Detect(
        const GeometricRaster::VulkanInterchange* OptionalDevice,
        const std::filesystem::path&              WorkspaceProbePath = {});

    // Pure classification helper (exposed for deterministic unit testing across GTX 1650S, GTX 1080 Ti, RTX 4070, RX 7800 XT, SwiftShader)
    [[nodiscard]] static SystemHardwareProfile ClassifySyntheticAdapter(
        std::string_view     AdapterTitle,
        uint32_t             VendorIdValue,
        uint32_t             DeviceIdValue,
        uint64_t             VramBytes,
        bool                 IsHardwareGpu,
        bool                 VkRayQuerySupported,
        uint32_t             PhysCores,
        uint32_t             LogThreads,
        uint64_t             SysRamBytes,
        HardwareStorageClass StorageKind);

    static void                          PublishProcessProfile(const SystemHardwareProfile& Profile);
    [[nodiscard]] static SystemHardwareProfile QueryProcessProfile();

    [[nodiscard]] std::string FormatDiagnosticLine() const;
    void                      AppendToTimingLog(const std::filesystem::path& RepoRoot) const;
};

[[nodiscard]] const char* ToString(HardwareGpuTier Tier) noexcept;
[[nodiscard]] const char* ToString(HardwareStorageClass Storage) noexcept;

} // namespace Frontier::Configuration
