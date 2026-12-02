/*============================================================================================================================================
                                                            VULKANINTERCHANGE.CPP
============================================================================================================================================*/
// 🧩 Implementation of VulkanInterchange with volk dynamic loading, SwiftShader ICD auto-discovery, and Timeline Semaphore synchronization

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#define VOLK_IMPLEMENTATION
#include "Engine/GeometricRaster/VulkanInterchange.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <dlfcn.h>
#endif

namespace Frontier::GeometricRaster
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      LIFECYCLE
//------------------------------------------------------------------------------------------------------------------------

VulkanInterchange::~VulkanInterchange()
{
    TeardownInterchange();
}

bool VulkanInterchange::InitializeInterchange(
    const std::filesystem::path& RepositoryRootPath,
    std::string*                 OptionalDiagnostic)
{
    if (LogicalDevice != VK_NULL_HANDLE)
    {
        return true;
    }

    const std::filesystem::path SwiftShaderDir = RepositoryRootPath / "ExternalPackages/VulkanCompute/SwiftShader";
    const std::filesystem::path SwiftIcdJson   = SwiftShaderDir / "vk_swiftshader_icd.json";
    const std::filesystem::path SwiftLoaderSo  = SwiftShaderDir / "libvulkan.so.1";

#if defined(__unix__) || defined(__APPLE__)
    if (std::filesystem::exists(SwiftIcdJson) && std::getenv("VK_ICD_FILENAMES") == nullptr)
    {
        const std::string AbsoluteIcd = std::filesystem::weakly_canonical(SwiftIcdJson).string();
        ::setenv("VK_ICD_FILENAMES", AbsoluteIcd.c_str(), 0);
        ::setenv("VK_DRIVER_FILES", AbsoluteIcd.c_str(), 0);
    }
#endif

    VkResult InitStatus = volkInitialize();
#if defined(__unix__) || defined(__APPLE__)
    if (InitStatus != VK_SUCCESS && std::filesystem::exists(SwiftLoaderSo))
    {
        const std::string LoaderPath = std::filesystem::weakly_canonical(SwiftLoaderSo).string();
        DynamicLoaderLibrary = ::dlopen(LoaderPath.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (DynamicLoaderLibrary != nullptr)
        {
            auto ResolveInstanceProc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
                ::dlsym(DynamicLoaderLibrary, "vkGetInstanceProcAddr"));
            if (ResolveInstanceProc != nullptr)
            {
                volkInitializeCustom(ResolveInstanceProc);
                InitStatus = VK_SUCCESS;
            }
        }
    }
#endif

    if (InitStatus != VK_SUCCESS)
    {
        if (OptionalDiagnostic != nullptr)
        {
            *OptionalDiagnostic = "Failed to initialize Vulkan loader via volk or bundled SwiftShader.";
        }
        return false;
    }

    VkApplicationInfo AppSpec {};
    AppSpec.sType              = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    AppSpec.pApplicationName   = "FrontierGeometricRaster";
    AppSpec.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    AppSpec.pEngineName        = "Frontier";
    AppSpec.engineVersion      = VK_MAKE_VERSION(1, 0, 0);
    AppSpec.apiVersion         = VK_API_VERSION_1_2;

    uint32_t InstExtCount = 0u;
    vkEnumerateInstanceExtensionProperties(nullptr, &InstExtCount, nullptr);
    std::vector<VkExtensionProperties> InstExts(InstExtCount);
    if (InstExtCount > 0u)
    {
        vkEnumerateInstanceExtensionProperties(nullptr, &InstExtCount, InstExts.data());
    }

    const char* DesiredInstanceExts[] = {
        "VK_KHR_surface",
        "VK_KHR_xcb_surface",
        "VK_KHR_xlib_surface",
        "VK_KHR_wayland_surface",
        "VK_KHR_win32_surface",
    };
    std::vector<const char*> EnabledInstanceExtensions {};
    for (const char* Desired : DesiredInstanceExts)
    {
        for (const auto& Available : InstExts)
        {
            if (std::strcmp(Available.extensionName, Desired) == 0)
            {
                EnabledInstanceExtensions.push_back(Desired);
                break;
            }
        }
    }

    VkInstanceCreateInfo InstanceSpec {};
    InstanceSpec.sType                   = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    InstanceSpec.pApplicationInfo        = &AppSpec;
    InstanceSpec.enabledExtensionCount   = static_cast<uint32_t>(EnabledInstanceExtensions.size());
    InstanceSpec.ppEnabledExtensionNames = EnabledInstanceExtensions.data();

    if (vkCreateInstance(&InstanceSpec, nullptr, &InstanceHandle) != VK_SUCCESS)
    {
        if (OptionalDiagnostic != nullptr)
        {
            *OptionalDiagnostic = "vkCreateInstance failed.";
        }
        return false;
    }
    volkLoadInstance(InstanceHandle);

    uint32_t AdapterCount = 0u;
    vkEnumeratePhysicalDevices(InstanceHandle, &AdapterCount, nullptr);
    if (AdapterCount == 0u)
    {
        if (OptionalDiagnostic != nullptr)
        {
            *OptionalDiagnostic = "No Vulkan physical devices enumerated.";
        }
        TeardownInterchange();
        return false;
    }

    std::vector<VkPhysicalDevice> Adapters(AdapterCount);
    vkEnumeratePhysicalDevices(InstanceHandle, &AdapterCount, Adapters.data());

    // Score all enumerated physical devices so Discrete RTX/GTX GPUs ALWAYS win over laptop/desktop CPU iGPUs
    PhysicalAdapter     = Adapters.front();
    HardwareAccelerated = false;
    DiscreteGpu         = false;
    uint64_t BestScore  = 0ull;
    for (VkPhysicalDevice Candidate : Adapters)
    {
        VkPhysicalDeviceProperties Props {};
        vkGetPhysicalDeviceProperties(Candidate, &Props);
        VkPhysicalDeviceMemoryProperties CandMem {};
        vkGetPhysicalDeviceMemoryProperties(Candidate, &CandMem);
        uint64_t CandVramMiB = 0ull;
        for (uint32_t H = 0u; H < CandMem.memoryHeapCount; ++H)
        {
            if ((CandMem.memoryHeaps[H].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0u)
            {
                CandVramMiB += static_cast<uint64_t>(CandMem.memoryHeaps[H].size) >> 20u;
            }
        }

        uint64_t Score = CandVramMiB;
        if (Props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
        {
            Score += (1ull << 40u);
        }
        else if (Props.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU)
        {
            Score += (1ull << 36u);
        }
        else if (Props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU)
        {
            Score += (1ull << 32u);
        }
        if (Score > BestScore)
        {
            BestScore       = Score;
            PhysicalAdapter = Candidate;
        }
    }

    VkPhysicalDeviceProperties SelectedProps {};
    vkGetPhysicalDeviceProperties(PhysicalAdapter, &SelectedProps);
    AdapterName         = SelectedProps.deviceName;
    VendorId            = SelectedProps.vendorID;
    DeviceId            = SelectedProps.deviceID;
    DiscreteGpu         = (SelectedProps.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU);
    HardwareAccelerated = DiscreteGpu ||
                          (SelectedProps.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) ||
                          (SelectedProps.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU);
    TimestampPeriodNs = (SelectedProps.limits.timestampPeriod > 0.0f) ? SelectedProps.limits.timestampPeriod : 1.0f;

    uint32_t QueueGroupCount = 0u;
    vkGetPhysicalDeviceQueueFamilyProperties(PhysicalAdapter, &QueueGroupCount, nullptr);
    std::vector<VkQueueFamilyProperties> QueueGroups(QueueGroupCount);
    vkGetPhysicalDeviceQueueFamilyProperties(PhysicalAdapter, &QueueGroupCount, QueueGroups.data());

    bool FoundQueue = false;
    for (uint32_t FamIdx = 0u; FamIdx < QueueGroupCount; ++FamIdx)
    {
        const VkQueueFlags UsageMask = QueueGroups[FamIdx].queueFlags;
        if ((UsageMask & VK_QUEUE_GRAPHICS_BIT) != 0u && (UsageMask & VK_QUEUE_COMPUTE_BIT) != 0u)
        {
            QueueOrdinal       = FamIdx;
            TimestampValidBits = QueueGroups[FamIdx].timestampValidBits;
            FoundQueue         = true;
            break;
        }
    }
    if (!FoundQueue)
    {
        if (OptionalDiagnostic != nullptr)
        {
            *OptionalDiagnostic = "No unified Graphics+Compute Vulkan queue family found.";
        }
        TeardownInterchange();
        return false;
    }

    // Check extension list for VK_KHR_timeline_semaphore when adapter reports < 1.2 or KHR entry points
    uint32_t DeviceExtCount = 0u;
    vkEnumerateDeviceExtensionProperties(PhysicalAdapter, nullptr, &DeviceExtCount, nullptr);
    std::vector<VkExtensionProperties> DeviceExts(DeviceExtCount);
    vkEnumerateDeviceExtensionProperties(PhysicalAdapter, nullptr, &DeviceExtCount, DeviceExts.data());

    bool SupportsTimelineExt       = false;
    bool SupportsSwapchainExt      = false;
    bool SupportsAccelStructExt    = false;
    bool SupportsRayQueryExt       = false;
    bool SupportsDeferredHostExt   = false;
    bool SupportsSpirv14Ext        = false;
    bool SupportsFloatControlsExt  = false;
    bool SupportsBufferAddressExt  = false;
    bool SupportsDynamicRenderExt  = false;
    bool SupportsDepthStencilRes   = false;
    bool SupportsCreateRenderPass2 = false;
    bool SupportsMultiviewExt      = false;
    bool SupportsMaintenance2Ext   = false;
    bool SupportsSync2Ext          = false;
    bool SupportsDrawIndCountExt   = false;
    for (const VkExtensionProperties& Ext : DeviceExts)
    {
        if (std::strcmp(Ext.extensionName, VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME) == 0)
        {
            SupportsTimelineExt = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_DRAW_INDIRECT_COUNT_EXTENSION_NAME) == 0)
        {
            SupportsDrawIndCountExt = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0)
        {
            SupportsSwapchainExt = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) == 0)
        {
            SupportsAccelStructExt = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_RAY_QUERY_EXTENSION_NAME) == 0)
        {
            SupportsRayQueryExt = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME) == 0)
        {
            SupportsDeferredHostExt = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_SPIRV_1_4_EXTENSION_NAME) == 0)
        {
            SupportsSpirv14Ext = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_SHADER_FLOAT_CONTROLS_EXTENSION_NAME) == 0)
        {
            SupportsFloatControlsExt = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME) == 0)
        {
            SupportsBufferAddressExt = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME) == 0)
        {
            SupportsDynamicRenderExt = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_DEPTH_STENCIL_RESOLVE_EXTENSION_NAME) == 0)
        {
            SupportsDepthStencilRes = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_CREATE_RENDERPASS_2_EXTENSION_NAME) == 0)
        {
            SupportsCreateRenderPass2 = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_MULTIVIEW_EXTENSION_NAME) == 0)
        {
            SupportsMultiviewExt = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_MAINTENANCE2_EXTENSION_NAME) == 0)
        {
            SupportsMaintenance2Ext = true;
        }
        else if (std::strcmp(Ext.extensionName, VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME) == 0)
        {
            SupportsSync2Ext = true;
        }
    }

    std::vector<const char*> EnabledDeviceExtensions {};
    if (SupportsTimelineExt)
    {
        EnabledDeviceExtensions.push_back(VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME);
    }
    if (SupportsSwapchainExt)
    {
        EnabledDeviceExtensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    }

    VkPhysicalDeviceFeatures SupportedDeviceFeatures {};
    vkGetPhysicalDeviceFeatures(PhysicalAdapter, &SupportedDeviceFeatures);
    VkPhysicalDeviceFeatures EnabledDeviceFeatures {};
    EnabledDeviceFeatures.independentBlend  = SupportedDeviceFeatures.independentBlend;
    EnabledDeviceFeatures.multiDrawIndirect = SupportedDeviceFeatures.multiDrawIndirect;
    EnabledDeviceFeatures.geometryShader    = SupportedDeviceFeatures.geometryShader;
    MultiDrawIndirectEnabled = (EnabledDeviceFeatures.multiDrawIndirect == VK_TRUE);
    GeometryShaderEnabled    = (EnabledDeviceFeatures.geometryShader == VK_TRUE);
    DrawIndirectCountEnabled = false;

    const bool UseUnifiedVulkan12Features =
        (SelectedProps.apiVersion >= VK_API_VERSION_1_2) && (vkGetPhysicalDeviceFeatures2 != nullptr);

    VkPhysicalDeviceVulkan12Features Supported12Features {};
    Supported12Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    VkPhysicalDeviceVulkan12Features Enabled12Features {};
    Enabled12Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;

    VkPhysicalDeviceTimelineSemaphoreFeatures TimelineFeatures {};
    TimelineFeatures.sType             = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES;
    TimelineFeatures.timelineSemaphore = VK_TRUE;

    if (UseUnifiedVulkan12Features)
    {
        VkPhysicalDeviceFeatures2 Probe12 {};
        Probe12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        Probe12.pNext = &Supported12Features;
        vkGetPhysicalDeviceFeatures2(PhysicalAdapter, &Probe12);

        Enabled12Features.timelineSemaphore = VK_TRUE;
        Enabled12Features.drawIndirectCount = Supported12Features.drawIndirectCount;
        DrawIndirectCountEnabled            = (Enabled12Features.drawIndirectCount == VK_TRUE);
    }
    else if (SupportsDrawIndCountExt)
    {
        EnabledDeviceExtensions.push_back(VK_KHR_DRAW_INDIRECT_COUNT_EXTENSION_NAME);
        DrawIndirectCountEnabled = true;
    }

    // Probe optional hardware VK_KHR_ray_query + VK_KHR_acceleration_structure capability chain (RTX / RDNA2+ / Arc)
    HardwareRayQuerySupported    = false;
    AccelerationScratchAlignment = 256u;
    VkPhysicalDeviceBufferDeviceAddressFeatures DeviceAddressFeatures {};
    DeviceAddressFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES;
    VkPhysicalDeviceAccelerationStructureFeaturesKHR AccelFeatures {};
    AccelFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
    VkPhysicalDeviceRayQueryFeaturesKHR RayQueryFeatures {};
    RayQueryFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;

    const bool CanProbeHardwareRayQuery =
        SupportsAccelStructExt &&
        SupportsRayQueryExt &&
        SupportsDeferredHostExt &&
        (SelectedProps.apiVersion >= VK_API_VERSION_1_2 || SupportsBufferAddressExt) &&
        (vkGetPhysicalDeviceFeatures2 != nullptr);

    if (CanProbeHardwareRayQuery)
    {
        RayQueryFeatures.pNext      = nullptr;
        AccelFeatures.pNext         = &RayQueryFeatures;
        DeviceAddressFeatures.pNext = &AccelFeatures;

        VkPhysicalDeviceFeatures2 Features2 {};
        Features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        Features2.pNext = &DeviceAddressFeatures;
        vkGetPhysicalDeviceFeatures2(PhysicalAdapter, &Features2);

        if (DeviceAddressFeatures.bufferDeviceAddress == VK_TRUE &&
            AccelFeatures.accelerationStructure == VK_TRUE &&
            RayQueryFeatures.rayQuery == VK_TRUE)
        {
            HardwareRayQuerySupported = true;
            EnabledDeviceExtensions.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
            EnabledDeviceExtensions.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME);
            EnabledDeviceExtensions.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
            if (SupportsSpirv14Ext)
            {
                EnabledDeviceExtensions.push_back(VK_KHR_SPIRV_1_4_EXTENSION_NAME);
            }
            if (SupportsFloatControlsExt)
            {
                EnabledDeviceExtensions.push_back(VK_KHR_SHADER_FLOAT_CONTROLS_EXTENSION_NAME);
            }
            if (SelectedProps.apiVersion < VK_API_VERSION_1_2 && SupportsBufferAddressExt)
            {
                EnabledDeviceExtensions.push_back(VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME);
            }

            // Trim to minimal required flags and chain strictly without VUID-VkDeviceCreateInfo-pNext-02829 duplication
            DeviceAddressFeatures.bufferDeviceAddressCaptureReplay = VK_FALSE;
            DeviceAddressFeatures.bufferDeviceAddressMultiDevice   = VK_FALSE;
            AccelFeatures.accelerationStructureCaptureReplay       = VK_FALSE;
            AccelFeatures.accelerationStructureIndirectBuild       = VK_FALSE;
            AccelFeatures.accelerationStructureHostCommands        = VK_FALSE;
            AccelFeatures.descriptorBindingAccelerationStructureUpdateAfterBind = VK_FALSE;
            if (UseUnifiedVulkan12Features)
            {
                Enabled12Features.bufferDeviceAddress = VK_TRUE;
                Enabled12Features.pNext               = &AccelFeatures;
            }
            else
            {
                TimelineFeatures.pNext = &DeviceAddressFeatures;
            }

            if (vkGetPhysicalDeviceProperties2 != nullptr)
            {
                VkPhysicalDeviceAccelerationStructurePropertiesKHR AccelProps {};
                AccelProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR;
                VkPhysicalDeviceProperties2 Props2 {};
                Props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
                Props2.pNext = &AccelProps;
                vkGetPhysicalDeviceProperties2(PhysicalAdapter, &Props2);
                if (AccelProps.minAccelerationStructureScratchOffsetAlignment > 0u)
                {
                    AccelerationScratchAlignment = AccelProps.minAccelerationStructureScratchOffsetAlignment;
                }
            }
        }
    }

    VkPhysicalDeviceDynamicRenderingFeaturesKHR DynRenderFeatures {};
    DynRenderFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES_KHR;
    VkPhysicalDeviceSynchronization2FeaturesKHR Sync2Features {};
    Sync2Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES_KHR;
    DynamicRenderingEnabled = false;
    Synchronization2Enabled = false;

    void* ChainHead = UseUnifiedVulkan12Features
        ? static_cast<void*>(&Enabled12Features)
        : static_cast<void*>(&TimelineFeatures);
    void*& HeadPNext = UseUnifiedVulkan12Features ? Enabled12Features.pNext : TimelineFeatures.pNext;
    auto AppendChain = [&](void* Node, void*& NodePNext) noexcept
    {
        NodePNext = HeadPNext;
        HeadPNext = Node;
    };

    if (SupportsDynamicRenderExt)
    {
        EnabledDeviceExtensions.push_back(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
        if (SupportsDepthStencilRes)   EnabledDeviceExtensions.push_back(VK_KHR_DEPTH_STENCIL_RESOLVE_EXTENSION_NAME);
        if (SupportsCreateRenderPass2) EnabledDeviceExtensions.push_back(VK_KHR_CREATE_RENDERPASS_2_EXTENSION_NAME);
        if (SupportsMultiviewExt)      EnabledDeviceExtensions.push_back(VK_KHR_MULTIVIEW_EXTENSION_NAME);
        if (SupportsMaintenance2Ext)   EnabledDeviceExtensions.push_back(VK_KHR_MAINTENANCE2_EXTENSION_NAME);
        DynRenderFeatures.dynamicRendering = VK_TRUE;
        AppendChain(&DynRenderFeatures, DynRenderFeatures.pNext);
        DynamicRenderingEnabled = true;
    }
    if (SupportsSync2Ext)
    {
        EnabledDeviceExtensions.push_back(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME);
        Sync2Features.synchronization2 = VK_TRUE;
        AppendChain(&Sync2Features, Sync2Features.pNext);
        Synchronization2Enabled = true;
    }

    const float QueuePriority = 1.0f;
    VkDeviceQueueCreateInfo QueueCreate {};
    QueueCreate.sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    QueueCreate.queueFamilyIndex = QueueOrdinal;
    QueueCreate.queueCount       = 1u;
    QueueCreate.pQueuePriorities = &QueuePriority;

    VkDeviceCreateInfo DeviceCreate {};
    DeviceCreate.sType                   = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    DeviceCreate.pNext                   = ChainHead;
    DeviceCreate.queueCreateInfoCount    = 1u;
    DeviceCreate.pQueueCreateInfos       = &QueueCreate;
    DeviceCreate.enabledExtensionCount   = static_cast<uint32_t>(EnabledDeviceExtensions.size());
    DeviceCreate.ppEnabledExtensionNames = EnabledDeviceExtensions.data();
    DeviceCreate.pEnabledFeatures        = &EnabledDeviceFeatures;

    if (vkCreateDevice(PhysicalAdapter, &DeviceCreate, nullptr, &LogicalDevice) != VK_SUCCESS)
    {
        if (OptionalDiagnostic != nullptr)
        {
            *OptionalDiagnostic = "vkCreateDevice with Timeline Semaphores failed.";
        }
        TeardownInterchange();
        return false;
    }
    volkLoadDevice(LogicalDevice);
    UseKhrTimelineEntry = (vkWaitSemaphores == nullptr && vkWaitSemaphoresKHR != nullptr);

    vkGetDeviceQueue(LogicalDevice, QueueOrdinal, 0u, &PrimaryQueue);

    VkCommandPoolCreateInfo AllocatorSpec {};
    AllocatorSpec.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    AllocatorSpec.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    AllocatorSpec.queueFamilyIndex = QueueOrdinal;
    if (vkCreateCommandPool(LogicalDevice, &AllocatorSpec, nullptr, &PrimaryCommandAllocator) != VK_SUCCESS)
    {
        TeardownInterchange();
        return false;
    }

    VkSemaphoreTypeCreateInfo TimelineTypeSpec {};
    TimelineTypeSpec.sType         = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    TimelineTypeSpec.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    TimelineTypeSpec.initialValue  = 0ull;

    VkSemaphoreCreateInfo SemSpec {};
    SemSpec.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    SemSpec.pNext = &TimelineTypeSpec;
    if (vkCreateSemaphore(LogicalDevice, &SemSpec, nullptr, &TimelineSyncHandle) != VK_SUCCESS)
    {
        TeardownInterchange();
        return false;
    }

    NextTimelineTick          = 1ull;
    DeviceLocalVramBytes      = 0ull;
    RebarHostVisibleVramBytes = 0ull;
    if (PhysicalAdapter != VK_NULL_HANDLE)
    {
        VkPhysicalDeviceMemoryProperties MemProps {};
        vkGetPhysicalDeviceMemoryProperties(PhysicalAdapter, &MemProps);
        for (uint32_t HeapIdx = 0u; HeapIdx < MemProps.memoryHeapCount; ++HeapIdx)
        {
            if ((MemProps.memoryHeaps[HeapIdx].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0u)
            {
                DeviceLocalVramBytes += static_cast<uint64_t>(MemProps.memoryHeaps[HeapIdx].size);
            }
        }
        for (uint32_t TypeIdx = 0u; TypeIdx < MemProps.memoryTypeCount; ++TypeIdx)
        {
            const VkMemoryPropertyFlags Flags = MemProps.memoryTypes[TypeIdx].propertyFlags;
            constexpr VkMemoryPropertyFlags RebarMask =
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
            if ((Flags & RebarMask) == RebarMask && MemProps.memoryTypes[TypeIdx].heapIndex < MemProps.memoryHeapCount)
            {
                RebarHostVisibleVramBytes = std::max<uint64_t>(
                    RebarHostVisibleVramBytes,
                    static_cast<uint64_t>(MemProps.memoryHeaps[MemProps.memoryTypes[TypeIdx].heapIndex].size));
            }
        }
    }
    InitializeSharedPipelineCache();
    return true;
}

void VulkanInterchange::InitializeSharedPipelineCache() noexcept
{
    if (LogicalDevice == VK_NULL_HANDLE || PhysicalAdapter == VK_NULL_HANDLE || SharedPipelineCache != VK_NULL_HANDLE)
    {
        return;
    }

    VkPhysicalDeviceProperties AdapterProps {};
    vkGetPhysicalDeviceProperties(PhysicalAdapter, &AdapterProps);

    char FileTag[96] {};
    std::snprintf(FileTag, sizeof(FileTag), "FrontierVkPipelineCache_%08X_%08X.bin",
        AdapterProps.vendorID, AdapterProps.deviceID);
    std::error_code FsErr {};
    const std::filesystem::path TempDir = std::filesystem::temp_directory_path(FsErr);
    if (!FsErr && !TempDir.empty())
    {
        SharedPipelineCachePath = TempDir / FileTag;
    }

    std::vector<uint8_t> InitialBlob {};
    if (!SharedPipelineCachePath.empty())
    {
        std::ifstream InStream(SharedPipelineCachePath, std::ios::binary | std::ios::ate);
        if (InStream.good())
        {
            const std::streamsize ByteLen = InStream.tellg();
            if (ByteLen >= static_cast<std::streamsize>(sizeof(VkPipelineCacheHeaderVersionOne)) &&
                ByteLen <= static_cast<std::streamsize>(256ull * 1024ull * 1024ull))
            {
                InitialBlob.resize(static_cast<std::size_t>(ByteLen));
                InStream.seekg(0, std::ios::beg);
                if (InStream.read(reinterpret_cast<char*>(InitialBlob.data()), ByteLen))
                {
                    VkPipelineCacheHeaderVersionOne Header {};
                    std::memcpy(&Header, InitialBlob.data(), sizeof(Header));
                    const bool ValidHeader =
                        Header.headerSize == sizeof(VkPipelineCacheHeaderVersionOne) &&
                        Header.headerVersion == VK_PIPELINE_CACHE_HEADER_VERSION_ONE &&
                        Header.vendorID == AdapterProps.vendorID &&
                        Header.deviceID == AdapterProps.deviceID &&
                        std::memcmp(Header.pipelineCacheUUID, AdapterProps.pipelineCacheUUID, VK_UUID_SIZE) == 0;
                    if (!ValidHeader)
                    {
                        InitialBlob.clear();
                    }
                }
                else
                {
                    InitialBlob.clear();
                }
            }
        }
    }

    VkPipelineCacheCreateInfo CacheSpec {};
    CacheSpec.sType           = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    CacheSpec.initialDataSize = InitialBlob.size();
    CacheSpec.pInitialData    = InitialBlob.empty() ? nullptr : InitialBlob.data();
    if (vkCreatePipelineCache(LogicalDevice, &CacheSpec, nullptr, &SharedPipelineCache) != VK_SUCCESS)
    {
        SharedPipelineCache     = VK_NULL_HANDLE;
        LastPersistedCacheBytes = 0u;
        WarmPipelineCacheLoaded = false;
    }
    else
    {
        LastPersistedCacheBytes = InitialBlob.size();
        WarmPipelineCacheLoaded = (InitialBlob.size() > sizeof(VkPipelineCacheHeaderVersionOne) + 1024u);
    }
}

void VulkanInterchange::NotifyDeviceLost(const char* OptionalContextTag) const noexcept
{
    LastSubmitResult.store(VK_ERROR_DEVICE_LOST, std::memory_order_relaxed);
    const bool AlreadyLost = DeviceLostObserved.exchange(true, std::memory_order_relaxed);
    if (!AlreadyLost && OptionalContextTag != nullptr)
    {
        std::fprintf(stderr, "[VulkanInterchange] ERROR: VK_ERROR_DEVICE_LOST latched (%s)\n", OptionalContextTag);
    }
}

std::vector<uint8_t> VulkanInterchange::ExportSharedIsaRepositoryBytes() const
{
    std::vector<uint8_t> Exported {};
    if (LogicalDevice == VK_NULL_HANDLE || SharedPipelineCache == VK_NULL_HANDLE)
    {
        return Exported;
    }
    std::size_t ByteCount = 0u;
    if (vkGetPipelineCacheData(LogicalDevice, SharedPipelineCache, &ByteCount, nullptr) != VK_SUCCESS ||
        ByteCount < sizeof(VkPipelineCacheHeaderVersionOne))
    {
        return Exported;
    }
    Exported.resize(ByteCount);
    if (vkGetPipelineCacheData(LogicalDevice, SharedPipelineCache, &ByteCount, Exported.data()) != VK_SUCCESS ||
        ByteCount < sizeof(VkPipelineCacheHeaderVersionOne))
    {
        Exported.clear();
        return Exported;
    }
    Exported.resize(ByteCount);
    return Exported;
}

void VulkanInterchange::MergeExternalIsaRepository(VkPipelineCache ExternalRepository) noexcept
{
    if (LogicalDevice == VK_NULL_HANDLE ||
        SharedPipelineCache == VK_NULL_HANDLE ||
        ExternalRepository == VK_NULL_HANDLE ||
        ExternalRepository == SharedPipelineCache)
    {
        return;
    }
    (void)vkMergePipelineCaches(LogicalDevice, SharedPipelineCache, 1u, &ExternalRepository);
}

void VulkanInterchange::PersistSharedPipelineCache() const noexcept
{
    if (LogicalDevice == VK_NULL_HANDLE || SharedPipelineCache == VK_NULL_HANDLE || SharedPipelineCachePath.empty() ||
        DeviceLostObserved.load(std::memory_order_relaxed))
    {
        return;
    }

    std::size_t CacheBytes = 0u;
    if (vkGetPipelineCacheData(LogicalDevice, SharedPipelineCache, &CacheBytes, nullptr) != VK_SUCCESS ||
        CacheBytes < sizeof(VkPipelineCacheHeaderVersionOne))
    {
        return;
    }

    // Skip redundant synchronous multi-MB disk rewrites on warm 2nd+ launches when no new ISA binaries were added!
    if (LastPersistedCacheBytes > 0u && CacheBytes <= LastPersistedCacheBytes + 256u)
    {
        return;
    }

    std::vector<uint8_t> CacheBlob(CacheBytes);
    if (vkGetPipelineCacheData(LogicalDevice, SharedPipelineCache, &CacheBytes, CacheBlob.data()) != VK_SUCCESS ||
        CacheBytes < sizeof(VkPipelineCacheHeaderVersionOne))
    {
        return;
    }

    std::error_code FsErr {};
    const std::filesystem::path TempPath = SharedPipelineCachePath.string() + ".tmp";
    {
        std::ofstream OutStream(TempPath, std::ios::binary | std::ios::trunc);
        if (!OutStream.good())
        {
            return;
        }
        OutStream.write(reinterpret_cast<const char*>(CacheBlob.data()), static_cast<std::streamsize>(CacheBytes));
        if (!OutStream.good())
        {
            return;
        }
    }
#if defined(_WIN32)
    if (MoveFileExW(TempPath.c_str(), SharedPipelineCachePath.c_str(), MOVEFILE_REPLACE_EXISTING))
    {
        LastPersistedCacheBytes = CacheBytes;
        return;
    }
#endif
    std::filesystem::rename(TempPath, SharedPipelineCachePath, FsErr);
    if (FsErr)
    {
        std::error_code CopyErr {};
        std::filesystem::copy_file(TempPath, SharedPipelineCachePath, std::filesystem::copy_options::overwrite_existing, CopyErr);
        std::filesystem::remove(TempPath, FsErr);
        if (!CopyErr)
        {
            LastPersistedCacheBytes = CacheBytes;
        }
    }
    else
    {
        LastPersistedCacheBytes = CacheBytes;
    }
}

void VulkanInterchange::TeardownInterchange() noexcept
{
    if (LogicalDevice != VK_NULL_HANDLE)
    {
        const bool DeviceHealthy = !DeviceLostObserved.load(std::memory_order_relaxed);
        if (DeviceHealthy)
        {
            vkDeviceWaitIdle(LogicalDevice);
            PersistSharedPipelineCache();
        }
        if (SharedPipelineCache != VK_NULL_HANDLE)
        {
            vkDestroyPipelineCache(LogicalDevice, SharedPipelineCache, nullptr);
            SharedPipelineCache = VK_NULL_HANDLE;
        }
        SharedPipelineCachePath.clear();
        LastPersistedCacheBytes = 0u;
        WarmPipelineCacheLoaded = false;
        if (TimelineSyncHandle != VK_NULL_HANDLE)
        {
            vkDestroySemaphore(LogicalDevice, TimelineSyncHandle, nullptr);
            TimelineSyncHandle = VK_NULL_HANDLE;
        }
        if (PrimaryCommandAllocator != VK_NULL_HANDLE)
        {
            vkDestroyCommandPool(LogicalDevice, PrimaryCommandAllocator, nullptr);
            PrimaryCommandAllocator = VK_NULL_HANDLE;
        }
        vkDestroyDevice(LogicalDevice, nullptr);
        LogicalDevice = VK_NULL_HANDLE;
    }
    DeviceLocalVramBytes      = 0ull;
    RebarHostVisibleVramBytes = 0ull;
    VendorId                  = 0u;
    DeviceId                  = 0u;
    DiscreteGpu               = false;
    DeviceLostObserved.store(false, std::memory_order_relaxed);
    LastSubmitResult.store(VK_SUCCESS, std::memory_order_relaxed);

    if (InstanceHandle != VK_NULL_HANDLE)
    {
        vkDestroyInstance(InstanceHandle, nullptr);
        InstanceHandle = VK_NULL_HANDLE;
    }

#if defined(__unix__) || defined(__APPLE__)
    if (DynamicLoaderLibrary != nullptr)
    {
        ::dlclose(DynamicLoaderLibrary);
        DynamicLoaderLibrary = nullptr;
    }
#endif
}

//------------------------------------------------------------------------------------------------------------------------
//                                              RESOURCE ALLOCATION & SHADERS
//------------------------------------------------------------------------------------------------------------------------

uint32_t VulkanInterchange::SelectMemoryTypeIndex(
    uint32_t              TypeFilterBits,
    VkMemoryPropertyFlags Properties) const noexcept
{
    VkPhysicalDeviceMemoryProperties MemProps {};
    vkGetPhysicalDeviceMemoryProperties(PhysicalAdapter, &MemProps);
    for (uint32_t Idx = 0u; Idx < MemProps.memoryTypeCount; ++Idx)
    {
        if ((TypeFilterBits & (1u << Idx)) != 0u &&
            (MemProps.memoryTypes[Idx].propertyFlags & Properties) == Properties)
        {
            return Idx;
        }
    }
    return UINT32_MAX;
}

uint64_t VulkanInterchange::QueryBufferDeviceAddress(VkBuffer BufferHandle) const noexcept
{
    if (LogicalDevice == VK_NULL_HANDLE || BufferHandle == VK_NULL_HANDLE)
    {
        return 0ull;
    }
    VkBufferDeviceAddressInfo AddressQuery {};
    AddressQuery.sType  = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    AddressQuery.buffer = BufferHandle;
    if (vkGetBufferDeviceAddress != nullptr)
    {
        return static_cast<uint64_t>(vkGetBufferDeviceAddress(LogicalDevice, &AddressQuery));
    }
    if (vkGetBufferDeviceAddressKHR != nullptr)
    {
        return static_cast<uint64_t>(vkGetBufferDeviceAddressKHR(LogicalDevice, &AddressQuery));
    }
    return 0ull;
}

DeviceBufferResource VulkanInterchange::AllocateBuffer(
    uint64_t              ByteSize,
    VkBufferUsageFlags    UsageMask,
    VkMemoryPropertyFlags RequiredProperties,
    VkMemoryPropertyFlags PreferredProperties,
    uint64_t              MinimumAlignment) const
{
    DeviceBufferResource Result {};
    if (LogicalDevice == VK_NULL_HANDLE || ByteSize == 0ull)
    {
        return Result;
    }

    VkBufferCreateInfo BufSpec {};
    BufSpec.sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    BufSpec.size        = ByteSize;
    BufSpec.usage       = UsageMask;
    BufSpec.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateBuffer(LogicalDevice, &BufSpec, nullptr, &Result.BufferHandle) != VK_SUCCESS)
    {
        return Result;
    }

    VkMemoryRequirements MemReq {};
    vkGetBufferMemoryRequirements(LogicalDevice, Result.BufferHandle, &MemReq);
    const uint64_t EffectiveAlign  = (MinimumAlignment > 0ull) ? MinimumAlignment : 1ull;
    const uint64_t AllocSizeBytes  = std::max(static_cast<uint64_t>(MemReq.size), ByteSize + EffectiveAlign);

    uint32_t MemIndex = UINT32_MAX;
    if (PreferredProperties != 0u)
    {
        MemIndex = SelectMemoryTypeIndex(MemReq.memoryTypeBits, RequiredProperties | PreferredProperties);
    }
    if (MemIndex == UINT32_MAX)
    {
        MemIndex = SelectMemoryTypeIndex(MemReq.memoryTypeBits, RequiredProperties);
    }
    if (MemIndex == UINT32_MAX)
    {
        vkDestroyBuffer(LogicalDevice, Result.BufferHandle, nullptr);
        Result.BufferHandle = VK_NULL_HANDLE;
        return Result;
    }

    VkMemoryAllocateFlagsInfo AddrFlagsInfo {};
    AddrFlagsInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
    AddrFlagsInfo.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;

    VkMemoryAllocateInfo AllocSpec {};
    AllocSpec.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    AllocSpec.allocationSize  = AllocSizeBytes;
    AllocSpec.memoryTypeIndex = MemIndex;
    if ((UsageMask & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) != 0u)
    {
        AllocSpec.pNext = &AddrFlagsInfo;
    }

    if (vkAllocateMemory(LogicalDevice, &AllocSpec, nullptr, &Result.MemoryHandle) != VK_SUCCESS)
    {
        vkDestroyBuffer(LogicalDevice, Result.BufferHandle, nullptr);
        Result.BufferHandle = VK_NULL_HANDLE;
        return Result;
    }

    vkBindBufferMemory(LogicalDevice, Result.BufferHandle, Result.MemoryHandle, 0u);
    Result.ByteCapacity = ByteSize;

    if ((RequiredProperties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0u)
    {
        vkMapMemory(LogicalDevice, Result.MemoryHandle, 0u, ByteSize, 0u, &Result.HostAddress);
    }
    return Result;
}

void VulkanInterchange::ReleaseBuffer(DeviceBufferResource& Resource) const noexcept
{
    if (LogicalDevice == VK_NULL_HANDLE)
    {
        return;
    }
    if (Resource.HostAddress != nullptr && Resource.MemoryHandle != VK_NULL_HANDLE)
    {
        vkUnmapMemory(LogicalDevice, Resource.MemoryHandle);
        Resource.HostAddress = nullptr;
    }
    if (Resource.BufferHandle != VK_NULL_HANDLE)
    {
        vkDestroyBuffer(LogicalDevice, Resource.BufferHandle, nullptr);
        Resource.BufferHandle = VK_NULL_HANDLE;
    }
    if (Resource.MemoryHandle != VK_NULL_HANDLE)
    {
        vkFreeMemory(LogicalDevice, Resource.MemoryHandle, nullptr);
        Resource.MemoryHandle = VK_NULL_HANDLE;
    }
    Resource.ByteCapacity = 0ull;
}

void VulkanInterchange::CmdDrawIndirectCount(
    VkCommandBuffer CmdBuffer,
    VkBuffer        IndirectBuffer,
    VkDeviceSize    IndirectOffset,
    VkBuffer        CountBuffer,
    VkDeviceSize    CountOffset,
    uint32_t        MaxDrawCount,
    uint32_t        StrideBytes) const noexcept
{
    if (CmdBuffer == VK_NULL_HANDLE || MaxDrawCount == 0u)
    {
        return;
    }
    if (DrawIndirectCountEnabled && vkCmdDrawIndirectCount != nullptr)
    {
        vkCmdDrawIndirectCount(
            CmdBuffer,
            IndirectBuffer,
            IndirectOffset,
            CountBuffer,
            CountOffset,
            MaxDrawCount,
            StrideBytes);
    }
    else if (DrawIndirectCountEnabled && vkCmdDrawIndirectCountKHR != nullptr)
    {
        vkCmdDrawIndirectCountKHR(
            CmdBuffer,
            IndirectBuffer,
            IndirectOffset,
            CountBuffer,
            CountOffset,
            MaxDrawCount,
            StrideBytes);
    }
    else if (MultiDrawIndirectEnabled)
    {
        vkCmdDrawIndirect(CmdBuffer, IndirectBuffer, IndirectOffset, MaxDrawCount, StrideBytes);
    }
}

void VulkanInterchange::CmdDrawIndexedIndirectCount(
    VkCommandBuffer CmdBuffer,
    VkBuffer        IndirectBuffer,
    VkDeviceSize    IndirectOffset,
    VkBuffer        CountBuffer,
    VkDeviceSize    CountOffset,
    uint32_t        MaxDrawCount,
    uint32_t        StrideBytes) const noexcept
{
    if (CmdBuffer == VK_NULL_HANDLE || MaxDrawCount == 0u)
    {
        return;
    }
    if (vkCmdDrawIndexedIndirectCount != nullptr)
    {
        vkCmdDrawIndexedIndirectCount(
            CmdBuffer,
            IndirectBuffer,
            IndirectOffset,
            CountBuffer,
            CountOffset,
            MaxDrawCount,
            StrideBytes);
    }
    else if (vkCmdDrawIndexedIndirectCountKHR != nullptr)
    {
        vkCmdDrawIndexedIndirectCountKHR(
            CmdBuffer,
            IndirectBuffer,
            IndirectOffset,
            CountBuffer,
            CountOffset,
            MaxDrawCount,
            StrideBytes);
    }
}

DeviceImageResource VulkanInterchange::AllocateImage2D(
    uint32_t           WidthPx,
    uint32_t           HeightPx,
    VkFormat           Format,
    VkImageUsageFlags  UsageMask,
    VkImageAspectFlags AspectMask,
    uint32_t           MipLevels) const
{
    DeviceImageResource Result {};
    if (LogicalDevice == VK_NULL_HANDLE || WidthPx == 0u || HeightPx == 0u)
    {
        return Result;
    }
    const uint32_t SafeMips = std::max(1u, MipLevels);

    VkImageCreateInfo ImgSpec {};
    ImgSpec.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ImgSpec.imageType     = VK_IMAGE_TYPE_2D;
    ImgSpec.format        = Format;
    ImgSpec.extent        = { WidthPx, HeightPx, 1u };
    ImgSpec.mipLevels     = SafeMips;
    ImgSpec.arrayLayers   = 1u;
    ImgSpec.samples       = VK_SAMPLE_COUNT_1_BIT;
    ImgSpec.tiling        = VK_IMAGE_TILING_OPTIMAL;
    ImgSpec.usage         = UsageMask;
    ImgSpec.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
    ImgSpec.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (vkCreateImage(LogicalDevice, &ImgSpec, nullptr, &Result.ImageHandle) != VK_SUCCESS)
    {
        return Result;
    }

    VkMemoryRequirements MemReq {};
    vkGetImageMemoryRequirements(LogicalDevice, Result.ImageHandle, &MemReq);

    const uint32_t MemIndex = SelectMemoryTypeIndex(MemReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (MemIndex == UINT32_MAX)
    {
        vkDestroyImage(LogicalDevice, Result.ImageHandle, nullptr);
        Result.ImageHandle = VK_NULL_HANDLE;
        return Result;
    }

    VkMemoryAllocateInfo AllocSpec {};
    AllocSpec.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    AllocSpec.allocationSize  = MemReq.size;
    AllocSpec.memoryTypeIndex = MemIndex;
    if (vkAllocateMemory(LogicalDevice, &AllocSpec, nullptr, &Result.MemoryHandle) != VK_SUCCESS)
    {
        vkDestroyImage(LogicalDevice, Result.ImageHandle, nullptr);
        Result.ImageHandle = VK_NULL_HANDLE;
        return Result;
    }

    vkBindImageMemory(LogicalDevice, Result.ImageHandle, Result.MemoryHandle, 0u);

    VkImageViewCreateInfo ViewSpec {};
    ViewSpec.sType                           = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ViewSpec.image                           = Result.ImageHandle;
    ViewSpec.viewType                        = VK_IMAGE_VIEW_TYPE_2D;
    ViewSpec.format                          = Format;
    ViewSpec.subresourceRange.aspectMask     = AspectMask;
    ViewSpec.subresourceRange.baseMipLevel   = 0u;
    ViewSpec.subresourceRange.levelCount     = SafeMips;
    ViewSpec.subresourceRange.baseArrayLayer = 0u;
    ViewSpec.subresourceRange.layerCount     = 1u;

    if (vkCreateImageView(LogicalDevice, &ViewSpec, nullptr, &Result.ViewHandle) != VK_SUCCESS)
    {
        ReleaseImage2D(Result);
        return Result;
    }

    Result.ImageFormat = Format;
    Result.WidthPx     = WidthPx;
    Result.HeightPx    = HeightPx;
    Result.DepthPx     = 1u;
    return Result;
}

VkImageView VulkanInterchange::CreateImageView2DMip(
    VkImage            ImageHandle,
    VkFormat           Format,
    uint32_t           BaseMipLevel,
    uint32_t           LevelCount,
    VkImageAspectFlags AspectMask) const
{
    if (LogicalDevice == VK_NULL_HANDLE || ImageHandle == VK_NULL_HANDLE || LevelCount == 0u)
    {
        return VK_NULL_HANDLE;
    }
    VkImageViewCreateInfo ViewSpec {};
    ViewSpec.sType                           = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ViewSpec.image                           = ImageHandle;
    ViewSpec.viewType                        = VK_IMAGE_VIEW_TYPE_2D;
    ViewSpec.format                          = Format;
    ViewSpec.subresourceRange.aspectMask     = AspectMask;
    ViewSpec.subresourceRange.baseMipLevel   = BaseMipLevel;
    ViewSpec.subresourceRange.levelCount     = LevelCount;
    ViewSpec.subresourceRange.baseArrayLayer = 0u;
    ViewSpec.subresourceRange.layerCount     = 1u;
    VkImageView View = VK_NULL_HANDLE;
    if (vkCreateImageView(LogicalDevice, &ViewSpec, nullptr, &View) != VK_SUCCESS)
    {
        return VK_NULL_HANDLE;
    }
    return View;
}

DeviceImageResource VulkanInterchange::AllocateImage3D(
    uint32_t           WidthPx,
    uint32_t           HeightPx,
    uint32_t           DepthPx,
    VkFormat           Format,
    VkImageUsageFlags  UsageMask,
    VkImageAspectFlags AspectMask,
    uint32_t           MipLevels) const
{
    DeviceImageResource Result {};
    if (LogicalDevice == VK_NULL_HANDLE || WidthPx == 0u || HeightPx == 0u || DepthPx == 0u)
    {
        return Result;
    }

    const uint32_t SafeMipLevels = std::max(1u, MipLevels);

    VkImageCreateInfo ImgSpec {};
    ImgSpec.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ImgSpec.imageType     = VK_IMAGE_TYPE_3D;
    ImgSpec.format        = Format;
    ImgSpec.extent        = { WidthPx, HeightPx, DepthPx };
    ImgSpec.mipLevels     = SafeMipLevels;
    ImgSpec.arrayLayers   = 1u;
    ImgSpec.samples       = VK_SAMPLE_COUNT_1_BIT;
    ImgSpec.tiling        = VK_IMAGE_TILING_OPTIMAL;
    ImgSpec.usage         = UsageMask;
    ImgSpec.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
    ImgSpec.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (vkCreateImage(LogicalDevice, &ImgSpec, nullptr, &Result.ImageHandle) != VK_SUCCESS)
    {
        return Result;
    }

    VkMemoryRequirements MemReq {};
    vkGetImageMemoryRequirements(LogicalDevice, Result.ImageHandle, &MemReq);

    const uint32_t MemIndex = SelectMemoryTypeIndex(MemReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (MemIndex == UINT32_MAX)
    {
        vkDestroyImage(LogicalDevice, Result.ImageHandle, nullptr);
        Result.ImageHandle = VK_NULL_HANDLE;
        return Result;
    }

    VkMemoryAllocateInfo AllocSpec {};
    AllocSpec.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    AllocSpec.allocationSize  = MemReq.size;
    AllocSpec.memoryTypeIndex = MemIndex;
    if (vkAllocateMemory(LogicalDevice, &AllocSpec, nullptr, &Result.MemoryHandle) != VK_SUCCESS)
    {
        vkDestroyImage(LogicalDevice, Result.ImageHandle, nullptr);
        Result.ImageHandle = VK_NULL_HANDLE;
        return Result;
    }

    vkBindImageMemory(LogicalDevice, Result.ImageHandle, Result.MemoryHandle, 0u);

    Result.ViewHandle = CreateImageView3DMip(Result.ImageHandle, Format, 0u, SafeMipLevels, AspectMask);
    if (Result.ViewHandle == VK_NULL_HANDLE)
    {
        ReleaseImage2D(Result);
        return Result;
    }

    Result.ImageFormat = Format;
    Result.WidthPx     = WidthPx;
    Result.HeightPx    = HeightPx;
    Result.DepthPx     = DepthPx;
    return Result;
}

VkImageView VulkanInterchange::CreateImageView3DMip(
    VkImage            ImageHandle,
    VkFormat           Format,
    uint32_t           BaseMipLevel,
    uint32_t           LevelCount,
    VkImageAspectFlags AspectMask) const
{
    if (LogicalDevice == VK_NULL_HANDLE || ImageHandle == VK_NULL_HANDLE || LevelCount == 0u)
    {
        return VK_NULL_HANDLE;
    }

    VkImageViewCreateInfo ViewSpec {};
    ViewSpec.sType                           = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ViewSpec.image                           = ImageHandle;
    ViewSpec.viewType                        = VK_IMAGE_VIEW_TYPE_3D;
    ViewSpec.format                          = Format;
    ViewSpec.subresourceRange.aspectMask     = AspectMask;
    ViewSpec.subresourceRange.baseMipLevel   = BaseMipLevel;
    ViewSpec.subresourceRange.levelCount     = LevelCount;
    ViewSpec.subresourceRange.baseArrayLayer = 0u;
    ViewSpec.subresourceRange.layerCount     = 1u;

    VkImageView View = VK_NULL_HANDLE;
    if (vkCreateImageView(LogicalDevice, &ViewSpec, nullptr, &View) != VK_SUCCESS)
    {
        return VK_NULL_HANDLE;
    }
    return View;
}

void VulkanInterchange::ReleaseImage2D(DeviceImageResource& Resource) const noexcept
{
    if (LogicalDevice == VK_NULL_HANDLE)
    {
        return;
    }
    if (Resource.ViewHandle != VK_NULL_HANDLE)
    {
        vkDestroyImageView(LogicalDevice, Resource.ViewHandle, nullptr);
        Resource.ViewHandle = VK_NULL_HANDLE;
    }
    if (Resource.ImageHandle != VK_NULL_HANDLE)
    {
        vkDestroyImage(LogicalDevice, Resource.ImageHandle, nullptr);
        Resource.ImageHandle = VK_NULL_HANDLE;
    }
    if (Resource.MemoryHandle != VK_NULL_HANDLE)
    {
        vkFreeMemory(LogicalDevice, Resource.MemoryHandle, nullptr);
        Resource.MemoryHandle = VK_NULL_HANDLE;
    }
    Resource.WidthPx  = 0u;
    Resource.HeightPx = 0u;
    Resource.DepthPx  = 1u;
}

bool VulkanInterchange::AllocateImage2DGroupPooled(
    std::span<const PooledImage2DRequest> Requests,
    PooledMemoryPool&                     OutPool) const
{
    ReleasePooledMemoryPool(OutPool);
    if (LogicalDevice == VK_NULL_HANDLE || Requests.empty())
    {
        return false;
    }

    struct PendingEntry
    {
        std::size_t          ReqIdx   = 0u;
        VkImage              Image    = VK_NULL_HANDLE;
        VkMemoryRequirements Req      {};
        uint32_t             MemType  = UINT32_MAX;
        VkDeviceSize         Offset   = 0ull;
    };

    std::vector<PendingEntry> Pending {};
    Pending.reserve(Requests.size());

    auto CleanupFailed = [&]()
    {
        for (const PendingEntry& E : Pending)
        {
            const auto& R = Requests[E.ReqIdx];
            if (R.Target != nullptr)
            {
                if (R.Target->ViewHandle != VK_NULL_HANDLE)
                {
                    vkDestroyImageView(LogicalDevice, R.Target->ViewHandle, nullptr);
                    R.Target->ViewHandle = VK_NULL_HANDLE;
                }
                R.Target->ImageHandle  = VK_NULL_HANDLE;
                R.Target->MemoryHandle = VK_NULL_HANDLE;
                R.Target->WidthPx      = 0u;
                R.Target->HeightPx     = 0u;
                R.Target->DepthPx      = 1u;
            }
            if (E.Image != VK_NULL_HANDLE)
            {
                vkDestroyImage(LogicalDevice, E.Image, nullptr);
            }
        }
        ReleasePooledMemoryPool(OutPool);
    };

    // 1. Create all VkImages and query memory requirements
    std::array<std::vector<std::size_t>, VK_MAX_MEMORY_TYPES> Buckets {};
    for (std::size_t I = 0u; I < Requests.size(); ++I)
    {
        const PooledImage2DRequest& R = Requests[I];
        if (R.Target == nullptr || R.WidthPx == 0u || R.HeightPx == 0u)
        {
            CleanupFailed();
            return false;
        }
        *R.Target = {};
        const uint32_t SafeMips = std::max(1u, R.MipLevels);

        VkImageCreateInfo ImgSpec {};
        ImgSpec.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ImgSpec.imageType     = VK_IMAGE_TYPE_2D;
        ImgSpec.format        = R.Format;
        ImgSpec.extent        = { R.WidthPx, R.HeightPx, 1u };
        ImgSpec.mipLevels     = SafeMips;
        ImgSpec.arrayLayers   = 1u;
        ImgSpec.samples       = VK_SAMPLE_COUNT_1_BIT;
        ImgSpec.tiling        = VK_IMAGE_TILING_OPTIMAL;
        ImgSpec.usage         = R.UsageMask;
        ImgSpec.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
        ImgSpec.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

        PendingEntry Entry {};
        Entry.ReqIdx = I;
        if (vkCreateImage(LogicalDevice, &ImgSpec, nullptr, &Entry.Image) != VK_SUCCESS)
        {
            CleanupFailed();
            return false;
        }
        vkGetImageMemoryRequirements(LogicalDevice, Entry.Image, &Entry.Req);
        Entry.MemType = SelectMemoryTypeIndex(Entry.Req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (Entry.MemType == UINT32_MAX || Entry.MemType >= VK_MAX_MEMORY_TYPES)
        {
            Pending.push_back(Entry);
            CleanupFailed();
            return false;
        }
        Buckets[Entry.MemType].push_back(Pending.size());
        Pending.push_back(Entry);
    }

    // 2. Pack each memory-type bucket into ONE single VkDeviceMemory slab & bind all images
    for (uint32_t MemType = 0u; MemType < VK_MAX_MEMORY_TYPES; ++MemType)
    {
        auto& List = Buckets[MemType];
        if (List.empty()) continue;

        VkDeviceSize Cursor = 0ull;
        for (std::size_t PIdx : List)
        {
            PendingEntry& E     = Pending[PIdx];
            const VkDeviceSize Align = std::max<VkDeviceSize>(E.Req.alignment, 4096ull);
            Cursor   = (Cursor + Align - 1ull) & ~(Align - 1ull);
            E.Offset = Cursor;
            Cursor  += E.Req.size;
        }

        VkMemoryAllocateInfo AllocSpec {};
        AllocSpec.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        AllocSpec.allocationSize  = Cursor;
        AllocSpec.memoryTypeIndex = MemType;

        VkDeviceMemory Slab = VK_NULL_HANDLE;
        const VkResult AllocRes = vkAllocateMemory(LogicalDevice, &AllocSpec, nullptr, &Slab);
        if (AllocRes != VK_SUCCESS || Slab == VK_NULL_HANDLE)
        {
            std::fprintf(stderr, "[VulkanInterchange] ERROR: Pooled vkAllocateMemory(%llu bytes, memType=%u) failed (VkResult=%d)\n",
                         static_cast<unsigned long long>(Cursor), MemType, static_cast<int>(AllocRes));
            CleanupFailed();
            return false;
        }
        OutPool.MemoryBlocks.push_back(Slab);
        OutPool.TotalAllocatedBytes += static_cast<uint64_t>(Cursor);

        for (std::size_t PIdx : List)
        {
            const PendingEntry& E = Pending[PIdx];
            if (vkBindImageMemory(LogicalDevice, E.Image, Slab, E.Offset) != VK_SUCCESS)
            {
                CleanupFailed();
                return false;
            }
        }
    }

    // 3. Create VkImageView for each sub-allocated image (MemoryHandle stays VK_NULL_HANDLE; owned by OutPool)
    for (const PendingEntry& E : Pending)
    {
        const PooledImage2DRequest& R = Requests[E.ReqIdx];
        const uint32_t SafeMips = std::max(1u, R.MipLevels);

        VkImageViewCreateInfo ViewSpec {};
        ViewSpec.sType                           = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ViewSpec.image                           = E.Image;
        ViewSpec.viewType                        = VK_IMAGE_VIEW_TYPE_2D;
        ViewSpec.format                          = R.Format;
        ViewSpec.subresourceRange.aspectMask     = R.AspectMask;
        ViewSpec.subresourceRange.baseMipLevel   = 0u;
        ViewSpec.subresourceRange.levelCount     = SafeMips;
        ViewSpec.subresourceRange.baseArrayLayer = 0u;
        ViewSpec.subresourceRange.layerCount     = 1u;

        VkImageView View = VK_NULL_HANDLE;
        if (vkCreateImageView(LogicalDevice, &ViewSpec, nullptr, &View) != VK_SUCCESS)
        {
            CleanupFailed();
            return false;
        }
        R.Target->ImageHandle  = E.Image;
        R.Target->MemoryHandle = VK_NULL_HANDLE;
        R.Target->ViewHandle   = View;
        R.Target->ImageFormat  = R.Format;
        R.Target->WidthPx      = R.WidthPx;
        R.Target->HeightPx     = R.HeightPx;
        R.Target->DepthPx      = 1u;
    }

    return true;
}

void VulkanInterchange::ReleasePooledMemoryPool(PooledMemoryPool& Pool) const noexcept
{
    if (LogicalDevice != VK_NULL_HANDLE)
    {
        for (VkDeviceMemory Slab : Pool.MemoryBlocks)
        {
            if (Slab != VK_NULL_HANDLE)
            {
                vkFreeMemory(LogicalDevice, Slab, nullptr);
            }
        }
    }
    Pool.MemoryBlocks.clear();
    Pool.TotalAllocatedBytes = 0ull;
}

VkShaderModule VulkanInterchange::LoadShaderBinary(const std::filesystem::path& SpirvFilePath) const
{
    std::ifstream Stream(SpirvFilePath, std::ios::binary | std::ios::ate);
    if (!Stream.is_open())
    {
        return VK_NULL_HANDLE;
    }
    const std::streamsize ByteLen = Stream.tellg();
    if (ByteLen <= 0 || (ByteLen % 4) != 0)
    {
        return VK_NULL_HANDLE;
    }
    Stream.seekg(0, std::ios::beg);
    std::vector<uint32_t> Words(static_cast<std::size_t>(ByteLen) / 4u);
    if (!Stream.read(reinterpret_cast<char*>(Words.data()), ByteLen))
    {
        return VK_NULL_HANDLE;
    }

    VkShaderModuleCreateInfo BinarySpec {};
    BinarySpec.sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    BinarySpec.codeSize = static_cast<std::size_t>(ByteLen);
    BinarySpec.pCode    = Words.data();

    VkShaderModule BinaryHandle = VK_NULL_HANDLE;
    if (vkCreateShaderModule(LogicalDevice, &BinarySpec, nullptr, &BinaryHandle) != VK_SUCCESS)
    {
        return VK_NULL_HANDLE;
    }
    return BinaryHandle;
}

//------------------------------------------------------------------------------------------------------------------------
//                                         TIMELINE SEMAPHORE COMMAND DISPATCH
//------------------------------------------------------------------------------------------------------------------------

VkCommandBuffer VulkanInterchange::BeginSingleTimeCommands() const
{
    VkCommandBufferAllocateInfo AllocSpec {};
    AllocSpec.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    AllocSpec.commandPool        = PrimaryCommandAllocator;
    AllocSpec.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    AllocSpec.commandBufferCount = 1u;

    VkCommandBuffer CmdBuffer = VK_NULL_HANDLE;
    if (vkAllocateCommandBuffers(LogicalDevice, &AllocSpec, &CmdBuffer) != VK_SUCCESS)
    {
        return VK_NULL_HANDLE;
    }

    VkCommandBufferBeginInfo BeginSpec {};
    BeginSpec.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    BeginSpec.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(CmdBuffer, &BeginSpec);
    return CmdBuffer;
}

void VulkanInterchange::FreeCommandBuffer(VkCommandBuffer CmdBuffer) const noexcept
{
    if (LogicalDevice != VK_NULL_HANDLE && PrimaryCommandAllocator != VK_NULL_HANDLE && CmdBuffer != VK_NULL_HANDLE)
    {
        vkFreeCommandBuffers(LogicalDevice, PrimaryCommandAllocator, 1u, &CmdBuffer);
    }
}

void VulkanInterchange::RetireBuffer(DeviceBufferResource& Resource) const noexcept
{
    if (Resource.BufferHandle == VK_NULL_HANDLE && Resource.MemoryHandle == VK_NULL_HANDLE)
    {
        Resource = DeviceBufferResource {};
        return;
    }

    // The buffer may already be bound into the command buffer that is STILL BEING RECORDED, so the
    // earliest safe free point is completion of the NEXT submit (NextTimelineTick is exactly the value
    // that submit will signal). Waiting one submit longer than strictly necessary is always safe and
    // costs no stall because reclamation is polled, never blocking.
    RetiredBufferRecord Record {};
    Record.Resource      = Resource;
    Record.AwaitTimeline = NextTimelineTick;
    RetiredBuffers.push_back(Record);

    // Caller drops its handle immediately: the queue keeps the resource alive until it is reclaimed.
    Resource = DeviceBufferResource {};

    // Bound the queue so a pathological reallocation storm on a 4 GiB card cannot pin VRAM forever.
    // Once the queue is deep the oldest submission is drained (this is an engine/level-switch path, so
    // a single bounded wait is acceptable) and everything that finished is released.
    if (RetiredBuffers.size() > 48u)
    {
        // Drain to the last submitted tick (bounded), then release everything that provably finished.
        (void)AwaitTimelineTick(QueryCurrentTimelineTick(), 2000000000ull);
        ReclaimRetiredBuffers(false);
    }
}

void VulkanInterchange::ReclaimRetiredBuffers(bool ForceAll) const noexcept
{
    if (RetiredBuffers.empty())
    {
        return;
    }

    if (LogicalDevice == VK_NULL_HANDLE || DeviceLostObserved.load(std::memory_order_relaxed))
    {
        // The device is gone: nothing can be destroyed through it any more and Vulkan frees the
        // allocations with the device, so drop the records without touching the driver.
        RetiredBuffers.clear();
        return;
    }

    for (auto It = RetiredBuffers.begin(); It != RetiredBuffers.end();)
    {
        const bool Finished = ForceAll || It->AwaitTimeline == 0ull || QueryTimelineReached(It->AwaitTimeline);
        if (!Finished)
        {
            ++It;
            continue;
        }

        DeviceBufferResource Resource = It->Resource;
        ReleaseBuffer(Resource);
        It = RetiredBuffers.erase(It);
    }
}

uint64_t VulkanInterchange::DispatchCommandBufferAsync(VkCommandBuffer CmdBuffer)
{
    if (LogicalDevice == VK_NULL_HANDLE || PrimaryQueue == VK_NULL_HANDLE || CmdBuffer == VK_NULL_HANDLE ||
        DeviceLostObserved.load(std::memory_order_relaxed))
    {
        return 0ull;
    }

    const VkResult EndStatus = vkEndCommandBuffer(CmdBuffer);
    if (EndStatus != VK_SUCCESS)
    {
        LastSubmitResult.store(EndStatus, std::memory_order_relaxed);
        std::fprintf(stderr, "[VulkanInterchange] ERROR: vkEndCommandBuffer failed (VkResult=%d)\n", static_cast<int>(EndStatus));
        return 0ull;
    }

    const uint64_t SignalTick = NextTimelineTick++;

    VkTimelineSemaphoreSubmitInfo TimelineSpec {};
    TimelineSpec.sType                     = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO;
    TimelineSpec.signalSemaphoreValueCount = 1u;
    TimelineSpec.pSignalSemaphoreValues    = &SignalTick;

    VkSubmitInfo QueueDispatch {};
    QueueDispatch.sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    QueueDispatch.pNext                = &TimelineSpec;
    QueueDispatch.commandBufferCount   = 1u;
    QueueDispatch.pCommandBuffers      = &CmdBuffer;
    QueueDispatch.signalSemaphoreCount = 1u;
    QueueDispatch.pSignalSemaphores    = &TimelineSyncHandle;

    const VkResult SubmitStatus = vkQueueSubmit(PrimaryQueue, 1u, &QueueDispatch, VK_NULL_HANDLE);
    LastSubmitResult.store(SubmitStatus, std::memory_order_relaxed);
    if (SubmitStatus != VK_SUCCESS)
    {
        --NextTimelineTick;
        if (SubmitStatus == VK_ERROR_DEVICE_LOST)
        {
            DeviceLostObserved.store(true, std::memory_order_relaxed);
        }
        std::fprintf(stderr, "[VulkanInterchange] ERROR: vkQueueSubmit failed (VkResult=%d%s)\n",
                     static_cast<int>(SubmitStatus),
                     SubmitStatus == VK_ERROR_DEVICE_LOST ? " - VK_ERROR_DEVICE_LOST" :
                     (SubmitStatus == VK_ERROR_OUT_OF_DEVICE_MEMORY ? " - VK_ERROR_OUT_OF_DEVICE_MEMORY" : ""));
        return 0ull;
    }
    return SignalTick;
}

bool VulkanInterchange::QueryTimelineReached(uint64_t TargetTimelineTick) const noexcept
{
    if (TargetTimelineTick == 0ull)
    {
        return true;
    }
    if (LogicalDevice == VK_NULL_HANDLE || TimelineSyncHandle == VK_NULL_HANDLE ||
        DeviceLostObserved.load(std::memory_order_relaxed))
    {
        return false;
    }
    uint64_t CurrentCounter = 0ull;
    VkResult Status         = VK_ERROR_UNKNOWN;
    if (UseKhrTimelineEntry && vkGetSemaphoreCounterValueKHR != nullptr)
    {
        Status = vkGetSemaphoreCounterValueKHR(LogicalDevice, TimelineSyncHandle, &CurrentCounter);
    }
    else if (vkGetSemaphoreCounterValue != nullptr)
    {
        Status = vkGetSemaphoreCounterValue(LogicalDevice, TimelineSyncHandle, &CurrentCounter);
    }
    if (Status == VK_ERROR_DEVICE_LOST)
    {
        DeviceLostObserved.store(true, std::memory_order_relaxed);
        return false;
    }
    return Status == VK_SUCCESS && CurrentCounter >= TargetTimelineTick;
}

bool VulkanInterchange::AwaitTimelineTick(
    uint64_t TargetTimelineTick,
    uint64_t TimeoutNanoseconds) const noexcept
{
    if (TargetTimelineTick == 0ull || LogicalDevice == VK_NULL_HANDLE || TimelineSyncHandle == VK_NULL_HANDLE ||
        DeviceLostObserved.load(std::memory_order_relaxed))
    {
        return false;
    }
    VkSemaphoreWaitInfo WaitSpec {};
    WaitSpec.sType          = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    WaitSpec.semaphoreCount = 1u;
    WaitSpec.pSemaphores    = &TimelineSyncHandle;
    WaitSpec.pValues        = &TargetTimelineTick;

    VkResult Status = VK_ERROR_UNKNOWN;
    if (UseKhrTimelineEntry && vkWaitSemaphoresKHR != nullptr)
    {
        Status = vkWaitSemaphoresKHR(LogicalDevice, &WaitSpec, TimeoutNanoseconds);
    }
    else if (vkWaitSemaphores != nullptr)
    {
        Status = vkWaitSemaphores(LogicalDevice, &WaitSpec, TimeoutNanoseconds);
    }
    if (Status == VK_ERROR_DEVICE_LOST)
    {
        DeviceLostObserved.store(true, std::memory_order_relaxed);
        std::fprintf(stderr, "[VulkanInterchange] ERROR: vkWaitSemaphores reported VK_ERROR_DEVICE_LOST (tick=%llu)\n",
                     static_cast<unsigned long long>(TargetTimelineTick));
    }
    return Status == VK_SUCCESS;
}

} // namespace Frontier::GeometricRaster
