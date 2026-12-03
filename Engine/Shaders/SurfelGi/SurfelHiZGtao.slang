/*============================================================================================================================================
                                                          SURFELHIZGTAO.SLANG
============================================================================================================================================*/
// Pass 4b: Lean, Physically-Based Hi-Z Ground-Truth Ambient Occlusion (Jimenez SIGGRAPH 2016 / Intel XeGTAO)
// Samples our 5-mip linear view-Z Hi-Z pyramid with STBN blue-noise slice rotation & step jitter, outputting
// RGBA16F (WorldBentNormal.xyz, AoVisibility) in ~0.2 ms on discrete GPUs.

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]] ConstantBuffer<GpuSurfelGiFrameUniforms> uFrame;
[[vk::binding(1, 0)]] StructuredBuffer<uint>                   sBlueNoise;
[[vk::binding(2, 0)]] Texture2D<float4>                        tGBufNormDep;
[[vk::binding(3, 0)]] Texture2D<float4>                        tGBufGeomNorm;
[[vk::binding(4, 0)]] Texture2D<float>                         tHiZDepth;      // 5-mip linear view-Z pyramid (R32F)
[[vk::binding(5, 0)]] RWTexture2D<float4>                      outGtaoBentVis; // (WorldBentNormal.xyz, AoVisibility)

