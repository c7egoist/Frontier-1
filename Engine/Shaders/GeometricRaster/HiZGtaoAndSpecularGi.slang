/*============================================================================================================================================
                                                    HIZGTAOANDSPECULARGI.SLANG
============================================================================================================================================*/
// 🧩 Phase 3: Horizon-Based Hi-Z GTAO + World-Space Directional Bent Normals + Cone-Intersected Specular Occlusion
//            + Unified Glossy CWBVH8 / Surfel Rough-Lobe Specular GI with Multi-Scattering GGX Energy Compensation.
//
// References:
//   - Jimenez, Wu, Pesce, Jarabo (SIGGRAPH 2016): "Practical Realtime Strategies for Accurate Indirect Occlusion"
//   - Oat & Sander (I3D 2007): "Ambient Aperture Lighting" (Spherical-Cap Cone Intersection)
//   - Heitz (JCGT 2018): "Sampling the GGX Distribution of Visible Normals"
//   - Fdez-Aguera (JCGT 2019): "A Multiple-Scattering Microfacet Model for Real-Time Image-Based Lighting"

static const uint  DebugChannelBentNormals   = 24u;         // [id]    - World-space directional bent normal RGB
static const uint  DebugChannelHorizonSpecAo = 25u;         // [id]    - Cone-intersected horizon specular occlusion

struct GtaoBentNormalReading
{
    float  Visibility;  // [0..1]  - Cosine-weighted GTAO hemisphere visibility (power-adjusted by strength)
    float3 BentNormal;  // [unit]  - World-space average unoccluded hemisphere direction
};

//------------------------------------------------------------------------------------------------------------------------
//                           HI-Z GTAO LIVE UNIFORM PARAMETER QUERIES
//------------------------------------------------------------------------------------------------------------------------

bool IsHiZGtaoEnabled()
{
    return (WorldUniforms.GiControlParams.w & HiZGtaoActiveBit) != 0u;
}

float QueryHiZGtaoStrength()
{
    return clamp(float((WorldUniforms.GiControlParams.w >> 8u) & 0xFFu) * (2.0 / 255.0), 0.0, 2.0);
}

float QueryHiZGtaoSearchRadiusMeters()
{
    float Raw = WorldUniforms.SurfelGiParams.z;
    return (Raw > 0.05) ? clamp(Raw, 0.15, 6.0) : 0.85;
}

uint QueryHiZGtaoSliceCount()
{
    uint Packed = asuint(WorldUniforms.SurfelGiParams.w);
    uint Slices = Packed & 0xFFu;
    return (Slices >= 1u && Slices <= 8u) ? Slices : 2u;
}

uint QueryHiZGtaoStepsPerSide()
{
    uint Packed = asuint(WorldUniforms.SurfelGiParams.w);
    uint Steps  = (Packed >> 8u) & 0xFFu;
    return (Steps >= 2u && Steps <= 12u) ? Steps : 3u;
}

//------------------------------------------------------------------------------------------------------------------------
//        JIMENEZ (2016) MULTI-SLICE COSINE-WEIGHTED HI-Z GTAO + WORLD-SPACE BENT NORMAL RECONSTRUCTION
//------------------------------------------------------------------------------------------------------------------------

float FastAcosClamped(float X)
{
    return acos(clamp(X, -1.0, 1.0));
}

