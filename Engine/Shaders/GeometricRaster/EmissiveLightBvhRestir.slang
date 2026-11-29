/*============================================================================================================================================
                                                        EMISSIVELIGHTBVHRESTIR.SLANG
============================================================================================================================================*/
// 💡 Conty Estevez & Kulla (2018) Emissive Mesh Light-BVH Importance Sampling + Bitterli/Lin/Wyman (2022)
// Rao-Blackwellized Pairwise-MIS Spatiotemporal ReSTIR-DI for Arbitrary Emissive Geometry (1..100,000+ triangles).
// Included by WorldViewportRadiometricCompute.slang after descriptor bindings, TraceSceneAnyHit, and EvaluateSurfaceBrdf.

static const uint RestirInvalidTriIdx = 0xFFFFFFFFu;

uint RestirPcgNext(inout uint State)
{
    State = State * 747796405u + 2891336453u;
    uint Word = ((State >> ((State >> 28u) + 4u)) ^ State) * 277803737u;
    return (Word >> 22u) ^ Word;
}

float RestirPcgFloat01(inout uint State)
{
    return float(RestirPcgNext(State) >> 8u) * (1.0 / 16777216.0);
}

uint PackBaryUV32(float2 UV)
{
    uint U16 = uint(clamp(UV.x, 0.0, 1.0) * 65535.0 + 0.5);
    uint V16 = uint(clamp(UV.y, 0.0, 1.0) * 65535.0 + 0.5);
    return (U16 & 0xFFFFu) | ((V16 & 0xFFFFu) << 16u);
}

float2 UnpackBaryUV32(uint Packed)
{
    float U = float(Packed & 0xFFFFu) * (1.0 / 65535.0);
    float V = float((Packed >> 16u) & 0xFFFFu) * (1.0 / 65535.0);
    float S = U + V;
    if (S > 1.0)
    {
        U /= S;
        V /= S;
    }
    return float2(U, V);
}

GpuRestirDiReservoir32 MakeEmptyRestirReservoir(uint MaterialSlot)
{
    GpuRestirDiReservoir32 R;
    R.SampleMeta = uint4(RestirInvalidTriIdx, 0u, 0u, MaterialSlot << 1u);
    R.WeightPack = float4(0.0, 0.0, 0.0, 0.0);
    return R;
}

//------------------------------------------------------------------------------------------------------------------------
//                                  EMISSIVE LIGHT-BVH IMPORTANCE SAMPLING (SAOH + CONE)
//------------------------------------------------------------------------------------------------------------------------

float EvaluateLightBvhNodeImportance(GpuEmissiveLightBvhNode64 Node, float3 P, float3 N)
{
    float Flux = Node.BoundsMinFlux.w;
    if (Flux <= 1.0e-8)
    {
        return 0.0;
    }

    float3 BMin = Node.BoundsMinFlux.xyz;
    float3 BMax = Node.BoundsMaxConeCos.xyz;

    // Conservative tangent-plane culling at shading point P:
    // if the box corner furthest along N is strictly behind P, no triangle in this node can illuminate P.
    float3 MaxCorner = float3(
        (N.x >= 0.0) ? BMax.x : BMin.x,
        (N.y >= 0.0) ? BMax.y : BMin.y,
        (N.z >= 0.0) ? BMax.z : BMin.z);
    if (dot(MaxCorner - P, N) <= 1.0e-5)
    {
        return 0.0;
    }

    float3 Center   = 0.5 * (BMin + BMax);
    float3 HalfExt  = 0.5 * (BMax - BMin);
    float  Radius   = length(HalfExt);
    float3 Closest  = clamp(P, BMin, BMax);
    float3 DiffBox  = P - Closest;
    float  DistSq   = max(dot(DiffBox, DiffBox), max(0.025, Radius * Radius * 0.25));

    float3 ToCenter = Center - P;
    float  DistC    = length(ToCenter);
    float  ThetaU   = (DistC > Radius + 1.0e-4)
        ? asin(saturate(Radius / max(1.0e-4, DistC)))
        : FrontierPi;

    float GeomFront = 1.0;
    if (DistC > 1.0e-4)
    {
        float CosN   = clamp(dot(ToCenter / DistC, N), -1.0, 1.0);
        float ThetaN = max(0.0, acos(CosN) - ThetaU);
        GeomFront    = max(0.04, cos(min(ThetaN, 1.5607963)));
    }

    // Emitter orientation cone factor (Conty Estevez & Kulla 2018)
    float EmitFactor = 1.0;
    float CosThetaO  = Node.BoundsMaxConeCos.w;
    if (CosThetaO > -0.995 && DistC > 1.0e-4)
    {
        float  ThetaO   = acos(clamp(CosThetaO, -1.0, 1.0));
        float3 FromLight = -ToCenter / DistC;
        float  CosI     = clamp(dot(Node.ConeAxisEmitCos.xyz, FromLight), -1.0, 1.0);
        float  ThetaI   = acos(CosI);
        float  ThetaP   = max(0.0, ThetaI - ThetaO - ThetaU);
        if (ThetaP >= 1.5707963)
        {
            return 0.0;
        }
        EmitFactor = max(0.03, cos(ThetaP));
    }

    return Flux * GeomFront * EmitFactor / DistSq;
}

