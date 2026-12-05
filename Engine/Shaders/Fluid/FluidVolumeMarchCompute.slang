/*============================================================================================================================================
                                                      FLUIDVOLUMEMARCHCOMPUTE.SLANG
============================================================================================================================================*/
// Half-resolution, AABB-clipped, SurfelGi G-Buffer depth-occluded volumetric raymarch for Frontier's existing
// FluidVulkanGpuExecutor (MacCormack + vorticity + infinite rolling grid).
// Brings VehicleHmiPrototype's visual realism & speed directly onto Frontier's fluid solver:
//   - Exact SurfelPrimaryCameraRay parity + 2x2 min-depth occlusion against GBufPosMat (smoke stays behind the car!)
//   - Zero nested shadow rays: reads pre-integrated ImgSunLight (sunT, zenithT, fireGlow) in 1 tap
//   - 3-octave Wrenninge multiple scattering + dual-lobe Henyey-Greenstein + powder darkening
//   - 32^3 periodic Value+Worley sub-cell edge erosion for billowy drifting rubber clouds
//   - Helland blackbody fire emission + fire-lit smoke scattering -> linear HDR (inScatter.rgb, transmittance)

import FluidVolumeAccess;

/// Matches C++ FluidVolumeMarchUniformBlock byte-for-byte (368 bytes, 16-byte aligned).
public struct FluidVolumeMarchUniformBlock
{
    public FluidVolumeUniformBlock Volume;                 // 160 B (Fluid Y-Up grid)
    public float4                  CamOriginFovTan;        // xyz = camera world origin (Z-Up), w = tan(fovY * 0.5)
    public float4                  CamRightAspect;         // xyz = camera right (Z-Up), w = aspect (fullW / fullH)
    public float4                  CamUpNear;              // xyz = camera up (Z-Up), w = nearClip
    public float4                  CamForwardFar;          // xyz = camera forward (Z-Up), w = farClip
    public uint4                   DimsFrameGBuf;          // x = fullW, y = fullH, z = frameIndex, w = depth source (0 none, 1 texture, 2 buffers)
    public uint4                   LightGridSteps;         // xyz = half-res light grid cells, w = marchSteps
    public float4                  SunDirIntensity;        // xyz = normalized sun dir (Y-Up), w = sunIntensity
    public float4                  SunColorAnisotropy;     // xyz = sun RGB, w = anisotropy g
    public float4                  AlbedoDensityScale;     // xyz = smoke albedo, w = densityScale
    public float4                  AmbientAbsorption;      // xyz = ambient sky RGB, w = absorption
    public float4                  FireParams;             // x = fireIntensity, y = fireThreshold, z = fireSoftness, w = fireLightStrength
    public float4                  DetailGroundTime;       // x = detailStrength, y = detailFreq, z = groundHeightYUp, w = simTimeSec
    public float4                  ExposureOpacity;        // x = exposure, y = fireOpacity, z = multiScatterGain, w = unused
};

[[vk::binding(0, 0)]] ConstantBuffer<FluidVolumeMarchUniformBlock> uParams;
[[vk::binding(1, 0)]] Texture3D<float4>                            gState;
[[vk::binding(2, 0)]] Texture3D<float4>                            gSunLight;
[[vk::binding(3, 0)]] SamplerState                                 gLinearClamp;
[[vk::binding(4, 0)]] Texture2D<float4>                            gGBufPosMat; // Full-res SurfelGi RGBA32F (xyz=WorldPos Z-Up, w==0 sky)
[[vk::binding(5, 0)]] StructuredBuffer<int>                        bCoverage;   // [0..2]=minXYZ, [4..6]=maxXYZ in light-grid cells
[[vk::binding(6, 0)]] Texture3D<float4>                            gDetailNoise;
[[vk::binding(7, 0)]] SamplerState                                 gDetailRepeat;
[[vk::binding(8, 0)]] [format("rgba16f")] RWTexture2D<float4>      gMarchOut;   // Half-res linear HDR (inScatter.rgb, transmittance)

static const float kInvPi = 0.31830988618;

[[vk::binding(9, 0)]] StructuredBuffer<float4> WorldPositions;
[[vk::binding(10, 0)]] StructuredBuffer<float4> WorldNormals;

