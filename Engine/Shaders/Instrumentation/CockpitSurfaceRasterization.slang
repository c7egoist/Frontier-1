/*============================================================================================================================================
                                                 COCKPITSURFACERASTERIZATION.SLANG
============================================================================================================================================*/
// 🧩 Post-world 3D diegetic cockpit LCD/OLED surface & collimated windshield virtual-image HUD rasterizer (zero GI coupling)

//------------------------------------------------------------------------------------------------------------------------
//                                                    UNIFORM & BUFFER LAYOUTS
//------------------------------------------------------------------------------------------------------------------------

struct CockpitSurfaceDescriptor
{
    float4 OriginLuminanceGain;   // xyz = World bottom-left corner [m], w = LuminanceGain [cd/m2 scale]
    float4 RightAxisWidthMeters;  // xyz = Unit right vector, w = PhysicalWidth [m]
    float4 UpAxisHeightMeters;    // xyz = Unit up vector, w = PhysicalHeight [m]
    float4 VirtualPlaneOriginDist;// xyz = Collimated virtual image center [m], w = CollimatedSpanScale
    float4 TouchCursorPacked;     // xy = NormalizedTouchUV [0..1], z = HoverActive (0/1), w = PressPulse [0..1]
    uint4  SurfaceModePacked;     // x = SurfaceSlot (0=WindshieldHud, 1=Cluster, 2=Hmi), y = CollimatedOptical (0/1), z = Enabled, w = Reserved
};

struct CockpitProjectionUniformBlock
{
    float4x4                 ViewProjection;
    float4                   CameraOriginExposure; // xyz = CameraOriginWorld [m], w = PostExposureScale
    CockpitSurfaceDescriptor Surfaces[4];
};

[[vk::binding(0, 0)]] ConstantBuffer<CockpitProjectionUniformBlock> ProjectionUniforms;
[[vk::binding(1, 0)]] Sampler2D                                     WindshieldHudTarget;
[[vk::binding(2, 0)]] Sampler2D                                     InstrumentClusterTarget;
[[vk::binding(3, 0)]] Sampler2D                                     CenterConsoleHmiTarget;
[[vk::binding(4, 0)]] Sampler2D                                     DashboardWidgetTarget;

struct CockpitVertexOutput
{
    float4               ClipPosition   : SV_Position;
    float3               WorldPosition  : TEXCOORD0;
    float3               SurfaceNormal  : TEXCOORD1;
    float2               ApertureUv     : TEXCOORD2;
    nointerpolation uint SurfaceOrdinal : TEXCOORD3;
};

float4 SampleRegisteredSurface(uint SurfaceOrdinal, float2 SampleUv)
{
    if (SurfaceOrdinal == 0u)
    {
        return WindshieldHudTarget.Sample(SampleUv);
    }
    if (SurfaceOrdinal == 1u)
    {
        return InstrumentClusterTarget.Sample(SampleUv);
    }
    if (SurfaceOrdinal == 2u)
    {
        return CenterConsoleHmiTarget.Sample(SampleUv);
    }
    return DashboardWidgetTarget.Sample(SampleUv);
}

//------------------------------------------------------------------------------------------------------------------------
//                                                      VERTEX SHADER
//------------------------------------------------------------------------------------------------------------------------

[shader("vertex")]
CockpitVertexOutput VertexEntry(uint VertexID : SV_VulkanVertexID, uint InstanceID : SV_VulkanInstanceID)
{
    CockpitSurfaceDescriptor Desc = ProjectionUniforms.Surfaces[InstanceID];
    CockpitVertexOutput      Out;

    if (Desc.SurfaceModePacked.z == 0u)
    {
        Out.ClipPosition   = float4(2.0, 2.0, 2.0, 1.0);
        Out.WorldPosition  = float3(0.0, 0.0, 0.0);
        Out.SurfaceNormal  = float3(0.0, 0.0, 1.0);
        Out.ApertureUv     = float2(0.0, 0.0);
        Out.SurfaceOrdinal = InstanceID;
        return Out;
    }

    float2 QuadUv = float2(
        (VertexID & 1u) != 0u ? 1.0 : 0.0,
        (VertexID & 2u) != 0u ? 1.0 : 0.0);

    float3 RightStep = Desc.RightAxisWidthMeters.xyz * (QuadUv.x * Desc.RightAxisWidthMeters.w);
    float3 UpStep    = Desc.UpAxisHeightMeters.xyz * (QuadUv.y * Desc.UpAxisHeightMeters.w);
    float3 WorldPos  = Desc.OriginLuminanceGain.xyz + RightStep + UpStep;
    float3 NormalVec = normalize(cross(Desc.RightAxisWidthMeters.xyz, Desc.UpAxisHeightMeters.xyz));

    Out.ClipPosition   = mul(ProjectionUniforms.ViewProjection, float4(WorldPos, 1.0));
    Out.WorldPosition  = WorldPos;
    Out.SurfaceNormal  = NormalVec;
    Out.ApertureUv     = QuadUv;
    Out.SurfaceOrdinal = InstanceID;
    return Out;
}

//------------------------------------------------------------------------------------------------------------------------
//                                                     FRAGMENT SHADER
//------------------------------------------------------------------------------------------------------------------------

