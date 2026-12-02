/*============================================================================================================================================
                                                        SYSTEMHARDWAREPROFILE.CPP
============================================================================================================================================*/
// 🧩 Cross-platform CPU core/thread topology, NVMe/SSD/HDD storage medium, RAM, and Vulkan GPU/RTX tier capability profiler

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Configuration/SystemHardwareProfile.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winioctl.h>
#elif defined(__linux__)
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#endif

namespace Frontier::Configuration
{

namespace
{

[[nodiscard]] std::string UppercaseAscii(std::string_view Input)
{
    std::string Out(Input);
    for (char& Ch : Out)
    {
        Ch = static_cast<char>(std::toupper(static_cast<unsigned char>(Ch)));
    }
    return Out;
}

[[nodiscard]] bool ContainsToken(std::string_view HaystackUpper, std::string_view NeedleUpper) noexcept
{
    return HaystackUpper.find(NeedleUpper) != std::string_view::npos;
}

// Distinguishes dedicated RT hardware (NVIDIA RTX / Ada / Ampere / Turing-RTX / Workstation RTX, AMD RDNA2+, Intel Arc)
// from NVIDIA's driver-emulated VK_KHR_ray_query on GTX 10-series (Pascal 6GB+) and GTX 16-series (TU116/TU117).
[[nodiscard]] bool EvaluateTrueHardwareRtSupport(
    bool             DriverRayQuerySupported,
    bool             HardwareGpu,
    uint32_t         VendorId,
    std::string_view AdapterName)
{
    if (const char* OverrideEnv = std::getenv("FRONTIER_FORCE_RAY_BACKEND"))
    {
        const std::string Mode = UppercaseAscii(OverrideEnv);
        if (Mode == "CWBVH" || Mode == "CWBVH8" || Mode == "GTX" || Mode == "0" || Mode == "OFF")
        {
            return false;
        }
        if ((Mode == "RTX" || Mode == "HWRT" || Mode == "1" || Mode == "ON") && DriverRayQuerySupported)
        {
            return true;
        }
    }

    if (!DriverRayQuerySupported || !HardwareGpu)
    {
        return false;
    }

    const std::string NameUpper = UppercaseAscii(AdapterName);
    if (ContainsToken(NameUpper, "SWIFTSHADER") || ContainsToken(NameUpper, "LLVMPPIPE") || ContainsToken(NameUpper, "LAVAPIPE"))
    {
        return false;
    }

    // NVIDIA (0x10DE): GeForce GTX / GT / MX / Pascal Quadro P* / Titan X/Xp have NO RT cores even when driver exposes RayQuery.
    if (VendorId == 0x10DEu || ContainsToken(NameUpper, "NVIDIA") || ContainsToken(NameUpper, "GEFORCE"))
    {
        if (ContainsToken(NameUpper, "GTX ") ||
            ContainsToken(NameUpper, "GTX1") ||
            ContainsToken(NameUpper, "GEFORCE GT ") ||
            ContainsToken(NameUpper, "GEFORCE MX") ||
            ContainsToken(NameUpper, "QUADRO P") ||
            ContainsToken(NameUpper, "QUADRO M") ||
            ContainsToken(NameUpper, "QUADRO K") ||
            ContainsToken(NameUpper, "TESLA P") ||
            ContainsToken(NameUpper, "TESLA V100") ||
            ContainsToken(NameUpper, "TITAN V") ||
            ContainsToken(NameUpper, "TITAN X"))
        {
            return false;
        }
        return true;
    }

    // AMD (RDNA2+ RX 6000/7000/9000+), Intel (Arc Alchemist/Battlemage+), Apple/Qualcomm:
    // VK_KHR_ray_query is only exposed when hardware ray-box / ray-tri units are present.
    return true;
}

void ProbeCpuAndMemory(uint32_t& OutPhysicalCores, uint32_t& OutLogicalThreads, uint64_t& OutSystemRamBytes) noexcept
{
    OutLogicalThreads = std::max(1u, std::thread::hardware_concurrency());
    OutPhysicalCores  = OutLogicalThreads;
    OutSystemRamBytes = 0ull;

#if defined(_WIN32)
    MEMORYSTATUSEX MemStatus {};
    MemStatus.dwLength = sizeof(MemStatus);
    if (GlobalMemoryStatusEx(&MemStatus) != 0)
    {
        OutSystemRamBytes = static_cast<uint64_t>(MemStatus.ullTotalPhys);
    }

    DWORD BufBytes = 0;
    (void)GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &BufBytes);
    if (BufBytes > 0)
    {
        std::vector<uint8_t> Raw(BufBytes);
        auto* InfoPtr = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(Raw.data());
        if (GetLogicalProcessorInformationEx(RelationProcessorCore, InfoPtr, &BufBytes) != 0)
        {
            uint32_t CoreCount = 0u;
            std::size_t Offset = 0u;
            while (Offset < BufBytes)
            {
                const auto* Entry = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(Raw.data() + Offset);
                if (Entry->Size == 0u)
                {
                    break;
                }
                if (Entry->Relationship == RelationProcessorCore)
                {
                    ++CoreCount;
                }
                Offset += Entry->Size;
            }
            if (CoreCount > 0u)
            {
                OutPhysicalCores = std::min(CoreCount, OutLogicalThreads);
            }
        }
    }
#elif defined(__linux__)
    struct sysinfo SysInfo {};
    if (sysinfo(&SysInfo) == 0)
    {
        OutSystemRamBytes = static_cast<uint64_t>(SysInfo.totalram) * static_cast<uint64_t>(std::max<unsigned long>(1ul, SysInfo.mem_unit));
    }

