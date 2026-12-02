/*============================================================================================================================================
                                                    WORLDINSTANCETRANSFORMCOMPUTE.SLANG
============================================================================================================================================*/
// 🧩 Pure GPU dirty-instance BVH4 + triangle world-space full 3D (Roll, Pitch, Yaw) + non-uniform scale transform shader

struct GpuWideTreeEntry128
{
    float4 BranchBoundsMinX;
    float4 BranchBoundsMaxX;
    float4 BranchBoundsMinY;
    float4 BranchBoundsMaxY;
    float4 BranchBoundsMinZ;
    float4 BranchBoundsMaxZ;
    uint4  BranchReference;
    uint4  BranchPrimitiveCount;
};

struct GpuShadedTriangle96
{
    float4 Corner0Pad;  // xyz = Corner0, w = PackedMeta
    float4 Edge01Pad;   // xyz = Edge01,  w = GlobalClusterOrdinal
    float4 Edge02Pad;   // xyz = Edge02,  w = SelfErrorMeters
    float4 Normal0Pad;  // xyz = Normal0, w = PackedUV01
    float4 Normal1Pad;  // xyz = Normal1, w = PackedUV2
    float4 Normal2Slot; // xyz = Normal2, w = MaterialSlot
};

struct GpuInstanceTransformUniform
{
    float4 LocalToWorldRow0;  // (R00*Sx, R01*Sy, R02*Sz, Tx)
    float4 LocalToWorldRow1;  // (R10*Sx, R11*Sy, R12*Sz, Ty)
    float4 LocalToWorldRow2;  // (R20*Sx, R21*Sy, R22*Sz, Tz)
    float4 NormalToWorldRow0; // (R00/Sx, R01/Sy, R02/Sz, MaxScaleAbs)
    float4 NormalToWorldRow1; // (R10/Sx, R11/Sy, R12/Sz, 0)
    float4 NormalToWorldRow2; // (R20/Sx, R21/Sy, R22/Sz, 0)
    uint4  RangeMaterialFlags;// x = FirstOffset, y = ElementCount, z = InstanceMaterialSlot, w = Flags (bit1=NonUni, bit2=DisableShadowCast)
};

[[vk::binding(0, 0)]] ConstantBuffer<GpuInstanceTransformUniform> InstanceTransform;
[[vk::binding(1, 0)]] StructuredBuffer<GpuWideTreeEntry128>       LocalBvhEntries;
[[vk::binding(2, 0)]] RWStructuredBuffer<GpuWideTreeEntry128>     WorldBvhEntries;
[[vk::binding(3, 0)]] StructuredBuffer<GpuShadedTriangle96>       LocalTriangles;
[[vk::binding(4, 0)]] RWStructuredBuffer<GpuShadedTriangle96>     WorldTriangles;

static const uint EmptyBranchRef = 0xFFFFFFFFu;

float3 TransformPointGpu(float3 P)
{
    return float3(
        dot(InstanceTransform.LocalToWorldRow0.xyz, P) + InstanceTransform.LocalToWorldRow0.w,
        dot(InstanceTransform.LocalToWorldRow1.xyz, P) + InstanceTransform.LocalToWorldRow1.w,
        dot(InstanceTransform.LocalToWorldRow2.xyz, P) + InstanceTransform.LocalToWorldRow2.w);
}

float3 TransformVectorGpu(float3 V)
{
    return float3(
        dot(InstanceTransform.LocalToWorldRow0.xyz, V),
        dot(InstanceTransform.LocalToWorldRow1.xyz, V),
        dot(InstanceTransform.LocalToWorldRow2.xyz, V));
}

void TransformAabbWorldGpu(
    float3 LMin,
    float3 LMax,
    out float3 WMin,
    out float3 WMax)
{
    float3 Center = 0.5 * (LMin + LMax);
    float3 Extent = max(float3(0.0), 0.5 * (LMax - LMin));
    float3 WorldCenter = TransformPointGpu(Center);
    float3 WorldExtent = float3(
        dot(abs(InstanceTransform.LocalToWorldRow0.xyz), Extent),
        dot(abs(InstanceTransform.LocalToWorldRow1.xyz), Extent),
        dot(abs(InstanceTransform.LocalToWorldRow2.xyz), Extent));
    WMin = WorldCenter - WorldExtent;
    WMax = WorldCenter + WorldExtent;
}