[shader("fragment")]
float4 FragmentEntry(CockpitVertexOutput In) : SV_Target0
{
    CockpitSurfaceDescriptor Desc = ProjectionUniforms.Surfaces[In.SurfaceOrdinal];
    if (Desc.SurfaceModePacked.z == 0u)
    {
        discard;
    }

    float3 ViewRayDir = normalize(In.WorldPosition - ProjectionUniforms.CameraOriginExposure.xyz);
    float  Gain       = max(0.05, Desc.OriginLuminanceGain.w) * max(0.1, ProjectionUniforms.CameraOriginExposure.w);

    // Collimated optical windshield HUD: virtual image projected ahead of windshield glass with infinity parallax
    if (Desc.SurfaceModePacked.y != 0u)
    {
        float2 EdgeFade2D = smoothstep(float2(0.0, 0.0), float2(0.04, 0.06), In.ApertureUv) *
                            smoothstep(float2(0.0, 0.0), float2(0.04, 0.06), float2(1.0, 1.0) - In.ApertureUv);
        float  ApertureMask = EdgeFade2D.x * EdgeFade2D.y;
        if (ApertureMask <= 1.0e-4)
        {
            discard;
        }

        float3 VirtualCenter = Desc.VirtualPlaneOriginDist.xyz;
        float3 RightAxis     = normalize(Desc.RightAxisWidthMeters.xyz);
        float3 VirtNormal    = normalize(cross(RightAxis, float3(0.0, 0.0, 1.0)));
        if (dot(VirtNormal, ViewRayDir) < 0.0)
        {
            VirtNormal = -VirtNormal;
        }
        float3 VirtUpAxis    = normalize(cross(VirtNormal, RightAxis));
        float  Denom         = dot(ViewRayDir, VirtNormal);

        float2 ProjectedUv   = float2(In.ApertureUv.x, 1.0 - In.ApertureUv.y);
        if (abs(Denom) > 1.0e-3)
        {
            float HitT = dot(VirtualCenter - ProjectionUniforms.CameraOriginExposure.xyz, VirtNormal) / Denom;
            if (HitT > 0.25)
            {
                float3 VirtHit  = ProjectionUniforms.CameraOriginExposure.xyz + ViewRayDir * HitT;
                float3 RelVirt  = VirtHit - VirtualCenter;
                float  SpanScale = max(0.35, Desc.VirtualPlaneOriginDist.w);
                float  VirtU    = 0.5 + dot(RelVirt, RightAxis) / max(Desc.RightAxisWidthMeters.w * SpanScale, 1.0e-3);
                float  VirtV    = 0.5 - dot(RelVirt, VirtUpAxis) / max(Desc.UpAxisHeightMeters.w * SpanScale, 1.0e-3);
                ProjectedUv     = float2(VirtU, VirtV);
            }
        }

        if (ProjectedUv.x < 0.0 || ProjectedUv.x > 1.0 || ProjectedUv.y < 0.0 || ProjectedUv.y > 1.0)
        {
            discard;
        }

        float4 HudTexel = SampleRegisteredSurface(In.SurfaceOrdinal, ProjectedUv);
        float  OpticalAlpha = saturate(HudTexel.a * ApertureMask);
        if (OpticalAlpha <= 1.0e-4)
        {
            discard;
        }

        // Premultiplied optical combiner output (RGB additive radiance, Alpha = subtle tint attenuation)
        float3 CombinerRgb = HudTexel.rgb * OpticalAlpha * Gain;
        return float4(CombinerRgb, OpticalAlpha * 0.12);
    }

    // Diegetic opaque automotive LCD / OLED display panel (Instrument Cluster & Center-Console HMI)
    float2 PanelUv       = float2(In.ApertureUv.x, 1.0 - In.ApertureUv.y);
    float4 PanelTexel    = SampleRegisteredSurface(In.SurfaceOrdinal, PanelUv);

    // Subtle anti-reflective automotive glass coat Fresnel + bezel edge darkening
    float  NdotV         = saturate(dot(normalize(In.SurfaceNormal), -ViewRayDir));
    float  CoatFresnel   = 0.025 + 0.14 * pow(1.0 - NdotV, 5.0);
    float2 CenteredUv    = PanelUv * 2.0 - 1.0;
    float  BezelVignette = 1.0 - 0.08 * dot(CenteredUv, CenteredUv);

    float3 LitRgb = PanelTexel.rgb * Gain * BezelVignette + float3(0.09, 0.11, 0.14) * CoatFresnel;

    // Interactive 3D ray-quad touch cursor feedback on the HMI tablet
    if (Desc.TouchCursorPacked.z > 0.5)
    {
        float2 AspectScale = float2(Desc.RightAxisWidthMeters.w / max(Desc.UpAxisHeightMeters.w, 1.0e-3), 1.0);
        float  CursorDist  = length((PanelUv - Desc.TouchCursorPacked.xy) * AspectScale);
        float  RingRadius  = 0.032 + 0.028 * Desc.TouchCursorPacked.w;
        float  RingGlow    = exp(-abs(CursorDist - RingRadius) * 95.0) * 0.55;
        float  CoreDot     = smoothstep(0.014, 0.005, CursorDist) * 0.70;
        LitRgb += float3(0.32, 0.68, 1.0) * (RingGlow + CoreDot);
    }

    return float4(LitRgb, 1.0);
}