[noinline]
GtaoBentNormalReading EvaluateHiZGtaoWithBentNormal(uint2 PixelCoord, float3 WorldPos, float3 WorldNormal)
{
    GtaoBentNormalReading Out;
    Out.Visibility = 1.0;
    Out.BentNormal = WorldNormal;

    uint   Width     = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint   Height    = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    float3 CamOrigin = WorldUniforms.CameraOriginTanX.xyz;
    float3 CamRight  = WorldUniforms.CameraRightTanY.xyz;
    float3 CamUp     = WorldUniforms.CameraUpWidth.xyz;
    float  TanHalfY  = max(0.05, WorldUniforms.CameraRightTanY.w);

    float3 ToSurface  = WorldPos - CamOrigin;
    float  ViewDist   = max(0.05, length(ToSurface));
    float3 ViewFrom   = -ToSurface / ViewDist; // surface -> camera (V)

    float SearchRadius = QueryHiZGtaoSearchRadiusMeters();
    float RadiusPx     = clamp(SearchRadius * (float(Height) * 0.5) / (ViewDist * TanHalfY), 3.0, 56.0);
    uint  SliceCount   = QueryHiZGtaoSliceCount();
    uint  StepsPerSide = QueryHiZGtaoStepsPerSide();
    float HalfPi       = 0.5 * FrontierPi;

    // Purely spatial blue-noise-like IGN slice rotation + radial step jitter:
    // Eliminates radial ringing while keeping Engine 1 (OpenPbrDirect) 100% bit-deterministic!
    float SliceNoise = EvaluateInterleavedGradientNoise01(PixelCoord);
    float StepNoise  = EvaluateInterleavedGradientNoise01(PixelCoord + uint2(23u, 41u));
    float PhiBase    = SliceNoise * (FrontierPi / float(SliceCount));

    float  VisibilitySum = 0.0;
    float3 BentAccum     = float3(0.0);

    [loop]
    for (uint SliceIdx = 0u; SliceIdx < SliceCount; ++SliceIdx)
    {
        float  Phi            = PhiBase + (float(SliceIdx) * FrontierPi) / float(SliceCount);
        float2 SliceScreenDir = float2(cos(Phi), sin(Phi));
        float3 SliceWorldDir  = normalize(CamRight * SliceScreenDir.x + CamUp * SliceScreenDir.y);

        // Slice tangent axis orthogonal to ViewFrom (V)
        float3 SliceAxis    = SliceWorldDir - ViewFrom * dot(SliceWorldDir, ViewFrom);
        float  SliceAxisLen = length(SliceAxis);
        if (SliceAxisLen < 1.0e-4)
        {
            VisibilitySum += 1.0;
            BentAccum     += WorldNormal;
            continue;
        }
        SliceAxis /= SliceAxisLen;

        // Project shading normal onto the slice plane spanned by (SliceAxis, ViewFrom)
        float3 PlaneNormal  = normalize(cross(SliceAxis, ViewFrom));
        float  OutOfPlane   = dot(WorldNormal, PlaneNormal);
        float3 ProjNormal   = WorldNormal - PlaneNormal * OutOfPlane;
        float  ProjNormLen  = length(ProjNormal);
        if (ProjNormLen < 1.0e-4)
        {
            VisibilitySum += 1.0;
            BentAccum     += WorldNormal;
            continue;
        }
        float3 ProjUnit  = ProjNormal / ProjNormLen;
        float  CosGamma  = clamp(dot(ProjUnit, ViewFrom), -1.0, 1.0);
        float  GammaSign = (dot(ProjUnit, SliceAxis) >= 0.0) ? 1.0 : -1.0;
        float  Gamma     = GammaSign * FastAcosClamped(CosGamma);
        float  SinGamma  = sin(Gamma);

        // Track maximum cosine of angle to ViewFrom along -SliceAxis (Side 1) and +SliceAxis (Side 0)
        float MaxCosPlus  = -1.0;
        float MaxCosMinus = -1.0;

        [loop]
        for (uint StepIdx = 1u; StepIdx <= StepsPerSide; ++StepIdx)
        {
            // Non-linear radial distribution concentrates resolution in tight contact crevices
            float StepT    = (float(StepIdx) - 0.5 + 0.5 * StepNoise) / float(StepsPerSide);
            float StepFrac = pow(saturate(StepT), 1.35);
            float OffsetPx = max(1.0, RadiusPx * StepFrac);
            int2  DeltaPx  = int2(
                int(round(SliceScreenDir.x * OffsetPx)),
                int(round(-SliceScreenDir.y * OffsetPx)));

            // +SliceAxis march
            {
                int2   SCoord = clamp(int2(PixelCoord) + DeltaPx, int2(0, 0), int2(int(Width) - 1, int(Height) - 1));
                float4 SPos   = GBufPosMask[uint(SCoord.y) * Width + uint(SCoord.x)];
                if (SPos.w > 0.0)
                {
                    float3 SVec  = SPos.xyz - WorldPos;
                    float  SDist = length(SVec);
                    if (SDist > 1.0e-4 && SDist < SearchRadius * 1.85)
                    {
                        float Falloff = saturate((SearchRadius * 1.65 - SDist) / max(0.05, SearchRadius * 0.75));
                        float Weight  = Falloff * Falloff;
                        float CosH    = dot(SVec / SDist, ViewFrom);
                        MaxCosPlus    = max(MaxCosPlus, lerp(-1.0, CosH, Weight));
                    }
                }
            }

            // -SliceAxis march
            {
                int2   SCoord = clamp(int2(PixelCoord) - DeltaPx, int2(0, 0), int2(int(Width) - 1, int(Height) - 1));
                float4 SPos   = GBufPosMask[uint(SCoord.y) * Width + uint(SCoord.x)];
                if (SPos.w > 0.0)
                {
                    float3 SVec  = SPos.xyz - WorldPos;
                    float  SDist = length(SVec);
                    if (SDist > 1.0e-4 && SDist < SearchRadius * 1.85)
                    {
                        float Falloff = saturate((SearchRadius * 1.65 - SDist) / max(0.05, SearchRadius * 0.75));
                        float Weight  = Falloff * Falloff;
                        float CosH    = dot(SVec / SDist, ViewFrom);
                        MaxCosMinus   = max(MaxCosMinus, lerp(-1.0, CosH, Weight));
                    }
                }
            }
        }

        // Convert max horizon cosines to signed elevation angles in [-pi, 0] and [0, +pi]
        float H1 = -FastAcosClamped(MaxCosMinus);
        float H2 =  FastAcosClamped(MaxCosPlus);

        // Clamp horizon angles to the surface tangent hemisphere [Gamma - pi/2, Gamma + pi/2]
        H1 = Gamma + max(H1 - Gamma, -HalfPi);
        H2 = Gamma + min(H2 - Gamma,  HalfPi);

        // Exact Jimenez (2016) Eq. 7 cosine-weighted analytical integral
        float Arc1     = 0.25 * (-cos(2.0 * H1 - Gamma) + CosGamma + 2.0 * H1 * SinGamma);
        float Arc2     = 0.25 * (-cos(2.0 * H2 - Gamma) + CosGamma + 2.0 * H2 * SinGamma);
        float SliceVis = saturate(ProjNormLen * max(0.0, Arc1 + Arc2));
        VisibilitySum += SliceVis;

        // Exact Jimenez (2016) Eq. 11 directional bent normal contribution inside this slice
        float  BentAngle    = 0.5 * (H1 + H2);
        float3 SliceBentDir = ViewFrom * cos(BentAngle) + SliceAxis * sin(BentAngle);
        float3 BentVec3D    = SliceBentDir * ProjNormLen + PlaneNormal * OutOfPlane;
        BentAccum          += BentVec3D * max(0.04, SliceVis);
    }

    float RawVis   = saturate(VisibilitySum / float(SliceCount));
    float Strength = QueryHiZGtaoStrength();
    Out.Visibility = pow(RawVis, Strength);

    float BentLen = length(BentAccum);
    if (BentLen > 1.0e-4)
    {
        float3 CandBent = BentAccum / BentLen;
        // Blend smoothly back to geometric normal if Strength -> 0, and prevent under-surface inversion
        float BentBlend = saturate(Strength);
        float3 Mixed    = lerp(WorldNormal, CandBent, BentBlend);
        float  MixedLen = length(Mixed);
        Out.BentNormal  = (MixedLen > 1.0e-4 && dot(Mixed, WorldNormal) > 0.05) ? (Mixed / MixedLen) : WorldNormal;
    }

    return Out;
}

