/*============================================================================================================================================
                                                        SURFELACTIVEFINALIZE.SLANG
============================================================================================================================================*/
// Pass 2b.1 (Phase 2.1): Converts sActiveCounters[0..2] into 3 VkDispatchIndirectCommand structs (Std, Hi, Commit)

[[vk::binding(0, 0)]] StructuredBuffer<uint>   sActiveCounters;
[[vk::binding(1, 0)]] RWStructuredBuffer<uint> sIndirectArgs; // 3 x uint3(groupsX, 1, 1)

[shader("compute")]
[numthreads(1, 1, 1)]
void ComputeEntry(uint3 Tid : SV_DispatchThreadID)
{
    if (Tid.x != 0u) return;

    [unroll]
    for (uint Q = 0u; Q < 3u; ++Q)
    {
        uint Count  = sActiveCounters[Q];
        uint Groups = (Count + 63u) >> 6u;
        sIndirectArgs[Q * 3u + 0u] = Groups;
        sIndirectArgs[Q * 3u + 1u] = (Groups > 0u) ? 1u : 0u;
        sIndirectArgs[Q * 3u + 2u] = (Groups > 0u) ? 1u : 0u;
    }
}
