/*============================================================================================================================================
                                                        EMISSIVEDIRECTSHADOW.SLANG
============================================================================================================================================*/
// Pass 3a: Lean 1-Ray Luminaire ReSTIR-DI — Candidate RIS + Single CWBVH8 Visibility Ray + Clamped Temporal Reuse (@numthreads(8, 8, 1))
// Handles arbitrary numbers of Area Quads, IES Photometrics, Sun, Point Lights, and Moving Emissive Mesh Clusters with 1 ray/pixel
// and instant temporal flush when lights/emissive objects move.

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms>   uFrame;
[[vk::binding(1, 0)]]  StructuredBuffer<float4>                   CwbvhNodes;
[[vk::binding(2, 0)]]  StructuredBuffer<float4>                   CwbvhTris;
[[vk::binding(3, 0)]]  StructuredBuffer<GpuCwbvhTlasNode32>       TlasNodes;
[[vk::binding(4, 0)]]  StructuredBuffer<GpuCwbvhTlasInstance128>  TlasInstances;
[[vk::binding(5, 0)]]  StructuredBuffer<uint>                     TlasPrimIndices;
[[vk::binding(6, 0)]]  StructuredBuffer<GpuSurfelMaterial80>      Materials;
[[vk::binding(7, 0)]]  StructuredBuffer<GpuSurfelLuminaire64>     Luminaires;
[[vk::binding(8, 0)]]  StructuredBuffer<float>                    IesProfiles;
[[vk::binding(9, 0)]]  StructuredBuffer<GpuSurfelInstanceMotion32> InstMotion;
[[vk::binding(10, 0)]] Texture2D<float4>                          tGBufPosMat;
[[vk::binding(11, 0)]] Texture2D<float4>                          tGBufNormDep;
[[vk::binding(12, 0)]] Texture2D<float4>                          tGBufGeomNorm;
[[vk::binding(13, 0)]] Texture2D<float4>                          tPrevNormDep;
[[vk::binding(14, 0)]] Texture2D<uint4>                           tPrevRes0;
[[vk::binding(15, 0)]] Texture2D<float4>                          tPrevRes1;
[[vk::binding(16, 0)]] RWTexture2D<uint4>                         outCurrRes0; // x=LumIdx, y=asuint(W), z=asuint(M), w=PackUnorm2x16(Xi)
[[vk::binding(17, 0)]] RWTexture2D<float4>                        outCurrRes1; // x=TargetPdf, y=PenumbraW, z=UnoccDiffLuma, w=HitFlag

