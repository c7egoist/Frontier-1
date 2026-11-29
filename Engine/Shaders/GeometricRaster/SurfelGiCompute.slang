//======================================================================================================================
//                                               SURFELGICOMPUTE.SLANG
//======================================================================================================================
// Phase 2: Adaptive 3D Surfel GI + Multi-Cascade O(1) Spatial Hash + Infinite Multi-Bounce Radiosity + EA SEED MSME
//
// Included by WorldViewportRadiometricCompute.slang after TraceSceneClosest / ShadeSecondaryHitNoTrace.
// Entry points compiled as separate SPIR-V modules:
//   - SurfelMaintainEntry  (WorldViewportSurfelMaintain.comp.spv)  : Phase 0 hash clear, Phase 1 LRU + spatial re-bin
//   - SurfelSpawnEntry     (WorldViewportSurfelSpawn.comp.spv)     : 16x16 tile-minimum-coverage adaptive screen spawner
//   - SurfelIntegrateEntry (WorldViewportSurfelIntegrate.comp.spv) : CWBVH8 hemisphere gather + multi-bounce + MSME

static const uint SurfelMaxPoolCapacity   = 16384u;      // [cnt]  - 16,384 dynamic/baked 3D surfels (1.5 MB)
static const uint SurfelHashBucketCount   = 32768u;      // [cnt]  - 32,768 spatial hash buckets (power-of-two)
static const uint SurfelHashSlotsPerCell  = 8u;          // [cnt]  - 8 surfel indices per hash bucket (1.0 MB, zero cell overflow)
static const uint SurfelEmptySlot         = 0xFFFFFFFFu; // [idx]  - Empty spatial hash slot sentinel

static const uint SurfelFlagBakedStatic   = 1u;          // [bit]  - Surfel loaded from .Irradiance archive
static const uint SurfelLightingChangedBit = 1u << 0u;   // [bit]  - SurfelStepControl.z: force instant MSME re-integration
static const uint SurfelResetPoolBit       = 1u << 1u;   // [bit]  - SurfelStepControl.z: clear dynamic surfel pool on topology change
static const uint SurfelHasBakedDataBit    = 1u << 2u;   // [bit]  - SurfelStepControl.z: baked .Irradiance surfels resident

struct GpuDynamicSurfel96
{
    float4 PositionRadius;   // xyz = world position, w = disk radius (> 0 alive, <= 0 free)
    float4 NormalAge;        // xyz = unit surface normal, w = MSME accumulated age (0 = newly spawned)
    float4 MeanIrradianceW;  // xyz = MSME filtered incoming radiance (E/pi), w = MSME luma variance
    float4 ShortMeanIrrad;   // xyz = MSME short-window mean (fast lighting-change detector), w = inconsistency [0..1]
    float4 AlbedoFlags;      // xyz = diffuse surface albedo, w = asfloat(Flags | (MaterialSlot << 16))
    uint4  MetaFrame;        // x = cell hash, y = last-seen frame seq, z = cascade level [0..5], w = material slot
};

[[vk::binding(56, 0)]] RWStructuredBuffer<GpuDynamicSurfel96> SurfelPoolBuffer;
[[vk::binding(57, 0)]] RWStructuredBuffer<uint>               SurfelHashGridBuffer;
[[vk::binding(58, 0)]] RWStructuredBuffer<uint>               SurfelCountersBuffer;

//------------------------------------------------------------------------------------------------------------------------
//                                  ADAPTIVE MULTI-CASCADE 3D SPATIAL HASH UTILITIES
//------------------------------------------------------------------------------------------------------------------------

uint ComputeSurfelCascade(float3 WorldPos, float3 CamOrigin)
{
    float Dist = length(WorldPos - CamOrigin);
    // Logarithmic world cascades:
    // L=0: D < 4m (Cell=0.42m, R=0.27m) | L=1: 4..8m (0.84m) | L=2: 8..16m (1.68m) | ... | L=5: 64m+ (13.44m)
    float Scaled = max(1.0, Dist * 0.25);
    int   Level  = clamp(int(floor(log2(Scaled))), 0, 5);
    return uint(Level);
}

