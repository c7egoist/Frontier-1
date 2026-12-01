/*============================================================================================================================================
                                                    SURFELSPECULARDENOISE.SLANG
============================================================================================================================================*/
// Pass 4d (P3): Full-Resolution Blue-Noise BRDF Spatial-Temporal Filter + Variance-Adaptive Hit-Distance Bilateral Cleanup
//   - Reconstructs full-res glossy reflections from half-res RIS samples (SurfelPlus SIGGRAPH '25) using:
//       * Exact source subpixel geometry, normal, depth, roughness, material-ID, and BRDF/PDF weighting
//       * Hit-distance-scaled footprint width (idTech 8 SIGGRAPH '25): tight contact reflections, silky far reflections
//   - Virtual Hit-Point Temporal Reprojection + 3x3 weighted variance clamping
//   - Single-pass 8x8 LDS Variance-Adaptive Hit-Distance Bilateral Cleanup (0 blur on crisp mirrors, dynamic radius on noisy glossy!)

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms>   uFrame;
[[vk::binding(1, 0)]]  StructuredBuffer<GpuSurfelMaterial80>      Materials;
[[vk::binding(2, 0)]]  StructuredBuffer<GpuSurfelInstanceMotion32> InstMotion;
[[vk::binding(3, 0)]]  Texture2D<float4>                          tGBufPosMat;
[[vk::binding(4, 0)]]  Texture2D<float4>                          tGBufNormDep;
[[vk::binding(5, 0)]]  Texture2D<float4>                          tGBufGeomNorm;
[[vk::binding(6, 0)]]  Texture2D<float4>                          tPrevNormDep;
[[vk::binding(7, 0)]]  Texture2D<float4>                          tHalfReflRadDist;
[[vk::binding(8, 0)]]  Texture2D<float4>                          tHalfReflMeta;
[[vk::binding(9, 0)]]  Texture2D<float4>                          tHistRefl;
[[vk::binding(10, 0)]] RWTexture2D<float4>                        outNextHistRefl;
[[vk::binding(11, 0)]] RWTexture2D<float4>                        outFilteredRefl;
[[vk::binding(12, 0)]] StructuredBuffer<uint>                     sTileLists;

struct SurfelTileDispatchPush
{
    uint TileListOffset;
    uint Pad0;
};

[[vk::push_constant]] SurfelTileDispatchPush uTilePush;