float4 LoadFluidOpaqueWorldPosition(int2 Pixel)
{
    if (uParams.DimsFrameGBuf.w == 2u)
    {
        uint Index = uint(Pixel.y) * uParams.DimsFrameGBuf.x + uint(Pixel.x);
        float4 Position = WorldPositions[Index];
        // Radiometric sky uses a negative position mask; opaque zero masks remain valid via normal.w's instance token.
        bool OpaqueHit = Position.w >= 0.0 && asuint(WorldNormals[Index].w) != 0u;
        return float4(Position.xyz, OpaqueHit ? 1.0 : 0.0);
    }
    return gGBufPosMat.Load(int3(Pixel, 0));
}

// Frontier Z-Up (X=fwd, Y=left, Z=up) -> Fluid Y-Up (X=fwd, Y=up, Z=-left)
float3 WorldZUpToFluidYUp(float3 zUp)
{
    return float3(zUp.x, zUp.z, -zUp.y);
}

float2 IntersectAabb(float3 origin, float3 dir, float3 boxMin, float3 boxMax)
{
    float3 safeDir = float3(
        (abs(dir.x) < 1.0e-5) ? 1.0e-5 : dir.x,
        (abs(dir.y) < 1.0e-5) ? 1.0e-5 : dir.y,
        (abs(dir.z) < 1.0e-5) ? 1.0e-5 : dir.z);
    float3 inv  = 1.0 / safeDir;
    float3 t0   = (boxMin - origin) * inv;
    float3 t1   = (boxMax - origin) * inv;
    float3 tmin = min(t0, t1);
    float3 tmax = max(t0, t1);
    return float2(max(max(tmin.x, tmin.y), tmin.z), min(min(tmax.x, tmax.y), tmax.z));
}

// Analytic scene depth (fluid Y-up): ground plane + vehicle collider entry distances.
// Bounded-depth redo: when no opaque G-Buffer sample exists (DepthSource == 0, or the 2x2 block is
// all sky), the march MUST still clip against the car. Previous fallback clipped only the ground
// plane, so tyre smoke marched straight through the bodywork and rendered IN FRONT of the car.
// Colliders ride in the existing Volume uniforms (OBB packing == FluidBoxColliderEncoding, or up to
// 4 spheres), so this costs zero extra bindings and zero extra CPU state.
float AnalyticSceneDepthYUp(float3 originY, float3 dirY, FluidVolumeUniformBlock vol, float groundY)
{
    float best = 1.0e30;
    if (dirY.y < -1.0e-4)
    {
        float tGround = (groundY - originY.y) / dirY.y;
        if (tGround > 0.05) best = min(best, tGround);
    }
    if (vol.LookupOriginCount.w == FluidBoxColliderEncoding)
    {
        float3 offset = originY - vol.Colliders[0].xyz;
        float3 localOrigin = float3(
            dot(offset, vol.Colliders[1].xyz),
            dot(offset, vol.Colliders[2].xyz),
            dot(offset, vol.Colliders[3].xyz));
        float3 localDir = float3(
            dot(dirY, vol.Colliders[1].xyz),
            dot(dirY, vol.Colliders[2].xyz),
            dot(dirY, vol.Colliders[3].xyz));
        float3 halfExtent = float3(vol.Colliders[1].w, vol.Colliders[2].w, vol.Colliders[3].w);
        float2 span = IntersectAabb(localOrigin, localDir, -halfExtent, halfExtent);
        float tBox = (span.x > 0.05) ? span.x : span.y;
        if (tBox > 0.05 && span.y > span.x) best = min(best, tBox);
    }
    else
    {
        int count = min(max(vol.LookupOriginCount.w, 0), kMaxFluidColliders);
        for (int i = 0; i < count; ++i)
        {
            float3 centre = vol.Colliders[i].xyz;
            float radius = vol.Colliders[i].w;
            float3 oc = originY - centre;
            float b = dot(oc, dirY);
            float c = dot(oc, oc) - radius * radius;
            float h = b * b - c;
            if (h >= 0.0)
            {
                float tSphere = -b - sqrt(h);
                if (tSphere > 0.05) best = min(best, tSphere);
            }
        }
    }
    return best;
}

float HenyeyGreenstein(float cosTheta, float g)
{
    float g2 = g * g;
    return (1.0 - g2) * (0.25 * kInvPi) / max(1.0e-4, pow(max(1.0 + g2 - 2.0 * g * cosTheta, 1.0e-4), 1.5));
}

