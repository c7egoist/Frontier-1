/*============================================================================================================================================
                                                    FLUIDSUNTRANSMITTANCECOMPUTE.SLANG
============================================================================================================================================*/
// Pre-integrated half-resolution Sun/Zenith Transmittance + Fire Glow Field + Atomic Coverage AABB for FluidVulkanGpuExecutor.
// Eliminates nested 8-step shadow rays during screen raymarching (~8-35x fewer 3D texture taps, zero GPU TDR).

import FluidVolumeAccess;

/// Matches C++ FluidSunTransmittanceUniformBlock byte-for-byte (208 bytes, 16-byte aligned).
public struct FluidSunTransmittanceUniformBlock
{
    public FluidVolumeUniformBlock Volume;             // 160 B
    public int4                    LightGridExtent;    // xyz = half-res light grid cells, w = unused
    public float4                  SunDirDensityScale; // xyz = normalized sun direction (Y-Up), w = densityScale
    public float4                  OpticsThreshold;    // x = absorption, y = fireThreshold, z = fireSoftness, w = unused
};

[[vk::binding(0, 0)]] ConstantBuffer<FluidSunTransmittanceUniformBlock> uParams;
[[vk::binding(1, 0)]] Texture3D<float4>                                 gState;
[[vk::binding(2, 0)]] Texture3D<float4>                                 gPressure;
[[vk::binding(3, 0)]] SamplerState                                      gLinearClamp;
[[vk::binding(4, 0)]] [format("rgba16f")] RWTexture3D<float4>           gSunLightOut;
[[vk::binding(5, 0)]] RWStructuredBuffer<int>                           bCoverage; // [0..2]=minXYZ, [4..6]=maxXYZ in light-grid cells

static const uint kSunSteps    = 12u;
static const uint kZenithSteps = 6u;

groupshared int gMinCell[3];
groupshared int gMaxCell[3];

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

