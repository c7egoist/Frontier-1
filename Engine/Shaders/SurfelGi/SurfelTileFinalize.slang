/*============================================================================================================================================
                                                        SURFELTILEFINALIZE.SLANG
============================================================================================================================================*/
// Pass 4b.1 (Phase 2.3): Converts sTileCounters[0..3] into 4 VkDispatchIndirectCommand structs (Matte, Complex, GlossyFull, HalfGlossy)

[[vk::binding(0, 0)]] StructuredBuffer<uint>   sTileCounters;
[[vk::binding(1, 0)]] RWStructuredBuffer<uint> sTileIndirectArgs; // 4 x uint3(groupsX, 1, 1)

[shader("compute")]
[numthreads(1, 1, 1)]
void ComputeEntry(uint3 Tid : SV_DispatchThreadID)
{
    if (Tid.x != 0u) return;

    [unroll]
    for (uint Q = 0u; Q < 4u; ++Q)
    {
        uint TileCount = sTileCounters[Q];
        sTileIndirectArgs[Q * 3u + 0u] = TileCount;
        sTileIndirectArgs[Q * 3u + 1u] = (TileCount > 0u) ? 1u : 0u;
        sTileIndirectArgs[Q * 3u + 2u] = (TileCount > 0u) ? 1u : 0u;
    }
}