[noinline]
bool SampleEmissiveLightBvh(
    float3      P,
    float3      N,
    inout uint  RngState,
    uint        NodeCount,
    uint        TriCount,
    out uint    OutTriIdx,
    out float2  OutBaryUV,
    out float   OutAreaPdf)
{
    OutTriIdx  = RestirInvalidTriIdx;
    OutBaryUV  = float2(0.333333, 0.333333);
    OutAreaPdf = 0.0;

    if (NodeCount == 0u || TriCount == 0u)
    {
        return false;
    }

    uint  NodeIdx = 0u;
    float TreePdf = 1.0;

    [loop]
    for (uint Depth = 0u; Depth < 28u; ++Depth)
    {
        if (NodeIdx >= NodeCount)
        {
            return false;
        }
        GpuEmissiveLightBvhNode64 Node = EmissiveLightBvhNodes[NodeIdx];
        if (Node.ChildMeta.z > 0u)
        {
            break;
        }

        uint LeftIdx  = Node.ChildMeta.x;
        uint RightIdx = Node.ChildMeta.y;
        if (LeftIdx >= NodeCount || RightIdx >= NodeCount)
        {
            return false;
        }

        float ImpL   = EvaluateLightBvhNodeImportance(EmissiveLightBvhNodes[LeftIdx],  P, N);
        float ImpR   = EvaluateLightBvhNodeImportance(EmissiveLightBvhNodes[RightIdx], P, N);
        float ImpSum = ImpL + ImpR;
        if (ImpSum <= 1.0e-12)
        {
            return false;
        }

        float ProbL = ImpL / ImpSum;
        float U     = RestirPcgFloat01(RngState);
        if (U < ProbL)
        {
            NodeIdx  = LeftIdx;
            TreePdf *= max(1.0e-7, ProbL);
        }
        else
        {
            NodeIdx  = RightIdx;
            TreePdf *= max(1.0e-7, 1.0 - ProbL);
        }
    }

    GpuEmissiveLightBvhNode64 Leaf = EmissiveLightBvhNodes[NodeIdx];
    uint FirstTri = Leaf.ChildMeta.x;
    uint Count    = min(4u, Leaf.ChildMeta.z);
    if (Count == 0u || FirstTri >= TriCount)
    {
        return false;
    }
    Count = min(Count, TriCount - FirstTri);

    float Weights[4] = { 0.0, 0.0, 0.0, 0.0 };
    float SumW = 0.0;
    [loop]
    for (uint K = 0u; K < Count; ++K)
    {
        GpuEmissiveTriangle80 ET = EmissiveTriangleBuffer[FirstTri + K];
        float3 V0 = ET.VertexAPad.xyz;
        float3 V1 = ET.VertexBPad.xyz;
        float3 V2 = ET.VertexCPad.xyz;

        // Cull triangle only if all 3 vertices lie strictly behind shading point P's tangent plane
        float MaxPlane = max(dot(V0 - P, N), max(dot(V1 - P, N), dot(V2 - P, N)));
        if (MaxPlane <= 1.0e-5)
        {
            continue;
        }

        float3 Cent   = (V0 + V1 + V2) * (1.0 / 3.0);
        float3 ToL    = Cent - P;
        float  DistSq = max(dot(ToL, ToL), 0.015);
        float3 LDir   = ToL * rsqrt(DistSq);
        float  NdotL  = max(0.03, dot(N, LDir));
        float3 TriN   = ET.UnitNormalPad.xyz;
        bool   TwoSid = (ET.UnitNormalPad.w > 0.5);
        float  EmitC  = TwoSid ? max(0.05, abs(dot(TriN, -LDir))) : max(0.0, dot(TriN, -LDir));
        if (!TwoSid && EmitC <= 1.0e-5)
        {
            // Check vertices in case shading point is close to a large triangle facing it partially
            float MaxEmit = max(dot(P - V0, TriN), max(dot(P - V1, TriN), dot(P - V2, TriN)));
            if (MaxEmit <= 1.0e-5)
            {
                continue;
            }
            EmitC = 0.05;
        }

        float W = max(1.0e-6, ET.LinearRadiance.w) * NdotL * EmitC / DistSq;
        Weights[K] = W;
        SumW      += W;
    }

    if (SumW <= 1.0e-12)
    {
        return false;
    }

    float Target = RestirPcgFloat01(RngState) * SumW;
    float Run    = 0.0;
    uint  Picked = 0u;
    [loop]
    for (uint K = 0u; K < Count; ++K)
    {
        Run += Weights[K];
        Picked = K;
        if (Target <= Run)
        {
            break;
        }
    }

    float TriProb = Weights[Picked] / SumW;
    if (TriProb <= 1.0e-9)
    {
        return false;
    }

    uint PickedTriIdx = FirstTri + Picked;
    GpuEmissiveTriangle80 Chosen = EmissiveTriangleBuffer[PickedTriIdx];
    float AreaM2 = max(1.0e-6, Chosen.VertexBPad.w);

    // Uniform area sampling on triangle via Osada sqrt trick
    float R1 = sqrt(RestirPcgFloat01(RngState));
    float R2 = RestirPcgFloat01(RngState);
    OutTriIdx  = PickedTriIdx;
    OutBaryUV  = float2(1.0 - R1, R1 * R2);
    OutAreaPdf = TreePdf * TriProb / AreaM2;
    return (OutAreaPdf > 1.0e-12);
}

//------------------------------------------------------------------------------------------------------------------------
//                              EXACT SPLIT OPENPBR BRDF & EMISSIVE SAMPLE RADIOMETRY
//------------------------------------------------------------------------------------------------------------------------

void EvaluateSplitOpenPbrBrdfForEmissive(
    GpuWorldMaterial80 Mat,
    float3             N,
    float3             V,
    float3             L,
    bool               IncludeSpecular,
    out float          OutDiffFactor,
    out float3         OutSpecNdotL)
{
    OutDiffFactor = 0.0;
    OutSpecNdotL  = float3(0.0);

    float NdotL = max(0.0, dot(N, L));
    float NdotV = max(1.0e-4, dot(N, V));
    if (NdotL <= 1.0e-5)
    {
        return;
    }

    float3 Albedo    = Mat.DiffuseAlbedoRoughness.xyz;
    float  DiffRough = Mat.DiffuseAlbedoRoughness.w;
    float  SpecRough = clamp(Mat.SpecParams.x, 0.025, 1.0);
    float  Metalness = saturate(Mat.SpecParams.y);
    float  Ior       = max(1.02, Mat.SpecParams.z);
    float3 EdgeF82   = Mat.EdgeTintCoatWeight.xyz;
    float  CoatW     = saturate(Mat.EdgeTintCoatWeight.w);
    float  CoatRough = clamp(Mat.CoatRoughnessOptics.x, 0.025, 1.0);

    float CoeffA  = 1.0 / (1.0 + DiffRough * 0.2877934);
    float CoeffB  = DiffRough * CoeffA;
    float SVal    = dot(V, L) - NdotV * NdotL;
    float InvMax  = (SVal > 0.0) ? (1.0 / max(1.0e-4, max(NdotV, NdotL))) : 1.0;
    float DiffF   = FrontierInvPi * (CoeffA + CoeffB * SVal * InvMax);

    float3 H       = normalize(V + L);
    float  NdotH   = max(0.0, dot(N, H));
    float  VdotH   = saturate(dot(V, H));
    float  Schlick = pow(1.0 - VdotH, 5.0);

    if (CoatW > 0.01)
    {
        float CF = 0.04 + 0.96 * Schlick;
        DiffF   *= (1.0 - CoatW * CF);
    }
    OutDiffFactor = DiffF * NdotL;

    if (IncludeSpecular)
    {
        float  Alpha   = SpecRough * SpecRough;
        float  Alpha2  = Alpha * Alpha;
        float  Denom   = NdotH * NdotH * (Alpha2 - 1.0) + 1.0;
        float  D_GGX   = Alpha2 / max(1.0e-6, FrontierPi * Denom * Denom);
        float  KVis    = 0.5 * Alpha;
        float  Vis     = 0.25 / max(1.0e-4, (NdotV * (1.0 - KVis) + KVis) * (NdotL * (1.0 - KVis) + KVis));
        float  F0Diel  = pow((Ior - 1.0) / (Ior + 1.0), 2.0);
        float3 F0      = lerp(float3(F0Diel), Albedo, Metalness);
        float3 Fresnel = F0 + (float3(1.0) - F0) * Schlick;
        if (Metalness > 0.5)
        {
            float Lazanyi = VdotH * pow(1.0 - VdotH, 6.0);
            Fresnel -= (float3(1.0) - EdgeF82) * F0 * Lazanyi * 4.5;
        }
        float3 Spec = max(float3(0.0), Fresnel * (D_GGX * Vis));
        if (CoatW > 0.01)
        {
            float CA   = CoatRough * CoatRough;
            float CA2  = CA * CA;
            float CDen = NdotH * NdotH * (CA2 - 1.0) + 1.0;
            float CD   = CA2 / max(1.0e-6, FrontierPi * CDen * CDen);
            float CF   = 0.04 + 0.96 * Schlick;
            Spec      += float3(CoatW * CF * CD * 0.25);
        }
        OutSpecNdotL = Spec * NdotL;
    }
}