groupshared float4 sDenRefl[8][8]; // (TempRefl.rgb, Variance)
groupshared float4 sDenGeom[8][8]; // (ShadeN.xyz, LinearDepth)

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeEntry(uint3 Gtid : SV_GroupThreadID, uint3 Gid : SV_GroupID)
{
    uint  PackedTile = sTileLists[uTilePush.TileListOffset + Gid.x];
    uint2 Pix        = uint2(PackedTile & 0xFFFFu, PackedTile >> 16u) * 8u + Gtid.xy;

    uint2 Dims     = uFrame.ViewportAndFrame.xy;
    uint2 HalfDims = (Dims + uint2(1u, 1u)) >> 1u;
    int2  Px       = int2(Pix);

    sDenRefl[Gtid.y][Gtid.x] = float4(0.0);
    sDenGeom[Gtid.y][Gtid.x] = float4(0.0, 0.0, 1.0, 0.0);

    bool   ValidPx     = (Pix.x < Dims.x && Pix.y < Dims.y);
    float4 NormDep     = float4(0.0, 0.0, 1.0, 0.0);
    float3 ShadeN      = float3(0.0, 0.0, 1.0);
    float  EffRough    = 1.0;
    bool   IsThinGlass = false;
    float3 TempRefl    = float3(0.0);
    float  SpatHitDist = 0.0;
    float  ReflAge     = 1.0;
    float  EstVar      = 0.0;
    bool   TracedRefl  = false;

    if (ValidPx)
    {
        NormDep = tGBufNormDep.Load(int3(Px, 0));
        if (NormDep.w <= 0.0 || NormDep.w >= 1.0e5)
        {
            outNextHistRefl[Px] = float4(0.0);
            outFilteredRefl[Px] = float4(0.0);
            ValidPx = false;
        }
    }

    if (ValidPx)
    {
        float4 PosMat     = tGBufPosMat.Load(int3(Px, 0));
        float3 WorldPos   = PosMat.xyz;
        ShadeN            = normalize(NormDep.xyz);
        uint   PackedMeta = asuint(PosMat.w);
        uint   MatSlot    = PackedMeta & 0xFFFFu;
        uint   InstIdx    = PackedMeta >> 16u;

        SurfelPbrMaterial Mat = UnpackSurfelMaterial(Materials, MatSlot, uFrame.GridAndVisMeta.z);
        IsThinGlass           = ((Mat.Flags & kSurfelMatFlagThinGlass) != 0u);
        bool IsGlossySurface  = IsThinGlass || Mat.CoatWeight > 0.12 || Mat.Metalness > 0.25 || Mat.Roughness < 0.29;
        if ((Mat.Flags & kSurfelMatFlagSkyDome) != 0u || !IsGlossySurface)
        {
            // Matte & sky pixels skip 27-tex spatial gather, temporal reprojection & 5x5 LDS blur completely;
            // alpha=0 signals Pass 5+6 to reuse its already-computed primary Surfel SH1 cache for rough specular!
            outNextHistRefl[Px] = float4(0.0);
            outFilteredRefl[Px] = float4(0.0);
            ValidPx = false;
        }
        else
        {
            uint  FlagsMask      = uint(uFrame.SkyGroundAndFlags.w + 0.5);
            bool  HasPrevHist    = ((FlagsMask & 8u) != 0u);
            bool  IsDynamic      = ((FlagsMask & 16u) != 0u);
            bool  LumTopoChanged = ((FlagsMask & 64u) != 0u);
            bool  LightsChanged  = ((FlagsMask & 128u) != 0u);
            bool  GeomMoved      = ((FlagsMask & 256u) != 0u);
            bool  AnyMove        = LumTopoChanged || LightsChanged || GeomMoved;

            EffRough             = (Mat.CoatWeight > 0.12) ? min(Mat.Roughness, max(0.04, Mat.CoatRoughness)) : Mat.Roughness;
            float3 ViewDir       = normalize(uFrame.CamOriginTanX.xyz - WorldPos);
            float3 MirrorDir     = reflect(-ViewDir, ShadeN);

            // 1. Blue-Noise BRDF + Material-ID + Hit-Distance Spatial Reconstruction from 3x3 Half-Res RIS Footprint (glossy pixels only!)
            int2   CenterHalf = Px >> 1;
            int2   MaxHalf    = int2(HalfDims) - int2(1, 1);
            int2   MaxFull    = int2(Dims) - int2(1, 1);
            float4 CenterMeta = tHalfReflMeta.Load(int3(clamp(CenterHalf, int2(0, 0), MaxHalf), 0));
            float  RefPdf     = max(0.15, CenterMeta.z);

            float3 AccM1   = float3(0.0);
            float3 AccM2   = float3(0.0);
            float  AccDist = 0.0;
            float  AccW    = 0.0;
            float  InvNormDep = 1.0 / max(0.20, NormDep.w);

            // Crisp mirror / clearcoat surfaces (EffRough < 0.045) gather only the 2x2 nearest half-res quadrant (4 taps instead of 9)!
            bool   MirrorTight = (!IsThinGlass && EffRough < 0.045);
            int    MinOx = MirrorTight ? (((Px.x & 1) == 0) ? -1 : 0) : -1;
            int    MaxOx = MirrorTight ? (MinOx + 1)                   :  1;
            int    MinOy = MirrorTight ? (((Px.y & 1) == 0) ? -1 : 0) : -1;
            int    MaxOy = MirrorTight ? (MinOy + 1)                   :  1;

            [loop]
            for (int Oy = MinOy; Oy <= MaxOy; ++Oy)
            {
                [loop]
                for (int Ox = MinOx; Ox <= MaxOx; ++Ox)
                {
                    int2 Hq = CenterHalf + int2(Ox, Oy);
                    if (Hq.x < 0 || Hq.y < 0 || Hq.x > MaxHalf.x || Hq.y > MaxHalf.y) continue;

                    float4 Hmeta = tHalfReflMeta.Load(int3(Hq, 0));
                    if (Hmeta.w < -0.5) continue;

                    uint   SubIdx = uint(max(0.0, Hmeta.x + 0.5)) & 3u;
                    int2   SrcPx  = clamp(Hq * 2 + int2(int(SubIdx & 1u), int(SubIdx >> 1u)), int2(0, 0), MaxFull);
                    float4 SrcNd  = tGBufNormDep.Load(int3(SrcPx, 0));
                    if (SrcNd.w <= 0.0 || SrcNd.w >= 1.0e5) continue;

                    float DepthRel = abs(SrcNd.w - NormDep.w) * InvNormDep;
                    if (DepthRel > 0.14) continue;

                    float NormSim = max(0.0, dot(normalize(SrcNd.xyz), ShadeN));
                    if (NormSim < 0.72) continue;

                    float4 Hrd      = tHalfReflRadDist.Load(int3(Hq, 0));
                    float  HitDistS = max(0.0, Hrd.w);
                    float  Ns2      = NormSim * NormSim;
                    float  Ns4      = Ns2 * Ns2;
                    float  WGeom    = exp2(DepthRel * (-22.0 * 1.44269504)) * (Ns4 * Ns4 * Ns4);
                    float  WMat     = (abs(Hmeta.w - float(MatSlot)) < 0.5) ? 1.0 : 0.15;
                    float  WRough   = exp2(abs(Hmeta.y - EffRough) * (-14.0 * 1.44269504));
                    float  WBrdf    = clamp(Hmeta.z / RefPdf, 0.35, 2.2);

                    // idTech 8 hit-distance-adaptive spatial footprint: crisp near-contact reflections, silky far reflections
                    float2 DeltaPx  = float2(SrcPx - Px);
                    float  DistSqPx = dot(DeltaPx, DeltaPx);
                    float  SigmaPx  = clamp(0.85 + min(HitDistS, 8.0) * EffRough * 1.65, 0.85, 2.85);
                    float  WKern    = exp2(-DistSqPx * (1.44269504 / max(0.25, 2.0 * SigmaPx * SigmaPx)));
                    if (SrcPx.x == Px.x && SrcPx.y == Px.y) { WKern *= 1.15; }

                    float W = WGeom * WMat * WRough * WBrdf * WKern;
                    if (W > 1.0e-5)
                    {
                        AccM1   += Hrd.xyz * W;
                        AccM2   += (Hrd.xyz * Hrd.xyz) * W;
                        AccDist += HitDistS * W;
                        AccW    += W;
                    }
                }
            }

            float3 SpatRefl = float3(0.0);
            float3 SpatStd  = float3(0.15);
            if (AccW > 1.0e-4)
            {
                float InvW  = 1.0 / AccW;
                SpatRefl    = AccM1 * InvW;
                SpatHitDist = AccDist * InvW;
                SpatStd     = sqrt(max(float3(1.0e-4), AccM2 * InvW - SpatRefl * SpatRefl));
            }
            else
            {
                float4 FallbackRd = tHalfReflRadDist.Load(int3(clamp(CenterHalf, int2(0, 0), MaxHalf), 0));
                SpatRefl    = FallbackRd.xyz;
                SpatHitDist = max(0.0, FallbackRd.w);
            }
            TracedRefl = (SpatHitDist > 0.01);
            TempRefl   = SpatRefl;

            // 2. Virtual Hit-Point Temporal Accumulation + Variance-Clamped History (SurfelPlus + GIBS2)
            if (HasPrevHist && !IsThinGlass)
            {
                float3 PrevWorld = ComputeSurfelPrevWorldPos(InstMotion, uFrame.GridAndVisMeta.w, WorldPos, InstIdx);
                float2 PrevF;
                float  PrevClipW;
                if (ProjectToPrevFrame(uFrame, PrevWorld, PrevF, PrevClipW))
                {
                    int2   P0     = int2(floor(PrevF));
                    float2 FracUv = PrevF - float2(P0);
                    if (P0.x >= 0 && P0.y >= 0 && P0.x + 1 < int(Dims.x) && P0.y + 1 < int(Dims.y))
                    {
                        float4 AccRefl = float4(0.0);
                        float  HAccW   = 0.0;
                        for (int Oy = 0; Oy <= 1; ++Oy)
                        {
                            for (int Ox = 0; Ox <= 1; ++Ox)
                            {
                                int2   Hp  = P0 + int2(Ox, Oy);
                                float4 Pnd = tPrevNormDep.Load(int3(Hp, 0));
                                if (Pnd.w > 0.0 && Pnd.w < 1.0e5)
                                {
                                    float DepthErr = abs(Pnd.w - PrevClipW) / max(0.20, PrevClipW);
                                    float NormSim  = dot(normalize(Pnd.xyz), ShadeN);
                                    if (DepthErr < 0.05 && NormSim > 0.86)
                                    {
                                        float4 HVal = tHistRefl.Load(int3(Hp, 0));
                                        if (HVal.w > 0.5)
                                        {
                                            float Bw = ((Ox == 1) ? FracUv.x : (1.0 - FracUv.x)) * ((Oy == 1) ? FracUv.y : (1.0 - FracUv.y));
                                            AccRefl += HVal * Bw;
                                            HAccW   += Bw;
                                        }
                                    }
                                }
                            }
                        }

                        // Virtual Reflection Hit-Point Reprojection for smooth planar/clearcoat reflections
                        float3 VirtReflHist = float3(0.0);
                        bool   HasVirtRefl  = false;
                        if (TracedRefl && EffRough < 0.25 && SpatHitDist > 0.10)
                        {
                            float3 VirtWorld     = WorldPos + MirrorDir * SpatHitDist;
                            float3 PrevVirtWorld = ComputeSurfelPrevWorldPos(InstMotion, uFrame.GridAndVisMeta.w, VirtWorld, InstIdx);
                            float2 VirtPrevF;
                            float  VirtClipW;
                            if (ProjectToPrevFrame(uFrame, PrevVirtWorld, VirtPrevF, VirtClipW))
                            {
                                int2   VP0   = int2(floor(VirtPrevF));
                                float2 VFrac = VirtPrevF - float2(VP0);
                                if (VP0.x >= 0 && VP0.y >= 0 && VP0.x + 1 < int(Dims.x) && VP0.y + 1 < int(Dims.y))
                                {
                                    float3 VAcc = float3(0.0);
                                    float  VW   = 0.0;
                                    for (int Oy = 0; Oy <= 1; ++Oy)
                                    {
                                        for (int Ox = 0; Ox <= 1; ++Ox)
                                        {
                                            int2   VHp  = VP0 + int2(Ox, Oy);
                                            float4 VPnd = tPrevNormDep.Load(int3(VHp, 0));
                                            if (VPnd.w > 0.0 && VPnd.w < 1.0e5)
                                            {
                                                float VDepthErr = abs(VPnd.w - PrevClipW) / max(0.35, PrevClipW);
                                                float VNormSim  = dot(normalize(VPnd.xyz), ShadeN);
                                                if (VDepthErr < 0.14 && VNormSim > 0.92)
                                                {
                                                    float4 VHVal = tHistRefl.Load(int3(VHp, 0));
                                                    if (VHVal.w > 0.5)
                                                    {
                                                        float Bw = ((Ox == 1) ? VFrac.x : (1.0 - VFrac.x)) * ((Oy == 1) ? VFrac.y : (1.0 - VFrac.y));
                                                        VAcc += VHVal.xyz * Bw;
                                                        VW   += Bw;
                                                    }
                                                }
                                            }
                                        }
                                    }
                                    if (VW > 0.25)
                                    {
                                        VirtReflHist = VAcc / VW;
                                        HasVirtRefl  = true;
                                    }
                                }
                            }
                        }

                        if (HAccW > 0.15)
                        {
                            float3 HRefl  = HasVirtRefl ? lerp(VirtReflHist, AccRefl.xyz / HAccW, saturate(EffRough * 4.0)) : (AccRefl.xyz / HAccW);
                            float  PrevRA = max(1.0, AccRefl.w / HAccW);

                            float  SubpixelMove = length(PrevF - float2(Px));
                            float3 PrevViewDir  = normalize(uFrame.PrevCamOriginTanX.xyz - PrevWorld);
                            float  ViewDelta    = 1.0 - saturate(dot(PrevViewDir, ViewDir));

                            float  GammaRefl    = (AnyMove || IsDynamic) ? 1.35 : lerp(2.65, 1.25, saturate(SubpixelMove + ViewDelta * 25.0));
                            float3 ClampedHRefl = clamp(HRefl, max(float3(0.0), SpatRefl - SpatStd * GammaRefl), SpatRefl + SpatStd * GammaRefl);

                            float MaxRA     = LumTopoChanged ? 2.0 : (LightsChanged ? 3.5 : (GeomMoved ? 5.0 : (IsDynamic ? 7.0 : ((SubpixelMove > 0.35) ? 10.0 : 28.0))));
                            ReflAge         = min(MaxRA, PrevRA + 1.0);
                            float ViewBoost = saturate(ViewDelta * (HasVirtRefl ? 14.0 : (42.0 / max(0.08, EffRough))));
                            float ReflBase  = LumTopoChanged ? 0.55 : (LightsChanged ? 0.42 : (GeomMoved ? 0.32 : (SubpixelMove > 0.25 ? 0.30 : max(0.06, 1.0 / ReflAge))));
                            float ReflAlpha = clamp(max(ReflBase, ViewBoost), 0.06, 0.90);

                            TempRefl = lerp(ClampedHRefl, SpatRefl, ReflAlpha);
                        }
                    }
                }
            }

            float SpatVarLuma = dot(SpatStd * SpatStd, float3(0.2126, 0.7152, 0.0722));
            EstVar = SpatVarLuma / max(1.0, min(ReflAge, 8.0) * 0.5);

            sDenRefl[Gtid.y][Gtid.x] = float4(TempRefl, EstVar);
            sDenGeom[Gtid.y][Gtid.x] = float4(ShadeN, NormDep.w);
        }
    }

    // Uniform 8x8 workgroup barrier — ALL 64 lanes reach this unconditionally!
    GroupMemoryBarrierWithGroupSync();
    if (!ValidPx)
    {
        return;
    }

    // 3. Variance-Adaptive Hit-Distance Bilateral Cleanup (SurfelPlus '25 + idTech 8 '25)
    //    Crisp mirrors / low-variance surfaces skip blur (radius 0); noisy rough/far reflections get dynamic 3x3..5x5 edge-stopped cleanup!
    float3 CleanRefl = TempRefl;
    if (!IsThinGlass && TracedRefl && EffRough >= 0.06 && EstVar >= 0.010)
    {
        int   Radius   = (EstVar > 0.08 && EffRough > 0.16 && SpatHitDist > 1.0) ? 2 : 1;
        float StdL     = sqrt(max(1.0e-4, EstVar));
        float CenterL  = dot(TempRefl, float3(0.2126, 0.7152, 0.0722));
        float SigmaR   = max(0.08, StdL * 2.5 + 0.12);
        float SigmaSp  = clamp(0.70 + StdL * 2.0 + min(SpatHitDist, 6.0) * EffRough * 0.80, 0.70, 2.30);
        float InvRefDep         = 1.0 / max(0.25, NormDep.w);
        float NegLog2Inv2SigSp2 = -1.44269504 / max(0.25, 2.0 * SigmaSp * SigmaSp);
        float NegLog2InvSigR    = -1.44269504 / SigmaR;

        float3 BAcc = TempRefl;
        float  BW   = 1.0;

        [loop]
        for (int Dy = -Radius; Dy <= Radius; ++Dy)
        {
            int Ly = int(Gtid.y) + Dy;
            if (Ly < 0 || Ly >= 8) continue;
            [loop]
            for (int Dx = -Radius; Dx <= Radius; ++Dx)
            {
                if (Dx == 0 && Dy == 0) continue;
                int Lx = int(Gtid.x) + Dx;
                if (Lx < 0 || Lx >= 8) continue;

                float4 Ng = sDenGeom[Ly][Lx];
                if (Ng.w <= 0.0) continue;

                float DepthRel = abs(Ng.w - NormDep.w) * InvRefDep;
                if (DepthRel > 0.08) continue;
                float NormSim = max(0.0, dot(Ng.xyz, ShadeN));
                if (NormSim < 0.85) continue;

                float3 Nr    = sDenRefl[Ly][Lx].xyz;
                float  NLuma = dot(Nr, float3(0.2126, 0.7152, 0.0722));
                float  Dist2 = float(Dx * Dx + Dy * Dy);
                float  Ns2   = NormSim * NormSim;
                float  Ns4   = Ns2 * Ns2;
                float  W     = (Ns4 * Ns4 * Ns2) * exp2(
                    DepthRel * (-24.0 * 1.44269504) +
                    Dist2    * NegLog2Inv2SigSp2 +
                    abs(NLuma - CenterL) * NegLog2InvSigR);
                BAcc += Nr * W;
                BW   += W;
            }
        }
        CleanRefl = BAcc / BW;
    }

    // Store crisp temporally-filtered reflection for next frame's feedback & bilateral-cleaned reflection for Pass 5+6!
    outNextHistRefl[Px] = float4(TempRefl, ReflAge);
    outFilteredRefl[Px] = float4(CleanRefl, SpatHitDist);
}
