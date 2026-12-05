/*============================================================================================================================================
                                                     PARTICLEUNIFIEDUNIFORMS.SLANG
============================================================================================================================================*/
// 🧩 Shared pure .slang GPU uniform ABI (240B Glob / 352B Sys / 80B Part), 15-driver ColourRamp, and thin bokeh head radius
// Reference: Engine/ParticleSpace/ParticleUnifiedParameters.{h,cpp} & Experimental/FluidEditor/Engine/ParticleCore/shaders.js

module ParticleUnifiedUniforms;

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

/// Matches C++ ParticleGlobalUniformBlock byte-for-byte (240 bytes, 16-byte aligned).
public struct ParticleGlobalUniformBlock
{
    public float4x4 ViewProjMatrix;
    public float4   CamRight;
    public float4   CamUp;
    public float4   CamPos;
    public float4   WindMin;
    public float4   WindSize;
    public float4   WindDim;
    public float4   Timing;
    public float4   Viz;
    public float4   Swirl;
    public float4   BallPosRadius;   // xyz = ball centre (m), w = radius (<= 0 inactive)
    public float4   BallVelImpulse;  // xyz = ball velocity (m/s), w = impact impulse scale
};

/// Matches C++ ParticleUnifiedUniformBlock byte-for-byte (352 bytes, 22 x float4).
public struct ParticleUnifiedUniformBlock
{
    public float4 Origin;
    public float4 Dir;
    public float4 Speed;
    public float4 Life;
    public float4 ColA;
    public float4 ColB;
    public float4 ColC;
    public float4 Phys;
    public float4 Phys2;
    public float4 Phys3;
    public float4 Phys4;
    public float4 Mol;
    public float4 Mol2;
    public float4 Mol3;
    public float4 Release;
    public float4 Misc;
    public float4 ColourCfg;
    public float4 ColourCfg2;
    public float4 Extra0;
    public float4 Extra1;
    public float4 Extra2;
    public float4 Extra3;
};

/// Matches C++ ParticleRecord byte-for-byte (80 bytes, 5 x float4).
public struct ParticleRecord
{
    public float4 PosAge;
    public float4 VelLife;
    public float4 Colour;
    public float4 Metrics;
    public float4 Auxiliary;
};

/// Matches 8-stop packed colour ramp buffer (160 bytes).
public struct ParticleColourRampBuffer
{
    public float4 StopColours[8];
    public float4 StopPositionsA; // stops 0..3
    public float4 StopPositionsB; // stops 4..7
};

//------------------------------------------------------------------------------------------------------------------------
//                                                    HASH & NOISE HELPERS
//------------------------------------------------------------------------------------------------------------------------

public uint HashU32(uint x0)
{
    uint x = x0;
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x;
}

public float NextRandom(inout uint seedWord)
{
    seedWord = HashU32(seedWord + 0x9e3779b9u);
    return float(seedWord & 0xffffffu) / 16777216.0;
}

public float HashSeedK(float seedVal, uint k)
{
    uint h = HashU32(uint(max(0.0, seedVal)) * 31u + k * 977u + 17u);
    return float(h & 0xffffffu) / 16777216.0;
}

public float RampLatticeHash3(int ix, int iy, int iz)
{
    uint h = uint(ix) * 374761393u + uint(iy) * 668265263u + uint(iz) * 2147483647u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    h = h ^ (h >> 16u);
    return float(h) / 4294967296.0;
}