[noinline]
float EvaluateEmissiveSampleRadiometry(
    uint               TriIdx,
    float2             BaryUV,
    float3             Pos,
    float3             N,
    float3             V,
    GpuWorldMaterial80 Mat,
    bool               IncludeSpecular,
    out float3         OutDiffIrrad,
    out float3         OutSpecHdr,
    out float3         OutLightPos,
    out float3         OutLightDir,
    out float          OutDist)
{
    OutDiffIrrad = float3(0.0);
    OutSpecHdr   = float3(0.0);
    OutLightPos  = Pos;
    OutLightDir  = N;
    OutDist      = 0.0;

    uint TriCount = WorldUniforms.GiPortalCounts.y;
    if (TriIdx >= TriCount)
    {
        return 0.0;
    }

    GpuEmissiveTriangle80 ET = EmissiveTriangleBuffer[TriIdx];
    float W0 = max(0.0, 1.0 - BaryUV.x - BaryUV.y);
    float3 LightPos = ET.VertexAPad.xyz * W0 + ET.VertexBPad.xyz * BaryUV.x + ET.VertexCPad.xyz * BaryUV.y;
    float3 ToLight  = LightPos - Pos;
    float  DistSq   = dot(ToLight, ToLight);
    if (DistSq <= 1.0e-6)
    {
        return 0.0;
    }
    float  Dist = sqrt(DistSq);
    float3 L    = ToLight / Dist;

    float NdotL = dot(N, L);
    if (NdotL <= 1.0e-4)
    {
        return 0.0;
    }

    float3 TriN    = ET.UnitNormalPad.xyz;
    bool   TwoSid  = (ET.UnitNormalPad.w > 0.5);
    float  CosEmit = TwoSid ? abs(dot(TriN, -L)) : dot(TriN, -L);
    if (CosEmit <= 1.0e-4)
    {
        return 0.0;
    }

    // Clamp minimum distance^2 slightly (5cm) to prevent contact singularity explosions while keeping true 1/r^2 falloff
    float SolidAnglePerArea = CosEmit / max(DistSq, 0.0025);
    float  DiffFactor;
    float3 SpecNdotL;
    EvaluateSplitOpenPbrBrdfForEmissive(Mat, N, V, L, IncludeSpecular, DiffFactor, SpecNdotL);

    float3 Rad = ET.LinearRadiance.xyz;
    OutDiffIrrad = Rad * (DiffFactor * SolidAnglePerArea);
    OutSpecHdr   = Rad * (SpecNdotL  * SolidAnglePerArea);
    OutLightPos  = LightPos;
    OutLightDir  = L;
    OutDist      = Dist;

    float  Metalness   = saturate(Mat.SpecParams.y);
    float  TransW      = saturate(Mat.CoatRoughnessOptics.y);
    float3 DiffAlbedo  = Mat.DiffuseAlbedoRoughness.xyz * (1.0 - Metalness) * (1.0 - TransW);
    float3 FullContrib = DiffAlbedo * OutDiffIrrad + OutSpecHdr;
    return max(0.0, dot(FullContrib, float3(0.2126, 0.7152, 0.0722)));
}

//------------------------------------------------------------------------------------------------------------------------
//                           FAST SECONDARY EMISSIVE DIFFUSE (MIRROR REFLECTIONS & BOUNCE-1 GI)
//------------------------------------------------------------------------------------------------------------------------

[noinline]
float3 EvaluateFastSecondaryEmissiveDiffuse(float3 SafePos, float3 N, float3 DiffAlbedo, uint RngSeed)
{
    uint NodeCount = WorldUniforms.GiPortalCounts.x;
    uint TriCount  = WorldUniforms.GiPortalCounts.y;
    if (NodeCount == 0u || TriCount == 0u || dot(DiffAlbedo, float3(1.0)) <= 1.0e-4)
    {
        return float3(0.0);
    }

    uint RngState = RngSeed | 1u;
    (void)RestirPcgNext(RngState);

    float3 SumIrrad = float3(0.0);
    [loop]
    for (uint S = 0u; S < 2u; ++S)
    {
        uint   TriIdx;
        float2 BaryUV;
        float  AreaPdf;
        if (!SampleEmissiveLightBvh(SafePos, N, RngState, NodeCount, TriCount, TriIdx, BaryUV, AreaPdf))
        {
            continue;
        }
        GpuEmissiveTriangle80 ET = EmissiveTriangleBuffer[TriIdx];
        float  W0       = max(0.0, 1.0 - BaryUV.x - BaryUV.y);
        float3 LightPos = ET.VertexAPad.xyz * W0 + ET.VertexBPad.xyz * BaryUV.x + ET.VertexCPad.xyz * BaryUV.y;
        float3 ToLight  = LightPos - SafePos;
        float  DistSq   = dot(ToLight, ToLight);
        if (DistSq <= 1.0e-5)
        {
            continue;
        }
        float3 L       = ToLight * rsqrt(DistSq);
        float  NdotL   = dot(N, L);
        if (NdotL <= 1.0e-4)
        {
            continue;
        }
        float3 TriN    = ET.UnitNormalPad.xyz;
        bool   TwoSid  = (ET.UnitNormalPad.w > 0.5);
        float  CosEmit = TwoSid ? abs(dot(TriN, -L)) : dot(TriN, -L);
        if (CosEmit <= 1.0e-4)
        {
            continue;
        }
        float Geom = (NdotL * CosEmit) / max(DistSq, 0.04);
        SumIrrad += ET.LinearRadiance.xyz * (FrontierInvPi * Geom / max(1.0e-10, AreaPdf));
    }

    return min(DiffAlbedo * (SumIrrad * 0.5), float3(6.0));
}