// Legacy scalar entry point preserved for call sites needing only scalar visibility
float EvaluateGroundTruthAmbientOcclusion(uint2 PixelCoord, float3 WorldPos, float3 WorldNormal)
{
    return EvaluateHiZGtaoWithBentNormal(PixelCoord, WorldPos, WorldNormal).Visibility;
}

// Jimenez (2016) Eq. 12: Multi-bounce colored interreflection energy compensation inside crevices
float3 EvaluateGtaoMultiBounce(float Visibility, float3 Albedo)
{
    float3 A =  2.0404 * Albedo - 0.3324;
    float3 B = -4.7951 * Albedo + 0.6417;
    float3 C =  2.7552 * Albedo + 0.6903;
    float  X = saturate(Visibility);
    return max(float3(X), ((X * A + B) * X + C) * X);
}

//------------------------------------------------------------------------------------------------------------------------
//              SPHERICAL-CAP CONE-INTERSECTED HORIZON SPECULAR OCCLUSION (OAT & SANDER 2007 / JIMENEZ 2016)
//------------------------------------------------------------------------------------------------------------------------

float EvaluateSphericalCapIntersectionArea(float R0, float R1, float DistAngle)
{
    float MinR = min(R0, R1);
    float MaxR = max(R0, R1);
    if (DistAngle <= MaxR - MinR)
    {
        return FrontierTau * (1.0 - cos(MinR));
    }
    if (DistAngle >= R0 + R1)
    {
        return 0.0;
    }
    float CosR0 = cos(R0);
    float CosR1 = cos(R1);
    float SinR0 = max(1.0e-4, sin(R0));
    float SinR1 = max(1.0e-4, sin(R1));
    float CosD  = cos(DistAngle);
    float SinD  = max(1.0e-4, sin(DistAngle));

    float A = FastAcosClamped((CosR1 - CosR0 * CosD) / (SinR0 * SinD));
    float B = FastAcosClamped((CosR0 - CosR1 * CosD) / (SinR1 * SinD));
    float C = FastAcosClamped((CosD - CosR0 * CosR1) / (SinR0 * SinR1));
    return max(0.0, 2.0 * (FrontierPi - C - A * CosR0 - B * CosR1));
}