public float EvaluateRampNoise3D(float3 p)
{
    float3 fl = floor(p);
    int ix = int(fl.x);
    int iy = int(fl.y);
    int iz = int(fl.z);
    float3 f = p - fl;
    float3 u = f * f * (3.0 - 2.0 * f);
    float c000 = RampLatticeHash3(ix,     iy,     iz);
    float c100 = RampLatticeHash3(ix + 1, iy,     iz);
    float c010 = RampLatticeHash3(ix,     iy + 1, iz);
    float c110 = RampLatticeHash3(ix + 1, iy + 1, iz);
    float c001 = RampLatticeHash3(ix,     iy,     iz + 1);
    float c101 = RampLatticeHash3(ix + 1, iy,     iz + 1);
    float c011 = RampLatticeHash3(ix,     iy + 1, iz + 1);
    float c111 = RampLatticeHash3(ix + 1, iy + 1, iz + 1);
    float x00 = lerp(c000, c100, u.x);
    float x10 = lerp(c010, c110, u.x);
    float x01 = lerp(c001, c101, u.x);
    float x11 = lerp(c011, c111, u.x);
    return lerp(lerp(x00, x10, u.y), lerp(x01, x11, u.y), u.z);
}

//------------------------------------------------------------------------------------------------------------------------
//                                              COLOUR RAMP & BOKEH HEAD SIZING
//------------------------------------------------------------------------------------------------------------------------

public float QueryRampStopPos(ParticleColourRampBuffer ramp, uint idx)
{
    if (idx < 4u)
    {
        return (idx == 0u) ? ramp.StopPositionsA.x : ((idx == 1u) ? ramp.StopPositionsA.y : ((idx == 2u) ? ramp.StopPositionsA.z : ramp.StopPositionsA.w));
    }
    uint j = idx - 4u;
    return (j == 0u) ? ramp.StopPositionsB.x : ((j == 1u) ? ramp.StopPositionsB.y : ((j == 2u) ? ramp.StopPositionsB.z : ramp.StopPositionsB.w));
}

public float4 EvaluateParticleRampColour(ParticleUnifiedUniformBlock u, ParticleColourRampBuffer ramp, float tRaw)
{
    uint count = clamp(uint(u.ColourCfg.x + 0.5), 1u, 8u);
    if (count == 1u)
    {
        return ramp.StopColours[0];
    }

    float rep = max(0.05, u.ColourCfg2.x);
    float phase = u.ColourCfg2.z;
    uint wrapCode = uint(u.ColourCfg2.y + 0.5);
    uint interpCode = uint(u.ColourCfg2.w + 0.5);

    float x = tRaw * rep + phase;
    float t = clamp(x, 0.0, 1.0);
    if (wrapCode == 1u)
    {
        t = frac(x);
    }
    else if (wrapCode == 2u)
    {
        float m2 = x - 2.0 * floor(x * 0.5);
        t = (m2 <= 1.0) ? m2 : (2.0 - m2);
    }

    if (t <= QueryRampStopPos(ramp, 0u))
    {
        return ramp.StopColours[0];
    }
    uint last = count - 1u;
    if (t >= QueryRampStopPos(ramp, last))
    {
        return ramp.StopColours[last];
    }

    uint lo = 0u;
    for (uint s = 0u; s < 7u; ++s)
    {
        if (s + 1u < count && QueryRampStopPos(ramp, s + 1u) <= t)
        {
            lo = s + 1u;
        }
    }
    float p0 = QueryRampStopPos(ramp, lo);
    float p1 = QueryRampStopPos(ramp, lo + 1u);
    float fracT = clamp((t - p0) / max(1.0e-5, p1 - p0), 0.0, 1.0);
    if (interpCode == 1u)
    {
        fracT = fracT * fracT * (3.0 - 2.0 * fracT);
    }
    else if (interpCode == 2u)
    {
        fracT = 0.0;
    }
    return lerp(ramp.StopColours[lo], ramp.StopColours[lo + 1u], fracT);
}

/// Exact spline-radius-matched thin bokeh head radius (1:1 FluidEditor shaders.js / SoftwarePreviewEngine.js).
public float EvaluateBokehHeadRadius(float particleSizeMeters, float sizeScale, float streakThin, float headScale)
{
    float thin = clamp(streakThin, 0.25, 3.0);
    float ribbonHalfWidth = particleSizeMeters * sizeScale * 0.34 * thin;
    return max(0.008, ribbonHalfWidth * 1.15 * max(0.1, headScale));
}
