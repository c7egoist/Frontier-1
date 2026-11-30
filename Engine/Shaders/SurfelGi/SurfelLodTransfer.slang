/*============================================================================================================================================
                                                         SURFELLODTRANSFER.SLANG
============================================================================================================================================*/
// Pass 2a: Adaptive Surfel LOD Radiance Inheritance (@numthreads(64, 1, 1))
// Standalone lean compute shader (zero BVH / material overhead!).
// Record layout (20 x uint): [dst, count, asuint(sampleCap), kind, src0..src7, asuint(w0..w7)]

struct SurfelLodTransferPush
{
    uint RecordCount;
    uint LatestIsB;
    uint Pad0;
    uint Pad1;
};

[[vk::push_constant]]
ConstantBuffer<SurfelLodTransferPush> uTransfer;

[[vk::binding(0, 0)]] StructuredBuffer<uint>     sRecords;
[[vk::binding(1, 0)]] RWStructuredBuffer<float4> sIrrA;
[[vk::binding(2, 0)]] RWStructuredBuffer<float4> sIrrB;
[[vk::binding(3, 0)]] RWStructuredBuffer<float4> sSurfelMsme;
[[vk::binding(4, 0)]] RWStructuredBuffer<float4> sSurfelDepthAtlas;
[[vk::binding(5, 0)]] RWStructuredBuffer<float>  sSurfelGuide;

static const uint kRecordWords = 20u;
static const uint kMaxSources  = 8u;

float4 LoadLatest(uint I)
{
    return (uTransfer.LatestIsB != 0u) ? sIrrB[I] : sIrrA[I];
}

[shader("compute")]
[numthreads(64, 1, 1)]
void ComputeEntry(uint3 Tid : SV_DispatchThreadID)
{
    uint R = Tid.x;
    if (R >= uTransfer.RecordCount)
    {
        return;
    }
    uint  Base      = R * kRecordWords;
    uint  Dst       = sRecords[Base + 0u];
    uint  Count     = min(sRecords[Base + 1u], kMaxSources);
    float SampleCap = asfloat(sRecords[Base + 2u]);

    float4 A0 = float4(0.0);
    float4 A1 = float4(0.0);
    float4 A2 = float4(0.0);
    float4 A3 = float4(0.0);
    float  WSum = 0.0;

    for (uint K = 0u; K < Count; ++K)
    {
        uint  Src = sRecords[Base + 4u + K];
        float W   = asfloat(sRecords[Base + 12u + K]);
        uint  Sb  = Src * 4u;
        A0 += LoadLatest(Sb + 0u) * W;
        A1 += LoadLatest(Sb + 1u) * W;
        A2 += LoadLatest(Sb + 2u) * W;
        A3 += LoadLatest(Sb + 3u) * W;
        WSum += W;
    }

    float4 O0 = float4(0.0);
    float4 O1 = float4(0.0);
    float4 O2 = float4(0.0);
    float4 O3 = float4(0.0);
    if (WSum > 1.0e-6)
    {
        float Inv = 1.0 / WSum;
        O0   = A0 * Inv;
        O0.w = min(O0.w, SampleCap);
        O1   = A1 * Inv;
        O2   = A2 * Inv;
        O3   = A3 * Inv;
    }

    uint Db = Dst * 4u;
    sIrrA[Db + 0u] = O0;
    sIrrA[Db + 1u] = O1;
    sIrrA[Db + 2u] = O2;
    sIrrA[Db + 3u] = O3;
    sIrrB[Db + 0u] = O0;
    sIrrB[Db + 1u] = O1;
    sIrrB[Db + 2u] = O2;
    sIrrB[Db + 3u] = O3;

    // Seed P1 Per-Surfel MSME statistics from inherited LOD irradiance (pop-free transition, modest initial variance)
    float LumaSeed = dot(O0.xyz, float3(0.2126, 0.7152, 0.0722));
    uint  Mb       = Dst * 2u;
    sSurfelMsme[Mb + 0u] = float4(O0.xyz, 0.03);
    sSurfelMsme[Mb + 1u] = float4(LumaSeed, LumaSeed * LumaSeed, 0.25, 0.0);

    // P2: Inherit 4x4 Radial Depth Atlas + 6x6 Guided Hemisphere weights from primary parent/child source
    uint DBaseDst = Dst * 16u;
    uint GBaseDst = Dst * 36u;
    uint Src0     = (Count > 0u) ? sRecords[Base + 4u] : 0u;
    uint DBaseSrc = Src0 * 16u;
    uint GBaseSrc = Src0 * 36u;
    for (uint I = 0u; I < 36u; ++I)
    {
        if (I < 16u) { sSurfelDepthAtlas[DBaseDst + I] = (Count > 0u) ? sSurfelDepthAtlas[DBaseSrc + I] : float4(1.0); }
        sSurfelGuide[GBaseDst + I] = (Count > 0u) ? sSurfelGuide[GBaseSrc + I] : 0.1;
    }
}