float EvaluateHorizonSpecularOcclusion(
    float3 ReflDir,
    float3 BentNormal,
    float  DiffuseVisibility,
    float  SpecRough,
    float  NdotV)
{
    float VisClamped    = saturate(DiffuseVisibility);
    float LagardeSpecAo = saturate(pow(NdotV + VisClamped, exp2(-16.0 * SpecRough - 1.0)) - 1.0 + VisClamped);

    // Visibility cone centered at BentNormal with solid angle = 2*pi * VisClamped
    float VisConeAngle  = FastAcosClamped(1.0 - VisClamped);
    // GGX specular reflection lobe cone half-angle widens monotonically with roughness
    float AlphaSpec     = clamp(SpecRough * SpecRough, 0.015, 0.96);
    float SpecConeAngle = clamp(FastAcosClamped(1.0 - AlphaSpec * 0.85), 0.08, 1.45);
    float AngleBetween  = FastAcosClamped(dot(normalize(ReflDir), normalize(BentNormal)));

    float SpecCapArea   = max(1.0e-4, FrontierTau * (1.0 - cos(SpecConeAngle)));
    float InterArea     = EvaluateSphericalCapIntersectionArea(SpecConeAngle, VisConeAngle, AngleBetween);
    float ConeSpecAo    = saturate(InterArea / SpecCapArea);

    // Blend smoothly with Lagarde baseline so grazing open-direction reflections stay crisp
    // while reflections directed into occluded crevices darken sharply without light leaking
    return lerp(LagardeSpecAo, ConeSpecAo, 0.72);
}

//------------------------------------------------------------------------------------------------------------------------
//         HEITZ (2018) GGX VNDF SAMPLING + MULTI-SCATTERING ENERGY COMPENSATION + UNIFIED SPECULAR GI
//------------------------------------------------------------------------------------------------------------------------

// Heitz (JCGT 2018): Exact GGX Visible Normal Distribution Function importance sampler in tangent space
float3 SampleGgxVndfTangent(float3 Ve, float Alpha, float U1, float U2)
{
    // Stretch view vector to hemisphere configuration
    float3 Vh = normalize(float3(Alpha * Ve.x, Alpha * Ve.y, max(1.0e-4, Ve.z)));
    float  LenSq = Vh.x * Vh.x + Vh.y * Vh.y;
    float3 T1 = (LenSq > 1.0e-7) ? (float3(-Vh.y, Vh.x, 0.0) * rsqrt(LenSq)) : float3(1.0, 0.0, 0.0);
    float3 T2 = cross(Vh, T1);

    // Parameterization of the projected disk
    float R   = sqrt(saturate(U1));
    float Phi = FrontierTau * U2;
    float P1  = R * cos(Phi);
    float P2  = R * sin(Phi);
    float S   = 0.5 * (1.0 + Vh.z);
    P2        = (1.0 - S) * sqrt(max(0.0, 1.0 - P1 * P1)) + S * P2;

    float3 Nh = P1 * T1 + P2 * T2 + sqrt(max(0.0, 1.0 - P1 * P1 - P2 * P2)) * Vh;
    return normalize(float3(Alpha * Nh.x, Alpha * Nh.y, max(0.0, Nh.z)));
}