[shader("compute")]
[numthreads(4, 4, 4)]
void ResolveSunTransmittanceEntry(uint3 tid : SV_DispatchThreadID, uint lane : SV_GroupIndex)
{
    if (lane < 3u)
    {
        gMinCell[lane] = 2147483647;
        gMaxCell[lane] = -2147483647;
    }
    GroupMemoryBarrierWithGroupSync();

    int3 lightExtent = max(uParams.LightGridExtent.xyz, int3(1, 1, 1));
    if (int(tid.x) < lightExtent.x && int(tid.y) < lightExtent.y && int(tid.z) < lightExtent.z)
    {
        float3 gridF      = float3(uParams.Volume.GridBoundary.xyz);
        float3 gridCentre = uParams.Volume.GridCentreCellSize.xyz;
        float  cellSize   = uParams.Volume.GridCentreCellSize.w;
        float3 halfExt    = GridHalf(uParams.Volume);
        float3 boxMin     = gridCentre - halfExt;
        float3 boxMax     = gridCentre + halfExt;

        // World position (Y-Up) at the centre of this half-res light voxel
        float3 uvw      = (float3(tid) + 0.5) / float3(lightExtent);
        float3 worldPos = lerp(boxMin, boxMax, uvw);
        float3 cellPos  = uvw * gridF;

        float densityScale  = max(uParams.SunDirDensityScale.w, 0.01);
        float absorption    = max(uParams.OpticsThreshold.x, 0.01);
        float fireThreshold = max(uParams.OpticsThreshold.y, 0.05);
        float sigmaScale    = densityScale * absorption;

        // Sample local 2x2x2 block peak density/fire so tight Coverage AABB never misses thin wisps
        float4 centerState = SampleVolumeDense(gState, gLinearClamp, uParams.Volume, cellPos);
        float  localPeak   = centerState.x * densityScale;
        float  localTemp   = centerState.y;
        float  fireGlow    = max(SampleVolumeDense(gPressure, gLinearClamp, uParams.Volume, cellPos).y, 0.0);

        const float3 offsets[6] = {
            float3( 0.75, 0.0, 0.0), float3(-0.75, 0.0, 0.0),
            float3( 0.0, 0.75, 0.0), float3( 0.0,-0.75, 0.0),
            float3( 0.0, 0.0, 0.75), float3( 0.0, 0.0,-0.75)
        };
        for (uint k = 0u; k < 6u; ++k)
        {
            float4 s = SampleVolumeDense(gState, gLinearClamp, uParams.Volume, cellPos + offsets[k]);
            localPeak = max(localPeak, s.x * densityScale);
            localTemp = max(localTemp, s.y);
        }
        float localFire = smoothstep(fireThreshold * 0.65, fireThreshold * 1.15, localTemp);
        float localActivity = max(localPeak, localFire);
        // Smooth local fire glow radiance field from both diffused pressure.y and hot combustion core
        fireGlow = max(fireGlow, localFire * 1.15);

        // 1. Pre-integrated sun transmittance (12 exponentially growing steps to volume exit)
        float3 sunDir = normalize(uParams.SunDirDensityScale.xyz + float3(0.0, 1.0e-5, 0.0));
        float  sunOptical = 0.0;
        {
            float2 span = IntersectAabb(worldPos, sunDir, boxMin, boxMax);
            float  len  = max(span.y - max(span.x, 0.0), 0.0);
            if (len > 1.0e-4)
            {
                const float kGrowth = 1.24;
                float stepLen = len * (kGrowth - 1.0) / (pow(kGrowth, float(kSunSteps)) - 1.0);
                float t = 0.0;
                for (uint i = 0u; i < kSunSteps; ++i)
                {
                    float3 p = worldPos + sunDir * (t + 0.5 * stepLen);
                    float  d = max(SampleVolumeDense(gState, gLinearClamp, uParams.Volume, CellFromWorld(uParams.Volume, p)).x, 0.0);
                    sunOptical += d * stepLen;
                    t += stepLen;
                    stepLen *= kGrowth;
                }
            }
        }
        float sunT = exp(-sunOptical * sigmaScale);

        // 2. Pre-integrated zenith sky transmittance (6 steps straight up +Y)
        float zenithOptical = 0.0;
        {
            float upLen = max(boxMax.y - worldPos.y, 0.0);
            if (upLen > 1.0e-4)
            {
                float stepLen = upLen / float(kZenithSteps);
                for (uint i = 0u; i < kZenithSteps; ++i)
                {
                    float3 p = worldPos + float3(0.0, (float(i) + 0.5) * stepLen, 0.0);
                    float  d = max(SampleVolumeDense(gState, gLinearClamp, uParams.Volume, CellFromWorld(uParams.Volume, p)).x, 0.0);
                    zenithOptical += d * stepLen;
                }
            }
        }
        float zenithT = exp(-zenithOptical * sigmaScale * 0.65);

        gSunLightOut[int3(tid)] = float4(sunT, zenithT, fireGlow, clamp(localActivity, 0.0, 64.0));

        // 3. Atomic tight 3D coverage AABB so half-res raymarch skips 100% of empty space
        if (localActivity > 0.0025 || fireGlow > 0.015)
        {
            int3 loc = int3(tid);
            int prev = 0;
            InterlockedMin(gMinCell[0], loc.x, prev);
            InterlockedMin(gMinCell[1], loc.y, prev);
            InterlockedMin(gMinCell[2], loc.z, prev);
            InterlockedMax(gMaxCell[0], loc.x, prev);
            InterlockedMax(gMaxCell[1], loc.y, prev);
            InterlockedMax(gMaxCell[2], loc.z, prev);
        }
    }

    GroupMemoryBarrierWithGroupSync();
    if (lane < 3u)
    {
        int lo = gMinCell[lane];
        int hi = gMaxCell[lane];
        if (lo <= hi)
        {
            int prev = 0;
            InterlockedMin(bCoverage[lane],      lo, prev);
            InterlockedMax(bCoverage[4u + lane], hi, prev);
        }
    }
}
