/*============================================================================================================================================
                                                        MESHTHUMBNAILPBRRASTER.SLANG
============================================================================================================================================*/
// Pure-GPU hardware-rasterized OpenPBR Mesh Screenshot Photographer for Outliner geometry icons (2x SSAA 256x256 -> 128x128 RGBA8).
// Renders the actual placed scene mesh triangles with their real per-triangle OpenPBR materials under 3-point studio lighting + softbox IBL.

struct GpuMeshThumbVertex
{
    float4 PosMatIdx; // xyz = local position [m], w = asfloat(materialIndex)
    float4 NormalPad; // xyz = creased smooth vertex normal, w = unused
};

struct GpuMeshThumbMaterial
{
    float4 BaseColorMetallic;  // rgb = linear base color, a = metallic [0..1]
    float4 RoughCoatTransEmit; // x = roughness, y = clearcoat, z = transmission, w = emissionNits
    float4 EmissionColorPad;   // rgb = linear emission tint, a = clearcoatRoughness
};

struct MeshThumbPushConstants
{
    float4 CamOriginTanHalf; // [16 B] - xyz = local camera position, w = tan(fovY * 0.5)
    float4 CamRightNearZ;    // [16 B] - xyz = camera right basis,    w = NearZ
    float4 CamUpFarZ;        // [16 B] - xyz = camera up basis,       w = FarZ
    float4 CamForwardMinZ;   // [16 B] - xyz = camera forward basis,  w = mesh local BoundsMin.z
    float4 SpanZMatCountPad; // [16 B] - x = BoundsSpanZ, y = asfloat(MaterialCount), z = 0, w = 0
};

[[vk::push_constant]]
ConstantBuffer<MeshThumbPushConstants> ThumbPC;

[[vk::binding(0, 0)]]
StructuredBuffer<GpuMeshThumbVertex> MeshVertexBuffer;

[[vk::binding(1, 0)]]
StructuredBuffer<GpuMeshThumbMaterial> MeshMaterialBuffer;

static const float kPi = 3.14159265359;

// ---------------------------------------------------------------------------------------------------------------------
// Backdrop Pass (Full-screen dark studio vignette so bright and dark PBR meshes both read cleanly in the Outliner)
// ---------------------------------------------------------------------------------------------------------------------

struct BackdropVarying
{
    float4 ClipPos : SV_Position;
    float2 Uv      : TEXCOORD0;
};

[shader("vertex")]
BackdropVarying MeshThumbBackdropVertexEntry(uint VertexId : SV_VertexID)
{
    BackdropVarying Out;
    float2 Pos = float2((VertexId == 1u) ? 3.0 : -1.0, (VertexId == 2u) ? 3.0 : -1.0);
    Out.ClipPos = float4(Pos, 0.9999, 1.0);
    Out.Uv      = Pos * 0.5 + 0.5;
    return Out;
}

float3 LinearToSrgb(float3 Lin)
{
    float3 C = max(Lin, float3(0.0));
    float3 Lo = C * 12.92;
    float3 Hi = 1.055 * pow(C, float3(1.0 / 2.4)) - 0.055;
    return saturate(lerp(Lo, Hi, step(float3(0.0031308), C)));
}

float3 ToneMapAcesFilmic(float3 X)
{
    float3 A = X * (2.51 * X + 0.03);
    float3 B = X * (2.43 * X + 0.59) + 0.14;
    return saturate(A / max(B, float3(1.0e-5)));
}

[shader("fragment")]
float4 MeshThumbBackdropFragmentEntry(BackdropVarying In) : SV_Target0
{
    float2 P      = In.Uv * 2.0 - 1.0;
    float  R      = length(P);
    float  Radial = saturate(1.0 - R * 0.68);
    float  FloorH = saturate((In.Uv.y - 0.56) * 2.4);

    // Subtle dark slate studio cyclorama backdrop with soft overhead falloff & gentle floor grounding
    float3 TopCol    = float3(0.022, 0.025, 0.031);
    float3 CenterCol = float3(0.044, 0.049, 0.059);
    float3 FloorCol  = float3(0.017, 0.019, 0.024);
    float3 Lin       = lerp(TopCol, CenterCol, Radial * Radial);
    Lin              = lerp(Lin, FloorCol, FloorH * 0.55);

    // Soft elliptical grounding shadow beneath the hero object silhouette
    float2 ShadowP   = float2(P.x * 1.18, (P.y - 0.54) * 3.15);
    float  ShadowD   = dot(ShadowP, ShadowP);
    float  ShadowAtt = 1.0 - 0.42 * exp(-ShadowD * 2.4);
    Lin             *= ShadowAtt;

    return float4(LinearToSrgb(ToneMapAcesFilmic(Lin)), 1.0);
}