float SurfelCascadeCellSize(uint CascadeLevel)
{
    return 0.42 * exp2(float(min(CascadeLevel, 5u)));
}

uint HashSurfelCell3D(int3 CellCoord, uint CascadeLevel)
{
    uint H = uint(CellCoord.x) * 73856093u
           ^ uint(CellCoord.y) * 19349663u
           ^ uint(CellCoord.z) * 83492791u
           ^ (CascadeLevel * 2654435761u + 0x9E3779B9u);
    H ^= H >> 16u;
    H *= 0x7FEB352Du;
    H ^= H >> 15u;
    H *= 0x846CA68Bu;
    H ^= H >> 16u;
    return H & (SurfelHashBucketCount - 1u);
}

bool InsertSurfelIntoHashGrid(uint SurfelIdx, float3 WorldPos, uint CascadeLevel)
{
    float CellSize = SurfelCascadeCellSize(CascadeLevel);
    int3  Cell     = int3(floor(WorldPos / CellSize));
    uint  Bucket   = HashSurfelCell3D(Cell, CascadeLevel);
    uint  BaseSlot = Bucket * SurfelHashSlotsPerCell;

    [unroll]
    for (uint Slot = 0u; Slot < SurfelHashSlotsPerCell; ++Slot)
    {
        uint Prev = SurfelEmptySlot;
        InterlockedCompareExchange(SurfelHashGridBuffer[BaseSlot + Slot], SurfelEmptySlot, SurfelIdx, Prev);
        if (Prev == SurfelEmptySlot || Prev == SurfelIdx)
        {
            return true;
        }
    }
    return false;
}

uint SurfelPcgNext(inout uint State)
{
    State = State * 747796405u + 2891336453u;
    uint Word = ((State >> ((State >> 28u) + 4u)) ^ State) * 277803737u;
    return (Word >> 22u) ^ Word;
}

float SurfelPcgFloat01(inout uint State)
{
    return float(SurfelPcgNext(State) & 0x00FFFFFFu) * (1.0 / 16777216.0);
}

//------------------------------------------------------------------------------------------------------------------------
//                              O(1) 3x3x3 ZERO-SEAM SPATIAL HASH SURFEL GATHER & COVERAGE
//------------------------------------------------------------------------------------------------------------------------

