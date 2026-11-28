/*============================================================================================================================================
                                                   GLOBALDISTANCEBRICKCULLCOMPUTE.SLANG
============================================================================================================================================*/
// 🧩 GPU Pass 1: Sparse 8x8x8 brick culling of local signed distance volumes & bone capsules + indirect dispatch argument builder

#include "GlobalDistanceBrickShared.slang"

[[vk::binding(0, 0)]] ConstantBuffer<GpuGlobalDistanceBrickUniforms>  BrickUniforms;
[[vk::binding(1, 0)]] StructuredBuffer<GpuDynamicLocalSdfInstance144> DynamicInstances;
[[vk::binding(2, 0)]] StructuredBuffer<GpuBoneCapsule32>              BoneCapsules;
[[vk::binding(3, 0)]] StructuredBuffer<uint>                          DirtyBrickCoords;
[[vk::binding(4, 0)]] RWStructuredBuffer<GpuBrickCullBucket144>       OutBrickBuckets;
[[vk::binding(5, 0)]] RWStructuredBuffer<uint>                        OutIndirectArgs;
[[vk::binding(6, 0)]] RWStructuredBuffer<GpuBrickCullBucket144>       OutCascade0PersistentBuckets;

[shader("compute")]
[numthreads(64, 1, 1)]
void BrickCullEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint DirtyIdx   = DispatchThreadID.x;
    uint DirtyCount = BrickUniforms.CountsTruncation.x;
    if (DirtyIdx >= DirtyCount)
    {
        return;
    }

    uint PackedCoord = DirtyBrickCoords[DirtyIdx];
    uint LogicalBX   = PackedCoord & 0xFFu;
    uint LogicalBY   = (PackedCoord >> 8u) & 0xFFu;
    uint LogicalBZ   = (PackedCoord >> 16u) & 0xFFu;

    float  HalfSpan   = max(0.25, BrickUniforms.CascadeCenterHalfSpan.w);
    float  VoxSize    = (2.0 * HalfSpan) / float(kGdfCascadeResolution);
    float  BrickSpan  = VoxSize * float(kGdfBrickResolution);
    float  TruncDist  = asfloat(BrickUniforms.CountsTruncation.w);
    int3   BaseCell   = BrickUniforms.CascadeMinCellIndex.xyz + int3(LogicalBX, LogicalBY, LogicalBZ) * int(kGdfBrickResolution);
    float3 BrickMinW  = float3(BaseCell) * VoxSize;
    float3 BrickMaxW  = BrickMinW + float3(BrickSpan);
    float3 BrickCtrW  = 0.5 * (BrickMinW + BrickMaxW);
    float  BrickRadW  = 0.8660254 * BrickSpan; // half-diagonal of 8x8x8 brick

    uint InstCount = BrickUniforms.CountsTruncation.y;
    uint CapCount  = min(512u, BrickUniforms.CountsTruncation.z);

    uint  PickedInstIdx[16];
    float PickedInstDist[16];
    uint  PickedCapIdx[16];
    float PickedCapDist[16];
    for (uint InitIdx = 0u; InitIdx < kGdfMaxInstancesPerBrick; ++InitIdx)
    {
        PickedInstIdx[InitIdx]  = 0u;
        PickedInstDist[InitIdx] = 1.0e9;
        PickedCapIdx[InitIdx]   = 0u;
        PickedCapDist[InitIdx]  = 1.0e9;
    }
    uint  CulledInstCnt = 0u;

    for (uint InstIdx = 0u; InstIdx < InstCount; ++InstIdx)
    {
        GpuDynamicLocalSdfInstance144 Inst = DynamicInstances[InstIdx];
        uint PackedBits = Inst.ResolutionOffset.w;
        if ((PackedBits >> kInstanceActiveBitShift) == 0u || (PackedBits & kInstanceGroundSlabBit) != 0u)
        {
            continue;
        }

        // Conservative brick-sphere vs oriented instance local AABB lower bound
        float3 LocalCtr = float3(
            dot(Inst.WorldToLocalRow0.xyz, BrickCtrW) + Inst.WorldToLocalRow0.w,
            dot(Inst.WorldToLocalRow1.xyz, BrickCtrW) + Inst.WorldToLocalRow1.w,
            dot(Inst.WorldToLocalRow2.xyz, BrickCtrW) + Inst.WorldToLocalRow2.w);
        float  MinWorldScale = max(kMinHalfExtentMeters, Inst.LocalToWorldNormRow0.w);
        float3 ClampedLocal  = clamp(LocalCtr, Inst.LocalMinPad.xyz, Inst.LocalMaxPad.xyz);
        float  CenterBoxD    = length(LocalCtr - ClampedLocal) * MinWorldScale;
        float  MinBrickDist  = max(0.0, CenterBoxD - BrickRadW);
        if (MinBrickDist > TruncDist + VoxSize)
        {
            continue;
        }

        if (CulledInstCnt < kGdfMaxInstancesPerBrick)
        {
            PickedInstIdx[CulledInstCnt]  = InstIdx;
            PickedInstDist[CulledInstCnt] = MinBrickDist;
            ++CulledInstCnt;
        }
        else
        {
            // Keep the 16 closest overlapping instances to this brick
            uint  WorstSlot = 0u;
            float WorstDist = PickedInstDist[0];
            for (uint K = 1u; K < kGdfMaxInstancesPerBrick; ++K)
            {
                if (PickedInstDist[K] > WorstDist)
                {
                    WorstDist = PickedInstDist[K];
                    WorstSlot = K;
                }
            }
            if (MinBrickDist < WorstDist)
            {
                PickedInstIdx[WorstSlot]  = InstIdx;
                PickedInstDist[WorstSlot] = MinBrickDist;
            }
        }
    }

    uint CulledCapCnt = 0u;
    float3 DilatedMin = BrickMinW - float3(TruncDist + VoxSize);
    float3 DilatedMax = BrickMaxW + float3(TruncDist + VoxSize);

    for (uint CapIdx = 0u; CapIdx < CapCount; ++CapIdx)
    {
        GpuBoneCapsule32 Cap = BoneCapsules[CapIdx];
        float  MaxR  = max(Cap.JointStartRadius.w, Cap.JointEndRadius.w);
        float3 CMin  = min(Cap.JointStartRadius.xyz, Cap.JointEndRadius.xyz) - float3(MaxR);
        float3 CMax  = max(Cap.JointStartRadius.xyz, Cap.JointEndRadius.xyz) + float3(MaxR);
        if (all(CMax >= DilatedMin) && all(CMin <= DilatedMax))
        {
            float CapDist = max(0.0, EvaluateTaperedCapsuleDistance(BrickCtrW, Cap) - BrickRadW);
            if (CapDist > TruncDist + VoxSize)
            {
                continue;
            }
            if (CulledCapCnt < kGdfMaxCapsulesPerBrick)
            {
                PickedCapIdx[CulledCapCnt]  = CapIdx;
                PickedCapDist[CulledCapCnt] = CapDist;
                ++CulledCapCnt;
            }
            else
            {
                uint  WorstCapSlot = 0u;
                float WorstCapDist = PickedCapDist[0];
                for (uint K = 1u; K < kGdfMaxCapsulesPerBrick; ++K)
                {
                    if (PickedCapDist[K] > WorstCapDist)
                    {
                        WorstCapDist = PickedCapDist[K];
                        WorstCapSlot = K;
                    }
                }
                if (CapDist < WorstCapDist)
                {
                    PickedCapIdx[WorstCapSlot]  = CapIdx;
                    PickedCapDist[WorstCapSlot] = CapDist;
                }
            }
        }
    }

    uint BucketSlot = 0u;
    InterlockedAdd(OutIndirectArgs[0], 1u, BucketSlot);
    if (BucketSlot == 0u)
    {
        OutIndirectArgs[1] = 1u;
        OutIndirectArgs[2] = 1u;
    }

    GpuBrickCullBucket144 Bucket;
    Bucket.PackedHeader = uint4(PackedCoord, CulledInstCnt, CulledCapCnt, 0u);
    for (uint I = 0u; I < kGdfMaxInstancesPerBrick; ++I)
    {
        Bucket.InstanceIndices[I] = (I < CulledInstCnt) ? PickedInstIdx[I] : 0u;
        Bucket.CapsuleIndices[I]  = (I < CulledCapCnt)  ? PickedCapIdx[I]  : 0u;
    }
    OutBrickBuckets[BucketSlot] = Bucket;

    // Persist Cascade 0 toroidal 16x16x16 brick bucket table containing ONLY exact un-voxelized analytical
    // primitives (ShapeCode != 0, non-ground) and tight-radius capsules (<= 0.22 m from brick) so shadow cone
    // marches skip 100% of baked-mesh instances and open-air bricks in a single 16-byte L1 header load!
    if (BrickUniforms.CascadeMinCellIndex.w == 0)
    {
        const float TightExactPad = 0.22;
        float3 TightMin = BrickMinW - float3(TightExactPad);
        float3 TightMax = BrickMaxW + float3(TightExactPad);

        GpuBrickCullBucket144 ExactBucket;
        uint ExactInstCnt = 0u;
        uint ExactCapCnt  = 0u;
        for (uint I = 0u; I < kGdfMaxInstancesPerBrick; ++I)
        {
            ExactBucket.InstanceIndices[I] = 0u;
            ExactBucket.CapsuleIndices[I]  = 0u;
        }
        for (uint I = 0u; I < CulledInstCnt; ++I)
        {
            uint InstIdx = PickedInstIdx[I];
            GpuDynamicLocalSdfInstance144 Inst = DynamicInstances[InstIdx];
            uint ShapeCode = Inst.ResolutionOffset.y >> 16u;
            uint GroundBit = Inst.ResolutionOffset.w & kInstanceGroundSlabBit;
            if (ShapeCode != 0u && GroundBit == 0u && PickedInstDist[I] <= TightExactPad)
            {
                ExactBucket.InstanceIndices[ExactInstCnt++] = InstIdx;
            }
        }
        for (uint C = 0u; C < CulledCapCnt; ++C)
        {
            uint CapIdx = PickedCapIdx[C];
            GpuBoneCapsule32 Cap = BoneCapsules[CapIdx];
            float  MaxR = max(Cap.JointStartRadius.w, Cap.JointEndRadius.w);
            float3 CMin = min(Cap.JointStartRadius.xyz, Cap.JointEndRadius.xyz) - float3(MaxR);
            float3 CMax = max(Cap.JointStartRadius.xyz, Cap.JointEndRadius.xyz) + float3(MaxR);
            if (all(CMax >= TightMin) && all(CMin <= TightMax) && PickedCapDist[C] <= TightExactPad)
            {
                ExactBucket.CapsuleIndices[ExactCapCnt++] = CapIdx;
            }
        }
        ExactBucket.PackedHeader = uint4(PackedCoord, ExactInstCnt, ExactCapCnt, 0u);

        uint3 PhysBrick       = WrapBrickCell(BaseCell >> int3(3));
        uint  PhysBrickLinear = PhysBrick.z * (kGdfBrickGridDim * kGdfBrickGridDim)
                              + PhysBrick.y * kGdfBrickGridDim
                              + PhysBrick.x;
        OutCascade0PersistentBuckets[PhysBrickLinear] = ExactBucket;
    }
}