// ---------------------------------------------------------------------------------------------------------------------
// OpenPBR Mesh Pass (Real mesh triangles + real per-triangle materials + 3-point studio PBR lighting + softbox IBL)
// ---------------------------------------------------------------------------------------------------------------------

struct MeshThumbVarying
{
    float4            ClipPos   : SV_Position;
    float3            LocalPos  : TEXCOORD0;
    float3            Normal    : TEXCOORD1;
    nointerpolation uint MatIdx : TEXCOORD2;
};

[shader("vertex")]
MeshThumbVarying MeshThumbVertexEntry(uint VertexId : SV_VertexID)
{
    GpuMeshThumbVertex V = MeshVertexBuffer[VertexId];
    MeshThumbVarying Out;
    Out.LocalPos = V.PosMatIdx.xyz;
    Out.Normal   = V.NormalPad.xyz;
    Out.MatIdx   = asuint(V.PosMatIdx.w);

    float3 Rel   = V.PosMatIdx.xyz - ThumbPC.CamOriginTanHalf.xyz;
    float  Vx    = dot(Rel, ThumbPC.CamRightNearZ.xyz);
    float  Vy    = dot(Rel, ThumbPC.CamUpFarZ.xyz);
    float  Vz    = dot(Rel, ThumbPC.CamForwardMinZ.xyz);
    float  TanH  = max(1.0e-5, ThumbPC.CamOriginTanHalf.w);
    float  ZNear = max(1.0e-4, ThumbPC.CamRightNearZ.w);
    float  ZFar  = max(ZNear + 0.1, ThumbPC.CamUpFarZ.w);

    float ClipX  =  Vx / TanH;
    float ClipY  = -Vy / TanH;
    float ClipZ  = (ZFar * (Vz - ZNear)) / (ZFar - ZNear);
    Out.ClipPos  = float4(ClipX, ClipY, ClipZ, Vz);
    return Out;
}

float DistributionGgx(float NdotH, float Alpha)
{
    float A2  = Alpha * Alpha;
    float D   = NdotH * NdotH * (A2 - 1.0) + 1.0;
    return A2 / max(1.0e-5, kPi * D * D);
}

float GeometrySchlickGgx(float NdotX, float K)
{
    return NdotX / max(1.0e-5, NdotX * (1.0 - K) + K);
}

float GeometrySmith(float NdotV, float NdotL, float Roughness)
{
    float R = Roughness + 1.0;
    float K = (R * R) * 0.125;
    return GeometrySchlickGgx(NdotV, K) * GeometrySchlickGgx(NdotL, K);
}

float3 FresnelSchlick(float CosTheta, float3 F0)
{
    float T  = saturate(1.0 - CosTheta);
    float T2 = T * T;
    return F0 + (1.0 - F0) * (T2 * T2 * T);
}

float3 EvaluateStudioSoftboxIbl(float3 Dir, float Roughness, float3 CamR, float3 CamU, float3 CamF)
{
    // Express reflection direction in camera-aligned studio coordinates so softboxes always frame the hero mesh cleanly
    float X = dot(Dir, CamR);
    float Y = dot(Dir, CamU);
    float Z = dot(Dir, CamF); // +Z points from camera into scene, -Z points back toward camera

    // Base studio cyclorama dome gradient
    float UpW     = saturate(Y * 0.5 + 0.5);
    float3 Dome   = lerp(float3(0.08, 0.09, 0.11), float3(0.32, 0.36, 0.44), pow(UpW, 0.75));

    // Overhead key softbox panel (slightly upper-right-front)
    float KeyDot  = saturate(dot(normalize(float3(X, Y, Z)), normalize(float3(0.38, 0.78, -0.49))));
    float KeyExp  = lerp(68.0, 4.0, Roughness * Roughness);
    float3 KeyBox = float3(1.55, 1.48, 1.38) * pow(KeyDot, KeyExp) * lerp(1.55, 0.45, Roughness);

    // Side cool strip softbox (left-front fill reflection for crisp automotive fender crease highlights)
    float StripDot  = saturate(dot(normalize(float3(X, Y, Z)), normalize(float3(-0.76, 0.42, -0.49))));
    float StripExp  = lerp(40.0, 3.0, Roughness * Roughness);
    float3 StripBox = float3(0.74, 0.88, 1.12) * pow(StripDot, StripExp) * lerp(1.10, 0.32, Roughness);

    // Horizon studio cyclorama band
    float Horizon   = exp(-abs(Y) * lerp(11.0, 2.5, Roughness));
    Dome           += float3(0.18, 0.21, 0.26) * Horizon * (1.0 - 0.5 * Roughness);

    return Dome + KeyBox + StripBox;
}