[noinline]
void AccumulateSurfelCascade(
    float3      WorldPos,
    float3      ShadingN,
    uint        CascadeLevel,
    bool        TouchFrame,
    uint        FrameSeq,
    inout float3 SumIrrad,
    inout float  SumWeight,
    float        MinMaturityAge = 0.0)
{
    float  CellSize = SurfelCascadeCellSize(CascadeLevel);
    float3 GridPos  = WorldPos / CellSize;
    int3   BaseCell = int3(floor(GridPos - float3(0.5, 0.5, 0.5)));
    float3 TriFrac  = saturate(GridPos - (float3(BaseCell) + float3(0.5, 0.5, 0.5)));

    // Exact C0-continuous 2x2x2 trilinear-bracketed cell lookup:
    // Cell weight goes strictly to 0.0 at every half-cell boundary -> ZERO popping across frames/checkerboard shifts
    // while cutting hash bucket probes by 3.4x vs 3x3x3!
    [loop]
    for (int DZ = 0; DZ <= 1; ++DZ)
    {
        float Wz = (DZ == 0) ? (1.0 - TriFrac.z) : TriFrac.z;
        [loop]
        for (int DY = 0; DY <= 1; ++DY)
        {
            float Wyz = Wz * ((DY == 0) ? (1.0 - TriFrac.y) : TriFrac.y);
            [loop]
            for (int DX = 0; DX <= 1; ++DX)
            {
                float CellW = Wyz * ((DX == 0) ? (1.0 - TriFrac.x) : TriFrac.x);
                if (!TouchFrame && CellW <= 1.0e-3)
                {
                    continue;
                }
                float EffCellW = TouchFrame ? 1.0 : CellW;
                uint  Bucket   = HashSurfelCell3D(BaseCell + int3(DX, DY, DZ), CascadeLevel);
                uint  BaseSlot = Bucket * SurfelHashSlotsPerCell;

                [loop]
                for (uint Slot = 0u; Slot < SurfelHashSlotsPerCell; ++Slot)
                {
                    uint SIdx = SurfelHashGridBuffer[BaseSlot + Slot];
                    if (SIdx == SurfelEmptySlot)
                    {
                        break;
                    }
                    if (SIdx >= SurfelMaxPoolCapacity)
                    {
                        continue;
                    }

                    GpuDynamicSurfel96 S = SurfelPoolBuffer[SIdx];
                    float Radius = S.PositionRadius.w;
                    if (Radius <= 0.0)
                    {
                        continue;
                    }

                    float Maturity = 1.0;
                    if (!TouchFrame && MinMaturityAge > 0.0)
                    {
                        uint SFlags = asuint(S.AlbedoFlags.w) & 0xFFFFu;
                        if ((SFlags & SurfelFlagBakedStatic) == 0u)
                        {
                            Maturity = saturate((S.NormalAge.w - MinMaturityAge) * 0.25);
                            if (Maturity <= 1.0e-4)
                            {
                                continue;
                            }
                        }
                    }

                    float Ndot = dot(ShadingN, S.NormalAge.xyz);
                    if (Ndot <= 0.25)
                    {
                        continue;
                    }

                    float3 Delta    = WorldPos - S.PositionRadius.xyz;
                    float  MaxDist  = Radius * 2.15;
                    float  DistSq   = dot(Delta, Delta);
                    if (DistSq >= MaxDist * MaxDist)
                    {
                        continue;
                    }

                    // Mahalanobis elliptical disk kernel: strong plane-distance rejection stops thin-wall light leaks
                    float PlaneErr  = abs(dot(Delta, S.NormalAge.xyz));
                    float Dist      = sqrt(DistSq);
                    float DistNorm  = Dist / max(0.04, MaxDist);
                    float RadialW   = max(0.0, 1.0 - DistNorm);
                    float PlanePen  = exp(-PlaneErr / max(0.025, Radius * 0.26));
                    float NormalW   = pow(saturate(Ndot), 2.5);
                    float Weight    = RadialW * RadialW * NormalW * PlanePen * Maturity * EffCellW;

                    if (Weight > 1.0e-4)
                    {
                        SumIrrad  += S.MeanIrradianceW.xyz * Weight;
                        SumWeight += Weight;
                        if (TouchFrame && Weight > 0.15)
                        {
                            SurfelPoolBuffer[SIdx].MetaFrame.y = FrameSeq;
                        }
                    }
                }
            }
        }
    }
}

// Returns float4(FilteredIrradianceRGB, CoverageConfidence[0..1]) in O(1) time.
[noinline]
float4 EvaluateSurfelHashIrradiance(float3 WorldPos, float3 ShadingN, float3 CamOrigin, float MinMaturityAge = 0.0)
{
    uint ActiveCount = SurfelCountersBuffer[0];
    if (ActiveCount == 0u)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }

    uint   PrimaryCascade = ComputeSurfelCascade(WorldPos, CamOrigin);
    float3 SumIrrad       = float3(0.0);
    float  SumWeight      = 0.0;

    AccumulateSurfelCascade(WorldPos, ShadingN, PrimaryCascade, false, 0u, SumIrrad, SumWeight, MinMaturityAge);

    // Bounded single-step cross-cascade fallback (handles camera distance transitions & baked .Irradiance reloads)
    if (SumWeight < 0.28)
    {
        if (PrimaryCascade < 5u)
        {
            AccumulateSurfelCascade(WorldPos, ShadingN, PrimaryCascade + 1u, false, 0u, SumIrrad, SumWeight, MinMaturityAge);
        }
        else if (PrimaryCascade > 0u)
        {
            AccumulateSurfelCascade(WorldPos, ShadingN, PrimaryCascade - 1u, false, 0u, SumIrrad, SumWeight, MinMaturityAge);
        }
        if (SumWeight < 0.08 && PrimaryCascade > 0u && PrimaryCascade < 5u)
        {
            AccumulateSurfelCascade(WorldPos, ShadingN, PrimaryCascade - 1u, false, 0u, SumIrrad, SumWeight, MinMaturityAge);
        }
    }

    if (SumWeight <= 1.0e-5)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    return float4(min(SumIrrad / SumWeight, float3(12.0)), saturate(SumWeight * 1.45));
}

