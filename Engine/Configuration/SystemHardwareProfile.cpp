/*============================================================================================================================================
                                                       SYSTEMHARDWAREPROFILE.CPP
============================================================================================================================================*/

#include "Engine/Configuration/SystemHardwareProfile.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winioctl.h>
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#elif defined(__linux__)
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/sysinfo.h>
#include <unistd.h>
#endif

namespace Frontier::Configuration
{

namespace
{

std::mutex            GProcessProfileMutex {};
SystemHardwareProfile GProcessProfile      {};
bool                  GProcessProfileValid = false;

[[nodiscard]] std::string ToUpperAscii(std::string_view Input)
{
    std::string Out(Input);
    for (char& Ch : Out)
    {
        Ch = static_cast<char>(std::toupper(static_cast<unsigned char>(Ch)));
    }
    return Out;
}

[[nodiscard]] bool IsNvidiaPascalOrNonRtGtx(uint32_t VendorId, uint32_t DeviceId, std::string_view UpperName) noexcept
{
    if (UpperName.find("GTX ") != std::string_view::npos ||
        UpperName.find("GEFORCE GTX") != std::string_view::npos ||
        UpperName.find("GT 10") != std::string_view::npos ||
        UpperName.find("QUADRO P") != std::string_view::npos ||
        UpperName.find("TESLA P") != std::string_view::npos ||
        UpperName.find("TITAN X") != std::string_view::npos ||
        UpperName.find("TITAN XP") != std::string_view::npos)
    {
        return true;
    }
    // NVIDIA PCI vendor 0x10DE: Pascal GP10x (0x1B80..0x1D81) & Turing TU116/TU117 GTX 16xx (0x1F82..0x21D1)
    if (VendorId == 0x10DEu)
    {
        if ((DeviceId >= 0x1B80u && DeviceId <= 0x1D81u) ||
            (DeviceId >= 0x2182u && DeviceId <= 0x21D1u))
        {
            return true;
        }
    }
    return false;
}

void DetectHostCpuTopology(uint32_t& OutPhysicalCores, uint32_t& OutLogicalThreads) noexcept
{
    const uint32_t HwConc = std::max(1u, std::thread::hardware_concurrency());
    OutLogicalThreads     = HwConc;
    OutPhysicalCores      = HwConc;

#if defined(_WIN32)
    DWORD ByteLength = 0;
    (void)GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &ByteLength);
    if (ByteLength > 0)
    {
        std::string Buffer(ByteLength, '\0');
        auto* Ptr = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(Buffer.data());
        if (GetLogicalProcessorInformationEx(RelationProcessorCore, Ptr, &ByteLength))
        {
            uint32_t PhysCount = 0u;
            DWORD    Offset    = 0;
            while (Offset < ByteLength)
            {
                const auto* Entry = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(Buffer.data() + Offset);
                if (Entry->Relationship == RelationProcessorCore)
                {
                    ++PhysCount;
                }
                if (Entry->Size == 0) break;
                Offset += Entry->Size;
            }
            if (PhysCount > 0u)
            {
                OutPhysicalCores = PhysCount;
            }
        }
    }
#elif defined(__APPLE__)
    int32_t Phys = 0;
    size_t  Len  = sizeof(Phys);
    if (sysctlbyname("hw.physicalcpu", &Phys, &Len, nullptr, 0) == 0 && Phys > 0)
    {
        OutPhysicalCores = static_cast<uint32_t>(Phys);
    }
#elif defined(__linux__)
    std::ifstream CpuInfo("/proc/cpuinfo");
    if (CpuInfo.is_open())
    {
        std::set<std::pair<int, int>> UniqueCores {};
        int CurPkg  = 0;
        int CurCore = -1;
        std::string Line {};
        while (std::getline(CpuInfo, Line))
        {
            if (Line.empty())
            {
                if (CurCore >= 0)
                {
                    UniqueCores.emplace(CurPkg, CurCore);
                }
                CurPkg  = 0;
                CurCore = -1;
                continue;
            }
            const auto Colon = Line.find(':');
            if (Colon == std::string::npos) continue;
            if (Line.rfind("physical id", 0u) == 0u)
            {
                CurPkg = std::atoi(Line.c_str() + Colon + 1u);
            }
            else if (Line.rfind("core id", 0u) == 0u)
            {
                CurCore = std::atoi(Line.c_str() + Colon + 1u);
            }
        }
        if (CurCore >= 0)
        {
            UniqueCores.emplace(CurPkg, CurCore);
        }
        if (!UniqueCores.empty())
        {
            OutPhysicalCores = static_cast<uint32_t>(UniqueCores.size());
        }
    }
#endif
    OutPhysicalCores = std::clamp(OutPhysicalCores, 1u, OutLogicalThreads);
}

[[nodiscard]] uint64_t DetectHostSystemRamBytes() noexcept
{
#if defined(_WIN32)
    MEMORYSTATUSEX Mem {};
    Mem.dwLength = sizeof(Mem);
    if (GlobalMemoryStatusEx(&Mem))
    {
        return static_cast<uint64_t>(Mem.ullTotalPhys);
    }
#elif defined(__APPLE__)
    uint64_t MemBytes = 0ull;
    size_t   Len      = sizeof(MemBytes);
    if (sysctlbyname("hw.memsize", &MemBytes, &Len, nullptr, 0) == 0)
    {
        return MemBytes;
    }
#elif defined(__linux__)
    struct sysinfo Info {};
    if (sysinfo(&Info) == 0 && Info.totalram > 0)
    {
        return static_cast<uint64_t>(Info.totalram) * static_cast<uint64_t>(std::max(1u, Info.mem_unit));
    }
#endif
    return 8ull * 1024ull * 1024ull * 1024ull;
}

[[nodiscard]] HardwareStorageClass DetectWorkspaceStorageClass(const std::filesystem::path& ProbePath) noexcept
{
    std::error_code Ec {};
    const std::filesystem::path Target = ProbePath.empty() ? std::filesystem::current_path(Ec) : ProbePath;
#if defined(__linux__)
    struct stat St {};
    if (::stat(Target.c_str(), &St) == 0)
    {
        const unsigned int Maj = major(St.st_dev);
        const unsigned int Min = minor(St.st_dev);
        const std::filesystem::path SysDev = "/sys/dev/block/" + std::to_string(Maj) + ":" + std::to_string(Min);
        std::filesystem::path RealBlock = std::filesystem::canonical(SysDev, Ec);
        if (!Ec && !RealBlock.empty())
        {
            // Climb from partition (e.g., nvme0n1p1 / sda1) to parent block device if queue/rotational lives on parent
            std::filesystem::path RotFile = RealBlock / "queue" / "rotational";
            std::filesystem::path DevNode = RealBlock;
            if (!std::filesystem::exists(RotFile, Ec) && RealBlock.has_parent_path())
            {
                const auto ParentRot = RealBlock.parent_path() / "queue" / "rotational";
                if (std::filesystem::exists(ParentRot, Ec))
                {
                    RotFile = ParentRot;
                    DevNode = RealBlock.parent_path();
                }
            }
            std::ifstream In(RotFile);
            int Rotational = -1;
            if (In >> Rotational)
            {
                if (Rotational > 0)
                {
                    return HardwareStorageClass::RotationalHdd;
                }
                const std::string DevName = DevNode.filename().string();
                if (DevName.rfind("nvme", 0u) == 0u)
                {
                    return HardwareStorageClass::NvmeSsd;
                }
                return HardwareStorageClass::SolidStateSsd;
            }
        }
        // Virtual / overlayfs / tmpfs inside cloud sandboxes have zero mechanical seek penalty
        return HardwareStorageClass::SolidStateSsd;
    }
#elif defined(_WIN32)
    std::wstring AbsW = std::filesystem::absolute(Target, Ec).wstring();
    if (AbsW.size() >= 2u && AbsW[1] == L':')
    {
        std::wstring DrivePath = L"\\\\.\\";
        DrivePath.push_back(AbsW[0]);
        DrivePath.push_back(L':');
        HANDLE Vol = CreateFileW(DrivePath.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (Vol != INVALID_HANDLE_VALUE)
        {
            STORAGE_PROPERTY_QUERY Query {};
            Query.PropertyId = StorageDeviceSeekPenaltyProperty;
            Query.QueryType  = PropertyStandardQuery;
            DEVICE_SEEK_PENALTY_DESCRIPTOR Desc {};
            DWORD BytesRet = 0;
            const BOOL Ok = DeviceIoControl(Vol, IOCTL_STORAGE_QUERY_PROPERTY, &Query, sizeof(Query), &Desc, sizeof(Desc), &BytesRet, nullptr);
            CloseHandle(Vol);
            if (Ok)
            {
                return Desc.IncursSeekPenalty ? HardwareStorageClass::RotationalHdd : HardwareStorageClass::SolidStateSsd;
            }
        }
    }
#else
    (void)Target;
#endif
    return HardwareStorageClass::SolidStateSsd;
}

} // namespace

const char* ToString(HardwareGpuTier Tier) noexcept
{
    switch (Tier)
    {
        case HardwareGpuTier::SoftwareCpuIcd:           return "SoftwareCpuIcd";
        case HardwareGpuTier::LowEndIntegratedOrBudget: return "LowEndIntegratedOrBudget";
        case HardwareGpuTier::MidRangeGtx:              return "MidRangeGtx";
        case HardwareGpuTier::HighEndRtx:               return "HighEndRtx";
    }
    return "Unknown";
}

const char* ToString(HardwareStorageClass Storage) noexcept
{
    switch (Storage)
    {
        case HardwareStorageClass::Unknown:       return "Unknown";
        case HardwareStorageClass::RotationalHdd: return "RotationalHdd";
        case HardwareStorageClass::SolidStateSsd: return "SolidStateSsd";
        case HardwareStorageClass::NvmeSsd:       return "NvmeSsd";
    }
    return "Unknown";
}

SystemHardwareProfile SystemHardwareProfile::ClassifySyntheticAdapter(
    std::string_view     AdapterTitle,
    uint32_t             VendorIdValue,
    uint32_t             DeviceIdValue,
    uint64_t             VramBytes,
    bool                 IsHardwareGpu,
    bool                 VkRayQuerySupported,
    uint32_t             PhysCores,
    uint32_t             LogThreads,
    uint64_t             SysRamBytes,
    HardwareStorageClass StorageKind)
{
    SystemHardwareProfile P {};
    P.AdapterName            = std::string(AdapterTitle);
    P.VendorId               = VendorIdValue;
    P.DeviceId               = DeviceIdValue;
    P.DeviceLocalVramBytes   = VramBytes;
    P.HardwareAcceleratedGpu = IsHardwareGpu;
    P.DriverReportsRayQuery  = VkRayQuerySupported;
    P.PhysicalCpuCores       = std::max(1u, PhysCores);
    P.LogicalCpuThreads      = std::max(P.PhysicalCpuCores, LogThreads);
    P.TotalSystemRamBytes    = SysRamBytes;
    P.StorageTier            = StorageKind;
    P.PreferSequentialBakePack = (StorageKind == HardwareStorageClass::RotationalHdd);

    // Reserve 1 physical core for UI/OS responsiveness when >= 2 cores exist, capped at 24 workers
    P.RecommendedBakeWorkerCount = std::clamp((P.PhysicalCpuCores > 1u) ? (P.PhysicalCpuCores - 1u) : 1u, 1u, 24u);

    const std::string Upper = ToUpperAscii(AdapterTitle);
    const bool SoftwareIcd  = !IsHardwareGpu ||
                              Upper.find("SWIFTSHADER") != std::string::npos ||
                              Upper.find("LLVMPIPE") != std::string::npos ||
                              Upper.find("LAVAPIPE") != std::string::npos;

    constexpr uint64_t kSixGiB      = 6ull * 1024ull * 1024ull * 1024ull;
    constexpr uint64_t kFourHalfGiB = (9ull * 1024ull * 1024ull * 1024ull) / 2ull;

    if (SoftwareIcd)
    {
        P.TrueHardwareRayQuery = false;
        P.LowVramBudgetMode    = true;
        P.GpuTier              = HardwareGpuTier::SoftwareCpuIcd;
        return P;
    }

    const bool NonRtGtxOrPascal = IsNvidiaPascalOrNonRtGtx(VendorIdValue, DeviceIdValue, Upper);
    P.TrueHardwareRayQuery      = VkRayQuerySupported && !NonRtGtxOrPascal;
    P.LowVramBudgetMode         = (VramBytes < kSixGiB);

    if (P.TrueHardwareRayQuery && VramBytes >= kSixGiB)
    {
        P.GpuTier = HardwareGpuTier::HighEndRtx;
    }
    else if (VramBytes >= kFourHalfGiB || Upper.find("GTX 16") != std::string::npos || Upper.find("GTX 10") != std::string::npos)
    {
        P.GpuTier = HardwareGpuTier::MidRangeGtx;
    }
    else
    {
        P.GpuTier = HardwareGpuTier::LowEndIntegratedOrBudget;
    }
    return P;
}

SystemHardwareProfile SystemHardwareProfile::Detect(
    const GeometricRaster::VulkanInterchange* OptionalDevice,
    const std::filesystem::path&              WorkspaceProbePath)
{
    uint32_t PhysCores = 1u;
    uint32_t LogThreads = 1u;
    DetectHostCpuTopology(PhysCores, LogThreads);
    const uint64_t             RamBytes = DetectHostSystemRamBytes();
    const HardwareStorageClass Storage  = DetectWorkspaceStorageClass(WorkspaceProbePath);

    std::string AdapterName = "CPU/Headless";
    uint32_t    VendorId    = 0u;
    uint32_t    DeviceId    = 0u;
    uint64_t    VramBytes   = 0ull;
    bool        HwGpu       = false;
    bool        VkRayQuery  = false;

    if (OptionalDevice != nullptr && OptionalDevice->Ready())
    {
        AdapterName = std::string(OptionalDevice->QueryAdapterName());
        VramBytes   = OptionalDevice->QueryDeviceLocalVramBytes();
        HwGpu       = OptionalDevice->QueryHardwareAccelerated();
        VkRayQuery  = OptionalDevice->QueryHardwareRayQuerySupported();
        if (VkPhysicalDevice Phys = OptionalDevice->AccessPhysicalDevice(); Phys != VK_NULL_HANDLE)
        {
            VkPhysicalDeviceProperties Props {};
            vkGetPhysicalDeviceProperties(Phys, &Props);
            VendorId = Props.vendorID;
            DeviceId = Props.deviceID;
        }
    }

    SystemHardwareProfile Detected = ClassifySyntheticAdapter(
        AdapterName,
        VendorId,
        DeviceId,
        VramBytes,
        HwGpu,
        VkRayQuery,
        PhysCores,
        LogThreads,
        RamBytes,
        Storage);
    PublishProcessProfile(Detected);
    return Detected;
}

void SystemHardwareProfile::PublishProcessProfile(const SystemHardwareProfile& Profile)
{
    std::scoped_lock Lock(GProcessProfileMutex);
    GProcessProfile      = Profile;
    GProcessProfileValid = true;
}

SystemHardwareProfile SystemHardwareProfile::QueryProcessProfile()
{
    {
        std::scoped_lock Lock(GProcessProfileMutex);
        if (GProcessProfileValid)
        {
            return GProcessProfile;
        }
    }
    return Detect(nullptr);
}

std::string SystemHardwareProfile::FormatDiagnosticLine() const
{
    std::ostringstream Os {};
    Os << "[SystemHardwareProfile] GPU='" << AdapterName
       << "' Tier=" << ToString(GpuTier)
       << " VRAM=" << (DeviceLocalVramBytes / (1024ull * 1024ull)) << "MiB"
       << " LowVRAM=" << (LowVramBudgetMode ? "YES" : "NO")
       << " TrueHWRayQuery=" << (TrueHardwareRayQuery ? "YES" : "NO")
       << " (DriverRQ=" << (DriverReportsRayQuery ? "YES" : "NO") << ")"
       << " | CPU=" << PhysicalCpuCores << "C/" << LogicalCpuThreads << "T"
       << " (BakeWorkers=" << RecommendedBakeWorkerCount << ")"
       << " | RAM=" << (TotalSystemRamBytes / (1024ull * 1024ull)) << "MiB"
       << " | Storage=" << ToString(StorageTier)
       << " (BakePack=" << (PreferSequentialBakePack ? "YES" : "NO") << ")";
    return Os.str();
}

void SystemHardwareProfile::AppendToTimingLog(const std::filesystem::path& RepoRoot) const
{
    std::error_code Ec {};
    const std::filesystem::path LogDir = RepoRoot.empty() ? std::filesystem::path("Logs") : (RepoRoot / "Logs");
    std::filesystem::create_directories(LogDir, Ec);
    std::ofstream Out(LogDir / "FrontierTiming.log", std::ios::app);
    if (Out.is_open())
    {
        Out << FormatDiagnosticLine() << "\n";
    }
}

} // namespace Frontier::Configuration