float3 EvaluateDirectPbrLight(
    float3 N,
    float3 V,
    float3 L,
    float3 LightRad,
    float3 BaseColor,
    float  Metallic,
    float  Roughness,
    float  Clearcoat,
    float  CoatRough,
    float3 F0)
{
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 1.0e-5)
    {
        return float3(0.0);
    }
    float  NdotV = max(dot(N, V), 1.0e-4);
    float3 H     = normalize(V + L);
    float  NdotH = max(dot(N, H), 0.0);
    float  VdotH = max(dot(V, H), 0.0);

    float  Alpha = max(0.02, Roughness * Roughness);
    float  D     = DistributionGgx(NdotH, Alpha);
    float  G     = GeometrySmith(NdotV, NdotL, Roughness);
    float3 F     = FresnelSchlick(VdotH, F0);

    float3 Spec  = (D * G * F) / max(1.0e-4, 4.0 * NdotV * NdotL);
    float3 Kd    = (1.0 - F) * (1.0 - Metallic);
    float3 Diff  = Kd * BaseColor / kPi;

    float3 Out   = (Diff + Spec) * LightRad * NdotL;

    if (Clearcoat > 1.0e-3)
    {
        float  CAlpha = max(0.015, CoatRough * CoatRough);
        float  Dc     = DistributionGgx(NdotH, CAlpha);
        float  Gc     = GeometrySmith(NdotV, NdotL, CoatRough);
        float  Fc     = 0.04 + 0.96 * pow(saturate(1.0 - VdotH), 5.0);
        float  CSpec  = (Dc * Gc * Fc) / max(1.0e-4, 4.0 * NdotV * NdotL);
        Out          += float3(CSpec * Clearcoat) * LightRad * NdotL;
    }

    return Out;
}

