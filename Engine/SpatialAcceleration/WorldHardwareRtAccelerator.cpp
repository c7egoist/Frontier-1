/*============================================================================================================================================
                                                   WORLDHARDWARERTACCELERATOR.CPP
============================================================================================================================================*/

#include "Engine/SpatialAcceleration/WorldHardwareRtAccelerator.h"
#include "Engine/Configuration/SystemHardwareProfile.h"
#include "Engine/SpatialAcceleration/SharedAccelerationBakeCache.h"

#include <algorithm>
#include <cstring>

namespace Frontier::SpatialAcceleration
{

namespace
{

[[nodiscard]] constexpr uint64_t AlignUp64(uint64_t Value, uint64_t Alignment) noexcept
{
    if (Alignment <= 1ull) return Value;
    return (Value + Alignment - 1ull) & ~(Alignment - 1ull);
}

} // namespace

WorldHardwareRtAccelerator::~WorldHardwareRtAccelerator() noexcept
{
    Teardown();
}

bool WorldHardwareRtAccelerator::Initialize(GeometricRaster::VulkanInterchange& Device) noexcept
{
    Teardown();
    if (!Device.Ready())
    {
        return false;
    }

    BoundDevice = &Device;
    const auto HwProfile = Configuration::SystemHardwareProfile::Detect(&Device);
    if (!HwProfile.TrueHardwareRayQuery ||
        vkCreateAccelerationStructureKHR == nullptr ||
        vkDestroyAccelerationStructureKHR == nullptr ||
        vkGetAccelerationStructureBuildSizesKHR == nullptr ||
        vkCmdBuildAccelerationStructuresKHR == nullptr ||
        vkGetAccelerationStructureDeviceAddressKHR == nullptr)
    {
        EnabledForTrueRtx = false;
        return false;
    }

    EnabledForTrueRtx = true;
    return true;
}

void WorldHardwareRtAccelerator::Teardown() noexcept
{
    PurgeSceneResidency();
    BoundDevice       = nullptr;
    EnabledForTrueRtx = false;
}

void WorldHardwareRtAccelerator::ReapRetiredTlas(bool ForceAll) noexcept
{
    if (BoundDevice == nullptr || RetiredTlasList.empty())
    {
        return;
    }
    VkDevice Dev = BoundDevice->AccessDevice();
    std::size_t WriteIdx = 0u;
    for (std::size_t I = 0u; I < RetiredTlasList.size(); ++I)
    {
        auto& Entry = RetiredTlasList[I];
        const bool Reached = ForceAll || (Entry.SafeTick == 0ull) || BoundDevice->QueryTimelineReached(Entry.SafeTick);
        if (Reached)
        {
            if (Entry.Handle != VK_NULL_HANDLE && vkDestroyAccelerationStructureKHR != nullptr)
            {
                vkDestroyAccelerationStructureKHR(Dev, Entry.Handle, nullptr);
            }
            BoundDevice->ReleaseBuffer(Entry.StorageBuffer);
            BoundDevice->ReleaseBuffer(Entry.InstanceBuffer);
            BoundDevice->ReleaseBuffer(Entry.ScratchBuffer);
        }
        else
        {
            if (WriteIdx != I)
            {
                RetiredTlasList[WriteIdx] = std::move(Entry);
            }
            ++WriteIdx;
        }
    }
    RetiredTlasList.resize(WriteIdx);
}

void WorldHardwareRtAccelerator::PurgeSceneResidency() noexcept
{
    if (BoundDevice == nullptr)
    {
        BlasByContentHash.clear();
        ActiveBlasAddresses.clear();
        RetiredTlasList.clear();
        TopLevelAccel          = VK_NULL_HANDLE;
        TopLevelStorageBuffer  = {};
        TopLevelInstanceBuffer = {};
        TopLevelScratchBuffer  = {};
        CachedBlasTableSig     = 0ull;
        CachedTlasTransformSig = 0ull;
        TotalCompactedBlasBytes = 0ull;
        return;
    }

    BoundDevice->WaitQueueIdleSafe();
    VkDevice Dev = BoundDevice->AccessDevice();

    ReapRetiredTlas(true);
    if (TopLevelAccel != VK_NULL_HANDLE && vkDestroyAccelerationStructureKHR != nullptr)
    {
        vkDestroyAccelerationStructureKHR(Dev, TopLevelAccel, nullptr);
        TopLevelAccel = VK_NULL_HANDLE;
    }
    BoundDevice->ReleaseBuffer(TopLevelStorageBuffer);
    BoundDevice->ReleaseBuffer(TopLevelInstanceBuffer);
    BoundDevice->ReleaseBuffer(TopLevelScratchBuffer);

    for (auto& [Hash, Blas] : BlasByContentHash)
    {
        if (Blas.Handle != VK_NULL_HANDLE && vkDestroyAccelerationStructureKHR != nullptr)
        {
            vkDestroyAccelerationStructureKHR(Dev, Blas.Handle, nullptr);
        }
        BoundDevice->ReleaseBuffer(Blas.StorageBuffer);
    }
    BlasByContentHash.clear();
    ActiveBlasAddresses.clear();
    CachedBlasTableSig      = 0ull;
    CachedTlasTransformSig  = 0ull;
    TotalCompactedBlasBytes = 0ull;
}

bool WorldHardwareRtAccelerator::BuildCompactedGpuBlasForPyramid(
    const ClusterPyramid&       Pyramid,
    const std::vector<uint8_t>* MaterialOpaqueFlags,
    CachedGpuBlas&              OutBlas)
{
    (void)MaterialOpaqueFlags;
    OutBlas = {};
    if (!EnabledForTrueRtx || BoundDevice == nullptr ||
        Pyramid.Clusters.empty() || Pyramid.Positions.empty() || Pyramid.Triangles.empty())
    {
        return false;
    }

    // Extract Level-0 triangles in the EXACT same loop order & degenerate filter as BuildCompressedBvh8BlasFromClusterPyramid
    // so CommittedPrimitiveIndex() matches GpuCwbvhTriShading64 1-to-1!
    std::vector<Mathematics::Axis3D> FlatVertices {};
    FlatVertices.reserve(Pyramid.Triangles.size() * 3u);

    for (const ClusterHeaderEntry& Cls : Pyramid.Clusters)
    {
        if (Cls.HierarchyLevel != 0u)
        {
            continue;
        }
        for (uint32_t T = 0u; T < Cls.TriangleCount; ++T)
        {
            const uint32_t TriIdx = Cls.TriangleStartOffset + T;
            if (TriIdx >= Pyramid.Triangles.size())
            {
                break;
            }
            const ClusterTriangleEntry& Tri = Pyramid.Triangles[TriIdx];
            if (Tri.VertexIndex0 >= Pyramid.Positions.size() ||
                Tri.VertexIndex1 >= Pyramid.Positions.size() ||
                Tri.VertexIndex2 >= Pyramid.Positions.size())
            {
                continue;
            }
            const Mathematics::Axis3D V0     = Pyramid.Positions[Tri.VertexIndex0];
            const Mathematics::Axis3D V1     = Pyramid.Positions[Tri.VertexIndex1];
            const Mathematics::Axis3D V2     = Pyramid.Positions[Tri.VertexIndex2];
            const Mathematics::Axis3D CrossN = Mathematics::EvaluateCross(V1 - V0, V2 - V0);
            if (Mathematics::EvaluateLengthSquared(CrossN) <= 1.0e-14f)
            {
                continue;
            }
            FlatVertices.push_back(V0);
            FlatVertices.push_back(V1);
            FlatVertices.push_back(V2);
        }
    }

    const uint32_t PrimCount = static_cast<uint32_t>(FlatVertices.size() / 3u);
    if (PrimCount == 0u)
    {
        return false;
    }

    VkDevice Dev = BoundDevice->AccessDevice();
    const uint64_t ScratchAlign = std::max<uint64_t>(256ull, BoundDevice->QueryAccelerationScratchAlignment());

    GeometricRaster::DeviceBufferResource VertexBuf = BoundDevice->AllocateBuffer(
        static_cast<uint64_t>(FlatVertices.size()) * sizeof(Mathematics::Axis3D),
        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (VertexBuf.HostAddress == nullptr)
    {
        BoundDevice->ReleaseBuffer(VertexBuf);
        return false;
    }
    std::memcpy(VertexBuf.HostAddress, FlatVertices.data(), FlatVertices.size() * sizeof(Mathematics::Axis3D));

    const uint64_t VertexAddr = BoundDevice->QueryBufferDeviceAddress(VertexBuf.BufferHandle);
    if (VertexAddr == 0ull)
    {
        BoundDevice->ReleaseBuffer(VertexBuf);
        return false;
    }

    VkAccelerationStructureGeometryTrianglesDataKHR TriSpec {};
    TriSpec.sType                    = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    TriSpec.vertexFormat             = VK_FORMAT_R32G32B32_SFLOAT;
    TriSpec.vertexData.deviceAddress = VertexAddr;
    TriSpec.vertexStride             = sizeof(Mathematics::Axis3D);
    TriSpec.maxVertex                = static_cast<uint32_t>(FlatVertices.size());
    TriSpec.indexType                = VK_INDEX_TYPE_NONE_KHR;

    VkAccelerationStructureGeometryKHR Geom {};
    Geom.sType              = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    Geom.flags              = VK_GEOMETRY_OPAQUE_BIT_KHR;
    Geom.geometryType       = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
    Geom.geometry.triangles = TriSpec;

    const bool CanCompact =
        (vkCmdWriteAccelerationStructuresPropertiesKHR != nullptr) &&
        (vkCmdCopyAccelerationStructureKHR != nullptr);

    VkAccelerationStructureBuildGeometryInfoKHR BuildInfo {};
    BuildInfo.sType         = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    BuildInfo.type          = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    BuildInfo.flags         = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR |
                              (CanCompact ? VkBuildAccelerationStructureFlagsKHR(VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_COMPACTION_BIT_KHR)
                                          : VkBuildAccelerationStructureFlagsKHR(0u));
    BuildInfo.mode          = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    BuildInfo.geometryCount = 1u;
    BuildInfo.pGeometries   = &Geom;

    VkAccelerationStructureBuildSizesInfoKHR Sizes {};
    Sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    vkGetAccelerationStructureBuildSizesKHR(Dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &BuildInfo, &PrimCount, &Sizes);

    GeometricRaster::DeviceBufferResource UncompactedStorage = BoundDevice->AllocateBuffer(
        Sizes.accelerationStructureSize,
        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (UncompactedStorage.BufferHandle == VK_NULL_HANDLE)
    {
        BoundDevice->ReleaseBuffer(VertexBuf);
        return false;
    }

    VkAccelerationStructureKHR UncompactedHandle = VK_NULL_HANDLE;
    VkAccelerationStructureCreateInfoKHR CreateInfo {};
    CreateInfo.sType  = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
    CreateInfo.buffer = UncompactedStorage.BufferHandle;
    CreateInfo.size   = Sizes.accelerationStructureSize;
    CreateInfo.type   = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    if (vkCreateAccelerationStructureKHR(Dev, &CreateInfo, nullptr, &UncompactedHandle) != VK_SUCCESS)
    {
        BoundDevice->ReleaseBuffer(UncompactedStorage);
        BoundDevice->ReleaseBuffer(VertexBuf);
        return false;
    }

    GeometricRaster::DeviceBufferResource Scratch = BoundDevice->AllocateBuffer(
        Sizes.buildScratchSize + ScratchAlign,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    const uint64_t ScratchAddr = AlignUp64(BoundDevice->QueryBufferDeviceAddress(Scratch.BufferHandle), ScratchAlign);
    if (ScratchAddr == 0ull)
    {
        vkDestroyAccelerationStructureKHR(Dev, UncompactedHandle, nullptr);
        BoundDevice->ReleaseBuffer(UncompactedStorage);
        BoundDevice->ReleaseBuffer(Scratch);
        BoundDevice->ReleaseBuffer(VertexBuf);
        return false;
    }

    BuildInfo.dstAccelerationStructure  = UncompactedHandle;
    BuildInfo.scratchData.deviceAddress = ScratchAddr;

    VkAccelerationStructureBuildRangeInfoKHR Range {};
    Range.primitiveCount = PrimCount;
    const VkAccelerationStructureBuildRangeInfoKHR* RangePtr = &Range;

    VkQueryPool CompactQueryPool = VK_NULL_HANDLE;
    if (CanCompact)
    {
        VkQueryPoolCreateInfo QpInfo {};
        QpInfo.sType      = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        QpInfo.queryType  = VK_QUERY_TYPE_ACCELERATION_STRUCTURE_COMPACTED_SIZE_KHR;
        QpInfo.queryCount = 1u;
        (void)vkCreateQueryPool(Dev, &QpInfo, nullptr, &CompactQueryPool);
    }

    VkCommandBuffer Cmd = BoundDevice->BeginSingleTimeCommands();
    vkCmdBuildAccelerationStructuresKHR(Cmd, 1u, &BuildInfo, &RangePtr);
    if (CompactQueryPool != VK_NULL_HANDLE)
    {
        VkMemoryBarrier Barrier {};
        Barrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        Barrier.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
        Barrier.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
            VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
            0, 1u, &Barrier, 0u, nullptr, 0u, nullptr);
        vkCmdResetQueryPool(Cmd, CompactQueryPool, 0u, 1u);
        vkCmdWriteAccelerationStructuresPropertiesKHR(
            Cmd, 1u, &UncompactedHandle, VK_QUERY_TYPE_ACCELERATION_STRUCTURE_COMPACTED_SIZE_KHR, CompactQueryPool, 0u);
    }
    const uint64_t BuildTick = BoundDevice->DispatchCommandBufferAsync(Cmd);
    (void)BoundDevice->AwaitTimelineTick(BuildTick);

    BoundDevice->ReleaseBuffer(Scratch);
    BoundDevice->ReleaseBuffer(VertexBuf);

    VkAccelerationStructureKHR            FinalHandle  = UncompactedHandle;
    GeometricRaster::DeviceBufferResource FinalStorage = UncompactedStorage;
    uint64_t                              FinalBytes   = Sizes.accelerationStructureSize;

    if (CompactQueryPool != VK_NULL_HANDLE)
    {
        VkDeviceSize CompactedBytes = 0u;
        const VkResult QRes = vkGetQueryPoolResults(
            Dev, CompactQueryPool, 0u, 1u, sizeof(CompactedBytes), &CompactedBytes, sizeof(CompactedBytes), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
        vkDestroyQueryPool(Dev, CompactQueryPool, nullptr);

        if (QRes == VK_SUCCESS && CompactedBytes > 0u && CompactedBytes < Sizes.accelerationStructureSize)
        {
            GeometricRaster::DeviceBufferResource CompactBuf = BoundDevice->AllocateBuffer(
                CompactedBytes,
                VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            if (CompactBuf.BufferHandle != VK_NULL_HANDLE)
            {
                VkAccelerationStructureKHR CompactHandle = VK_NULL_HANDLE;
                VkAccelerationStructureCreateInfoKHR CInfo {};
                CInfo.sType  = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
                CInfo.buffer = CompactBuf.BufferHandle;
                CInfo.size   = CompactedBytes;
                CInfo.type   = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
                if (vkCreateAccelerationStructureKHR(Dev, &CInfo, nullptr, &CompactHandle) == VK_SUCCESS)
                {
                    VkCopyAccelerationStructureInfoKHR CopyInfo {};
                    CopyInfo.sType = VK_STRUCTURE_TYPE_COPY_ACCELERATION_STRUCTURE_INFO_KHR;
                    CopyInfo.src   = UncompactedHandle;
                    CopyInfo.dst   = CompactHandle;
                    CopyInfo.mode  = VK_COPY_ACCELERATION_STRUCTURE_MODE_COMPACT_KHR;

                    VkCommandBuffer CopyCmd = BoundDevice->BeginSingleTimeCommands();
                    vkCmdCopyAccelerationStructureKHR(CopyCmd, &CopyInfo);
                    const uint64_t CopyTick = BoundDevice->DispatchCommandBufferAsync(CopyCmd);
                    (void)BoundDevice->AwaitTimelineTick(CopyTick);

                    vkDestroyAccelerationStructureKHR(Dev, UncompactedHandle, nullptr);
                    BoundDevice->ReleaseBuffer(UncompactedStorage);
                    FinalHandle  = CompactHandle;
                    FinalStorage = CompactBuf;
                    FinalBytes   = CompactedBytes;
                }
                else
                {
                    BoundDevice->ReleaseBuffer(CompactBuf);
                }
            }
        }
    }

    VkAccelerationStructureDeviceAddressInfoKHR AddrInfo {};
    AddrInfo.sType                 = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
    AddrInfo.accelerationStructure = FinalHandle;
    const uint64_t BlasAddr        = vkGetAccelerationStructureDeviceAddressKHR(Dev, &AddrInfo);
    if (BlasAddr == 0ull)
    {
        vkDestroyAccelerationStructureKHR(Dev, FinalHandle, nullptr);
        BoundDevice->ReleaseBuffer(FinalStorage);
        return false;
    }

    OutBlas.Handle        = FinalHandle;
    OutBlas.StorageBuffer = FinalStorage;
    OutBlas.DeviceAddress = BlasAddr;
    OutBlas.ByteSize      = FinalBytes;
    OutBlas.TriangleCount = PrimCount;
    return true;
}

bool WorldHardwareRtAccelerator::SynchronizeScene(
    std::span<const ClusterPyramid* const>   UniqueAssets,
    std::span<const GpuCwbvhTlasInstance128> BuiltTlasInstances,
    std::span<const uint32_t>                InstanceBlasOrdinals,
    uint64_t                                 BlasTableSig,
    uint64_t                                 TlasTransformSig,
    uint64_t                                 MaterialOpaqueSig,
    const std::vector<uint8_t>*              MaterialOpaqueFlags)
{
    if (!EnabledForTrueRtx || BoundDevice == nullptr)
    {
        return false;
    }

    ReapRetiredTlas(false);

    if (BlasTableSig != CachedBlasTableSig || ActiveBlasAddresses.size() != UniqueAssets.size())
    {
        ActiveBlasAddresses.assign(UniqueAssets.size(), 0ull);
        uint64_t SumBytes = 0ull;
        for (std::size_t I = 0u; I < UniqueAssets.size(); ++I)
        {
            const ClusterPyramid* Asset = UniqueAssets[I];
            if (Asset == nullptr || Asset->Triangles.empty())
            {
                continue;
            }
            const uint64_t Hash = ComputeClusterPyramidCwbvhHash(*Asset, MaterialOpaqueSig);
            auto It = BlasByContentHash.find(Hash);
            if (It == BlasByContentHash.end())
            {
                CachedGpuBlas Built {};
                if (BuildCompactedGpuBlasForPyramid(*Asset, MaterialOpaqueFlags, Built))
                {
                    It = BlasByContentHash.emplace(Hash, Built).first;
                }
            }
            if (It != BlasByContentHash.end())
            {
                ActiveBlasAddresses[I] = It->second.DeviceAddress;
                SumBytes += It->second.ByteSize;
            }
        }
        TotalCompactedBlasBytes = SumBytes;
        CachedBlasTableSig      = BlasTableSig;
        CachedTlasTransformSig  = 0ull; // Force TLAS refresh when BLAS table updates
    }

    if (TopLevelAccel != VK_NULL_HANDLE && TlasTransformSig == CachedTlasTransformSig)
    {
        return true;
    }

    const std::size_t InstCount = std::min(BuiltTlasInstances.size(), InstanceBlasOrdinals.size());
    std::vector<VkAccelerationStructureInstanceKHR> VkInstances {};
    VkInstances.reserve(std::max<std::size_t>(1u, InstCount));

    for (std::size_t I = 0u; I < InstCount; ++I)
    {
        const uint32_t BlasOrd = InstanceBlasOrdinals[I];
        if (BlasOrd >= ActiveBlasAddresses.size() || ActiveBlasAddresses[BlasOrd] == 0ull)
        {
            continue;
        }
        const GpuCwbvhTlasInstance128& Src = BuiltTlasInstances[I];
        const uint32_t Flags = Src.InstanceFlags[0];
        uint32_t Mask = 0u;
        if ((Flags & kCwbvhInstanceFlagVisible) != 0u)
        {
            Mask |= kHwRtMaskVisibleAny;
            if ((Flags & kCwbvhInstanceThinGlassShadowBit) != 0u)
            {
                Mask |= kHwRtMaskThinGlassShadow;
            }
            else if ((Flags & kCwbvhInstanceFlagCastShadows) != 0u)
            {
                Mask |= kHwRtMaskOpaqueShadow;
            }
        }

        VkAccelerationStructureInstanceKHR VkInst {};
        std::memcpy(VkInst.transform.matrix[0], Src.LocalToWorldRow0, sizeof(float) * 4u);
        std::memcpy(VkInst.transform.matrix[1], Src.LocalToWorldRow1, sizeof(float) * 4u);
        std::memcpy(VkInst.transform.matrix[2], Src.LocalToWorldRow2, sizeof(float) * 4u);
        VkInst.instanceCustomIndex                    = static_cast<uint32_t>(I) & 0x00FFFFFFu;
        VkInst.mask                                   = Mask & 0xFFu;
        VkInst.instanceShaderBindingTableRecordOffset = 0u;
        VkInst.flags                                  = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
        VkInst.accelerationStructureReference         = ActiveBlasAddresses[BlasOrd];
        VkInstances.push_back(VkInst);
    }

    VkDevice Dev = BoundDevice->AccessDevice();
    const uint64_t ScratchAlign = std::max<uint64_t>(256ull, BoundDevice->QueryAccelerationScratchAlignment());
    const uint32_t ActiveCount  = static_cast<uint32_t>(VkInstances.size());

    GeometricRaster::DeviceBufferResource InstBuf = BoundDevice->AllocateBuffer(
        std::max<std::size_t>(1u, VkInstances.size()) * sizeof(VkAccelerationStructureInstanceKHR),
        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (InstBuf.HostAddress == nullptr)
    {
        BoundDevice->ReleaseBuffer(InstBuf);
        return false;
    }
    if (!VkInstances.empty())
    {
        std::memcpy(InstBuf.HostAddress, VkInstances.data(), VkInstances.size() * sizeof(VkAccelerationStructureInstanceKHR));
    }
    else
    {
        std::memset(InstBuf.HostAddress, 0, sizeof(VkAccelerationStructureInstanceKHR));
    }
    const uint64_t InstAddr = BoundDevice->QueryBufferDeviceAddress(InstBuf.BufferHandle);
    if (InstAddr == 0ull)
    {
        BoundDevice->ReleaseBuffer(InstBuf);
        return false;
    }

    VkAccelerationStructureGeometryInstancesDataKHR InstData {};
    InstData.sType                = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    InstData.arrayOfPointers      = VK_FALSE;
    InstData.data.deviceAddress   = InstAddr;

    VkAccelerationStructureGeometryKHR TlasGeom {};
    TlasGeom.sType              = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    TlasGeom.geometryType       = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    TlasGeom.geometry.instances = InstData;

    VkAccelerationStructureBuildGeometryInfoKHR TlasBuild {};
    TlasBuild.sType         = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    TlasBuild.type          = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    TlasBuild.flags         = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    TlasBuild.mode          = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    TlasBuild.geometryCount = 1u;
    TlasBuild.pGeometries   = &TlasGeom;

    VkAccelerationStructureBuildSizesInfoKHR TlasSizes {};
    TlasSizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    vkGetAccelerationStructureBuildSizesKHR(Dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &TlasBuild, &ActiveCount, &TlasSizes);

    GeometricRaster::DeviceBufferResource NewStorage = BoundDevice->AllocateBuffer(
        std::max<VkDeviceSize>(256u, TlasSizes.accelerationStructureSize),
        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    GeometricRaster::DeviceBufferResource NewScratch = BoundDevice->AllocateBuffer(
        TlasSizes.buildScratchSize + ScratchAlign,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    const uint64_t ScratchAddr = AlignUp64(BoundDevice->QueryBufferDeviceAddress(NewScratch.BufferHandle), ScratchAlign);

    VkAccelerationStructureKHR NewTlas = VK_NULL_HANDLE;
    if (NewStorage.BufferHandle != VK_NULL_HANDLE && ScratchAddr != 0ull)
    {
        VkAccelerationStructureCreateInfoKHR TInfo {};
        TInfo.sType  = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
        TInfo.buffer = NewStorage.BufferHandle;
        TInfo.size   = std::max<VkDeviceSize>(256u, TlasSizes.accelerationStructureSize);
        TInfo.type   = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
        (void)vkCreateAccelerationStructureKHR(Dev, &TInfo, nullptr, &NewTlas);
    }
    if (NewTlas == VK_NULL_HANDLE)
    {
        BoundDevice->ReleaseBuffer(NewStorage);
        BoundDevice->ReleaseBuffer(NewScratch);
        BoundDevice->ReleaseBuffer(InstBuf);
        return false;
    }

    TlasBuild.dstAccelerationStructure  = NewTlas;
    TlasBuild.scratchData.deviceAddress = ScratchAddr;

    VkAccelerationStructureBuildRangeInfoKHR Range {};
    Range.primitiveCount = ActiveCount;
    const VkAccelerationStructureBuildRangeInfoKHR* RangePtr = &Range;

    VkCommandBuffer Cmd = BoundDevice->BeginSingleTimeCommands();
    vkCmdBuildAccelerationStructuresKHR(Cmd, 1u, &TlasBuild, &RangePtr);
    VkMemoryBarrier PostBarrier {};
    PostBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    PostBarrier.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    PostBarrier.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0, 1u, &PostBarrier, 0u, nullptr, 0u, nullptr);
    const uint64_t TlasTick = BoundDevice->DispatchCommandBufferAsync(Cmd);

    if (TopLevelAccel != VK_NULL_HANDLE)
    {
        RetiredTlasEntry Ret {};
        Ret.SafeTick       = BoundDevice->QueryCurrentTimelineTick() + 2ull;
        Ret.Handle         = TopLevelAccel;
        Ret.StorageBuffer  = TopLevelStorageBuffer;
        Ret.InstanceBuffer = TopLevelInstanceBuffer;
        Ret.ScratchBuffer  = TopLevelScratchBuffer;
        RetiredTlasList.push_back(std::move(Ret));
    }

    (void)BoundDevice->AwaitTimelineTick(TlasTick);
    TopLevelAccel          = NewTlas;
    TopLevelStorageBuffer  = NewStorage;
    TopLevelInstanceBuffer = InstBuf;
    TopLevelScratchBuffer  = NewScratch;
    CachedTlasTransformSig = TlasTransformSig;
    return true;
}

} // namespace Frontier::SpatialAcceleration