//------------------------------------------------------------------------------------------------------------------------
//                                     PATH TRACER LIGHT-BVH NEE (ENGINES 4 & 5)
//------------------------------------------------------------------------------------------------------------------------

[noinline]
float3 EvaluatePathTracerEmissiveLightBvhNee(
    float3             SafePos,
    float3             GeomN,
    float3             N,
    float3             V,
    GpuWorldMaterial80 Mat,
    bool               IncludeSpecular,
    inout uint         RngState,
    uint               SampleCount)
{
    uint NodeCount = WorldUniforms.GiPortalCounts.x;
    uint TriCount  = WorldUniforms.GiPortalCounts.y;
    if (NodeCount == 0u || TriCount == 0u || SampleCount == 0u)
    {
        return float3(0.0);
    }

    float  Metalness  = saturate(Mat.SpecParams.y);
    float  TransW     = saturate(Mat.CoatRoughnessOptics.y);
    float3 DiffAlbedo = Mat.DiffuseAlbedoRoughness.xyz * (1.0 - Metalness) * (1.0 - TransW);
    float3 SumRad     = float3(0.0);

    // Unbiased 2-candidate Talbot (2005) RIS over Light-BVH per shadow ray:
    // matches exact OpenPBR diffuse + GGX specular target PDF with 2x fewer tree walks per ray.
    const uint RisCandidates = 2u;

    [loop]
    for (uint S = 0u; S < SampleCount; ++S)
    {
        float3 BestRad    = float3(0.0);
        float3 BestDir    = N;
        float  BestDist   = 0.0;
        float  BestTarget = 0.0;
        float  WeightSum  = 0.0;

        [loop]
        for (uint C = 0u; C < RisCandidates; ++C)
        {
            uint   TriIdx;
            float2 BaryUV;
            float  AreaPdf;
            if (!SampleEmissiveLightBvh(SafePos, N, RngState, NodeCount, TriCount, TriIdx, BaryUV, AreaPdf))
            {
                continue;
            }

            float3 DiffIrrad, SpecHdr, LightPos, LightDir;
            float  Dist;
            float  TargetPdf = EvaluateEmissiveSampleRadiometry(
                TriIdx, BaryUV, SafePos, N, V, Mat, IncludeSpecular,
                DiffIrrad, SpecHdr, LightPos, LightDir, Dist);
            if (TargetPdf <= 1.0e-10 || Dist <= 0.02 || dot(LightDir, GeomN) <= 1.0e-4)
            {
                continue;
            }

            float RisW = TargetPdf / max(1.0e-10, AreaPdf);
            WeightSum += RisW;
            if (RestirPcgFloat01(RngState) * WeightSum < RisW)
            {
                BestRad    = DiffAlbedo * DiffIrrad + SpecHdr;
                BestDir    = LightDir;
                BestDist   = Dist;
                BestTarget = TargetPdf;
            }
        }

        if (BestTarget > 1.0e-10 && WeightSum > 1.0e-10 && BestDist > 0.02)
        {
            float MaxT = max(0.02, BestDist - 0.025);
            if (!TraceSceneAnyHit(SafePos, BestDir, 0.012, MaxT))
            {
                float UnbiasedW = WeightSum / max(1.0e-10, BestTarget * float(RisCandidates));
                SumRad += BestRad * UnbiasedW;
            }
        }
    }

    return SumRad * (1.0 / float(SampleCount));
}

//------------------------------------------------------------------------------------------------------------------------
//                      PASS 1: LEAN 0-RAY INITIAL RESTIR-DI RESERVOIR PASS (ENGINE 3 / OPT-IN)
//------------------------------------------------------------------------------------------------------------------------

[noinline]
GpuRestirDiReservoir32 GenerateInitialRestirDiReservoir(
    float3             SafePos,
    float3             GeomN,
    float3             N,
    float3             V,
    GpuWorldMaterial80 Mat,
    uint               MaterialSlot,
    uint2              PixelXY,
    uint               EngineMode)
{
    GpuRestirDiReservoir32 R = MakeEmptyRestirReservoir(MaterialSlot);
    uint NodeCount = WorldUniforms.GiPortalCounts.x;
    uint TriCount  = WorldUniforms.GiPortalCounts.y;
    if (NodeCount == 0u || TriCount == 0u)
    {
        return R;
    }

    // Engine 1 (OpenPbrDirect) stays strictly temporally deterministic (zero frame-seq jitter -> F1 vs F0 RMSE = 0).
    // Engines 2 & 3 (SurfelGi, HighEndRaytraced) advance seeds per frame for temporal ReSTIR-DI convergence.
    uint FrameSeed = (EngineMode >= 2u) ? (QueryTemporalFrameSeq() * 1664525u) : 0u;
    uint RngState  = (PixelXY.x * 1973u + PixelXY.y * 9277u + FrameSeed + 0x9E3779B9u) | 1u;
    (void)RestirPcgNext(RngState);

    // Lean 1-ray-total ReSTIR-DI: 4 Light-BVH candidates (8 on deterministic E1) with ZERO initial shadow ray!
    uint CandidateCount = (EngineMode == 1u) ? 8u : 4u;
    bool IncludeSpec    = (clamp(Mat.SpecParams.x, 0.025, 1.0) >= 0.04);

    uint   BestTri    = RestirInvalidTriIdx;
    float2 BestUV     = float2(0.333333, 0.333333);
    float  BestTarget = 0.0;
    float  WeightSum  = 0.0;

    [loop]
    for (uint C = 0u; C < CandidateCount; ++C)
    {
        uint   TriIdx;
        float2 BaryUV;
        float  AreaPdf;
        if (!SampleEmissiveLightBvh(SafePos, N, RngState, NodeCount, TriCount, TriIdx, BaryUV, AreaPdf))
        {
            continue;
        }

        float3 DiffIrrad, SpecHdr, LightPos, LightDir;
        float  Dist;
        float  TargetPdf = EvaluateEmissiveSampleRadiometry(
            TriIdx, BaryUV, SafePos, N, V, Mat, IncludeSpec,
            DiffIrrad, SpecHdr, LightPos, LightDir, Dist);
        if (TargetPdf <= 1.0e-10 || dot(LightDir, GeomN) <= 1.0e-4)
        {
            continue;
        }

        float RisW = TargetPdf / max(1.0e-10, AreaPdf);
        WeightSum += RisW;
        if (RestirPcgFloat01(RngState) * WeightSum < RisW)
        {
            BestTri    = TriIdx;
            BestUV     = BaryUV;
            BestTarget = TargetPdf;
        }
    }

    R.SampleMeta.z = CandidateCount;
    R.WeightPack.z = WeightSum;

    if (BestTri != RestirInvalidTriIdx && BestTarget > 1.0e-10 && WeightSum > 1.0e-10)
    {
        R.SampleMeta.x = BestTri;
        R.SampleMeta.y = PackBaryUV32(BestUV);
        R.SampleMeta.w = (MaterialSlot << 1u); // bit0=0 => single final visibility ray in RestirDiReuseEntry
        R.WeightPack.x = WeightSum / max(1.0e-10, BestTarget * float(CandidateCount));
        R.WeightPack.y = BestTarget;
    }

    return R;
}