[shader("fragment")]
float4 MeshThumbFragmentEntry(MeshThumbVarying In) : SV_Target0
{
    uint MatCount = max(1u, asuint(ThumbPC.SpanZMatCountPad.y));
    uint SafeMat  = min(In.MatIdx, MatCount - 1u);
    GpuMeshThumbMaterial Mat = MeshMaterialBuffer[SafeMat];

    float3 BaseColor = saturate(Mat.BaseColorMetallic.rgb);
    float  Metallic  = saturate(Mat.BaseColorMetallic.a);
    float  Roughness = clamp(Mat.RoughCoatTransEmit.x, 0.04, 0.98);
    float  Clearcoat = saturate(Mat.RoughCoatTransEmit.y);
    float  Trans     = saturate(Mat.RoughCoatTransEmit.z);
    float  EmitNits  = max(0.0, Mat.RoughCoatTransEmit.w);
    float3 EmitTint  = max(float3(0.0), Mat.EmissionColorPad.rgb);
    float  CoatRough = clamp(Mat.EmissionColorPad.a, 0.03, 0.45);

    float3 CamPos = ThumbPC.CamOriginTanHalf.xyz;
    float3 V      = normalize(CamPos - In.LocalPos);

    // Use interpolated smooth normal; fallback to screen-space geometric normal if degenerate, and keep two-sided
    float  NLenSq = dot(In.Normal, In.Normal);
    float3 N      = (NLenSq > 1.0e-6)
        ? (In.Normal * rsqrt(NLenSq))
        : normalize(cross(ddx(In.LocalPos), ddy(In.LocalPos)));
    if (dot(N, V) < 0.0)
    {
        N = -N;
    }

    // Orthonormal camera studio basis for camera-locked 3-point key/fill/rim lights
    float3 CamR = normalize(ThumbPC.CamRightNearZ.xyz);
    float3 CamU = normalize(ThumbPC.CamUpFarZ.xyz);
    float3 CamF = normalize(ThumbPC.CamForwardMinZ.xyz);

    // For transmissive glass (windshields, lenses, glass props), render dark tinted glass interior + crisp Fresnel IBL
    float3 EffBase = BaseColor;
    float  EffRough = Roughness;
    if (Trans > 0.12)
    {
        EffBase  = lerp(BaseColor, BaseColor * 0.24 + float3(0.03, 0.05, 0.07), Trans);
        EffRough = min(Roughness, 0.10);
        Clearcoat = max(Clearcoat, 0.65 * Trans);
    }

    float3 F0 = lerp(float3(0.04), EffBase, Metallic);

    // Classic 3-point studio lighting locked to the camera frame
    float3 KeyDir  = normalize(CamR *  0.56 + CamU *  0.64 - CamF * 0.52);
    float3 FillDir = normalize(CamR * -0.76 + CamU *  0.26 - CamF * 0.59);
    float3 RimDir  = normalize(CamR * -0.28 + CamU *  0.68 + CamF * 0.68);

    float3 Color = float3(0.0);
    Color += EvaluateDirectPbrLight(N, V, KeyDir,  float3(3.15, 3.04, 2.86), EffBase, Metallic, EffRough, Clearcoat, CoatRough, F0);
    Color += EvaluateDirectPbrLight(N, V, FillDir, float3(1.12, 1.24, 1.44), EffBase, Metallic, EffRough, Clearcoat, CoatRough, F0);
    Color += EvaluateDirectPbrLight(N, V, RimDir,  float3(1.85, 1.98, 2.18), EffBase, Metallic, EffRough, Clearcoat, CoatRough, F0);

    // Soft studio IBL (diffuse hemisphere + glossy specular reflection)
    float  NdotV   = max(dot(N, V), 1.0e-4);
    float3 R       = reflect(-V, N);
    float3 F_Ibl   = FresnelSchlick(NdotV, F0);
    float3 KdIbl   = (1.0 - F_Ibl) * (1.0 - Metallic);
    float3 DiffIbl = EvaluateStudioSoftboxIbl(N, 0.92, CamR, CamU, CamF);
    float3 SpecIbl = EvaluateStudioSoftboxIbl(R, EffRough, CamR, CamU, CamF);
    float  EnvFade = 1.0 - 0.45 * EffRough;
    Color         += KdIbl * EffBase * DiffIbl * 0.85 + F_Ibl * SpecIbl * EnvFade * 1.18;

    if (Clearcoat > 1.0e-3)
    {
        float  FcIbl   = 0.04 + 0.96 * pow(saturate(1.0 - NdotV), 5.0);
        float3 CoatIbl = EvaluateStudioSoftboxIbl(R, CoatRough, CamR, CamU, CamF);
        Color         += CoatIbl * (FcIbl * Clearcoat * 1.05);
    }

    // Subtle ground-proximity contact AO so wheels/feet/bases have realistic weight
    float NormH    = saturate((In.LocalPos.z - ThumbPC.CamForwardMinZ.w) / max(0.01, ThumbPC.SpanZMatCountPad.x));
    float GroundAo = lerp(0.74, 1.0, smoothstep(0.0, 0.22, NormH));
    Color         *= GroundAo;

    // Subtle grazing silhouette rim lift so very dark obsidian/rubber/anodized meshes read crisply at 18px Outliner size
    float RimLift  = pow(saturate(1.0 - NdotV), 2.8);
    Color         += float3(0.14, 0.17, 0.21) * RimLift * (0.55 + 0.45 * (1.0 - EffRough));

    // Self-emission (softboxes, emissive orbs, tail lights, headlights)
    if (EmitNits > 1.0e-3)
    {
        float EmitScale = min(2.4, 0.35 + log2(1.0 + EmitNits) * 0.45);
        Color += EmitTint * EmitScale;
    }

    return float4(LinearToSrgb(ToneMapAcesFilmic(Color)), 1.0);
}