float DualLobePhase(float cosTheta, float g)
{
    return lerp(HenyeyGreenstein(cosTheta, -0.22), HenyeyGreenstein(cosTheta, g), 0.74) * (4.0 * 3.14159265);
}

// Helland Planckian blackbody (1000-6600 K) decoded to linear Rec.709
float3 ResolveBlackbodyColour(float tempK)
{
    float hecto = clamp(tempK, 1000.0, 6600.0) * 0.01;
    float green = clamp((99.4708025861 * log(hecto) - 161.1195681661) / 255.0, 0.0, 1.0);
    float blue  = (hecto <= 19.0)
        ? 0.0
        : clamp((138.5177312231 * log(max(hecto - 10.0, 1.0)) - 305.0447927307) / 255.0, 0.0, 1.0);
    return pow(float3(1.0, green, blue), float3(2.2, 2.2, 2.2));
}

float3 ResolveFluidFireRadiance(float fluidTemp)
{
    float threshold = max(uParams.FireParams.y, 0.05);
    float softness  = max(uParams.FireParams.z, 0.05);
    float norm      = clamp((fluidTemp - threshold) / softness, 0.0, 1.0);
    float tempK     = lerp(1250.0, 2950.0, norm);
    float r         = tempK / 1500.0;
    return ResolveBlackbodyColour(tempK) * (r * r * r * r) * (0.18 + 2.8 * norm * norm);
}

float StableIgnJitter(uint2 px, uint frameIdx)
{
    float2 p = float2(px) + float2(float(frameIdx & 63u) * 5.588238, float(frameIdx & 63u) * 3.141592);
    return frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715))));
}