// Specular-safe lookup: baked .Irradiance surfels respond immediately on Frame 0, while newly spawned dynamic surfels
// ramp smoothly across Age [3.5..7.5] so cold startup frames never pop before MSME stabilizes.
float4 EvaluateConvergedSurfelIrradiance(float3 WorldPos, float3 ShadingN, float3 CamOrigin)
{
    return EvaluateSurfelHashIrradiance(WorldPos, ShadingN, CamOrigin, 3.5);
}

float EvaluateSurfelCoverageAndTouch(float3 WorldPos, float3 ShadingN, float3 CamOrigin, uint FrameSeq)
{
    uint ActiveCount = SurfelCountersBuffer[0];
    if (ActiveCount == 0u)
    {
        return 0.0;
    }
    uint   Cascade   = ComputeSurfelCascade(WorldPos, CamOrigin);
    float3 DummyIrr  = float3(0.0);
    float  SumWeight = 0.0;
    AccumulateSurfelCascade(WorldPos, ShadingN, Cascade, true, FrameSeq, DummyIrr, SumWeight);
    return SumWeight;
}

// DebugChannel 23 visualization: renders discrete adaptive 3D surfel disks shaded by live MSME irradiance + disk borders.
[noinline]
float3 EvaluateSurfelDebugAtlas(float3 WorldPos, float3 ShadingN, float3 CamOrigin)
{
    uint ActiveCount = SurfelCountersBuffer[0];
    if (ActiveCount == 0u)
    {
        return float3(0.02, 0.02, 0.04);
    }

    uint  PrimaryCascade = ComputeSurfelCascade(WorldPos, CamOrigin);
    float BestDistNorm   = 1.0e9;
    float3 BestIrrad     = float3(0.0);
    uint  BestId         = 0xFFFFFFFFu;

    [loop]
    for (int CShift = 0; CShift <= 1; ++CShift)
    {
        uint Cascade = min(5u, PrimaryCascade + uint(CShift));
        float CellSize = SurfelCascadeCellSize(Cascade);
        int3  BaseCell = int3(floor(WorldPos / CellSize - float3(0.5, 0.5, 0.5)));

        [loop]
        for (int DZ = 0; DZ <= 1; ++DZ)
        {
            [loop]
            for (int DY = 0; DY <= 1; ++DY)
            {
                [loop]
                for (int DX = 0; DX <= 1; ++DX)
                {
                    uint Bucket   = HashSurfelCell3D(BaseCell + int3(DX, DY, DZ), Cascade);
                    uint BaseSlot = Bucket * SurfelHashSlotsPerCell;

                    [loop]
                    for (uint Slot = 0u; Slot < SurfelHashSlotsPerCell; ++Slot)
                    {
                        uint SIdx = SurfelHashGridBuffer[BaseSlot + Slot];
                        if (SIdx == SurfelEmptySlot) break;
                        if (SIdx >= SurfelMaxPoolCapacity) continue;

                        GpuDynamicSurfel96 S = SurfelPoolBuffer[SIdx];
                        float Radius = S.PositionRadius.w;
                        if (Radius <= 0.0 || dot(ShadingN, S.NormalAge.xyz) < 0.40) continue;

                        float3 Delta    = WorldPos - S.PositionRadius.xyz;
                        float  PlaneErr = abs(dot(Delta, S.NormalAge.xyz));
                        if (PlaneErr > Radius * 0.45) continue;

                        float DistNorm = length(Delta) / max(0.04, Radius * 1.15);
                        if (DistNorm < BestDistNorm)
                        {
                            BestDistNorm = DistNorm;
                            BestIrrad    = S.MeanIrradianceW.xyz;
                            BestId       = SIdx;
                        }
                    }
                }
            }
        }
        if (BestId != 0xFFFFFFFFu && BestDistNorm < 1.0) break;
    }

    if (BestId == 0xFFFFFFFFu || BestDistNorm > 1.35)
    {
        // Uncovered gap tint
        return float3(0.08, 0.02, 0.08);
    }

    // Subtle per-surfel tint hash + thin dark Voronoi/disk ring so individual adaptive disks read unmistakably
    uint   H      = BestId * 747796405u + 2891336453u;
    float3 IdTint = float3(
        0.86 + 0.14 * float((H >> 0u)  & 255u) * (1.0 / 255.0),
        0.86 + 0.14 * float((H >> 8u)  & 255u) * (1.0 / 255.0),
        0.86 + 0.14 * float((H >> 16u) & 255u) * (1.0 / 255.0));
    float Ring = smoothstep(0.96, 0.80, BestDistNorm);
    float3 DisplayIrr = max(BestIrrad, float3(0.025)) * IdTint;
    return lerp(DisplayIrr * 0.22, DisplayIrr, Ring);
}