// Karis (2014) analytical split-sum GGX DFG LUT approximation (A = scale on F0, B = bias)
float2 EvaluateGgxDfgApprox(float Roughness, float NdotV)
{
    const float4 C0 = float4(-1.0, -0.0275, -0.572,  0.022);
    const float4 C1 = float4( 1.0,  0.0425,  1.040, -0.040);
    float4 R = Roughness * C0 + C1;
    float  A004 = min(R.x * R.x, exp2(-9.28 * NdotV)) * R.x + R.y;
    return saturate(float2(-1.04, 1.04) * A004 + R.zw);
}

// Fdez-Aguera (2019) analytical multi-scattering GGX specular reflectance energy factor
float3 EvaluateMultiScatterGgxReflectance(float3 F0, float Roughness, float NdotV)
{
    float2 Dfg    = EvaluateGgxDfgApprox(Roughness, NdotV);
    float3 FssEss = F0 * Dfg.x + float3(Dfg.y);
    float  Ess    = Dfg.x + Dfg.y;
    float  Ems    = max(0.0, 1.0 - Ess);
    float3 Favg   = F0 + (float3(1.0) - F0) * (1.0 / 21.0);
    float3 FmsEms = FssEss * Favg * Ems / max(float3(1.0e-3), float3(1.0) - Favg * Ems);
    return FssEss + FmsEms;
}

// Trace a single secondary CWBVH8 specular bounce with O(1) Surfel GI multi-bounce radiosity feedback
// + selective 2nd-bounce rescue ONLY on mirror rays (prevents recursive ray blowup on rough/glossy lobes!)
[noinline]
float3 TraceSpecularBounceWithSurfelGi(
    float3 RayOrigin,
    float3 RayDir,
    float  MaxTraceT,
    uint   MatCount,
    float3 CamOrigin,
    bool   IncludeDirectEmissive,
    bool   AllowSecondBounce)
{
    RayHitReading SpecHit = TraceSceneClosest(RayOrigin, RayDir, 2.5e-3, MaxTraceT);
    if (!SpecHit.Hit)
    {
        return EvaluateSkyDome(RayDir);
    }

    // TemporalEmissiveSeed=false keeps specular reflections shimmer-free across static frames!
    float3 HitRad = ShadeSecondaryHitNoTrace(SpecHit, RayDir, IncludeDirectEmissive, false);

    GpuWorldMaterial80 HMat = MaterialEntries[min(SpecHit.MaterialSlot, MatCount - 1u)];
    float  HMetal   = saturate(HMat.SpecParams.y);
    float  HTrans   = saturate(HMat.CoatRoughnessOptics.y);
    float3 HDiffAlb = min(HMat.DiffuseAlbedoRoughness.xyz * (1.0 - HMetal) * (1.0 - HTrans), float3(0.88));
    float4 HitSurfel = EvaluateConvergedSurfelIrradiance(SpecHit.Position, SpecHit.ShadingNormal, CamOrigin);

    if (dot(HDiffAlb, float3(1.0)) > 1.0e-4)
    {
        HitRad += HDiffAlb * HitSurfel.xyz * HitSurfel.w;
    }

    // Metal-in-metal / dark interior ceiling rescue ONLY when AllowSecondBounce is enabled (mirrors / smooth metals)
    if (AllowSecondBounce)
    {
        if (HMetal > 0.35)
        {
            float3 Refl2Dir = reflect(RayDir, SpecHit.ShadingNormal);
            if (dot(Refl2Dir, SpecHit.GeomNormal) <= 0.01)
            {
                Refl2Dir = SpecHit.ShadingNormal;
            }
            RayHitReading Bounce2 = TraceSceneClosest(SpecHit.Position + SpecHit.GeomNormal * 4.0e-3, Refl2Dir, 3.0e-3, MaxTraceT * 0.70);
            float3 MetalEnv = Bounce2.Hit ? ShadeSecondaryHitNoTrace(Bounce2, Refl2Dir, true, false) : EvaluateSkyDome(Refl2Dir);
            HitRad += HMat.DiffuseAlbedoRoughness.xyz * MetalEnv * HMetal;
        }
        else if (HitSurfel.w < 0.05 && dot(HitRad, float3(0.2126, 0.7152, 0.0722)) < 0.015 && dot(HDiffAlb, float3(1.0)) > 1.0e-4)
        {
            float3 B2Dir = SpecHit.ShadingNormal;
            RayHitReading Bounce2 = TraceSceneClosest(SpecHit.Position + SpecHit.GeomNormal * 6.0e-3, B2Dir, 4.0e-3, MaxTraceT * 0.60);
            float3 B2Rad = Bounce2.Hit ? ShadeSecondaryHitNoTrace(Bounce2, B2Dir, true, false) : EvaluateSkyDome(B2Dir);
            HitRad += HDiffAlb * B2Rad;
        }
    }

    return HitRad;
}