float4 SampleSunLightVolume(float3 worldPosYUp, float3 boxMin, float3 boxMax)
{
    float3 uvw = clamp((worldPosYUp - boxMin) / max(boxMax - boxMin, float3(1.0e-4, 1.0e-4, 1.0e-4)),
                       float3(0.0, 0.0, 0.0), float3(1.0, 1.0, 1.0));
    return gSunLight.SampleLevel(gLinearClamp, uvw, 0.0);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void MarchFluidVolumeEntry(uint3 tid : SV_DispatchThreadID)
{
    uint fullW = max(uParams.DimsFrameGBuf.x, 1u);
    uint fullH = max(uParams.DimsFrameGBuf.y, 1u);
    uint halfW = max((fullW + 1u) >> 1u, 1u);
    uint halfH = max((fullH + 1u) >> 1u, 1u);
    if (tid.x >= halfW || tid.y >= halfH) return;

    // Early-out if Coverage AABB is empty (zero active smoke or fire)
    int3 covMin = int3(bCoverage[0], bCoverage[1], bCoverage[2]);
    int3 covMax = int3(bCoverage[4], bCoverage[5], bCoverage[6]);
    if (covMin.x > covMax.x || covMin.y > covMax.y || covMin.z > covMax.z)
    {
        gMarchOut[int2(tid.xy)] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    // Exact SurfelPrimaryCameraRay parity at the centre of the 2x2 full-res block
    float2 fullCenter = (float2(tid.xy) + 0.5) * 2.0;
    float  ndcX       = (fullCenter.x / float(fullW)) * 2.0 - 1.0;
    float  ndcY       = 1.0 - (fullCenter.y / float(fullH)) * 2.0;
    float  tanHalfFov = uParams.CamOriginFovTan.w;
    float  aspect     = uParams.CamRightAspect.w;
    float3 camOriginZ = uParams.CamOriginFovTan.xyz;
    float3 rayDirZ    = normalize(
        uParams.CamForwardFar.xyz +
        uParams.CamRightAspect.xyz * (ndcX * aspect * tanHalfFov) +
        uParams.CamUpNear.xyz      * (ndcY * tanHalfFov));

    // Minimum opaque depth across the 2x2 full-res G-Buffer block so smoke never bleeds in front of car fenders/wheels
    float sceneDepth = uParams.CamForwardFar.w;
    bool foundOpaque = false;
    if (uParams.DimsFrameGBuf.w != 0u)
    {
        uint baseX = tid.x * 2u;
        uint baseY = tid.y * 2u;
        for (uint dy = 0u; dy < 2u; ++dy)
        {
            for (uint dx = 0u; dx < 2u; ++dx)
            {
                int2 sp = int2(min(baseX + dx, fullW - 1u), min(baseY + dy, fullH - 1u));
                float4 pm = LoadFluidOpaqueWorldPosition(sp);
                if (asuint(pm.w) != 0u)
                {
                    float d = length(pm.xyz - camOriginZ);
                    if (d > 0.05) { sceneDepth = min(sceneDepth, d); foundOpaque = true; }
                }
            }
        }
    }
    if (!foundOpaque)
    {
        // No usable opaque depth (no G-Buffer bound, or this 2x2 block is all sky): clip analytically
        // against ground + vehicle colliders in fluid Y-up space. Rigid Z-up->Y-up rotation preserves
        // ray distances, so the analytic depth compares directly with the G-Buffer depth above.
        // (Bounded-depth redo: previously this branch clipped ONLY the ground plane, so with no depth
        // source the smoke marched through the car body and rendered in front of the tyres.)
        float3 originYNow = WorldZUpToFluidYUp(camOriginZ);
        float3 dirYNow    = WorldZUpToFluidYUp(rayDirZ);
        float analyticDepth = AnalyticSceneDepthYUp(originYNow, dirYNow, uParams.Volume, uParams.DetailGroundTime.z);
        sceneDepth = min(sceneDepth, analyticDepth);
    }

    // Transform camera ray to Fluid Y-Up space (exact rigid rotation -> distances identical!)
    float3 originY = WorldZUpToFluidYUp(camOriginZ);
    float3 dirY    = WorldZUpToFluidYUp(rayDirZ);

    float3 gridCentre = uParams.Volume.GridCentreCellSize.xyz;
    float3 halfExt    = GridHalf(uParams.Volume);
    float3 volMin     = gridCentre - halfExt;
    float3 volMax     = gridCentre + halfExt;

    // Tight world-space AABB from GPU atomic Coverage (padded by 1 light cell on each face for trilinear safety)
    float3 lightExtentF = float3(max(uParams.LightGridSteps.xyz, uint3(1u, 1u, 1u)));
    float3 minUvw       = clamp((float3(covMin) - 1.0) / lightExtentF, float3(0.0, 0.0, 0.0), float3(1.0, 1.0, 1.0));
    float3 maxUvw       = clamp((float3(covMax) + 2.0) / lightExtentF, float3(0.0, 0.0, 0.0), float3(1.0, 1.0, 1.0));
    float3 activeMin    = lerp(volMin, volMax, minUvw);
    float3 activeMax    = lerp(volMin, volMax, maxUvw);

    float2 span  = IntersectAabb(originY, dirY, activeMin, activeMax);
    float  tNear = max(span.x, uParams.CamUpNear.w);
    float  tFar  = min(span.y, sceneDepth);
    if (tFar <= tNear + 1.0e-4)
    {
        gMarchOut[int2(tid.xy)] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    uint   steps        = clamp(uParams.LightGridSteps.w, 16u, 72u);
    float  stepLen      = (tFar - tNear) / float(steps);
    float  jitter       = StableIgnJitter(tid.xy, uParams.DimsFrameGBuf.z);

    float3 sunDirY      = normalize(uParams.SunDirIntensity.xyz + float3(0.0, 1.0e-5, 0.0));
    float3 sunLight     = uParams.SunColorAnisotropy.xyz * uParams.SunDirIntensity.w;
    float  anisotropy   = clamp(uParams.SunColorAnisotropy.w, -0.75, 0.85);
    float  cosTheta     = dot(dirY, sunDirY);
    float3 octavePhase  = float3(
        DualLobePhase(cosTheta, anisotropy),
        DualLobePhase(cosTheta, anisotropy * 0.5),
        DualLobePhase(cosTheta, anisotropy * 0.25));

    float3 albedo       = uParams.AlbedoDensityScale.xyz;
    float  densityScale = uParams.AlbedoDensityScale.w;
    float3 ambientCol   = uParams.AmbientAbsorption.xyz;
    float  absorption   = uParams.AmbientAbsorption.w;
    float  fireInt      = uParams.FireParams.x;
    float  fireThresh   = uParams.FireParams.y;
    float  fireLightStr = uParams.FireParams.w;
    float  detailStr    = uParams.DetailGroundTime.x;
    float  detailFreq   = uParams.DetailGroundTime.y;
    float  simTime      = uParams.DetailGroundTime.w;
    float  fireOpacity  = uParams.ExposureOpacity.y;
    float  multiScat    = max(uParams.ExposureOpacity.z, 0.2);

    float3 accumulated   = float3(0.0, 0.0, 0.0);
    float  transmittance = 1.0;

    for (uint i = 0u; i < 72u; ++i)
    {
        if (i >= steps || transmittance < 0.008) break;
        float  t = tNear + (float(i) + jitter) * stepLen;
        float3 p = originY + dirY * t;

        float3 coord = CellFromWorld(uParams.Volume, p);
        float4 state = SampleVolumeDense(gState, gLinearClamp, uParams.Volume, coord);
        float  rawDensity = max(state.x, 0.0) * densityScale;
        float  temp       = state.y;
        float  fire       = smoothstep(fireThresh * 0.70, fireThresh * 1.15, temp);
        if (rawDensity < 0.002 && fire < 0.002) continue;

        // 32^3 periodic Value+Worley sub-cell edge erosion (VehicleHmiPrototype billowy wisps!)
        float density = rawDensity;
        if (detailStr > 0.001 && density > 0.002)
        {
            float3 advectUv = p * detailFreq + float3(0.0, -simTime * 0.28, 0.0);
            float4 det      = gDetailNoise.SampleLevel(gDetailRepeat, advectUv, 0.0);
            float  fbm      = det.r * 0.62 + det.g * 0.28 + det.b * 0.10;
            // Carve more strongly at translucent plume fringes while keeping dense tyre-contact core solid
            float  edgeMask = 1.0 - smoothstep(0.15, 1.60, density);
            float  erosion  = lerp(1.0, clamp(0.45 + 0.95 * fbm, 0.12, 1.38), detailStr * (0.35 + 0.65 * edgeMask));
            density *= erosion;
        }

        float sigmaSmoke = density * absorption;
        float sigmaFire  = fire * fireOpacity;
        float sigma      = sigmaSmoke + sigmaFire;
        if (sigma < 1.0e-4 && fire < 0.002) continue;

        float3 emission = (fire > 0.002)
            ? (ResolveFluidFireRadiance(temp) * fireInt * fire)
            : float3(0.0, 0.0, 0.0);

        float3 scattering = float3(0.0, 0.0, 0.0);
        if (sigmaSmoke > 1.0e-4)
        {
            // Single-tap pre-integrated sun transmittance, zenith sky occlusion, and local fire glow!
            float4 lightSample = SampleSunLightVolume(p, volMin, volMax);
            float  sunT        = clamp(lightSample.r, 0.0, 1.0);
            float  zenithT     = clamp(lightSample.g, 0.0, 1.0);
            float  fireGlow    = max(lightSample.b, 0.0);

            // 3-octave Wrenninge multiple scattering directly from sunT (sunT, sunT^0.5, sunT^0.25)
            float sunT2 = sqrt(max(sunT, 1.0e-5));
            float sunT3 = sqrt(sunT2);
            float sunScatter = (octavePhase.x * sunT
                              + 0.50 * octavePhase.y * sunT2 * multiScat
                              + 0.25 * octavePhase.z * sunT3 * multiScat) / 1.75;

            // Powder darkening (gives dense billowing folds rich self-shadow contrast instead of flat cotton)
            float powder = 1.0 - 0.42 * exp(-sigmaSmoke * 2.1);

            // Slight height-dependent soot/rubber tint (warm grey-white near rubber contact, soft bright sunlit top)
            float3 warmFireCol = float3(1.0, 0.44, 0.10) * fireGlow * fireLightStr * max(fireInt, 0.5) * 0.42;
            scattering = albedo * (ambientCol * (0.28 + 0.72 * zenithT) + sunLight * sunScatter * powder + warmFireCol);
        }

        // Soft depth feather near opaque car/tarmac surfaces so there's zero hard staircase seam
        float depthFade = clamp((sceneDepth - t) / max(stepLen * 1.15, 0.08), 0.0, 1.0);
        float3 source   = (scattering * sigmaSmoke + emission * (1.0 + sigmaFire)) * depthFade;
        float  effSigma = sigma * depthFade;
        float  stepT    = exp(-effSigma * stepLen);
        float3 contrib  = (effSigma > 1.0e-4) ? (source * (1.0 - stepT) / effSigma) : (source * stepLen);

        accumulated   += transmittance * contrib;
        transmittance *= stepT;
    }

    gMarchOut[int2(tid.xy)] = float4(accumulated, clamp(transmittance, 0.0, 1.0));
}
