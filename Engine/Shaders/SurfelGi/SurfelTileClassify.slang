/*============================================================================================================================================
                                                        SURFELTILECLASSIFY.SLANG
============================================================================================================================================*/
// Pass 4b (P4 GIBS 2): 8x8 Screen-Tile Classifier + Sky Direct Write + Indirect Tile Queue Builder
//   - Pure sky tiles: write display & history directly and push ZERO downstream resolve/reflection tiles!
//   - Non-glossy tiles: clear 4x4 half-res reflection metadata (-1 sentinel) & skip Pass 4c/4d completely!
//   - Pure matte/GI-Fast tiles (standard modes, no glass/contact ray): routed to ultra-lean BVH-free SurfelGiMatteResolve!
//   - Glossy / thin-glass / Q4 contact / debug tiles: routed to SurfelGiSpecularResolve + indirect Pass 4c/4d!

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms>   uFrame;
[[vk::binding(1, 0)]]  StructuredBuffer<GpuSurfelMaterial80>      Materials;
[[vk::binding(2, 0)]]  Texture2D<float4>                          tGBufPosMat;
[[vk::binding(3, 0)]]  Texture2D<float4>                          tGBufNormDep;
[[vk::binding(4, 0)]]  RWStructuredBuffer<uint>                   sTileCounters;      // [0]=Matte, [1]=Complex, [2]=GlossyFull, [3]=HalfGlossy
[[vk::binding(5, 0)]]  RWStructuredBuffer<uint>                   sTileLists;         // 4 contiguous lists of stride uPush.TileListStride
[[vk::binding(6, 0)]]  RWStructuredBuffer<uint>                   sHalfTileDirty;     // 1 uint per 8x8 half-res tile (deduplicates half-res queue)
[[vk::binding(7, 0)]]  RWTexture2D<float4>                        outNextHistGi;
[[vk::binding(8, 0)]]  RWTexture2D<float4>                        outDisplayRgba8;
[[vk::binding(9, 0)]]  RWTexture2D<float4>                        outHalfReflRadDist; // only written when uPush.NeedHalfReflClear != 0
[[vk::binding(10, 0)]] RWTexture2D<float4>                        outHalfReflMeta;    // only written when uPush.NeedHalfReflClear != 0
[[vk::binding(11, 0)]] RWTexture2D<float4>                        outNextHistRefl;    // only written when uPush.NeedHalfReflClear != 0

struct TileClassifyPush
{
    uint TileListStride;
    uint HalfTileCols;
    uint NeedHalfReflClear;
    uint NeedReflWork;
};

[[vk::push_constant]] TileClassifyPush uPush;

groupshared uint sTileFlags; // bit 0 = any non-sky, bit 1 = any glossy/glass, bit 2 = any thin-glass

float4 PresentSkyHdrToDisplay(float3 Hdr, float2 Uv, uint RenderMode, uint2 Dims)
{
    float3 Exposed    = max(float3(0.0), Hdr) * uFrame.SkyTopAndExposure.w;
    float3 Tonemapped = SurfelAgxStudioNeutralTonemap(Exposed);

    float Sat = max(0.0, uFrame.PostProcessParams.x);
    float Con = max(0.2, uFrame.PostProcessParams.y);
    if (abs(Sat - 1.0) > 1.0e-3)
    {
        float L = dot(Tonemapped, float3(0.2126, 0.7152, 0.0722));
        Tonemapped = max(float3(0.0), lerp(float3(L), Tonemapped, Sat));
    }
    if (abs(Con - 1.0) > 1.0e-3)
    {
        Tonemapped = pow(max(Tonemapped, float3(0.0)), float3(Con));
    }

    float3 Srgb = SurfelLinearToSrgb(Tonemapped);

    if (RenderMode == 0u || RenderMode == 3u || RenderMode == 7u)
    {
        float2 Centered    = Uv - float2(0.5, 0.5);
        float  VigStrength = 0.28 + saturate(uFrame.PostProcessParams.z) * 0.50;
        float  Vig         = clamp(1.0 - dot(Centered, Centered) * VigStrength, 0.72, 1.0);
        Srgb *= Vig;
    }

    if (RenderMode == 7u)
    {
        float SplitX = uFrame.QualityKnobs.w;
        float DxPx   = abs(Uv.x - SplitX) * float(Dims.x);
        if (DxPx < 1.35)
        {
            Srgb = lerp(Srgb, float3(0.95, 0.78, 0.28), 0.92);
        }
    }

    return float4(saturate(Srgb), 1.0);
}