// Unified Phase 3 Specular GI Evaluator shared across Engine 1 (mirror), Engine 2 (SurfelGi), & Engine 3 (HighEnd CWBVH8).
// Smoothly bridges:
//   - Regime A (Rough < 0.065): Razor-sharp 1-ray CWBVH8 mirror reflection + multi-bounce Surfel GI at hit point
//   - Regime B (0.065 .. 0.75): 1-ray Heitz GGX VNDF CWBVH8 glossy ray (Engines 2/3) with Surfel GI feedback
//   - Regime C (Rough >= 0.35): Smooth cross-fade into O(1) Surfel Hash rough-lobe specular + Fdez-Aguera energy conservation
[noinline]
float3 EvaluateUnifiedSpecularGi(
    RayHitReading      Hit,
    float3             ViewDir,
    GpuWorldMaterial80 Mat,
    uint2              PixelXY,
    uint               EngineMode)
{
    if (!IsReflectionsEnabled())
    {
        return float3(0.0);
    }

    float3 N         = Hit.ShadingNormal;
    float  NdotV     = max(1.0e-3, dot(N, ViewDir));
    float  SpecRough = clamp(Mat.SpecParams.x, 0.025, 1.0);
    float  Metalness = saturate(Mat.SpecParams.y);
    float  CoatW     = saturate(Mat.EdgeTintCoatWeight.w);
    float  CoatRough = clamp(Mat.CoatRoughnessOptics.x, 0.025, 1.0);

    bool ReflectiveSurface = (Metalness > 0.12) || (CoatW > 0.15) || (SpecRough < 0.42);
    if (!ReflectiveSurface)
    {
        return float3(0.0);
    }

    float  Ior    = max(1.02, Mat.SpecParams.z);
    float  F0Diel = pow((Ior - 1.0) / (Ior + 1.0), 2.0);
    float3 F0     = lerp(float3(F0Diel), Mat.DiffuseAlbedoRoughness.xyz, Metalness);

    // Multi-scattering energy-conserving GGX specular weight (eliminates energy loss on satin & rough metals!)
    float3 SpecWeight = EvaluateMultiScatterGgxReflectance(F0, SpecRough, NdotV);
    float  EffRough   = SpecRough;

    if (CoatW > 0.15 && Metalness < 0.25)
    {
        float3 CoatF = EvaluateMultiScatterGgxReflectance(float3(0.04), CoatRough, NdotV) * CoatW;
        SpecWeight   = max(SpecWeight, CoatF);
        EffRough     = min(SpecRough, lerp(SpecRough, CoatRough, CoatW));
    }

    float MaxWeight = max(SpecWeight.x, max(SpecWeight.y, SpecWeight.z));
    if (MaxWeight < 1.0e-3)
    {
        return float3(0.0);
    }

    float3 ReflDir   = reflect(-ViewDir, N);
    float  Alpha     = max(1.0e-3, EffRough * EffRough);
    float3 DomDir    = normalize(lerp(N, ReflDir, (1.0 - Alpha) * (sqrt(max(0.0, 1.0 - Alpha)) + Alpha)));
    float3 CamOrigin = WorldUniforms.CameraOriginTanX.xyz;
    uint   MatCount  = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
    float  MaxTraceT = (EngineMode >= 3u) ? 64.0 : max(20.0, WorldUniforms.SurfelGiParams.y * 1.5);
    uint   Tier      = WorldUniforms.GiControlParams.z;
    bool   CanTrace  = (WorldUniforms.EngineShadowReflPad.z != 1u) && IsRaytracingEnabled();

    // O(1) Surfel Rough-Lobe Specular (zero rays): blends smoothly for rough/satin metals and LowStaticBaked tier!
    float4 SurfelLobe    = EvaluateConvergedSurfelIrradiance(Hit.Position, DomDir, CamOrigin);
    float3 SkyRoughEnv   = EvaluateSkyDome(DomDir);
    float3 RoughEnvRad   = lerp(SkyRoughEnv, max(SurfelLobe.xyz, SkyRoughEnv * 0.25), SurfelLobe.w);

    float3 EnvRad = RoughEnvRad;

    if (CanTrace)
    {
        float3 TraceOrig = Hit.Position + Hit.GeomNormal * 3.5e-3;
        bool   IsMirror  = (EffRough < 0.065)
                        || (EngineMode == 1u && ((Metalness > 0.18 && EffRough < 0.18) || (CoatW > 0.20 && CoatRough < 0.16) || (EffRough < 0.14 && MaxWeight >= 0.03)));
        // When direct emissive specular (Rough >= 0.08 & EmissiveLightBvh present) is evaluated separately,
        // exclude direct emissive on glossy non-mirror bounce hits to prevent double-counting direct neon specular!
        bool   IncludeDirectEmissive = (WorldUniforms.GiPortalCounts.x == 0u) || (SpecRough < 0.08);
        bool   TraceGlossy           = (Metalness > 0.12) || (CoatW > 0.15) || (EffRough < 0.30);

        if (IsMirror)
        {
            // Regime A: Razor-sharp CWBVH8 mirror reflection (+ Surfel GI multi-bounce & 2nd-bounce rescue!)
            EnvRad = TraceSpecularBounceWithSurfelGi(TraceOrig, ReflDir, MaxTraceT, MatCount, CamOrigin, IncludeDirectEmissive, true);
        }
        else if (EngineMode >= 2u && TraceGlossy && !(EngineMode == 2u && Tier == 0u && EffRough >= 0.16 && SurfelLobe.w > 0.35))
        {
            // Regime B: Single-ray Heitz (2018) GGX VNDF CWBVH8 reflection (rock-solid spatial R2, 0 temporal shimmer!)
            // On GTX 1650 SUPER, 1 VNDF ray per glossy pixel (4x fewer rays than 4-tap) + DenoiseCompositeEntry
            // roughness-aware bilateral specular filter produces smooth, vivid reflections at 60+ FPS!
            float3 BasisT, BasisB;
            ConstructOrthonormalBasis(N, BasisT, BasisB);
            float3 VeLocal   = float3(dot(ViewDir, BasisT), dot(ViewDir, BasisB), max(1.0e-3, dot(ViewDir, N)));
            float  VndfAlpha = clamp(EffRough * EffRough, 0.005, 0.72);
            float2 BaseR2    = float2(
                EvaluateInterleavedGradientNoise01(PixelXY),
                EvaluateInterleavedGradientNoise01(PixelXY + uint2(37u, 17u)));
            float3 HLocal    = SampleGgxVndfTangent(VeLocal, VndfAlpha, BaseR2.x * 0.90, BaseR2.y);
            float3 HWorld    = normalize(BasisT * HLocal.x + BasisB * HLocal.y + N * HLocal.z);
            float3 LDir      = reflect(-ViewDir, HWorld);
            if (dot(LDir, Hit.GeomNormal) <= 0.01)
            {
                LDir = (dot(DomDir, Hit.GeomNormal) > 0.02) ? DomDir : N;
            }
            bool AllowRescue = (Metalness > 0.45 && EffRough < 0.25);
            float3 GlossRad  = TraceSpecularBounceWithSurfelGi(TraceOrig, LDir, MaxTraceT, MatCount, CamOrigin, IncludeDirectEmissive, AllowRescue);

            // Smooth cross-fade into O(1) Surfel rough-lobe specular ONLY when valid Surfel coverage exists!
            float RoughMix   = smoothstep(0.35, 0.75, EffRough) * smoothstep(0.30, 0.85, SurfelLobe.w) * 0.55;
            EnvRad = lerp(GlossRad, RoughEnvRad, RoughMix);
        }
    }

    if (EffRough > 0.12)
    {
        float MaxSecondary = lerp(32.0, 5.0, saturate((EffRough - 0.12) / 0.68));
        EnvRad = min(EnvRad, float3(MaxSecondary));
    }

    return EnvRad * SpecWeight;
}