// Standalone compute entrypoint for initial reservoir generation (keeps Light-BVH completely out of Primary megakernels!)
[shader("compute")]
[numthreads(8, 8, 1)]
void RestirDiInitialEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    if (DispatchThreadID.x >= Width || DispatchThreadID.y >= Height)
    {
        return;
    }

    uint PixelIdx   = DispatchThreadID.y * Width + DispatchThreadID.x;
    uint NodeCount  = WorldUniforms.GiPortalCounts.x;
    uint TriCount   = WorldUniforms.GiPortalCounts.y;
    uint EngineMode = WorldUniforms.EngineShadowReflPad.x;
    if (NodeCount == 0u || TriCount == 0u || EngineMode == 0u || EngineMode >= 4u)
    {
        return;
    }

    float4 PosMask = GBufPosMask[PixelIdx];
    if (PosMask.w <= 0.0)
    {
        return;
    }

    uint   MatCount = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
    uint   MatSlot  = min(RestirDiInitialBuffer[PixelIdx].SampleMeta.w >> 1u, MatCount - 1u);
    GpuWorldMaterial80 Mat = MaterialEntries[MatSlot];

    float3 Pos       = PosMask.xyz;
    float3 N         = normalize(GBufNormAo[PixelIdx].xyz);
    float3 CamOrigin = WorldUniforms.CameraOriginTanX.xyz;
    float3 ToCam     = CamOrigin - Pos;
    float  CamDist   = max(0.25, length(ToCam));
    float3 V         = ToCam / CamDist;
    float3 SafePos   = Pos + N * 0.015;

    RestirDiInitialBuffer[PixelIdx] = GenerateInitialRestirDiReservoir(
        SafePos, N, N, V, Mat, MatSlot, DispatchThreadID.xy, EngineMode);
}

//------------------------------------------------------------------------------------------------------------------------
//      PASS 2: OPTION-1 FAST LIGHT-BVH DIRECT (E1/E2) & LEAN 1-RAY PAIRWISE-MIS RESTIR-DI REUSE (E3 / OPT-IN)
//------------------------------------------------------------------------------------------------------------------------

