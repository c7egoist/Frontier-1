/*============================================================================================================================================
                                                        SURFELACTIVECOMPACT.SLANG
============================================================================================================================================*/
// Pass 2b.0 (Phase 2.1): True GPU Active-Surfel Compaction + Exact P1 MSME Cadence + Coherent Ray-Count Bucketing
// Scans 0..HighWater-1, skips ALL dead/empty/staggered-off slots (75%-87.5% of cloud at steady state!), and packs
// active surfels into two warp-coherent work queues so ZERO lanes waste time on stagnant copies or mixed ray counts:
//   - Queue 0 (Std): active surfels tracing 1..2 hemisphere rays (converged / standard steady state)
//   - Queue 1 (Hi):  active surfels tracing 3..8 hemisphere rays (newborns / high-variance / dynamic bursts)
//   - Queue 2 (All): every active surfel (used by SurfelRadiosityCommit to copy ONLY active slots back!)

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]] ConstantBuffer<GpuSurfelGiFrameUniforms> uFrame;
[[vk::binding(1, 0)]] StructuredBuffer<float4>                 sSurfelGeometry; // Capacity * 3 float4
[[vk::binding(2, 0)]] StructuredBuffer<float4>                 sSurfelMsme;     // Capacity * 2 float4
[[vk::binding(3, 0)]] StructuredBuffer<float4>                 sSurfelIrrRead;  // Capacity * 4 float4 (canonical IrrA)
[[vk::binding(4, 0)]] RWStructuredBuffer<uint>                 sActiveCounters; // [0]=StdCount, [1]=HiCount, [2]=AllCount
[[vk::binding(5, 0)]] RWStructuredBuffer<uint>                 sActiveQueue;    // 3 * QueueStride uints

struct CompactPush
{
    uint QueueStride;
};

[[vk::push_constant]] CompactPush uCompact;

[shader("compute")]
[numthreads(64, 1, 1)]
void ComputeEntry(uint3 Tid : SV_DispatchThreadID)
{
    uint SIdx      = Tid.x;
    uint HighWater = uFrame.SceneMeta.z;
    if (SIdx >= HighWater)
    {
        return;
    }

    uint   GBase = SIdx * 3u;
    float4 G0    = sSurfelGeometry[GBase + 0u];
    if (G0.w <= 0.0)
    {
        return;
    }

    uint  FrameIdx        = uFrame.ViewportAndFrame.z;
    uint  FlagsMask       = uint(uFrame.SkyGroundAndFlags.w + 0.5);
    float ModeFlag        = uFrame.ClipmapMeta.w;
    bool  IsWarmup        = (ModeFlag > 0.5) || ((FlagsMask & 32u) != 0u);
    bool  IsDynamicChange = (ModeFlag < -0.5) || ((FlagsMask & 16u) != 0u);
    bool  LumTopoChanged  = ((FlagsMask & 64u) != 0u);
    bool  LightsChanged   = ((FlagsMask & 128u) != 0u);
    bool  GeomMoved       = ((FlagsMask & 256u) != 0u);
    bool  AnyMove         = LumTopoChanged || LightsChanged || GeomMoved;
    bool  ResetCloud      = IsWarmup && (FrameIdx == 0u);

    uint   IBase         = SIdx * 4u;
    uint   MBase         = SIdx * 2u;
    float  PrevSampCount = ResetCloud ? 0.0 : sSurfelIrrRead[IBase + 0u].w;
    float4 PrevMsme0     = ResetCloud ? float4(0.0, 0.0, 0.0, 0.05) : sSurfelMsme[MBase + 0u];
    float4 PrevMsme1     = ResetCloud ? float4(0.0, 0.0, 0.0, 0.0)  : sSurfelMsme[MBase + 1u];
    float  PrevVariance  = max(1.0e-5, PrevMsme0.w);
    float  PrevIncon     = saturate(PrevMsme1.z);
    bool   IsFresh       = (PrevSampCount < 8.0);
    bool   HighPriority  = (PrevVariance > 0.08) || (PrevIncon > 0.35);

    // Exact P1 Variance-Driven Adaptive Cadence (SurfelPlus / EA GIBS 2):
    //   Warmup/Fresh -> 1/1; High-Variance or Locally Inconsistent -> 1/2;
    //   Motion/Converging -> 1/4; Converged Quiet Steady-State -> 1/8
    uint StaggerMask  = 3u;
    uint StaggerShift = 2u;
    if (IsWarmup || IsFresh)
    {
        StaggerMask  = 0u;
        StaggerShift = 0u;
    }
    else if (HighPriority)
    {
        StaggerMask  = 1u;
        StaggerShift = 1u;
    }
    else if (!AnyMove && !IsDynamicChange && PrevSampCount >= 24.0 && PrevVariance < 0.025 && PrevIncon < 0.15)
    {
        StaggerMask  = 7u;
        StaggerShift = 3u;
    }

    if ((SIdx & StaggerMask) != (FrameIdx & StaggerMask))
    {
        return;
    }

    // Exact P1 Variance-Driven Adaptive Ray Allocation
    uint CfgRays  = clamp(uint(uFrame.GiTraceKnobs.x + 0.5), 1u, 15u);
    uint RayCount = CfgRays;
    if (IsWarmup)
    {
        RayCount = max(2u, CfgRays);
    }
    else if (HighPriority || IsFresh)
    {
        RayCount = min(CfgRays + ((PrevIncon > 0.55 || PrevVariance > 0.25) ? 2u : 1u), 8u);
    }
    else if (!AnyMove && PrevSampCount >= 64.0 && PrevVariance < 0.008 && PrevIncon < 0.08)
    {
        RayCount = 1u;
    }

    uint PackedEntry = (SIdx & 0x00FFFFFFu) | ((RayCount & 0xFu) << 24u) | ((StaggerShift & 0x3u) << 28u);

    if (RayCount <= 2u)
    {
        uint Dst = 0u;
        InterlockedAdd(sActiveCounters[0u], 1u, Dst);
        if (Dst < uCompact.QueueStride)
        {
            sActiveQueue[Dst] = PackedEntry;
        }
    }
    else
    {
        uint Dst = 0u;
        InterlockedAdd(sActiveCounters[1u], 1u, Dst);
        if (Dst < uCompact.QueueStride)
        {
            sActiveQueue[uCompact.QueueStride + Dst] = PackedEntry;
        }
    }

    uint AllDst = 0u;
    InterlockedAdd(sActiveCounters[2u], 1u, AllDst);
    if (AllDst < uCompact.QueueStride)
    {
        sActiveQueue[2u * uCompact.QueueStride + AllDst] = SIdx;
    }
}
