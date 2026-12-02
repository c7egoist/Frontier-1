/*============================================================================================================================================
                                                   WORLDHARDWARERTACCELERATOR.CPP
============================================================================================================================================*/
// 🧩 Batched GPU VK_KHR_acceleration_structure BLAS builder & zero-stall per-frame TLAS updater for RTX world raytracing

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/GeometricRaster/GlobalIllumination/WorldHardwareRtAccelerator.h"

#include <algorithm>
#include <cstring>

namespace Frontier::GeometricRaster
{

namespace
{

[[nodiscard]] uint64_t AlignUpBytes(uint64_t Value, uint64_t Alignment) noexcept
{
    const uint64_t SafeAlign = std::max<uint64_t>(1ull, Alignment);
    return (Value + SafeAlign - 1ull) & ~(SafeAlign - 1ull);
}

} // namespace

WorldHardwareRtAccelerator::~WorldHardwareRtAccelerator()
{
    ReleaseResources();
}

void WorldHardwareRtAccelerator::ReleaseResources() noexcept
{
    if (DeviceOwner != nullptr && DeviceOwner->Ready())
    {
        VkDevice DeviceHandle = DeviceOwner->AccessDevice();
        if (!DeviceOwner->QueryDeviceLost())
        {
            vkDeviceWaitIdle(DeviceHandle);
        }

        if (TopLevelAccel != VK_NULL_HANDLE && vkDestroyAccelerationStructureKHR != nullptr)
        {
            vkDestroyAccelerationStructureKHR(DeviceHandle, TopLevelAccel, nullptr);
            TopLevelAccel = VK_NULL_HANDLE;
        }
        for (ResidentBlasEntry& Entry : BlasEntries)
        {
            if (Entry.AccelHandle != VK_NULL_HANDLE && vkDestroyAccelerationStructureKHR != nullptr)
            {
                vkDestroyAccelerationStructureKHR(DeviceHandle, Entry.AccelHandle, nullptr);
                Entry.AccelHandle = VK_NULL_HANDLE;
            }
            DeviceOwner->ReleaseBuffer(Entry.StorageBuffer);
        }

        DeviceOwner->ReleaseBuffer(TlasScratchBuffer);
        DeviceOwner->ReleaseBuffer(TlasStorageBuffer);
        DeviceOwner->ReleaseBuffer(InstanceUploadBuffer);
    }
    BlasEntries.clear();
    TopLevelAccel       = VK_NULL_HANDLE;
    ActiveInstanceCount = 0u;
    TopLevelReady       = false;
}

bool WorldHardwareRtAccelerator::BuildBlasTable(
    VulkanInterchange*                        BoundDevice,
    std::span<const WorldHardwareRtBlasInput> BlasInputs)
{
    ReleaseResources();
    DeviceOwner = BoundDevice;
    if (DeviceOwner == nullptr ||
        !DeviceOwner->Ready() ||
        !DeviceOwner->QueryHardwareRayQuerySupported() ||
        vkGetAccelerationStructureBuildSizesKHR == nullptr ||
        vkCreateAccelerationStructureKHR == nullptr ||
        vkGetAccelerationStructureDeviceAddressKHR == nullptr ||
        vkCmdBuildAccelerationStructuresKHR == nullptr ||
        BlasInputs.empty())
    {
        return false;
    }

    VkDevice DeviceHandle = DeviceOwner->AccessDevice();
    const uint64_t ScratchAlign = std::max<uint64_t>(256ull, DeviceOwner->QueryAccelerationScratchAlignment());

    BlasEntries.resize(BlasInputs.size());

    // Process BLASes in bounded VRAM chunks (~64 MB temporary vertex + scratch budget per submit)
    // so even 100+ meshes never spike VRAM on 6-8 GB RTX cards!
    constexpr uint64_t kMaxBatchTempBytes = 64ull * 1024ull * 1024ull;

    std::size_t Cursor = 0u;
    while (Cursor < BlasInputs.size())
    {
        struct PendingBlasBuild
        {
            std::size_t                                 BlasIdx = 0u;
            DeviceBufferResource                        VertexBuffer {};
            uint64_t                                    ScratchOffset = 0ull;
            VkAccelerationStructureGeometryKHR          Geom {};
            VkAccelerationStructureBuildGeometryInfoKHR BuildInfo {};
            VkAccelerationStructureBuildRangeInfoKHR    RangeInfo {};
        };

        std::vector<PendingBlasBuild> Batch {};
        uint64_t BatchScratchBytes = 0ull;
        uint64_t BatchVertexBytes  = 0ull;

        while (Cursor < BlasInputs.size())
        {
            const std::size_t Idx = Cursor;
            const WorldHardwareRtBlasInput& Src = BlasInputs[Idx];
            if (Src.FlatPositionsFloat3 == nullptr || Src.TriangleCount == 0u)
            {
                ++Cursor;
                continue;
            }

            const uint64_t VertBytes = static_cast<uint64_t>(Src.TriangleCount) * 9ull * sizeof(float);
            PendingBlasBuild Item {};
            Item.BlasIdx = Idx;
            Item.VertexBuffer = DeviceOwner->AllocateBuffer(
                VertBytes,
                VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                    VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            if (Item.VertexBuffer.BufferHandle == VK_NULL_HANDLE || Item.VertexBuffer.HostAddress == nullptr)
            {
                ReleaseResources();
                return false;
            }
            std::memcpy(Item.VertexBuffer.HostAddress, Src.FlatPositionsFloat3, static_cast<std::size_t>(VertBytes));

            const VkDeviceAddress VertAddr = DeviceOwner->QueryBufferDeviceAddress(Item.VertexBuffer.BufferHandle);
            if (VertAddr == 0ull)
            {
                DeviceOwner->ReleaseBuffer(Item.VertexBuffer);
                ReleaseResources();
                return false;
            }

            Item.Geom.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
            Item.Geom.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
            Item.Geom.flags = Src.AllTrianglesOpaque
                ? static_cast<VkGeometryFlagsKHR>(VK_GEOMETRY_OPAQUE_BIT_KHR)
                : static_cast<VkGeometryFlagsKHR>(0u);
            Item.Geom.geometry.triangles.sType        = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
            Item.Geom.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
            Item.Geom.geometry.triangles.vertexData.deviceAddress = VertAddr;
            Item.Geom.geometry.triangles.vertexStride = sizeof(float) * 3u;
            Item.Geom.geometry.triangles.maxVertex    = Src.TriangleCount * 3u - 1u;
            Item.Geom.geometry.triangles.indexType    = VK_INDEX_TYPE_NONE_KHR;

            Item.BuildInfo.sType         = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
            Item.BuildInfo.type          = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
            Item.BuildInfo.flags         = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
            Item.BuildInfo.mode          = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
            Item.BuildInfo.geometryCount = 1u;
            Item.BuildInfo.pGeometries   = &Item.Geom;

            VkAccelerationStructureBuildSizesInfoKHR SizeInfo {};
            SizeInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
            vkGetAccelerationStructureBuildSizesKHR(
                DeviceHandle,
                VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                &Item.BuildInfo,
                &Src.TriangleCount,
                &SizeInfo);

            ResidentBlasEntry& DstEntry = BlasEntries[Idx];
            DstEntry.TriangleCount = Src.TriangleCount;
            DstEntry.StorageBuffer = DeviceOwner->AllocateBuffer(
                SizeInfo.accelerationStructureSize,
                VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR |
                    VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            if (DstEntry.StorageBuffer.BufferHandle == VK_NULL_HANDLE)
            {
                DeviceOwner->ReleaseBuffer(Item.VertexBuffer);
                ReleaseResources();
                return false;
            }

            VkAccelerationStructureCreateInfoKHR CreateSpec {};
            CreateSpec.sType  = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
            CreateSpec.buffer = DstEntry.StorageBuffer.BufferHandle;
            CreateSpec.size   = SizeInfo.accelerationStructureSize;
            CreateSpec.type   = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
            if (vkCreateAccelerationStructureKHR(DeviceHandle, &CreateSpec, nullptr, &DstEntry.AccelHandle) != VK_SUCCESS)
            {
                DeviceOwner->ReleaseBuffer(Item.VertexBuffer);
                ReleaseResources();
                return false;
            }

            VkAccelerationStructureDeviceAddressInfoKHR AddrSpec {};
            AddrSpec.sType                 = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
            AddrSpec.accelerationStructure = DstEntry.AccelHandle;
            DstEntry.DeviceAddress         = vkGetAccelerationStructureDeviceAddressKHR(DeviceHandle, &AddrSpec);

            Item.BuildInfo.dstAccelerationStructure = DstEntry.AccelHandle;
            Item.ScratchOffset                      = BatchScratchBytes;
            Item.RangeInfo.primitiveCount           = Src.TriangleCount;

            BatchScratchBytes = AlignUpBytes(BatchScratchBytes + SizeInfo.buildScratchSize, ScratchAlign);
            BatchVertexBytes += VertBytes;
            Batch.push_back(std::move(Item));
            ++Cursor;

            if ((BatchScratchBytes + BatchVertexBytes) >= kMaxBatchTempBytes)
            {
                break;
            }
        }

        if (Batch.empty())
        {
            continue;
        }

        DeviceBufferResource ScratchPool = DeviceOwner->AllocateBuffer(
            std::max<uint64_t>(256ull, BatchScratchBytes),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        const VkDeviceAddress ScratchBaseAddr = DeviceOwner->QueryBufferDeviceAddress(ScratchPool.BufferHandle);
        if (ScratchPool.BufferHandle == VK_NULL_HANDLE || ScratchBaseAddr == 0ull)
        {
            DeviceOwner->ReleaseBuffer(ScratchPool);
            for (PendingBlasBuild& Item : Batch)
            {
                DeviceOwner->ReleaseBuffer(Item.VertexBuffer);
            }
            ReleaseResources();
            return false;
        }

        std::vector<VkAccelerationStructureBuildGeometryInfoKHR> BuildInfos(Batch.size());
        std::vector<const VkAccelerationStructureBuildRangeInfoKHR*> RangePtrs(Batch.size());
        for (std::size_t B = 0u; B < Batch.size(); ++B)
        {
            Batch[B].BuildInfo.pGeometries                 = &Batch[B].Geom;
            Batch[B].BuildInfo.scratchData.deviceAddress   = ScratchBaseAddr + Batch[B].ScratchOffset;
            BuildInfos[B]                                  = Batch[B].BuildInfo;
            RangePtrs[B]                                   = &Batch[B].RangeInfo;
        }

        VkCommandBuffer Cmd = DeviceOwner->BeginSingleTimeCommands();
        vkCmdBuildAccelerationStructuresKHR(
            Cmd,
            static_cast<uint32_t>(BuildInfos.size()),
            BuildInfos.data(),
            RangePtrs.data());

        VkMemoryBarrier BlasBarrier {};
        BlasBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        BlasBarrier.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
        BlasBarrier.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
        vkCmdPipelineBarrier(
            Cmd,
            VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
            VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
            0u,
            1u,
            &BlasBarrier,
            0u,
            nullptr,
            0u,
            nullptr);

        const uint64_t SubmitTick = DeviceOwner->DispatchCommandBufferAsync(Cmd);
        const bool Ok = (SubmitTick != 0ull) && DeviceOwner->AwaitTimelineTick(SubmitTick, 60000000000ull);
        DeviceOwner->FreeCommandBuffer(Cmd);

        DeviceOwner->ReleaseBuffer(ScratchPool);
        for (PendingBlasBuild& Item : Batch)
        {
            DeviceOwner->ReleaseBuffer(Item.VertexBuffer);
        }

        if (!Ok)
        {
            ReleaseResources();
            return false;
        }
    }

    return !BlasEntries.empty();
}

bool WorldHardwareRtAccelerator::RebuildTopLevelFromTlasBuild(
    const SpatialAcceleration::CompressedBvh8TlasBuild& TlasBuild,
    VkCommandBuffer                                     OptionalActiveCmd)
{
    TopLevelReady = false;
    ActiveInstanceCount = 0u;
    if (DeviceOwner == nullptr ||
        !DeviceOwner->Ready() ||
        BlasEntries.empty() ||
        TlasBuild.TlasInstances.empty() ||
        TlasBuild.TlasInstanceBlasIndices.size() != TlasBuild.TlasInstances.size())
    {
        return false;
    }

    std::vector<VkAccelerationStructureInstanceKHR> VkInstances {};
    VkInstances.reserve(TlasBuild.TlasInstances.size());

    for (std::size_t InstSlot = 0u; InstSlot < TlasBuild.TlasInstances.size(); ++InstSlot)
    {
        const uint32_t BlasIdx = TlasBuild.TlasInstanceBlasIndices[InstSlot];
        if (BlasIdx >= BlasEntries.size() || BlasEntries[BlasIdx].DeviceAddress == 0ull)
        {
            continue;
        }

        const auto& SrcInst = TlasBuild.TlasInstances[InstSlot];
        const uint32_t FlagsWord = SrcInst.InstanceFlags[0];
        if ((FlagsWord & SpatialAcceleration::kCwbvhInstanceFlagVisible) == 0u)
        {
            continue;
        }

        VkAccelerationStructureInstanceKHR DstInst {};
        std::memcpy(DstInst.transform.matrix[0], SrcInst.LocalToWorldRow0, sizeof(float) * 4u);
        std::memcpy(DstInst.transform.matrix[1], SrcInst.LocalToWorldRow1, sizeof(float) * 4u);
        std::memcpy(DstInst.transform.matrix[2], SrcInst.LocalToWorldRow2, sizeof(float) * 4u);

        // instanceCustomIndex == InstSlot in CwbvhTlasInstances (24-bit unsigned)
        DstInst.instanceCustomIndex = static_cast<uint32_t>(InstSlot) & 0x00FFFFFFu;
        // Mask bit 0 = Visible (0x01), bit 1 = CastShadows (0x02), bit 2 = ThinGlassShadow (0x04)
        uint32_t InstMask = 0x01u;
        if ((FlagsWord & SpatialAcceleration::kCwbvhInstanceFlagCastShadows) != 0u)
        {
            InstMask |= 0x02u;
        }
        if ((FlagsWord & SpatialAcceleration::kCwbvhInstanceThinGlassShadowBit) != 0u)
        {
            InstMask |= 0x04u;
        }
        DstInst.mask = InstMask;
        DstInst.instanceShaderBindingTableRecordOffset = 0u;

        uint32_t GeomFlags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
        if ((FlagsWord & SpatialAcceleration::kCwbvhInstanceThinGlassShadowBit) != 0u)
        {
            GeomFlags |= VK_GEOMETRY_INSTANCE_FORCE_NO_OPAQUE_BIT_KHR;
        }
        DstInst.flags                          = GeomFlags;
        DstInst.accelerationStructureReference = BlasEntries[BlasIdx].DeviceAddress;
        VkInstances.push_back(DstInst);
    }

    if (VkInstances.empty())
    {
        return false;
    }

    VkDevice DeviceHandle = DeviceOwner->AccessDevice();
    const uint32_t InstanceCount = static_cast<uint32_t>(VkInstances.size());
    const uint64_t InstBytes     = static_cast<uint64_t>(InstanceCount) * sizeof(VkAccelerationStructureInstanceKHR);

    if (InstanceUploadBuffer.BufferHandle == VK_NULL_HANDLE || InstanceUploadBuffer.ByteCapacity < InstBytes)
    {
        if (InstanceUploadBuffer.BufferHandle != VK_NULL_HANDLE)
        {
            vkDeviceWaitIdle(DeviceHandle);
            DeviceOwner->ReleaseBuffer(InstanceUploadBuffer);
        }
        const uint64_t AllocBytes = AlignUpBytes(InstBytes + InstBytes / 2ull, 256ull);
        InstanceUploadBuffer = DeviceOwner->AllocateBuffer(
            AllocBytes,
            VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (InstanceUploadBuffer.BufferHandle == VK_NULL_HANDLE || InstanceUploadBuffer.HostAddress == nullptr)
        {
            return false;
        }
    }
    std::memcpy(InstanceUploadBuffer.HostAddress, VkInstances.data(), static_cast<std::size_t>(InstBytes));

    const VkDeviceAddress InstAddr = DeviceOwner->QueryBufferDeviceAddress(InstanceUploadBuffer.BufferHandle);
    if (InstAddr == 0ull)
    {
        return false;
    }

    VkAccelerationStructureGeometryKHR TopGeom {};
    TopGeom.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    TopGeom.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    TopGeom.geometry.instances.sType           = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    TopGeom.geometry.instances.arrayOfPointers = VK_FALSE;
    TopGeom.geometry.instances.data.deviceAddress = InstAddr;

    VkAccelerationStructureBuildGeometryInfoKHR BuildInfo {};
    BuildInfo.sType         = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    BuildInfo.type          = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    BuildInfo.flags         = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    BuildInfo.mode          = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    BuildInfo.geometryCount = 1u;
    BuildInfo.pGeometries   = &TopGeom;

    VkAccelerationStructureBuildSizesInfoKHR SizeInfo {};
    SizeInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    vkGetAccelerationStructureBuildSizesKHR(
        DeviceHandle,
        VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
        &BuildInfo,
        &InstanceCount,
        &SizeInfo);

    if (TopLevelAccel == VK_NULL_HANDLE || TlasStorageBuffer.ByteCapacity < SizeInfo.accelerationStructureSize)
    {
        vkDeviceWaitIdle(DeviceHandle);
        if (TopLevelAccel != VK_NULL_HANDLE)
        {
            vkDestroyAccelerationStructureKHR(DeviceHandle, TopLevelAccel, nullptr);
            TopLevelAccel = VK_NULL_HANDLE;
        }
        DeviceOwner->ReleaseBuffer(TlasStorageBuffer);

        const uint64_t StorageCap = AlignUpBytes(
            SizeInfo.accelerationStructureSize + SizeInfo.accelerationStructureSize / 2ull,
            256ull);
        TlasStorageBuffer = DeviceOwner->AllocateBuffer(
            StorageCap,
            VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR |
                VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (TlasStorageBuffer.BufferHandle == VK_NULL_HANDLE)
        {
            return false;
        }

        VkAccelerationStructureCreateInfoKHR CreateSpec {};
        CreateSpec.sType  = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
        CreateSpec.buffer = TlasStorageBuffer.BufferHandle;
        CreateSpec.size   = StorageCap;
        CreateSpec.type   = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
        if (vkCreateAccelerationStructureKHR(DeviceHandle, &CreateSpec, nullptr, &TopLevelAccel) != VK_SUCCESS)
        {
            DeviceOwner->ReleaseBuffer(TlasStorageBuffer);
            return false;
        }
    }

    if (TlasScratchBuffer.BufferHandle == VK_NULL_HANDLE || TlasScratchBuffer.ByteCapacity < SizeInfo.buildScratchSize)
    {
        if (TlasScratchBuffer.BufferHandle != VK_NULL_HANDLE)
        {
            vkDeviceWaitIdle(DeviceHandle);
            DeviceOwner->ReleaseBuffer(TlasScratchBuffer);
        }
        const uint64_t ScratchAlign = std::max<uint64_t>(256ull, DeviceOwner->QueryAccelerationScratchAlignment());
        const uint64_t ScratchCap   = AlignUpBytes(
            std::max<uint64_t>(256ull, SizeInfo.buildScratchSize + SizeInfo.buildScratchSize / 2ull),
            ScratchAlign);
        TlasScratchBuffer = DeviceOwner->AllocateBuffer(
            ScratchCap,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (TlasScratchBuffer.BufferHandle == VK_NULL_HANDLE)
        {
            return false;
        }
    }

    const VkDeviceAddress ScratchAddr = DeviceOwner->QueryBufferDeviceAddress(TlasScratchBuffer.BufferHandle);
    if (ScratchAddr == 0ull)
    {
        return false;
    }

    BuildInfo.dstAccelerationStructure  = TopLevelAccel;
    BuildInfo.scratchData.deviceAddress = ScratchAddr;

    VkAccelerationStructureBuildRangeInfoKHR RangeInfo {};
    RangeInfo.primitiveCount = InstanceCount;
    const VkAccelerationStructureBuildRangeInfoKHR* RangePtr = &RangeInfo;

    const bool StandaloneCmd = (OptionalActiveCmd == VK_NULL_HANDLE);
    VkCommandBuffer Cmd = StandaloneCmd ? DeviceOwner->BeginSingleTimeCommands() : OptionalActiveCmd;

    VkMemoryBarrier HostToBuildBarrier {};
    HostToBuildBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    HostToBuildBarrier.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT;
    HostToBuildBarrier.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_HOST_BIT,
        VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
        0u,
        1u,
        &HostToBuildBarrier,
        0u,
        nullptr,
        0u,
        nullptr);

    vkCmdBuildAccelerationStructuresKHR(Cmd, 1u, &BuildInfo, &RangePtr);

    VkMemoryBarrier TlasToComputeBarrier {};
    TlasToComputeBarrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    TlasToComputeBarrier.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    TlasToComputeBarrier.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(
        Cmd,
        VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0u,
        1u,
        &TlasToComputeBarrier,
        0u,
        nullptr,
        0u,
        nullptr);

    if (StandaloneCmd)
    {
        const uint64_t Tick = DeviceOwner->DispatchCommandBufferAsync(Cmd);
        const bool Ok = (Tick != 0ull) && DeviceOwner->AwaitTimelineTick(Tick, 60000000000ull);
        DeviceOwner->FreeCommandBuffer(Cmd);
        if (!Ok)
        {
            return false;
        }
    }

    ActiveInstanceCount = InstanceCount;
    TopLevelReady       = true;
    return true;
}

} // namespace Frontier::GeometricRaster
