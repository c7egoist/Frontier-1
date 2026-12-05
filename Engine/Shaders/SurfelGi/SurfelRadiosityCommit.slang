/*============================================================================================================================================
                                                        SURFELRADIOSITYCOMMIT.SLANG
============================================================================================================================================*/
// Pass 2b.3 (Phase 2.1): Copies ONLY active updated surfels from scratch IrrB -> canonical IrrA!
// Eliminates copying 75% stagnant surfels AND keeps IrrA always canonical!

[[vk::binding(0, 0)]] StructuredBuffer<uint>     sActiveCounters;
[[vk::binding(1, 0)]] StructuredBuffer<uint>     sActiveQueue;
[[vk::binding(2, 0)]] StructuredBuffer<float4>   sSurfelIrrScratch;
[[vk::binding(3, 0)]] RWStructuredBuffer<float4> sSurfelIrrCanonical;

struct CommitPush
{
    uint QueueStride;
};

[[vk::push_constant]] CommitPush uCommit;

[shader("compute")]
[numthreads(64, 1, 1)]
void ComputeEntry(uint3 Tid : SV_DispatchThreadID)
{
    uint AllCount = sActiveCounters[2u];
    if (Tid.x >= AllCount)
    {
        return;
    }

    uint SIdx  = sActiveQueue[2u * uCommit.QueueStride + Tid.x];
    uint IBase = SIdx * 4u;
    sSurfelIrrCanonical[IBase + 0u] = sSurfelIrrScratch[IBase + 0u];
    sSurfelIrrCanonical[IBase + 1u] = sSurfelIrrScratch[IBase + 1u];
    sSurfelIrrCanonical[IBase + 2u] = sSurfelIrrScratch[IBase + 2u];
    sSurfelIrrCanonical[IBase + 3u] = sSurfelIrrScratch[IBase + 3u];
}