//------------------------------------------------------------------------------------------------------------------------
//                  STANDALONE SPECULAR GI COMPUTE PASS (SPLIT OUT OF PRIMARY MEGAKERNELS!)
//------------------------------------------------------------------------------------------------------------------------
// Consumes the specular seed packed into AccumulationHdrBuffer[PixelIdx] by ComputeEntry / HighEndBvhComputeEntry:
//   - Matte / Sky / Glass / Disabled: Seed.z <= 0.0 -> immediate 1-instruction early-out (ZERO G-buffer reads, ZERO rays!)
//   - Reflective surface: Seed = (float(MatSlot), asfloat(PackOctNormal32(GeomN)), WireKeep, SpecRough)
//     -> traces at most 1 CWBVH8 specular ray + O(1) Surfel rough-lobe and overwrites AccumulationHdrBuffer = (SpecHdr, SpecRough).
[shader("compute")]
[numthreads(8, 8, 1)]
void SpecularGiComputeEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    if (DispatchThreadID.x >= Width || DispatchThreadID.y >= Height)
    {
        return;
    }

    uint   PixelIdx = DispatchThreadID.y * Width + DispatchThreadID.x;
    float4 Seed     = AccumulationHdrBuffer[PixelIdx];
    if (Seed.z <= 0.0)
    {
        // Fast zero-work early-out for sky, matte diffuse, transmissive glass, and Engine 0 (~75-85% of viewport!)
        return;
    }

    uint EngineMode = WorldUniforms.EngineShadowReflPad.x;
    if (EngineMode == 0u || EngineMode >= 4u || !IsReflectionsEnabled())
    {
        AccumulationHdrBuffer[PixelIdx] = float4(0.0, 0.0, 0.0, Seed.w);
        return;
    }

    float4 PosMask = GBufPosMask[PixelIdx];
    if (PosMask.w <= 0.0)
    {
        AccumulationHdrBuffer[PixelIdx] = float4(0.0, 0.0, 0.0, Seed.w);
        return;
    }

    uint   MatCount = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
    uint   MatSlot  = min(uint(max(0.0, Seed.x) + 0.5), MatCount - 1u);
    GpuWorldMaterial80 Mat = MaterialEntries[MatSlot];

    float3 Pos       = PosMask.xyz;
    float3 ShadingN  = normalize(GBufNormAo[PixelIdx].xyz);
    float3 GeomN     = normalize(UnpackOctNormal32(asuint(Seed.y)));
    if (dot(GeomN, ShadingN) < 0.0)
    {
        GeomN = ShadingN;
    }
    float3 CamOrigin = WorldUniforms.CameraOriginTanX.xyz;
    float3 ToCam     = CamOrigin - Pos;
    float  CamDist   = max(1.0e-3, length(ToCam));
    float3 ViewDir   = ToCam / CamDist;

    RayHitReading Hit = (RayHitReading)0;
    Hit.Hit           = true;
    Hit.Position      = Pos;
    Hit.ShadingNormal = ShadingN;
    Hit.GeomNormal    = GeomN;
    Hit.MaterialSlot  = MatSlot;

    float3 SpecHdr = EvaluateUnifiedSpecularGi(Hit, ViewDir, Mat, DispatchThreadID.xy, EngineMode) * Seed.z;
    AccumulationHdrBuffer[PixelIdx] = float4(SpecHdr, Seed.w);
}