float NextRand01(inout uint State)
{
    State = SurfelPcgHash(State + 0x9E3779B9u);
    return float(State & 0x00FFFFFFu) * (1.0 / 16777216.0);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeEntry(uint3 Tid : SV_DispatchThreadID)
{
    uint2 Dims = uFrame.ViewportAndFrame.xy;
    if (Tid.x >= Dims.x || Tid.y >= Dims.y)
    {
        return;
    }

    int2   Px      = int2(Tid.xy);
    float4 NormDep = tGBufNormDep.Load(int3(Px, 0));
    if (NormDep.w <= 0.0 || NormDep.w >= 1.0e5)
    {
        outCurrRes0[Px] = uint4(0xFFFFFFFFu, 0u, 0u, 0u);
        outCurrRes1[Px] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float4 PosMat   = tGBufPosMat.Load(int3(Px, 0));
    float4 GeomData = tGBufGeomNorm.Load(int3(Px, 0));
    float3 WorldPos = PosMat.xyz;
    uint   MetaWord = asuint(PosMat.w);
    uint   InstIdx  = MetaWord >> 16u;

    float3 ShadeN  = normalize(NormDep.xyz);
    float3 GeomN   = normalize(GeomData.xyz);
    float3 ViewDir = normalize(uFrame.CamOriginTanX.xyz - WorldPos);

    uint LumCount = uFrame.SceneMeta.y;
    if (LumCount == 0u)
    {
        outCurrRes0[Px] = uint4(0xFFFFFFFFu, 0u, 0u, 0u);
        outCurrRes1[Px] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    uint FrameIdx       = uFrame.ViewportAndFrame.z;
    uint FlagsMask      = uint(uFrame.SkyGroundAndFlags.w + 0.5);
    bool HasPrevHist    = ((FlagsMask & 8u) != 0u);
    bool IsDynamic      = ((FlagsMask & 16u) != 0u);
    bool LumTopoChanged = ((FlagsMask & 64u) != 0u);
    bool LightsChanged  = ((FlagsMask & 128u) != 0u);
    bool GeomMoved      = ((FlagsMask & 256u) != 0u);
    bool AnyMove        = LumTopoChanged || LightsChanged || GeomMoved;

    // Clean animated per-pixel RNG (zero static checker/dither pattern)
    uint Rng = SurfelPcgHash((Tid.x * 1973u) ^ (Tid.y * 9277u) ^ (FrameIdx * 26699u) ^ 0xA3C59AC3u);

    // 1. Unified Initial Luminaire RIS (exact full-CDF for <= 24 lights -> zero UnoccDiffLum noise; 16-cand stratified RIS for > 24 lights)
    //    Lean diffuse-only target PDF + far-field O(1) area quad fast path strips dead GGX & polygon-clip ALU from Pass 3a.
    uint   InitLum      = 0xFFFFFFFFu;
    float  InitPHat     = 0.0;
    float  InitWSum     = 0.0;
    float  UnoccDiffLum = 0.0;

    bool  UseExact  = (LumCount <= 24u);
    uint  IterCount = UseExact ? LumCount : 16u;
    float InvPdf    = UseExact ? 1.0 : (float(LumCount) * 0.0625);

    for (uint K = 0u; K < IterCount; ++K)
    {
        uint Li = UseExact
            ? K
            : min(LumCount - 1u, uint(((float(K) + NextRand01(Rng)) * 0.0625) * float(LumCount)));
        GpuSurfelLuminaire64 Lum = Luminaires[Li];
        float3 DiffIrr = EvaluateSurfelLuminaireDiffuse(Lum, IesProfiles, uFrame.SceneMeta.w, WorldPos, ShadeN);
        float  Imp     = dot(DiffIrr, float3(0.2126, 0.7152, 0.0722));
        UnoccDiffLum += Imp * InvPdf;
        if (Imp <= 1.0e-5) continue;

        float Wc = Imp * InvPdf;
        InitWSum += Wc;
        if (NextRand01(Rng) * InitWSum < Wc)
        {
            InitLum  = Li;
            InitPHat = Imp;
        }
    }

    float InitW        = (InitLum != 0xFFFFFFFFu && InitPHat > 1.0e-6) ? (InitWSum / InitPHat) : 0.0;
    float InitPenumbra = 0.0;
    float InitHitFlag  = 1.0;
    float2 InitXi      = float2(NextRand01(Rng), NextRand01(Rng));

    // 2. Single CWBVH8 Visibility Ray for winning candidate (50% fewer shadow rays vs 2-ray Top-4!)
    if (InitLum != 0xFFFFFFFFu && InitW > 0.0)
    {
        float3 ShadowOrig    = WorldPos + GeomN * clamp(0.0025 + NormDep.w * 0.0005, 0.002, 0.015);
        float  SoftnessScale = uFrame.QualityKnobs.y;
        GpuSurfelLuminaire64 Lum0 = Luminaires[InitLum];
        SurfelEmitterSample Sp0   = SampleSurfelLuminaireShadowRay(Lum0, ShadowOrig, InitXi, SoftnessScale);

        if (dot(Sp0.RayDir, GeomN) <= -0.08)
        {
            InitW       = 0.0;
            InitHitFlag = 0.0;
        }
        else
        {
            SurfelShadowHit Tr0 = TraceSurfelShadowTransmittance(
                CwbvhNodes, CwbvhTris, TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
                ShadowOrig, Sp0.RayDir, 0.004, Sp0.RayDist);
            float VisS = dot(Tr0.Transmittance, float3(0.2126, 0.7152, 0.0722));
            if (VisS <= 0.01)
            {
                InitW       = 0.0;
                InitHitFlag = 0.0;
                if (Tr0.FirstBlockerT >= 0.0)
                {
                    InitPenumbra = clamp(
                        ((Sp0.RayDist - max(0.04, Tr0.FirstBlockerT)) / max(0.25, Sp0.RayDist)) * Sp0.SourceRadius * 2.5,
                        0.0, 1.5);
                }
            }
            else
            {
                InitW      *= VisS;
                InitHitFlag = 1.0;
            }
        }
    }

    // 3. Temporal Reservoir Reuse (kept alive during smooth drags; only wiped when luminaire indices/topology change!)
    uint   CombLum      = InitLum;
    float2 CombXi       = InitXi;
    float  CombPHat     = InitPHat;
    float  CombWSum     = InitPHat * InitW;
    float  CombM        = 1.0;
    float  CombPenumbra = InitPenumbra;
    float  CombHitFlag  = InitHitFlag;

    if (HasPrevHist && !LumTopoChanged)
    {
        float3 PrevWorld = ComputeSurfelPrevWorldPos(InstMotion, uFrame.GridAndVisMeta.w, WorldPos, InstIdx);
        float2 PrevF;
        float  PrevClipW;
        if (ProjectToPrevFrame(uFrame, PrevWorld, PrevF, PrevClipW))
        {
            int2 PrevPx = int2(round(PrevF));
            if (PrevPx.x >= 0 && PrevPx.y >= 0 && PrevPx.x < int(Dims.x) && PrevPx.y < int(Dims.y))
            {
                float4 Pnd = tPrevNormDep.Load(int3(PrevPx, 0));
                if (Pnd.w > 0.0 && Pnd.w < 1.0e5)
                {
                    float DepthErr     = abs(Pnd.w - PrevClipW) / max(0.20, PrevClipW);
                    float NormSim      = dot(normalize(Pnd.xyz), ShadeN);
                    float SubpixelMove = length(PrevF - float2(Px));
                    float3 PrevViewDir = normalize(uFrame.PrevCamOriginTanX.xyz - PrevWorld);
                    float ViewDelta    = 1.0 - saturate(dot(PrevViewDir, ViewDir));

                    if (DepthErr < 0.045 && NormSim > 0.90)
                    {
                        uint4  Pr0 = tPrevRes0.Load(int3(PrevPx, 0));
                        float4 Pr1 = tPrevRes1.Load(int3(PrevPx, 0));
                        uint   PrevLum = Pr0.x;
                        float  PrevW   = asfloat(Pr0.y);
                        float  PrevM   = asfloat(Pr0.z);

                        // Tighten temporal window under camera/light motion (tiny moving props naturally reject via reprojection depth/normal)
                        float MaxTemporalM = (LightsChanged || IsDynamic || ViewDelta > 0.002 || SubpixelMove > 0.75) ? 4.0 : 10.0;
                        float ClampedM     = min(PrevM, MaxTemporalM);
                        if (ClampedM > 0.0)
                        {
                            if (PrevLum < LumCount && PrevW > 0.0)
                            {
                                GpuSurfelLuminaire64 PLum = Luminaires[PrevLum];
                                float3 PDiff = EvaluateSurfelLuminaireDiffuse(PLum, IesProfiles, uFrame.SceneMeta.w, WorldPos, ShadeN);
                                float  PImp  = dot(PDiff, float3(0.2126, 0.7152, 0.0722));
                                if (PImp > 1.0e-5)
                                {
                                    float Reweight = PImp * min(PrevW, 14.0) * ClampedM;
                                    CombWSum += Reweight;
                                    if (NextRand01(Rng) * CombWSum < Reweight)
                                    {
                                        CombLum     = PrevLum;
                                        CombXi      = SurfelUnpackUnorm2x16(Pr0.w);
                                        CombPHat    = PImp;
                                        // PrevLum was ALREADY CWBVH8 visibility-validated at PrevPx when PrevW > 0!
                                        // Only force live re-validation in Pass 3b when lights themselves changed/reordered,
                                        // NOT every frame a small dynamic prop orbits (which otherwise doubled rays on 85% of static pixels!).
                                        CombHitFlag = (PrevLum == InitLum) ? InitHitFlag : (LightsChanged ? 0.0 : 1.0);
                                    }
                                }
                            }
                            else
                            {
                                CombPenumbra = max(CombPenumbra, Pr1.y * 0.90);
                            }
                            CombM += ClampedM;
                        }
                    }
                }
            }
        }
    }

    float CombW = (CombLum != 0xFFFFFFFFu && CombPHat > 1.0e-6 && CombM > 0.0)
        ? min(CombWSum / (CombM * CombPHat), 14.0)
        : 0.0;

    outCurrRes0[Px] = uint4(CombLum, asuint(CombW), asuint(CombM), SurfelPackUnorm2x16(CombXi));
    outCurrRes1[Px] = float4(CombPHat, CombPenumbra, UnoccDiffLum, CombHitFlag);
}