float4 ApplySkySelectionOutline(int2 Px, uint2 Dims, float4 BaseSrgb, uint DebugChannel, uint RenderMode)
{
    uint SelInst = uFrame.SelectionOutlineMeta.x;
    if (SelInst == 0xFFFFFFFFu || DebugChannel != 0u || RenderMode != 0u)
    {
        return BaseSrgb;
    }

    int MinX = int(uFrame.SelectionOutlineMeta.z & 0xFFFFu);
    int MinY = int(uFrame.SelectionOutlineMeta.z >> 16u);
    int MaxX = int(uFrame.SelectionOutlineMeta.w & 0xFFFFu);
    int MaxY = int(uFrame.SelectionOutlineMeta.w >> 16u);
    if (Px.x < MinX || Px.x > MaxX || Px.y < MinY || Px.y > MaxY)
    {
        return BaseSrgb;
    }

    float MinDistSq = 1.0e9;
    [loop]
    for (int Dy = -1; Dy <= 1; ++Dy)
    {
        int Ny = Px.y + Dy;
        if (Ny < 0 || Ny >= int(Dims.y)) continue;
        [loop]
        for (int Dx = -1; Dx <= 1; ++Dx)
        {
            int D2 = Dx * Dx + Dy * Dy;
            if (D2 == 0 || D2 > 1) continue;
            int Nx = Px.x + Dx;
            if (Nx < 0 || Nx >= int(Dims.x)) continue;

            float NDep = tGBufNormDep.Load(int3(Nx, Ny, 0)).w;
            if (NDep > 0.0 && NDep < 1.0e5)
            {
                uint NInst = asuint(tGBufPosMat.Load(int3(Nx, Ny, 0)).w) >> 16u;
                if (NInst == (SelInst & 0xFFFFu))
                {
                    MinDistSq = min(MinDistSq, float(D2));
                }
            }
        }
    }

    if (MinDistSq < 1.0e8)
    {
        float Dist  = sqrt(MinDistSq);
        float Alpha = saturate((1.45 - Dist) * 0.70);
        float3 OutlineSrgb = SurfelLinearToSrgb(max(float3(0.0), uFrame.SelectionOutlineColor.xyz));
        BaseSrgb.rgb = lerp(BaseSrgb.rgb, OutlineSrgb, Alpha);
    }
    return BaseSrgb;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void ClassifyEntry(
    uint3 Tid  : SV_DispatchThreadID,
    uint3 Gtid : SV_GroupThreadID,
    uint3 Gid  : SV_GroupID)
{
    uint FlatLane = Gtid.y * 8u + Gtid.x;
    if (FlatLane == 0u)
    {
        sTileFlags = 0u;
    }
    GroupMemoryBarrierWithGroupSync();

    uint2 Dims     = uFrame.ViewportAndFrame.xy;
    uint2 HalfDims = (Dims + uint2(1u, 1u)) >> 1u;
    bool  InBounds = (Tid.x < Dims.x && Tid.y < Dims.y);
    int2  Px       = int2(Tid.xy);

    bool   IsEmptySky = true;
    bool   IsSkyDome  = false;
    float3 SkyDomeEm  = float3(0.0);

    if (InBounds)
    {
        float4 NormDep = tGBufNormDep.Load(int3(Px, 0));
        if (NormDep.w > 0.0 && NormDep.w < 1.0e5)
        {
            IsEmptySky = false;
            uint MetaWord = asuint(tGBufPosMat.Load(int3(Px, 0)).w);
            uint MatSlot  = MetaWord & 0xFFFFu;
            SurfelPbrMaterial Mat = UnpackSurfelMaterial(Materials, MatSlot, uFrame.GridAndVisMeta.z);
            if ((Mat.Flags & kSurfelMatFlagSkyDome) != 0u)
            {
                IsSkyDome = true;
                SkyDomeEm = Mat.Emission;
            }
            else
            {
                bool IsThinGlass     = ((Mat.Flags & kSurfelMatFlagThinGlass) != 0u);
                bool IsGlossySurface = IsThinGlass || Mat.CoatWeight > 0.12 || Mat.Metalness > 0.25 || Mat.Roughness < 0.29;
                uint LaneFlags       = 1u | (IsGlossySurface ? 2u : 0u) | (IsThinGlass ? 4u : 0u);
                InterlockedOr(sTileFlags, LaneFlags);
            }
        }
    }

    GroupMemoryBarrierWithGroupSync();

    uint Flags = sTileFlags;

    // Clear 4x4 half-res reflection metadata + history on non-glossy tiles so adjacent glossy 3x3 filters never read stale data
    if (uPush.NeedHalfReflClear != 0u && (Flags & 2u) == 0u)
    {
        if (InBounds)
        {
            outNextHistRefl[Px] = float4(0.0);
        }
        if (Gtid.x < 4u && Gtid.y < 4u)
        {
            uint2 HPx = Gid.xy * 4u + Gtid.xy;
            if (HPx.x < HalfDims.x && HPx.y < HalfDims.y)
            {
                outHalfReflRadDist[int2(HPx)] = float4(0.0);
                outHalfReflMeta[int2(HPx)]    = float4(0.0, 1.0, 1.0, -1.0);
            }
        }
    }

    // Pure Sky / SkyDome tile: write display + history directly here and emit ZERO downstream tile dispatches!
    if ((Flags & 1u) == 0u)
    {
        if (InBounds)
        {
            uint   DebugChannel = uFrame.DebugAndGtaoMeta.x;
            uint   RenderMode   = (DebugChannel >= 30u && DebugChannel <= 37u)
                ? (DebugChannel - 29u)
                : uFrame.ViewportAndFrame.w;
            float2 Uv           = (float2(Tid.xy) + float2(0.5, 0.5)) / float2(Dims);
            float3 PrimaryDir   = SurfelPrimaryCameraRay(uFrame, Tid.xy);

            outNextHistGi[Px] = float4(0.0, 0.0, 0.0, 1.0);
            if (DebugChannel == 28u || DebugChannel == 9u)
            {
                outDisplayRgba8[Px] = float4(1.0, 1.0, 1.0, 1.0);
            }
            else if (IsEmptySky && (DebugChannel == 29u || DebugChannel == 3u || DebugChannel == 7u))
            {
                outDisplayRgba8[Px] = float4(normalize(PrimaryDir) * 0.5 + 0.5, 1.0);
            }
            else if (IsEmptySky && DebugChannel == 1u)
            {
                outDisplayRgba8[Px] = float4(0.0, 0.0, 0.0, 1.0);
            }
            else
            {
                float3 SkyHdr = EvaluateSurfelSkyEnvironment(uFrame, PrimaryDir);
                if (IsSkyDome) SkyHdr = max(SkyDomeEm, SkyHdr);
                outDisplayRgba8[Px] = ApplySkySelectionOutline(
                    Px, Dims, PresentSkyHdrToDisplay(SkyHdr, Uv, RenderMode, Dims), DebugChannel, RenderMode);
            }
        }
        return;
    }

    // Non-sky tile: lane 0 routes tile into Matte vs Complex resolve queue and (if glossy) reflection tile queues!
    if (FlatLane == 0u)
    {
        uint PackedTile = (Gid.x & 0xFFFFu) | (Gid.y << 16u);
        bool HasGlossy  = ((Flags & 2u) != 0u);
        bool HasGlass   = ((Flags & 4u) != 0u);

        if (uPush.NeedReflWork != 0u && HasGlossy)
        {
            uint FullSlot = 0u;
            InterlockedAdd(sTileCounters[2u], 1u, FullSlot);
            sTileLists[2u * uPush.TileListStride + FullSlot] = PackedTile;

            uint HalfTx    = Gid.x >> 1u;
            uint HalfTy    = Gid.y >> 1u;
            uint HalfIdx   = HalfTy * uPush.HalfTileCols + HalfTx;
            uint PrevDirty = 0u;
            InterlockedOr(sHalfTileDirty[HalfIdx], 1u, PrevDirty);
            if (PrevDirty == 0u)
            {
                uint HalfSlot = 0u;
                InterlockedAdd(sTileCounters[3u], 1u, HalfSlot);
                sTileLists[3u * uPush.TileListStride + HalfSlot] = (HalfTx & 0xFFFFu) | (HalfTy << 16u);
            }
        }

        uint FlagsMask          = uint(uFrame.SkyGroundAndFlags.w + 0.5);
        uint RenderMode         = uFrame.ViewportAndFrame.w;
        uint DebugChannel       = uFrame.DebugAndGtaoMeta.x;
        bool EnableRefl         = ((FlagsMask & 2u) != 0u);
        bool EnableContactRay   = ((FlagsMask & 4u) != 0u);
        bool UseSurfelCacheRefl = ((FlagsMask & 1024u) != 0u);
        bool EnableHiZGtao      = (uFrame.DebugAndGtaoMeta.y != 0u);
        uint QualityTier        = uFrame.DebugAndGtaoMeta.w;

        bool GlobalContactRay = EnableContactRay && (uFrame.GiTraceKnobs.w > 0.02) && (!EnableHiZGtao || QualityTier >= 4u);
        bool StandardMode     = (DebugChannel == 0u) &&
                                (RenderMode == 0u || RenderMode == 1u || RenderMode == 2u || RenderMode == 3u || RenderMode == 7u);
        bool TileNeedsSpecResolve = HasGlass || (HasGlossy && EnableRefl && !UseSurfelCacheRefl);
        bool RouteToMatte     = StandardMode && !GlobalContactRay && !TileNeedsSpecResolve;

        if (RouteToMatte)
        {
            uint MSlot = 0u;
            InterlockedAdd(sTileCounters[0u], 1u, MSlot);
            sTileLists[MSlot] = PackedTile;
        }
        else
        {
            uint CSlot = 0u;
            InterlockedAdd(sTileCounters[1u], 1u, CSlot);
            sTileLists[uPush.TileListStride + CSlot] = PackedTile;
        }
    }
}