float3 ReconstructViewPosFromPixel(GpuSurfelGiFrameUniforms U, float2 PxCenter, float ViewZ)
{
    float2 Dims = float2(max(1u, U.ViewportAndFrame.x), max(1u, U.ViewportAndFrame.y));
    float  NdcX = (PxCenter.x / Dims.x) * 2.0 - 1.0;
    float  NdcY = 1.0 - (PxCenter.y / Dims.y) * 2.0;
    return float3(
        NdcX * U.CamOriginTanX.w * ViewZ,
        NdcY * U.CamRightTanY.w  * ViewZ,
        ViewZ);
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
    float  ViewZ   = NormDep.w;
    if (ViewZ <= 1.0e-4 || ViewZ >= 9.9e4)
    {
        outGtaoBentVis[Px] = float4(0.0, 0.0, 1.0, 1.0);
        return;
    }

    float3 ShadeN = normalize(NormDep.xyz);
    if (uFrame.DebugAndGtaoMeta.y == 0u)
    {
        outGtaoBentVis[Px] = float4(ShadeN, 1.0);
        return;
    }

    float3 GeomN   = normalize(tGBufGeomNorm.Load(int3(Px, 0)).xyz);
    float3 CamR    = uFrame.CamRightTanY.xyz;
    float3 CamU    = uFrame.CamUpNearZ.xyz;
    float3 CamF    = uFrame.CamForwardFarZ.xyz;

    // Slight view-space depth bias along geometric normal prevents self-shadow acne on grazing curved meshes
    float2 DimsF       = float2(max(1u, Dims.x), max(1u, Dims.y));
    float2 ViewMulXY   = float2(2.0 / DimsF.x, -2.0 / DimsF.y) * float2(uFrame.CamOriginTanX.w, uFrame.CamRightTanY.w);
    float2 ViewAddXY   = float2(-uFrame.CamOriginTanX.w, uFrame.CamRightTanY.w);
    float2 CenterPxF   = float2(Px) + float2(0.5, 0.5);
    float3 ViewPos     = float3((CenterPxF * ViewMulXY + ViewAddXY) * ViewZ, ViewZ);
    float3 ViewNorm    = normalize(float3(dot(ShadeN, CamR), dot(ShadeN, CamU), dot(ShadeN, CamF)));
    float3 ViewGeomN   = normalize(float3(dot(GeomN,  CamR), dot(GeomN,  CamU), dot(GeomN,  CamF)));
    ViewPos           += ViewGeomN * clamp(0.002 + ViewZ * 0.0008, 0.002, 0.025);

    float3 ViewDir   = normalize(-ViewPos); // From surface toward camera at (0,0,0)

    float Strength     = clamp(uFrame.HiZGtaoParams.x, 0.0, 2.5);
    float SearchRadius = clamp(uFrame.HiZGtaoParams.y, 0.25, 3.0);
    uint  SliceCount   = clamp(uint(uFrame.HiZGtaoParams.z + 0.5), 2u, 8u);
    uint  StepsPerSide = clamp(uint(uFrame.HiZGtaoParams.w + 0.5), 2u, 8u);
    uint  MaxMip       = (uFrame.DebugAndGtaoMeta.z > 0u) ? (uFrame.DebugAndGtaoMeta.z - 1u) : 0u;

    float PxPerMeterX = (0.5 * float(Dims.x)) / max(1.0e-4, ViewZ * uFrame.CamOriginTanX.w);
    float PxPerMeterY = (0.5 * float(Dims.y)) / max(1.0e-4, ViewZ * uFrame.CamRightTanY.w);
    float ScreenRadPx = clamp(SearchRadius * PxPerMeterY, 2.5, 96.0);
    if (ScreenRadPx < 2.6 || Strength <= 1.0e-4)
    {
        outGtaoBentVis[Px] = float4(ShadeN, 1.0);
        return;
    }

    uint   FramePhase  = uFrame.ViewportAndFrame.z & 15u;
    float2 Noise2D     = SurfelSampleBlueNoise2D(sBlueNoise, Tid.xy, FramePhase);
    float  AspectRatio = PxPerMeterX / max(1.0e-4, PxPerMeterY);

    float FalloffStart = SearchRadius * 0.55;
    float FalloffEnd   = SearchRadius;
    float InvFalloff   = 1.0 / max(1.0e-4, FalloffEnd - FalloffStart);

    float  VisibilityAcc = 0.0;
    float3 BentViewAcc   = float3(0.0);
    float  SliceWeightAcc = 0.0;
    float  HalfPi        = 0.5 * kSurfelPi;

    for (uint S = 0u; S < SliceCount; ++S)
    {
        float  Phi    = (float(S) + Noise2D.x) * (kSurfelPi / float(SliceCount));
        float2 OmegaV = float2(cos(Phi), sin(Phi));
        // Screen +Y maps to view -Up
        float2 OmegaPx = float2(OmegaV.x * AspectRatio, -OmegaV.y);

        // Slice plane orthonormal basis (U_dir, ViewDir) & projected normal angle n
        float3 SliceDirV = float3(OmegaV.x, OmegaV.y, 0.0);
        float3 OrthoDirV = SliceDirV - ViewDir * dot(SliceDirV, ViewDir);
        float  OrthoLen  = length(OrthoDirV);
        if (OrthoLen <= 1.0e-5) continue;
        float3 UDir      = OrthoDirV / OrthoLen;
        float3 SliceAxis = cross(UDir, ViewDir);

        float3 ProjN     = ViewNorm - SliceAxis * dot(ViewNorm, SliceAxis);
        float  ProjNLen  = length(ProjN);
        if (ProjNLen <= 1.0e-4) continue;

        float3 ProjNHat  = ProjN / ProjNLen;
        float  NAngle    = atan2(dot(ProjNHat, UDir), dot(ProjNHat, ViewDir));
        float  SinN      = sin(NAngle);
        float  CosN      = cos(NAngle);

        // Initial horizon cosines at the surface tangent plane (exact over full [-PI, +PI] range -> zero grazing-angle darkening!)
        float MinH1      = max(-kSurfelPi, NAngle - HalfPi);
        float MaxH2      = min( kSurfelPi, NAngle + HalfPi);
        float MaxCosH1   = cos(MinH1); // Side -1 (theta in [MinH1, 0])
        float MaxCosH2   = cos(MaxH2); // Side +1 (theta in [0, MaxH2])

        float StepJitter = frac(Noise2D.y + float(S) * 0.6180339887);

        for (uint Step = 0u; Step < StepsPerSide; ++Step)
        {
            float U          = (float(Step) + 0.25 + StepJitter * 0.70) / float(StepsPerSide);
            float DistPx     = max(1.25, U * U * ScreenRadPx);
            uint  RawMipExp  = (asuint(max(1.0, DistPx * 0.25)) >> 23u);
            uint  Mip        = min(MaxMip, (RawMipExp > 127u) ? (RawMipExp - 127u) : 0u);
            int2  MipDims    = int2(max(1u, Dims.x >> Mip), max(1u, Dims.y >> Mip));
            int2  MaxMipPx   = MipDims - int2(1, 1);
            float MipScale   = asfloat((127u - Mip) << 23u);

            // +Omega side (h2) and -Omega side (h1)
            [unroll]
            for (int Side = 0; Side < 2; ++Side)
            {
                float  SignS     = (Side == 0) ? -1.0 : 1.0;
                float2 SamplePxF = CenterPxF + OmegaPx * (SignS * DistPx);
                if (SamplePxF.x < 0.0 || SamplePxF.y < 0.0 || SamplePxF.x >= DimsF.x || SamplePxF.y >= DimsF.y)
                {
                    continue;
                }
                int2  MipPx   = clamp(int2(SamplePxF * MipScale), int2(0, 0), MaxMipPx);
                float SampleZ = tHiZDepth.Load(int3(MipPx, int(Mip)));
                if (SampleZ <= 1.0e-4 || SampleZ >= 9.9e4)
                {
                    continue;
                }

                float3 SampleV  = float3((SamplePxF * ViewMulXY + ViewAddXY) * SampleZ, SampleZ);
                float3 DeltaV   = SampleV - ViewPos;
                float  DistSq   = dot(DeltaV, DeltaV);
                if (DistSq <= 1.0e-6) continue;

                float  InvDistM = rsqrt(DistSq);
                float  DistM    = DistSq * InvDistM;
                float  CosH     = dot(DeltaV, ViewDir) * InvDistM;

                // Distance falloff + thin-occluder thickness heuristic (prevents dark halos around thin props/mirrors)
                float Falloff = saturate((FalloffEnd - DistM) * InvFalloff);
                float ThinW   = (DistM > SearchRadius * 0.35 && CosH > 0.72) ? 0.55 : 1.0;
                float EffW    = Falloff * ThinW;

                if (Side == 0)
                {
                    float Blended = lerp(MaxCosH1, CosH, EffW);
                    MaxCosH1 = max(MaxCosH1, Blended);
                }
                else
                {
                    float Blended = lerp(MaxCosH2, CosH, EffW);
                    MaxCosH2 = max(MaxCosH2, Blended);
                }
            }
        }

        float H1 = clamp(-acos(clamp(MaxCosH1, -1.0, 1.0)), NAngle - HalfPi, NAngle + HalfPi);
        float H2 = clamp( acos(clamp(MaxCosH2, -1.0, 1.0)), NAngle - HalfPi, NAngle + HalfPi);

        // Exact Jimenez SIGGRAPH 2016 GTAO cosine-weighted hemisphere integral
        float Int1 = 0.25 * (-cos(2.0 * H1 - NAngle) + CosN + 2.0 * H1 * SinN);
        float Int2 = 0.25 * (-cos(2.0 * H2 - NAngle) + CosN + 2.0 * H2 * SinN);
        VisibilityAcc += ProjNLen * max(0.0, Int1 + Int2);
        SliceWeightAcc += 1.0;

        // Weighted unoccluded bisector -> view-space bent normal
        float  BentAngle = 0.5 * (H1 + H2);
        float3 SliceBent = (UDir * sin(BentAngle) + ViewDir * cos(BentAngle)) * ProjNLen;
        BentViewAcc += SliceBent;
    }

    float RawVis = (SliceWeightAcc > 0.0) ? saturate(VisibilityAcc / SliceWeightAcc) : 1.0;
    float FinalAo = pow(RawVis, Strength);

    float3 BentWorldN = ShadeN;
    if (dot(BentViewAcc, BentViewAcc) > 1.0e-6)
    {
        float3 Bv = normalize(BentViewAcc);
        BentWorldN = normalize(CamR * Bv.x + CamU * Bv.y + CamF * Bv.z);
        if (dot(BentWorldN, GeomN) < 0.05)
        {
            BentWorldN = normalize(lerp(ShadeN, BentWorldN, 0.5));
        }
    }

    outGtaoBentVis[Px] = float4(BentWorldN, FinalAo);
}
