/*============================================================================================================================================
                                                        WORLDCLUSTERVISRASTER.SLANG
============================================================================================================================================*/
// Hardware Vulkan Indirect-Count Instanced Cluster VisBuffer Rasterizer (vkCmdDrawIndirectCount / vkCmdDrawIndirect):
//   - Shared deduplicated 16 B vertex pool + 12 B/tri uint32 index pool (zero duplicated world-space triangles!)
//   - Pure Vulkan BuiltIn semantics (SV_VulkanVertexID + SV_VulkanInstanceID): ZERO DrawParameters, ZERO geometryShader!
//   - SV_VulkanInstanceID == firstInstance == DrawSlot (0..33.5M visible clusters/frame)
//   - SV_VulkanVertexID   == 0 .. TriCount*3 - 1 -> LocalTriIdx = VertexID / 3, Corner = VertexID % 3
//   - Writes ((DrawSlot << 7u) | (LocalTriIdx & 0x7Fu)) + 1u into 4-byte R32_UINT PrimaryVisImg2D + Reversed-Z D32!

struct GpuClusterHeader128
{
    float4 SphereCenterRadius;
    float4 BoundsMinTriStart;
    float4 BoundsMaxMeta;
    float4 NormalConeSinCutoff;
    float4 SelfLodSphere;
    float4 CoarserLodSphere;
    float4 ErrorsAndGroups;
    uint4  PoolOffsets;
};

struct GpuClusterInstance128
{
    float4 LocalToWorldRow0;
    float4 LocalToWorldRow1;
    float4 LocalToWorldRow2;
    float4 NormalToWorldRow0;
    float4 NormalToWorldRow1;
    float4 NormalToWorldRow2;
    uint4  ClusterSpanMeta;
    float4 PrevTranslationPad;
};

struct ClusterVisPushConstants64
{
    float4 CamOriginTanX;   // xyz = CameraOrigin,  w = TanHalfFovX
    float4 CamRightTanY;    // xyz = CameraRight,   w = TanHalfFovY
    float4 CamUpNearZ;      // xyz = CameraUp,      w = NearZ (0.08)
    float4 CamForwardFarZ;  // xyz = CameraForward, w = FarZ  (PrimaryMaxT)
};

[[vk::push_constant]]
ConstantBuffer<ClusterVisPushConstants64> VisPush;

[[vk::binding(0, 0)]] StructuredBuffer<float4>                ClusterVertexPool;
[[vk::binding(1, 0)]] StructuredBuffer<uint>                  ClusterIndexPool;
[[vk::binding(2, 0)]] StructuredBuffer<GpuClusterHeader128>   ClusterHeaderPool;
[[vk::binding(3, 0)]] StructuredBuffer<GpuClusterInstance128> ClusterInstanceTable;
[[vk::binding(4, 0)]] StructuredBuffer<uint4>                 VisibleDrawTable; // (InstIdx, GlobalClusterIdx, GlobalClusterOrd, 0)

struct ClusterVisVarying
{
    float4               ClipPos  : SV_Position;
    nointerpolation uint VisToken : TEXCOORD0;
};

[shader("vertex")]
ClusterVisVarying ClusterVisVertexEntry(uint VertexID : SV_VulkanVertexID, uint InstanceID : SV_VulkanInstanceID)
{
    uint  DrawSlot     = InstanceID;
    uint  LocalTriIdx  = VertexID / 3u;
    uint  CornerInTri  = VertexID - LocalTriIdx * 3u;

    uint4 DrawRec              = VisibleDrawTable[DrawSlot];
    GpuClusterInstance128 Inst = ClusterInstanceTable[DrawRec.x];
    GpuClusterHeader128   Cl   = ClusterHeaderPool[DrawRec.y];

    uint  GlobalTriIdx = asuint(Cl.BoundsMinTriStart.w) + LocalTriIdx;
    uint  VertIdx      = Cl.PoolOffsets.x + ClusterIndexPool[GlobalTriIdx * 3u + CornerInTri];
    float3 LocalPos    = ClusterVertexPool[VertIdx].xyz;

    float3 WorldPos = float3(
        dot(Inst.LocalToWorldRow0.xyz, LocalPos) + Inst.LocalToWorldRow0.w,
        dot(Inst.LocalToWorldRow1.xyz, LocalPos) + Inst.LocalToWorldRow1.w,
        dot(Inst.LocalToWorldRow2.xyz, LocalPos) + Inst.LocalToWorldRow2.w);

    float3 Rel   = WorldPos - VisPush.CamOriginTanX.xyz;
    float  Vx    = dot(Rel, VisPush.CamRightTanY.xyz);
    float  Vy    = dot(Rel, VisPush.CamUpNearZ.xyz);
    float  Vz    = dot(Rel, VisPush.CamForwardFarZ.xyz);
    float  TanX  = max(1.0e-5, VisPush.CamOriginTanX.w);
    float  TanY  = max(1.0e-5, VisPush.CamRightTanY.w);
    float  ZNear = max(1.0e-3, VisPush.CamUpNearZ.w);
    float  ZFar  = max(ZNear + 1.0, VisPush.CamForwardFarZ.w);

    // Exact Vulkan clip-space with Reversed-Z [1 at ZNear, 0 at ZFar] matching ComputeEntry primary rays pixel-for-pixel
    float ClipX =  Vx / TanX;
    float ClipY = -Vy / TanY;
    float ClipZ = (ZNear * (ZFar - Vz)) / (ZFar - ZNear);

    ClusterVisVarying Out;
    Out.ClipPos  = float4(ClipX, ClipY, ClipZ, Vz);
    Out.VisToken = ((DrawSlot << 7u) | (LocalTriIdx & 0x7Fu)) + 1u;
    return Out;
}

[shader("fragment")]
uint ClusterVisFragmentEntry(ClusterVisVarying In) : SV_Target0
{
    return In.VisToken;
}