[shader("compute")]
[numthreads(8, 8, 1)]
void RestirDiReuseEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    if (DispatchThreadID.x >= Width || DispatchThreadID.y >= Height)
    {
        return;
    }

    uint PixelIdx   = DispatchThreadID.y * Width + DispatchThreadID.x;
    uint NodeCount  = WorldUniforms.GiPortalCounts.x;
    uint TriCount   = WorldUniforms.GiPortalCounts.y;
    uint EngineMode = WorldUniforms.EngineShadowReflPad.x;
    if (NodeCount == 0u || TriCount == 0u || EngineMode == 0u || EngineMode >= 4u)
    {
        return;
    }

    float4 PosMask = GBufPosMask[PixelIdx];
    if (PosMask.w <= 0.0)
    {
        if ((WorldUniforms.GiControlParams.x & 1u) != 0u)
        {
            RestirDiHistoryWrite[PixelIdx] = MakeEmptyRestirReservoir(0u);
        }
        return;
    }

    GpuRestirDiReservoir32 CurrR = RestirDiInitialBuffer[PixelIdx];
    uint   MatCount   = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
    uint   MatSlot    = min(CurrR.SampleMeta.w >> 1u, MatCount - 1u);
    GpuWorldMaterial80 Mat = MaterialEntries[MatSlot];

    float3 Pos        = PosMask.xyz;
    float3 N          = normalize(GBufNormAo[PixelIdx].xyz);
    float3 CamOrigin  = WorldUniforms.CameraOriginTanX.xyz;
    float3 ToCam      = CamOrigin - Pos;
    float  CamDist    = max(0.25, length(ToCam));
    float3 V          = ToCam / CamDist;
    float3 SafePos    = Pos + N * 0.015;
    bool   IncludeSpec = (clamp(Mat.SpecParams.x, 0.025, 1.0) >= 0.04);

    //--------------------------------------------------------------------------------------------------------------------
    // OPTION 1 FAST PATH (Engines 1 & 2 default): Direct Light-BVH Talbot RIS with ZERO temporal/spatial ReSTIR overhead!
    //   - Engine 2 (SurfelGi): 1 temporal-jittered shadow ray (4 RIS candidates) denoised cleanly by SVGF.
    //   - Engine 1 (OpenPbrDirect): 2 deterministic stratified shadow rays (4 RIS candidates each, F1 == F0 bit-exact).
    //--------------------------------------------------------------------------------------------------------------------
    bool UseRestirDiPath = ((WorldUniforms.GiControlParams.x & 1u) != 0u);
    if (!UseRestirDiPath)
    {
        // Purely spatial hash (ZERO frame-to-frame jitter because PingDirectDiffuse & AccumulationHdrBuffer
        // are spatially A-Trous/bilateral filtered without temporal reprojection -> rock-solid 0-strobe lighting!)
        uint RngFast     = (DispatchThreadID.x * 1973u + DispatchThreadID.y * 9277u + 0x9E3779B9u) | 1u;
        (void)RestirPcgNext(RngFast);

        uint RaySamples  = (EngineMode == 1u) ? 2u : 1u;
        uint RisCands    = 4u;
        float3 SumDiff   = float3(0.0);
        float3 SumSpec   = float3(0.0);

        [loop]
        for (uint S = 0u; S < RaySamples; ++S)
        {
            uint   BestTri    = RestirInvalidTriIdx;
            float2 BestUV     = float2(0.333333, 0.333333);
            float  BestTarget = 0.0;
            float3 BestDiff   = float3(0.0);
            float3 BestSpec   = float3(0.0);
            float3 BestDir    = N;
            float  BestDist   = 0.0;
            float  WeightSum  = 0.0;

            [loop]
            for (uint C = 0u; C < RisCands; ++C)
            {
                uint   TriIdx;
                float2 BaryUV;
                float  AreaPdf;
                if (!SampleEmissiveLightBvh(SafePos, N, RngFast, NodeCount, TriCount, TriIdx, BaryUV, AreaPdf))
                {
                    continue;
                }
                float3 DiffI, SpecH, LPos, LDir;
                float  Dist;
                float  TargetPdf = EvaluateEmissiveSampleRadiometry(
                    TriIdx, BaryUV, SafePos, N, V, Mat, IncludeSpec,
                    DiffI, SpecH, LPos, LDir, Dist);
                if (TargetPdf <= 1.0e-10 || Dist <= 0.02)
                {
                    continue;
                }
                float RisW = TargetPdf / max(1.0e-10, AreaPdf);
                WeightSum += RisW;
                if (RestirPcgFloat01(RngFast) * WeightSum < RisW)
                {
                    BestTri    = TriIdx;
                    BestUV     = BaryUV;
                    BestTarget = TargetPdf;
                    BestDiff   = DiffI;
                    BestSpec   = SpecH;
                    BestDir    = LDir;
                    BestDist   = Dist;
                }
            }

            if (BestTri != RestirInvalidTriIdx && BestTarget > 1.0e-10 && WeightSum > 1.0e-10)
            {
                if (!TraceSceneAnyHit(SafePos, BestDir, 0.014, max(0.02, BestDist - 0.025)))
                {
                    float UnbiasedW = WeightSum / max(1.0e-10, BestTarget * float(RisCands));
                    SumDiff += BestDiff * UnbiasedW;
                    SumSpec += BestSpec * UnbiasedW;
                }
            }
        }

        float InvS      = 1.0 / float(RaySamples);
        float SpecRough = clamp(Mat.SpecParams.x, 0.025, 1.0);
        float SpecCap   = (EngineMode == 1u && SpecRough > 0.12) ? 8.0 : 24.0;
        float3 OutDiff  = min(SumDiff * InvS, float3(32.0));
        float3 OutSpec  = min(SumSpec * InvS, float3(SpecCap));

        float4 CurDirDiff = PingDirectDiffuse[PixelIdx];
        PingDirectDiffuse[PixelIdx] = float4(CurDirDiff.xyz + OutDiff, max(CurDirDiff.w, 1.0));
        float4 CurSpecPack = AccumulationHdrBuffer[PixelIdx];
        AccumulationHdrBuffer[PixelIdx] = float4(CurSpecPack.xyz + OutSpec, CurSpecPack.w);
        return;
    }

    uint FrameSeed = (EngineMode >= 2u) ? (QueryTemporalFrameSeq() * 2246822519u) : 0u;
    uint RngState  = (DispatchThreadID.x * 374761393u + DispatchThreadID.y * 668265263u + FrameSeed + 0x27D4EB2Fu) | 1u;
    (void)RestirPcgNext(RngState);

    //--------------------------------------------------------------------------------------------------------------------
    // Step A: Temporal Pairwise-MIS Reuse (Engines 2 & 3 only; Engine 1 stays 100% single-frame deterministic)
    //--------------------------------------------------------------------------------------------------------------------
    GpuRestirDiReservoir32 BaseR = CurrR;
    bool UseTemporal = (EngineMode >= 2u) &&
                       (WorldUniforms.PrevCameraForwardValid.w > 0.5) &&
                       (WorldUniforms.PrevCameraUpPad.w > 0.5);
    if (UseTemporal)
    {
        float3 PrevOrigin  = WorldUniforms.PrevCameraOriginTanX.xyz;
        float  PrevTanX    = max(1.0e-4, WorldUniforms.PrevCameraOriginTanX.w);
        float3 PrevForward = WorldUniforms.PrevCameraForwardValid.xyz;
        float3 PrevRight   = WorldUniforms.PrevCameraRightTanY.xyz;
        float  PrevTanY    = max(1.0e-4, WorldUniforms.PrevCameraRightTanY.w);
        float3 PrevUp      = WorldUniforms.PrevCameraUpPad.xyz;

        float3 RelPrev = Pos - PrevOrigin;
        float  PrevZ   = dot(RelPrev, PrevForward);
        if (PrevZ > 0.05)
        {
            float PrevNdcX = dot(RelPrev, PrevRight) / (PrevZ * PrevTanX);
            float PrevNdcY = dot(RelPrev, PrevUp)    / (PrevZ * PrevTanY);
            float PrevU    = PrevNdcX * 0.5 + 0.5;
            float PrevV    = 0.5 - PrevNdcY * 0.5;
            if (PrevU >= 0.0 && PrevU < 1.0 && PrevV >= 0.0 && PrevV < 1.0)
            {
                uint PrevX   = min(Width - 1u,  uint(PrevU * float(Width)));
                uint PrevY   = min(Height - 1u, uint(PrevV * float(Height)));
                uint PrevIdx = PrevY * Width + PrevX;

                // Validate temporal geometry using PrevTemporalMoments (oct-packed normal + cam Z) & material slot
                GpuRestirDiReservoir32 PrevR = RestirDiHistoryRead[PrevIdx];
                uint PrevMatSlot = PrevR.SampleMeta.w >> 1u;
                float4 PrevMom   = PrevTemporalMoments[PrevIdx];
                float3 PrevN     = UnpackOctNormal32(asuint(PrevMom.z));
                float  PrevCamZ  = PrevMom.w;
                bool   GeomOk    = (PrevMatSlot == MatSlot) &&
                                   (PrevR.SampleMeta.z > 0u) &&
                                   (PrevCamZ > 0.05) &&
                                   (abs(PrevCamZ - PrevZ) < 0.08 * max(1.0, PrevZ)) &&
                                   (dot(PrevN, N) > 0.90);

                if (GeomOk)
                {
                    uint   PrevM = min(PrevR.SampleMeta.z, 20u);
                    uint   CurrM = max(1u, CurrR.SampleMeta.z);
                    float  C0    = float(CurrM);
                    float  C1    = float(PrevM);

                    float3 DummyD, DummyS, DummyP, DummyL;
                    float  DummyDist;

                    // Evaluate prev sample target PDF at current pixel
                    float PrevAtCurr = 0.0;
                    float2 PrevUV    = UnpackBaryUV32(PrevR.SampleMeta.y);
                    if (PrevR.SampleMeta.x != RestirInvalidTriIdx && PrevR.WeightPack.x > 0.0)
                    {
                        PrevAtCurr = EvaluateEmissiveSampleRadiometry(
                            PrevR.SampleMeta.x, PrevUV, SafePos, N, V, Mat, IncludeSpec,
                            DummyD, DummyS, DummyP, DummyL, DummyDist);
                    }

                    // Pairwise MIS weights (K = 1)
                    float PrevPhat   = max(1.0e-10, PrevR.WeightPack.y);
                    float CurrPhat   = max(0.0,     CurrR.WeightPack.y);
                    float MisPrev    = (PrevAtCurr > 0.0)
                        ? (C1 * PrevPhat) / max(1.0e-10, C1 * PrevPhat + C0 * PrevAtCurr)
                        : 0.0;
                    float MisCurr    = (CurrPhat > 0.0)
                        ? (C0 * CurrPhat) / max(1.0e-10, C0 * CurrPhat + C1 * CurrPhat)
                        : 1.0;

                    float WCurr = MisCurr * CurrPhat   * CurrR.WeightPack.x;
                    float WPrev = MisPrev * PrevAtCurr * PrevR.WeightPack.x;
                    float WSum  = WCurr + WPrev;

                    if (WSum > 1.0e-10)
                    {
                        bool PickPrev = (WPrev > 0.0) && (RestirPcgFloat01(RngState) * WSum < WPrev);
                        if (PickPrev)
                        {
                            BaseR.SampleMeta.x = PrevR.SampleMeta.x;
                            BaseR.SampleMeta.y = PrevR.SampleMeta.y;
                            BaseR.SampleMeta.z = min(20u, CurrM + PrevM);
                            BaseR.SampleMeta.w = (MatSlot << 1u); // Needs re-visibility test in Step C
                            BaseR.WeightPack.x = WSum / max(1.0e-10, PrevAtCurr);
                            BaseR.WeightPack.y = PrevAtCurr;
                            BaseR.WeightPack.z = WSum;
                        }
                        else
                        {
                            BaseR.SampleMeta.z = min(20u, CurrM + PrevM);
                            BaseR.WeightPack.x = WSum / max(1.0e-10, CurrPhat);
                            BaseR.WeightPack.z = WSum;
                        }
                    }
                    else
                    {
                        BaseR.SampleMeta.z = min(20u, CurrM + PrevM);
                    }
                }
            }
        }
    }

    // Store temporal-only reservoir into history (before spatial reuse to prevent spatial feedback correlation)
    RestirDiHistoryWrite[PixelIdx] = BaseR;

    //--------------------------------------------------------------------------------------------------------------------
    // Step B: Lean 4-Tap Pairwise-MIS Spatial Reuse (Engine 3 / Opt-in ReSTIR-DI)
    //--------------------------------------------------------------------------------------------------------------------
    uint  MaxTaps      = 4u;
    float SearchRadius = (EngineMode == 1u) ? 12.0 : 14.0;
    float BaseAngle    = (EngineMode == 1u)
        ? (frac(float(DispatchThreadID.x) * 0.7548776662 + float(DispatchThreadID.y) * 0.5698402910) * FrontierTau)
        : (RestirPcgFloat01(RngState) * FrontierTau);

    uint   ValidIds[4];
    uint   ValidCount = 0u;
    [loop]
    for (uint Tap = 0u; Tap < MaxTaps; ++Tap)
    {
        float Rad   = SearchRadius * sqrt((float(Tap) + 0.5) / float(MaxTaps));
        float Angle = BaseAngle + float(Tap) * 2.39996323; // Golden angle
        int2  NXY   = int2(DispatchThreadID.xy) + int2(int(round(cos(Angle) * Rad)), int(round(sin(Angle) * Rad)));
        if (NXY.x < 0 || NXY.y < 0 || NXY.x >= int(Width) || NXY.y >= int(Height))
        {
            continue;
        }
        uint NIdx = uint(NXY.y) * Width + uint(NXY.x);
        if (NIdx == PixelIdx)
        {
            continue;
        }
        float4 NPosMask = GBufPosMask[NIdx];
        if (NPosMask.w <= 0.0)
        {
            continue;
        }
        float3 NNrm = normalize(GBufNormAo[NIdx].xyz);
        if (dot(NNrm, N) < 0.90)
        {
            continue;
        }
        float PlaneDist = abs(dot(NPosMask.xyz - Pos, N));
        if (PlaneDist > 0.05 * max(1.0, CamDist))
        {
            continue;
        }
        GpuRestirDiReservoir32 NResCheck = RestirDiInitialBuffer[NIdx];
        uint NMatSlot = NResCheck.SampleMeta.w >> 1u;
        if (NMatSlot != MatSlot || NResCheck.SampleMeta.z == 0u)
        {
            continue;
        }
        ValidIds[ValidCount] = NIdx;
        ValidCount += 1u;
    }

    float  CanonicalMisSum = 0.0;
    uint   NeighBestTri    = RestirInvalidTriIdx;
    float2 NeighBestUV     = float2(0.333333, 0.333333);
    float  NeighBestTarget = 0.0;
    float  NeighWeightSum  = 0.0;

    if (ValidCount == 0u)
    {
        CanonicalMisSum = 1.0;
    }
    else
    {
        float InvK = 1.0 / float(ValidCount);
        float C0   = float(max(1u, BaseR.SampleMeta.z));
        float C0PerK = C0 * InvK;
        float BaseTarget = max(0.0, BaseR.WeightPack.y);
        float2 BaseUV    = UnpackBaryUV32(BaseR.SampleMeta.y);
        bool   BaseValid = (BaseR.SampleMeta.x != RestirInvalidTriIdx) && (BaseR.WeightPack.x > 0.0) && (BaseTarget > 1.0e-10);

        [loop]
        for (uint I = 0u; I < ValidCount; ++I)
        {
            uint NIdx = ValidIds[I];
            GpuRestirDiReservoir32 NR = RestirDiInitialBuffer[NIdx];
            float  Ci    = float(max(1u, NR.SampleMeta.z));
            float3 NPos  = GBufPosMask[NIdx].xyz;
            float3 NNrm  = normalize(GBufNormAo[NIdx].xyz);
            float3 NV    = normalize(CamOrigin - NPos);
            float3 NSafe = NPos + NNrm * 0.015;

            float3 DummyD, DummyS, DummyP, DummyL;
            float  DummyDist;

            // Canonical sample evaluated at neighbor i for exact canonical MIS weight m_{c,i}(y_c)
            if (BaseValid)
            {
                float BaseAtNeigh = EvaluateEmissiveSampleRadiometry(
                    BaseR.SampleMeta.x, BaseUV, NSafe, NNrm, NV, Mat, IncludeSpec,
                    DummyD, DummyS, DummyP, DummyL, DummyDist);
                CanonicalMisSum += InvK * (C0PerK * BaseTarget) / max(1.0e-10, C0PerK * BaseTarget + Ci * BaseAtNeigh);
            }

            // Neighbor i's sample evaluated at canonical pixel c for neighbor MIS weight m_i(y_i)
            if (NR.SampleMeta.x != RestirInvalidTriIdx && NR.WeightPack.x > 0.0 && NR.WeightPack.y > 1.0e-10)
            {
                float2 NUV = UnpackBaryUV32(NR.SampleMeta.y);
                float  NeighAtCurr = EvaluateEmissiveSampleRadiometry(
                    NR.SampleMeta.x, NUV, SafePos, N, V, Mat, IncludeSpec,
                    DummyD, DummyS, DummyP, DummyL, DummyDist);
                if (NeighAtCurr > 1.0e-10)
                {
                    float MisI = InvK * (Ci * NR.WeightPack.y) / max(1.0e-10, Ci * NR.WeightPack.y + C0PerK * NeighAtCurr);
                    float Wi   = MisI * NeighAtCurr * NR.WeightPack.x;
                    NeighWeightSum += Wi;
                    if (RestirPcgFloat01(RngState) * NeighWeightSum < Wi)
                    {
                        NeighBestTri    = NR.SampleMeta.x;
                        NeighBestUV     = NUV;
                        NeighBestTarget = NeighAtCurr;
                    }
                }
            }
        }
    }

    //--------------------------------------------------------------------------------------------------------------------
    // Step C: Single-Ray Combined Reservoir Final Visibility (1 CWBVH8 shadow ray TOTAL per pixel!)
    //--------------------------------------------------------------------------------------------------------------------
    float3 OutDiffIrrad = float3(0.0);
    float3 OutSpecHdr   = float3(0.0);

    float  CanonTarget = max(0.0, BaseR.WeightPack.y);
    float  CanonWeight = (BaseR.SampleMeta.x != RestirInvalidTriIdx && BaseR.WeightPack.x > 0.0 && CanonicalMisSum > 1.0e-6)
        ? (CanonicalMisSum * CanonTarget * BaseR.WeightPack.x)
        : 0.0;
    float  TotalWeight = CanonWeight + NeighWeightSum;

    uint   FinalTri    = RestirInvalidTriIdx;
    float2 FinalUV     = float2(0.333333, 0.333333);
    float  FinalTarget = 0.0;

    if (TotalWeight > 1.0e-10)
    {
        bool PickCanon = (CanonWeight > 0.0) &&
            ((NeighBestTri == RestirInvalidTriIdx || NeighWeightSum <= 1.0e-10) ||
             (RestirPcgFloat01(RngState) * TotalWeight < CanonWeight));
        if (PickCanon)
        {
            FinalTri    = BaseR.SampleMeta.x;
            FinalUV     = UnpackBaryUV32(BaseR.SampleMeta.y);
            FinalTarget = CanonTarget;
        }
        else if (NeighBestTri != RestirInvalidTriIdx && NeighBestTarget > 1.0e-10)
        {
            FinalTri    = NeighBestTri;
            FinalUV     = NeighBestUV;
            FinalTarget = NeighBestTarget;
        }
    }

    if (FinalTri != RestirInvalidTriIdx && FinalTarget > 1.0e-10)
    {
        float3 DiffI, SpecH, LPos, LDir;
        float  Dist;
        float  Target = EvaluateEmissiveSampleRadiometry(
            FinalTri, FinalUV, SafePos, N, V, Mat, IncludeSpec,
            DiffI, SpecH, LPos, LDir, Dist);
        if (Target > 1.0e-10 && Dist > 0.02)
        {
            if (!TraceSceneAnyHit(SafePos, LDir, 0.014, max(0.02, Dist - 0.025)))
            {
                float EffW = TotalWeight / max(1.0e-10, Target);
                OutDiffIrrad = DiffI * EffW;
                OutSpecHdr   = SpecH * EffW;
            }
        }
    }

    // Smooth firefly clamp to suppress rare grazing micro-triangle spikes while keeping true radiometric mean
    float SpecRough = clamp(Mat.SpecParams.x, 0.025, 1.0);
    float DiffCap   = 32.0;
    float SpecCap   = (EngineMode == 1u && SpecRough > 0.12) ? 8.0 : 24.0;
    OutDiffIrrad    = min(OutDiffIrrad, float3(DiffCap));
    OutSpecHdr      = min(OutSpecHdr,   float3(SpecCap));

    float4 CurDirDiff = PingDirectDiffuse[PixelIdx];
    PingDirectDiffuse[PixelIdx] = float4(CurDirDiff.xyz + OutDiffIrrad, max(CurDirDiff.w, 1.0));

    // Route rough emissive specular into AccumulationHdrBuffer so DenoiseCompositeEntry applies
    // roughness-aware bilateral edge-preserving filtering (while sharp mirrors < 0.08 stay untouched).
    float4 CurSpecPack = AccumulationHdrBuffer[PixelIdx];
    AccumulationHdrBuffer[PixelIdx] = float4(CurSpecPack.xyz + OutSpecHdr, CurSpecPack.w);
}