float3 TransformNormalGpu(float3 N)
{
    float3 Res = float3(
        dot(InstanceTransform.NormalToWorldRow0.xyz, N),
        dot(InstanceTransform.NormalToWorldRow1.xyz, N),
        dot(InstanceTransform.NormalToWorldRow2.xyz, N));
    float LenSq = dot(Res, Res);
    return (LenSq > 1.0e-12) ? (Res * rsqrt(LenSq)) : float3(0.0, 0.0, 1.0);
}

[shader("compute")]
[numthreads(64, 1, 1)]
void TransformBvhNodesEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint LocalIdx = DispatchThreadID.x;
    uint Count    = InstanceTransform.RangeMaterialFlags.y;
    if (LocalIdx >= Count)
    {
        return;
    }

    uint NodeIdx = InstanceTransform.RangeMaterialFlags.x + LocalIdx;
    GpuWideTreeEntry128 Node = LocalBvhEntries[NodeIdx];

    float4 OutMinX = Node.BranchBoundsMinX;
    float4 OutMaxX = Node.BranchBoundsMaxX;
    float4 OutMinY = Node.BranchBoundsMinY;
    float4 OutMaxY = Node.BranchBoundsMaxY;
    float4 OutMinZ = Node.BranchBoundsMinZ;
    float4 OutMaxZ = Node.BranchBoundsMaxZ;

    [unroll]
    for (uint Lane = 0u; Lane < 4u; ++Lane)
    {
        if (Node.BranchReference[Lane] == EmptyBranchRef)
        {
            continue;
        }
        float3 LMin = float3(Node.BranchBoundsMinX[Lane], Node.BranchBoundsMinY[Lane], Node.BranchBoundsMinZ[Lane]);
        float3 LMax = float3(Node.BranchBoundsMaxX[Lane], Node.BranchBoundsMaxY[Lane], Node.BranchBoundsMaxZ[Lane]);
        float3 WMin, WMax;
        TransformAabbWorldGpu(LMin, LMax, WMin, WMax);
        OutMinX[Lane] = WMin.x;
        OutMaxX[Lane] = WMax.x;
        OutMinY[Lane] = WMin.y;
        OutMaxY[Lane] = WMax.y;
        OutMinZ[Lane] = WMin.z;
        OutMaxZ[Lane] = WMax.z;
    }

    Node.BranchBoundsMinX = OutMinX;
    Node.BranchBoundsMaxX = OutMaxX;
    Node.BranchBoundsMinY = OutMinY;
    Node.BranchBoundsMaxY = OutMaxY;
    Node.BranchBoundsMinZ = OutMinZ;
    Node.BranchBoundsMaxZ = OutMaxZ;
    WorldBvhEntries[NodeIdx] = Node;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void TransformTrianglesEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint LocalIdx = DispatchThreadID.x;
    uint Count    = InstanceTransform.RangeMaterialFlags.y;
    if (LocalIdx >= Count)
    {
        return;
    }

    uint TriIdx = InstanceTransform.RangeMaterialFlags.x + LocalIdx;
    GpuShadedTriangle96 Tri = LocalTriangles[TriIdx];

    float MaxScaleAbs       = InstanceTransform.NormalToWorldRow0.w;
    uint  InstMat           = InstanceTransform.RangeMaterialFlags.z;
    uint  Flags             = InstanceTransform.RangeMaterialFlags.w;
    bool  DisableShadowCast = (Flags & 4u) != 0u;

    float3 WC0  = TransformPointGpu(Tri.Corner0Pad.xyz);
    float3 WE01 = TransformVectorGpu(Tri.Edge01Pad.xyz);
    float3 WE02 = TransformVectorGpu(Tri.Edge02Pad.xyz);

    float3 WN0 = TransformNormalGpu(Tri.Normal0Pad.xyz);
    float3 WN1 = TransformNormalGpu(Tri.Normal1Pad.xyz);
    float3 WN2 = TransformNormalGpu(Tri.Normal2Slot.xyz);

    uint LocalMat = uint(Tri.Normal2Slot.w + 0.5);
    uint FinalMat = (LocalMat != 0u) ? LocalMat : InstMat;

    Tri.Corner0Pad.xyz  = WC0;
    Tri.Edge01Pad.xyz   = WE01;
    Tri.Edge02Pad.xyz   = WE02;
    Tri.Edge02Pad.w     = Tri.Edge02Pad.w * MaxScaleAbs;
    Tri.Normal0Pad.xyz  = WN0;
    Tri.Normal1Pad.xyz  = WN1;
    Tri.Normal2Slot.xyz = WN2;
    Tri.Normal2Slot.w   = DisableShadowCast ? -(float(FinalMat) + 1.0) : float(FinalMat);

    WorldTriangles[TriIdx] = Tri;
}