    std::error_code Ec {};
    const std::filesystem::path CpuRoot("/sys/devices/system/cpu");
    if (std::filesystem::exists(CpuRoot, Ec))
    {
        std::set<std::string> UniqueCoreLists {};
        for (const auto& Entry : std::filesystem::directory_iterator(CpuRoot, Ec))
        {
            if (Ec)
            {
                break;
            }
            const std::string Name = Entry.path().filename().string();
            if (Name.size() < 4u || Name.compare(0u, 3u, "cpu") != 0 || !std::isdigit(static_cast<unsigned char>(Name[3])))
            {
                continue;
            }
            std::filesystem::path SiblingFile = Entry.path() / "topology" / "core_cpus_list";
            if (!std::filesystem::exists(SiblingFile, Ec))
            {
                SiblingFile = Entry.path() / "topology" / "thread_siblings_list";
            }
            std::ifstream In(SiblingFile);
            std::string Line {};
            if (In && std::getline(In, Line) && !Line.empty())
            {
                UniqueCoreLists.insert(Line);
            }
        }
        if (!UniqueCoreLists.empty())
        {
            OutPhysicalCores = std::min<uint32_t>(static_cast<uint32_t>(UniqueCoreLists.size()), OutLogicalThreads);
        }
    }
#endif
}

[[nodiscard]] StorageMediumKind ProbeStorageMedium(const std::filesystem::path& ProbePath) noexcept
{
    if (const char* OverrideEnv = std::getenv("FRONTIER_FORCE_STORAGE_KIND"))
    {
        const std::string Val = UppercaseAscii(OverrideEnv);
        if (Val == "HDD" || Val == "ROTATIONAL") return StorageMediumKind::RotationalHdd;
        if (Val == "SSD" || Val == "SATA")       return StorageMediumKind::SataSsd;
        if (Val == "NVME")                       return StorageMediumKind::NvmeSsd;
    }

    std::error_code Ec {};
    std::filesystem::path Resolved = ProbePath.empty() ? std::filesystem::current_path(Ec) : ProbePath;
    if (!std::filesystem::exists(Resolved, Ec))
    {
        Resolved = std::filesystem::current_path(Ec);
    }

#if defined(_WIN32)
    const std::filesystem::path Abs = std::filesystem::weakly_canonical(Resolved, Ec);
    const std::wstring RootName     = Abs.root_name().wstring(); // e.g. L"C:"
    if (RootName.size() >= 2u && RootName[1] == L':')
    {
        const std::wstring VolumeDevice = L"\\\\.\\" + RootName.substr(0u, 2u);
        HANDLE VolHandle = CreateFileW(
            VolumeDevice.c_str(),
            0, // Zero access rights required for IOCTL_STORAGE_QUERY_PROPERTY (works unprivileged!)
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr);
        if (VolHandle != INVALID_HANDLE_VALUE)
        {
            bool IsNvme       = false;
            bool KnownPenalty = false;
            bool HasPenalty   = false;

            STORAGE_PROPERTY_QUERY AdapterQuery {};
            AdapterQuery.PropertyId = StorageAdapterProperty;
            AdapterQuery.QueryType  = PropertyStandardQuery;
            uint8_t AdapterBuf[512] {};
            DWORD   BytesReturned = 0;
            if (DeviceIoControl(VolHandle, IOCTL_STORAGE_QUERY_PROPERTY, &AdapterQuery, sizeof(AdapterQuery), AdapterBuf, sizeof(AdapterBuf), &BytesReturned, nullptr) != 0)
            {
                const auto* Desc = reinterpret_cast<const STORAGE_ADAPTER_DESCRIPTOR*>(AdapterBuf);
                if (Desc->BusType == BusTypeNvme)
                {
                    IsNvme = true;
                }
            }

            STORAGE_PROPERTY_QUERY SeekQuery {};
            SeekQuery.PropertyId = StorageDeviceSeekPenaltyProperty;
            SeekQuery.QueryType  = PropertyStandardQuery;
            DEVICE_SEEK_PENALTY_DESCRIPTOR SeekDesc {};
            BytesReturned = 0;
            if (DeviceIoControl(VolHandle, IOCTL_STORAGE_QUERY_PROPERTY, &SeekQuery, sizeof(SeekQuery), &SeekDesc, sizeof(SeekDesc), &BytesReturned, nullptr) != 0 &&
                BytesReturned >= sizeof(DEVICE_SEEK_PENALTY_DESCRIPTOR))
            {
                KnownPenalty = true;
                HasPenalty   = (SeekDesc.IncursSeekPenalty != FALSE);
            }

            CloseHandle(VolHandle);
            if (IsNvme)
            {
                return StorageMediumKind::NvmeSsd;
            }
            if (KnownPenalty)
            {
                return HasPenalty ? StorageMediumKind::RotationalHdd : StorageMediumKind::SataSsd;
            }
        }
    }
    return StorageMediumKind::SataSsd;
#elif defined(__linux__)
    struct stat St {};
    if (stat(Resolved.c_str(), &St) == 0)
    {
        char SysDevPath[128] {};
        std::snprintf(SysDevPath, sizeof(SysDevPath), "/sys/dev/block/%u:%u", major(St.st_dev), minor(St.st_dev));
        std::filesystem::path RealBlock = std::filesystem::weakly_canonical(SysDevPath, Ec);
        if (!Ec && !RealBlock.empty())
        {
            // Walk up from partition (e.g. nvme0n1p1) to parent block device (nvme0n1) if needed
            std::filesystem::path QueueRot = RealBlock / "queue" / "rotational";
            std::filesystem::path DevNode  = RealBlock;
            if (!std::filesystem::exists(QueueRot, Ec) && RealBlock.has_parent_path())
            {
                DevNode  = RealBlock.parent_path();
                QueueRot = DevNode / "queue" / "rotational";
            }
            const std::string DevName = DevNode.filename().string();
            if (DevName.rfind("nvme", 0u) == 0u)
            {
                return StorageMediumKind::NvmeSsd;
            }
            std::ifstream RotIn(QueueRot);
            int Rotational = -1;
            if (RotIn && (RotIn >> Rotational))
            {
                return (Rotational == 0) ? StorageMediumKind::SataSsd : StorageMediumKind::RotationalHdd;
            }
        }
    }
    return StorageMediumKind::SataSsd;
#else
    return StorageMediumKind::SataSsd;
#endif
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                    PUBLIC OPERATIONS
//------------------------------------------------------------------------------------------------------------------------

const char* QueryStorageMediumLabel(StorageMediumKind Kind) noexcept
{
    switch (Kind)
    {
        case StorageMediumKind::RotationalHdd: return "HDD (Sequential Pack)";
        case StorageMediumKind::SataSsd:       return "SSD";
        case StorageMediumKind::NvmeSsd:       return "NVMe SSD";
        case StorageMediumKind::Unknown:
        default:                               return "Storage-Auto";
    }
}

const char* QueryGpuCapabilityTierLabel(GpuCapabilityTier Tier) noexcept
{
    switch (Tier)
    {
        case GpuCapabilityTier::EnthusiastHardwareRtx: return "Tier5-EnthusiastRTX";
        case GpuCapabilityTier::DiscreteHardwareRtx:   return "Tier4-HardwareRTX";
        case GpuCapabilityTier::DiscreteMidHighGtx:    return "Tier3-MidHighGTX";
        case GpuCapabilityTier::DiscreteLowVramGtx:    return "Tier2-LowVramGTX";
        case GpuCapabilityTier::IntegratedGpu:         return "Tier1-IntegratedGPU";
        case GpuCapabilityTier::SoftwareOrCpu:
        default:                                       return "Tier0-SoftwareCPU";
    }
}

std::filesystem::path ResolvePersistentRenderCacheDirectory(const std::filesystem::path& HintPath)
{
    std::error_code Ec {};
    auto FindRepoRoot = [&](std::filesystem::path Cursor) -> std::filesystem::path
    {
        for (int Depth = 0; Depth < 8 && !Cursor.empty(); ++Depth)
        {
            if (std::filesystem::exists(Cursor / "EngineContent", Ec) ||
                std::filesystem::exists(Cursor / "Projects" / "AutoSpace", Ec))
            {
                return Cursor;
            }
            if (!Cursor.has_parent_path() || Cursor == Cursor.parent_path())
            {
                break;
            }
            Cursor = Cursor.parent_path();
        }
        return {};
    };

    std::filesystem::path Root = !HintPath.empty() ? FindRepoRoot(HintPath) : std::filesystem::path {};
    if (Root.empty())
    {
        std::filesystem::path ExeDir {};
#if defined(_WIN32)
        wchar_t ModuleBuf[MAX_PATH * 4] {};
        const DWORD Len = GetModuleFileNameW(nullptr, ModuleBuf, static_cast<DWORD>(sizeof(ModuleBuf) / sizeof(wchar_t)));
        if (Len > 0u && Len < (sizeof(ModuleBuf) / sizeof(wchar_t)))
        {
            ExeDir = std::filesystem::path(ModuleBuf).parent_path();
        }
#elif defined(__linux__)
        const std::filesystem::path ExeLink = std::filesystem::read_symlink("/proc/self/exe", Ec);
        if (!Ec && !ExeLink.empty())
        {
            ExeDir = ExeLink.parent_path();
        }
#endif
        if (!ExeDir.empty())
        {
            Root = FindRepoRoot(ExeDir);
        }
    }
    if (Root.empty())
    {
        Root = FindRepoRoot(std::filesystem::current_path(Ec));
    }
#ifdef FRONTIER_REPO_ROOT_DIR
    if (Root.empty())
    {
        Root = FindRepoRoot(std::filesystem::path(FRONTIER_REPO_ROOT_DIR));
    }
#endif
    if (!Root.empty())
    {
        return Root / ".cache";
    }
    return std::filesystem::current_path(Ec) / ".cache";
}

SystemHardwareProfile ProbeSystemHardwareProfile(
    const GeometricRaster::VulkanInterchange* OptionalDevice,
    const std::filesystem::path&              CacheProbePath)
{
    SystemHardwareProfile Profile {};
    ProbeCpuAndMemory(Profile.PhysicalCoreCount, Profile.LogicalThreadCount, Profile.SystemRamBytes);

    const std::filesystem::path EffectiveProbePath = CacheProbePath.empty()
        ? ResolvePersistentRenderCacheDirectory()
        : CacheProbePath;
    Profile.StorageKind              = ProbeStorageMedium(EffectiveProbePath);
    Profile.PreferSequentialBakePack = (Profile.StorageKind == StorageMediumKind::RotationalHdd);

    // Scale parallel CPU worker lanes to physical core & logical thread counts without starving OS/window responsiveness:
    // - <= 2 cores: 2 lanes max
    // - 3..4 physical cores (low-end quad-core): reserve 1 thread for UI/DWM event pump (3..7 lanes)
    // - 6..8 physical cores (mid-range): Logical - 2 lanes
    // - 12+ physical cores (high-end desktop/workstation): up to 28 lanes
    if (Profile.PhysicalCoreCount <= 2u)
    {
        Profile.RecommendedBakeWorkerThreads = std::min(2u, Profile.LogicalThreadCount);
    }
    else if (Profile.PhysicalCoreCount <= 4u)
    {
        Profile.RecommendedBakeWorkerThreads = std::clamp(
            Profile.LogicalThreadCount > 1u ? Profile.LogicalThreadCount - 1u : 1u,
            2u,
            6u);
    }
    else
    {
        Profile.RecommendedBakeWorkerThreads = std::clamp(
            Profile.LogicalThreadCount > 2u ? Profile.LogicalThreadCount - 2u : Profile.LogicalThreadCount,
            4u,
            28u);
    }

    switch (Profile.StorageKind)
    {
        case StorageMediumKind::RotationalHdd:
            Profile.RecommendedDiskIoThreads = 1u;
            break;
        case StorageMediumKind::NvmeSsd:
            Profile.RecommendedDiskIoThreads = std::min(8u, Profile.RecommendedBakeWorkerThreads);
            break;
        case StorageMediumKind::SataSsd:
        case StorageMediumKind::Unknown:
        default:
            Profile.RecommendedDiskIoThreads = std::min(4u, Profile.RecommendedBakeWorkerThreads);
            break;
    }

    if (OptionalDevice != nullptr && OptionalDevice->Ready())
    {
        Profile.AdapterName               = std::string(OptionalDevice->QueryAdapterName());
        Profile.VendorId                  = OptionalDevice->QueryVendorId();
        Profile.DeviceId                  = OptionalDevice->QueryDeviceId();
        Profile.HardwareGpu               = OptionalDevice->QueryHardwareAccelerated();
        Profile.DiscreteGpu               = OptionalDevice->QueryIsDiscreteGpu();
        Profile.DeviceLocalVramBytes      = OptionalDevice->QueryDeviceLocalVramBytes();
        Profile.RebarHostVisibleVramBytes = OptionalDevice->QueryRebarHostVisibleVramBytes();
        Profile.DriverExposesRayQuery     = OptionalDevice->QueryHardwareRayQuerySupported();
        Profile.TrueHardwareRtCores       = EvaluateTrueHardwareRtSupport(
            Profile.DriverExposesRayQuery,
            Profile.HardwareGpu,
            Profile.VendorId,
            Profile.AdapterName);

        constexpr uint64_t SixGiB = 6ull * 1024ull * 1024ull * 1024ull;
        constexpr uint64_t TenGiB = 10ull * 1024ull * 1024ull * 1024ull;

        if (!Profile.HardwareGpu)
        {
            Profile.GpuTier                     = GpuCapabilityTier::SoftwareOrCpu;
            Profile.StrictVramPoolEviction      = true;
            Profile.UseCompactFp16Intermediates = true;
            Profile.DefaultRenderEngineOrdinal  = 1u; // OpenPbrDirect
            Profile.DefaultQualityTier          = 2u;
            Profile.MaxSafeHighEndTracePixels   = 640ull * 384ull;
        }
        else if (!Profile.DiscreteGpu && !Profile.TrueHardwareRtCores)
        {
            Profile.GpuTier                     = GpuCapabilityTier::IntegratedGpu;
            Profile.StrictVramPoolEviction      = true;
            Profile.UseCompactFp16Intermediates = true;
            Profile.DefaultRenderEngineOrdinal  = 1u; // OpenPbrDirect
            Profile.DefaultQualityTier          = 2u;
            Profile.MaxSafeHighEndTracePixels   = 960ull * 540ull;
        }
        else if (Profile.TrueHardwareRtCores)
        {
            const bool Enthusiast = (Profile.DeviceLocalVramBytes >= TenGiB);
            Profile.GpuTier                     = Enthusiast
                ? GpuCapabilityTier::EnthusiastHardwareRtx
                : GpuCapabilityTier::DiscreteHardwareRtx;
            Profile.StrictVramPoolEviction      = (Profile.DeviceLocalVramBytes < SixGiB);
            Profile.UseCompactFp16Intermediates = !Enthusiast;
            Profile.DefaultRenderEngineOrdinal  = 2u; // SurfelGi (with RTX RayQuery active!)
            Profile.DefaultQualityTier          = Enthusiast ? 4u : 3u;
            Profile.MaxSafeHighEndTracePixels   = Enthusiast ? (3840ull * 2160ull) : (2560ull * 1440ull);
        }
        else if (Profile.DeviceLocalVramBytes < SixGiB)
        {
            // GTX 1650 SUPER (4 GB) / GTX 1650 / RX 570 4GB / etc.
            Profile.GpuTier                     = GpuCapabilityTier::DiscreteLowVramGtx;
            Profile.StrictVramPoolEviction      = true;
            Profile.UseCompactFp16Intermediates = true;
            Profile.DefaultRenderEngineOrdinal  = 2u; // 3D Surfel GI
            Profile.DefaultQualityTier          = 3u;
            Profile.MaxSafeHighEndTracePixels   = 1152ull * 648ull; // Safe ~746k px TDR & VRAM ceiling on 4 GB GTX
        }
        else
        {
            // GTX 1070 / 1080 / 1080 Ti / 1660 SUPER / 1660 Ti (6..11 GB VRAM, no RT cores)
            Profile.GpuTier                     = GpuCapabilityTier::DiscreteMidHighGtx;
            Profile.StrictVramPoolEviction      = false;
            Profile.UseCompactFp16Intermediates = true;
            Profile.DefaultRenderEngineOrdinal  = 2u;
            Profile.DefaultQualityTier          = 3u;
            Profile.MaxSafeHighEndTracePixels   = 1920ull * 1080ull;
        }
    }

    return Profile;
}

const SystemHardwareProfile& QueryActiveSystemHardwareProfile(
    const GeometricRaster::VulkanInterchange* OptionalDevice,
    const std::filesystem::path&              CacheProbePath)
{
    static std::mutex            Guard {};
    static SystemHardwareProfile ActiveProfile {};
    static bool                  Initialized = false;
    static bool                  HasGpuInfo  = false;

    std::lock_guard<std::mutex> Lock(Guard);
    const bool DeviceProvided = (OptionalDevice != nullptr && OptionalDevice->Ready());
    if (!Initialized || (DeviceProvided && !HasGpuInfo))
    {
        ActiveProfile = ProbeSystemHardwareProfile(OptionalDevice, CacheProbePath);
        Initialized   = true;
        HasGpuInfo    = DeviceProvided;
    }
    return ActiveProfile;
}

std::string SystemHardwareProfile::FormatSummaryLine() const
{
    const double VramGiB = static_cast<double>(DeviceLocalVramBytes) / (1024.0 * 1024.0 * 1024.0);
    const double RamGiB  = static_cast<double>(SystemRamBytes)       / (1024.0 * 1024.0 * 1024.0);
    char Buffer[512] {};
    std::snprintf(
        Buffer,
        sizeof(Buffer),
        "%s | GPU: %s (%.2f GiB VRAM, TrueRT=%s, RayQueryExt=%s) | CPU: %uC/%uT (BakeLanes=%u) | RAM: %.1f GiB | Storage: %s (IOLanes=%u)",
        QueryGpuCapabilityTierLabel(GpuTier),
        AdapterName.empty() ? "CPU" : AdapterName.c_str(),
        VramGiB,
        TrueHardwareRtCores ? "YES" : "NO",
        DriverExposesRayQuery ? "YES" : "NO",
        PhysicalCoreCount,
        LogicalThreadCount,
        RecommendedBakeWorkerThreads,
        RamGiB,
        QueryStorageMediumLabel(StorageKind),
        RecommendedDiskIoThreads);
    return std::string(Buffer);
}

} // namespace Frontier::Configuration