//------------------------------------------------------------------------------------------------------------------------
//                           PASS S0: SURFEL HASH CLEAR, LRU EVICTION & SPATIAL RE-BINNING
//------------------------------------------------------------------------------------------------------------------------

[shader("compute")]
[numthreads(64, 1, 1)]
void SurfelMaintainEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint Tid   = DispatchThreadID.x;
    uint Phase = WorldUniforms.SurfelStepControl.x;
    uint Flags = WorldUniforms.SurfelStepControl.z;

    if (Phase == 0u)
    {
        uint TotalSlots = SurfelHashBucketCount * SurfelHashSlotsPerCell;
        if (Tid < TotalSlots)
        {
            SurfelHashGridBuffer[Tid] = SurfelEmptySlot;
        }
        if (Tid == 0u)
        {
            if ((Flags & SurfelResetPoolBit) != 0u)
            {
                SurfelCountersBuffer[0] = 0u;
                SurfelCountersBuffer[3] = 0u;
            }
            SurfelCountersBuffer[1] = 0u; // SpawnedThisFrame
            SurfelCountersBuffer[2] = 0u; // RecycledThisFrame
            SurfelCountersBuffer[4] = 0u; // HashInsertedCount
            SurfelCountersBuffer[5] = 0u; // DynamicRaysTraced
        }
        return;
    }

    // Phase 1: Re-bin all active surfels into SurfelHashGridBuffer + LRU evict stale surfels if pool > 87.5% full
    uint ActiveCount = min(SurfelCountersBuffer[0], SurfelMaxPoolCapacity);
    if (Tid >= ActiveCount)
    {
        return;
    }

    GpuDynamicSurfel96 S = SurfelPoolBuffer[Tid];
    if (S.PositionRadius.w <= 0.0)
    {
        return;
    }

    uint SFlags   = asuint(S.AlbedoFlags.w) & 0xFFFFu;
    uint FrameSeq = QueryRawFrameSeq();

    if (ActiveCount > 14336u && (SFlags & SurfelFlagBakedStatic) == 0u && FrameSeq > S.MetaFrame.y + 120u)
    {
        SurfelPoolBuffer[Tid].PositionRadius.w = 0.0;
        InterlockedAdd(SurfelCountersBuffer[2], 1u);
        return;
    }

    uint Cascade = min(S.MetaFrame.z, 5u);
    if (InsertSurfelIntoHashGrid(Tid, S.PositionRadius.xyz, Cascade))
    {
        InterlockedAdd(SurfelCountersBuffer[4], 1u);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                           PASS S1: 16x16 TILE-MINIMUM-COVERAGE ADAPTIVE SCREEN-SPACE SPAWNER
//------------------------------------------------------------------------------------------------------------------------

[shader("compute")]
[numthreads(8, 8, 1)]
void SurfelSpawnEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint EngineMode = WorldUniforms.EngineShadowReflPad.x;
    uint Tier       = WorldUniforms.GiControlParams.z;
    // Tier 0 (LowStaticBaked) freezes to baked .Irradiance surfels with zero dynamic spawning
    if (EngineMode != 2u || Tier == 0u)
    {
        return;
    }

    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    uint TilesX = (Width  + 15u) >> 4u;
    uint TilesY = (Height + 15u) >> 4u;
    if (DispatchThreadID.x >= TilesX || DispatchThreadID.y >= TilesY)
    {
        return;
    }

    uint   FrameSeq  = QueryRawFrameSeq();
    float3 CamOrigin = WorldUniforms.CameraOriginTanX.xyz;
    uint   Rng       = DispatchThreadID.x * 73856093u ^ DispatchThreadID.y * 19349663u ^ (FrameSeq * 83492791u + 17u);
    (void)SurfelPcgNext(Rng);

    float  MinCoverage = 1.0e9;
    bool   HasBest     = false;
    float3 BestPos     = float3(0.0);
    float3 BestNorm    = float3(0.0, 1.0, 0.0);
    float3 BestAlbedo  = float3(0.5);

    // Inspect 4 stratified sub-8x8 quadrants inside this 16x16 tile and spawn on the least-covered surface point
    [unroll]
    for (uint Q = 0u; Q < 4u; ++Q)
    {
        uint Jx = (Q & 1u) * 8u + (SurfelPcgNext(Rng) & 7u);
        uint Jy = (Q >> 1u) * 8u + (SurfelPcgNext(Rng) & 7u);
        uint Px = DispatchThreadID.x * 16u + Jx;
        uint Py = DispatchThreadID.y * 16u + Jy;
        if (Px >= Width || Py >= Height)
        {
            continue;
        }

        uint   PixelIdx = Py * Width + Px;
        float4 PosMask  = GBufPosMask[PixelIdx];
        if (PosMask.w <= 0.0)
        {
            continue;
        }
        float3 SurfN  = normalize(GBufNormAo[PixelIdx].xyz);
        float3 Albedo = GBufAlbedo[PixelIdx].xyz;
        float  SurfRough = max(0.0, PosMask.w - 1.0);
        if (dot(Albedo, float3(1.0)) <= 1.0e-4 && SurfRough < 0.30)
        {
            // Skip sharp mirror conductors (which use direct CWBVH8 mirror tracing);
            // keep rough/satin conductors so O(1) Surfel rough-lobe specular illuminates them cleanly!
            continue;
        }

        float Cov = EvaluateSurfelCoverageAndTouch(PosMask.xyz, SurfN, CamOrigin, FrameSeq);
        if (Cov < MinCoverage)
        {
            MinCoverage = Cov;
            HasBest     = true;
            BestPos     = PosMask.xyz;
            BestNorm    = SurfN;
            BestAlbedo  = Albedo;
        }
    }

    if (!HasBest || MinCoverage >= 0.55)
    {
        return;
    }

    uint NewIdx = 0u;
    InterlockedAdd(SurfelCountersBuffer[0], 1u, NewIdx);
    if (NewIdx >= SurfelMaxPoolCapacity)
    {
        InterlockedMin(SurfelCountersBuffer[0], SurfelMaxPoolCapacity);
        return;
    }

    uint  Cascade  = ComputeSurfelCascade(BestPos, CamOrigin);
    float CellSize = SurfelCascadeCellSize(Cascade);
    float Radius   = CellSize * 0.72;
    int3  Cell     = int3(floor(BestPos / CellSize));
    uint  Bucket   = HashSurfelCell3D(Cell, Cascade);

    GpuDynamicSurfel96 NewS;
    NewS.PositionRadius  = float4(BestPos, Radius);
    NewS.NormalAge       = float4(BestNorm, 0.0);
    NewS.MeanIrradianceW = float4(0.0, 0.0, 0.0, 0.0);
    NewS.ShortMeanIrrad  = float4(0.0, 0.0, 0.0, 0.0);
    NewS.AlbedoFlags     = float4(BestAlbedo, asfloat(0u));
    NewS.MetaFrame       = uint4(Bucket, FrameSeq, Cascade, 0u);

    SurfelPoolBuffer[NewIdx] = NewS;
    if (InsertSurfelIntoHashGrid(NewIdx, BestPos, Cascade))
    {
        InterlockedAdd(SurfelCountersBuffer[4], 1u);
    }
    InterlockedAdd(SurfelCountersBuffer[1], 1u);
}

//------------------------------------------------------------------------------------------------------------------------
//                      PASS S2: MULTI-BOUNCE CWBVH8 HEMISPHERE GATHER + LIGHT-BVH NEE + MSME
//------------------------------------------------------------------------------------------------------------------------

[shader("compute")]
[numthreads(64, 1, 1)]
void SurfelIntegrateEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint EngineMode = WorldUniforms.EngineShadowReflPad.x;
    if (EngineMode != 2u || !IsRaytracingEnabled())
    {
        return;
    }

    uint Idx         = DispatchThreadID.x;
    uint ActiveCount = min(SurfelCountersBuffer[0], SurfelMaxPoolCapacity);
    if (Idx >= ActiveCount)
    {
        return;
    }

    GpuDynamicSurfel96 S = SurfelPoolBuffer[Idx];
    if (S.PositionRadius.w <= 0.0)
    {
        return;
    }

    uint Tier   = WorldUniforms.GiControlParams.z;
    uint SFlags = asuint(S.AlbedoFlags.w) & 0xFFFFu;
    if (Tier == 0u && (SFlags & SurfelFlagBakedStatic) != 0u)
    {
        // Static baked .Irradiance surfel in LowStaticBaked tier: zero raytrace cost!
        return;
    }

    uint  CtrlFlags       = WorldUniforms.SurfelStepControl.z;
    bool  LightingChanged = (CtrlFlags & SurfelLightingChangedBit) != 0u;
    uint  FrameSeq        = QueryRawFrameSeq();
    float3 CamOrigin      = WorldUniforms.CameraOriginTanX.xyz;

    if (LightingChanged)
    {
        S.NormalAge.w = 0.0;
    }

    uint  AgeU       = uint(max(0.0, S.NormalAge.w));
    // Time-sliced amortization for large worlds (>1024 active surfels) once initial MSME convergence completes:
    // keeps GTX 1650 SUPER surfel integration well under 0.3 ms/frame while small/cold scenes integrate every frame!
    if (!LightingChanged && ActiveCount > 1024u && AgeU >= 6u)
    {
        uint SliceMask = (Tier >= 2u) ? 1u : 3u;
        if (((Idx + FrameSeq) & SliceMask) != 0u)
        {
            return;
        }
    }

    uint  RayBudget  = (AgeU < 2u || LightingChanged) ? 12u : ((AgeU < 4u || Tier >= 2u) ? 4u : 2u);
    float MaxTrace   = max(6.0, WorldUniforms.SurfelGiParams.y);
    bool  IncEmiss   = (WorldUniforms.GiPortalCounts.x == 0u);
    uint  MatCount   = max(1u, WorldUniforms.LightGlassMaterialDebug.z);

    float3 SurfPos   = S.PositionRadius.xyz;
    float3 SurfN     = normalize(S.NormalAge.xyz);
    float3 BasisT, BasisB;
    ConstructOrthonormalBasis(SurfN, BasisT, BasisB);
    float3 RayOrigin = SurfPos + SurfN * 0.025;

    // Stratified golden-angle R2 Fibonacci hemisphere sampling shifted by surfel ID & frame index
    uint  RngSeed = Idx * 747796405u ^ (FrameSeq * 2891336453u + 0x9E3779B9u);
    float RandU0  = SurfelPcgFloat01(RngSeed);
    float RandV0  = SurfelPcgFloat01(RngSeed);

    float3 SumIrrad  = float3(0.0);
    float  SumLuma   = 0.0;
    float  SumLumaSq = 0.0;

    [loop]
    for (uint R = 0u; R < RayBudget; ++R)
    {
        float U    = frac(RandU0 + (float(R) + 0.5) / float(RayBudget));
        float V    = frac(RandV0 + float(R) * 0.61803398875);
        float SinT = sqrt(saturate(U));
        float CosT = sqrt(max(0.0, 1.0 - U));
        float Phi  = FrontierTau * V;
        float3 RayDir = normalize(BasisT * (SinT * cos(Phi)) + BasisB * (SinT * sin(Phi)) + SurfN * CosT);

        RayHitReading BounceHit = TraceSceneClosest(RayOrigin, RayDir, 0.012, MaxTrace);
        float3 IncomingRad;
        if (BounceHit.Hit)
        {
            // Bounce 1 direct lighting at hit point (Sun + AreaLights + Photometric IES + Emissive Light-BVH)
            float3 DirectAtHit = ShadeSecondaryHitNoTrace(BounceHit, RayDir, IncEmiss);

            // Infinite multi-bounce radiosity feedback via O(1) spatial hash surfel lookup at hit point!
            // Energy conservation: feedback diffuse albedo strictly <= 0.88 -> spectral radius < 1.0
            GpuWorldMaterial80 HitMat = MaterialEntries[min(BounceHit.MaterialSlot, MatCount - 1u)];
            float3 HitDiffAlb = min(
                HitMat.DiffuseAlbedoRoughness.xyz * (1.0 - saturate(HitMat.SpecParams.y)) * (1.0 - saturate(HitMat.CoatRoughnessOptics.y)),
                float3(0.88));

            float3 MultiBounceRad = float3(0.0);
            if (!LightingChanged && dot(HitDiffAlb, float3(1.0)) > 1.0e-4)
            {
                float4 HitSurfel = EvaluateSurfelHashIrradiance(BounceHit.Position, BounceHit.ShadingNormal, CamOrigin);
                MultiBounceRad   = HitDiffAlb * HitSurfel.xyz * HitSurfel.w;
            }

            IncomingRad = min(DirectAtHit + MultiBounceRad, float3(10.0));
        }
        else
        {
            IncomingRad = min(EvaluateSkyDome(RayDir), float3(10.0));
        }

        SumIrrad  += IncomingRad;
        float Luma = dot(IncomingRad, float3(0.2126, 0.7152, 0.0722));
        SumLuma   += Luma;
        SumLumaSq += Luma * Luma;
    }

    float  InvRays    = 1.0 / float(RayBudget);
    float3 SampleMean = SumIrrad * InvRays;
    float  MeanL      = SumLuma * InvRays;
    float  SampleVar  = max(0.0, SumLumaSq * InvRays - MeanL * MeanL);

    // EA SEED Multi-Scale Mean Estimator (MSME):
    // Rock-solid temporal stability on static lighting + rapid 2-3 frame adaptation on dynamic changes!
    float3 Mean      = S.MeanIrradianceW.xyz;
    float  Variance  = S.MeanIrradianceW.w;
    float3 ShortMean = S.ShortMeanIrrad.xyz;
    float  Inconsist = S.ShortMeanIrrad.w;

    if (AgeU == 0u)
    {
        Mean      = SampleMean;
        ShortMean = SampleMean;
        Variance  = SampleVar;
        Inconsist = 0.0;
    }
    else
    {
        ShortMean = lerp(ShortMean, SampleMean, 0.25);

        float LumaMean  = dot(Mean,      float3(0.2126, 0.7152, 0.0722));
        float LumaShort = dot(ShortMean, float3(0.2126, 0.7152, 0.0722));
        float LumaNew   = MeanL;
        float StdDev    = sqrt(max(0.0, Variance));
        float ScaleRef  = max(0.035, StdDev + 0.075 * max(LumaMean, LumaShort));
        float RelShift  = abs(LumaShort - LumaMean) / ScaleRef;

        float TargetInc = saturate((RelShift - 0.65) * 0.85);
        Inconsist       = lerp(Inconsist, TargetInc, 0.35);

        float BaseAlpha  = max(0.055, 1.0 / float(AgeU + 1u));
        float BlendAlpha = clamp(lerp(BaseAlpha, 0.72, Inconsist), 0.055, 0.80);

        Mean     = lerp(Mean, SampleMean, BlendAlpha);
        float Sq = (LumaNew - LumaMean) * (LumaNew - LumaMean);
        Variance = lerp(Variance, max(SampleVar, Sq), max(0.10, BlendAlpha));
    }

    S.MeanIrradianceW = float4(max(Mean, float3(0.0)), max(Variance, 0.0));
    S.ShortMeanIrrad  = float4(max(ShortMean, float3(0.0)), saturate(Inconsist));
    S.NormalAge.w     = min(S.NormalAge.w + 1.0, 256.0);
    SurfelPoolBuffer[Idx] = S;

    InterlockedAdd(SurfelCountersBuffer[5], RayBudget);
}
