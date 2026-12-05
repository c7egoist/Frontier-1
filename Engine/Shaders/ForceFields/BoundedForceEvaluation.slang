/*============================================================================================================================================
                                                      BOUNDEDFORCEEVALUATION.SLANG
============================================================================================================================================*/
// 🧩 Pure .slang GPU evaluation of bounded particle force models (0..16) and placeable 3D Effector A/B SDF volumes (0..4)
// Reference: Engine/SimulationSpace/ForceFields/BoundedForceModel.{h,cpp} & Experimental/FluidEditor/Engine/ParticleCore/shaders.js

module BoundedForceEvaluation;

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

/// Matches C++ BoundedForceGpuRecord byte-for-byte (64 bytes, 16-byte aligned).
public struct BoundedForceGpuRecord
{
    public float4 CentreRadius;  // xyz = resolved centre (m), w = radius (m)
    public float4 ModelReachBox; // x = modelCode (0..16), y = reach (0..2), z = falloff (0..3), w = envelope
    public float4 MotionParamsA; // x = strength, y = bearingRad, z = height, w = ageSeconds
    public float4 MotionParamsB; // x = innerRadius/halfX, y = collar/halfZ/swirl, z = inflow/length/lift, w = updraft/thickness
};

/// Placeable 3D Effector volume packed into two float4 vectors (Centre + Size, Shape + Active).
public struct EffectorVolumeGpuRecord
{
    public float4 CentreSize;  // xyz = world centre (m), w = size (m), <= 0.01 disables
    public float4 ShapeEnable; // x = shape (0 Sphere, 1 Box, 2 Torus, 3 Disc, 4 Cone), y = enabled (0/1)
};

//------------------------------------------------------------------------------------------------------------------------
//                                                FALLOFF & EFFECTOR SDF MATH
//------------------------------------------------------------------------------------------------------------------------

public float EvaluateBoundedFalloff(int falloffOrdinal, float distanceMeters, float reachMeters)
{
    if (falloffOrdinal == 3)
    {
        return (distanceMeters <= reachMeters) ? 1.0 : 0.0;
    }
    float q = clamp(distanceMeters / max(1.0e-4, reachMeters), 0.0, 1.0);
    if (q >= 1.0)
    {
        return 0.0;
    }
    if (falloffOrdinal == 1)
    {
        return 1.0 - q;
    }
    if (falloffOrdinal == 2)
    {
        return (1.0 - q * q) / (1.0 + 8.0 * q * q);
    }
    float s = 1.0 - q * q;
    return s * s;
}

/// Signed distance (metres) to a placeable Effector volume (negative inside; 1:1 effShapeSdf in shaders.js).
public float EvaluateEffectorVolumeSdf(float3 offsetMeters, uint shapeOrdinal, float sizeMeters)
{
    float s = max(sizeMeters, 0.05);
    if (shapeOrdinal == 1u)
    {
        float3 q = abs(offsetMeters) - float3(s, s, s);
        return length(max(q, float3(0.0, 0.0, 0.0))) + min(max(q.x, max(q.y, q.z)), 0.0);
    }
    if (shapeOrdinal == 2u)
    {
        float radialXZ = length(offsetMeters.xz) - s;
        return length(float2(radialXZ, offsetMeters.y)) - s * 0.32;
    }
    if (shapeOrdinal == 3u)
    {
        float h = s * 0.12;
        float2 q = float2(length(offsetMeters.xz) - s, abs(offsetMeters.y) - h);
        return length(max(q, float2(0.0, 0.0))) + min(max(q.x, q.y), 0.0);
    }
    if (shapeOrdinal == 4u)
    {
        float r = length(offsetMeters.xz);
        float h = s;
        float hh = clamp((offsetMeters.y + h) / max(2.0 * h, 1.0e-4), 0.0, 1.0);
        float rad = lerp(s, 0.0, hh);
        float side = (r - rad) * 0.86;
        float cap = max(offsetMeters.y - h, -offsetMeters.y - h);
        return max(side, cap);
    }
    return length(offsetMeters) - s;
}

public float EvaluateEffectorWeight(EffectorVolumeGpuRecord effector, float3 worldPositionMeters)
{
    if (effector.ShapeEnable.y < 0.5 || effector.CentreSize.w <= 0.01)
    {
        return 0.0;
    }
    uint shapeOrdinal = uint(effector.ShapeEnable.x + 0.5);
    float sdf = EvaluateEffectorVolumeSdf(worldPositionMeters - effector.CentreSize.xyz, shapeOrdinal, effector.CentreSize.w);
    float feather = max(0.35, effector.CentreSize.w * 0.55);
    return clamp(1.0 - smoothstep(0.0, feather, sdf), 0.0, 1.0);
}

/// Evaluates live Effectors A and B and returns xyz = 3D displacement offset (metres), w = combined weight [0, 1].
public float4 EvaluateDualEffectorDisplacement(
    EffectorVolumeGpuRecord effectorA,
    EffectorVolumeGpuRecord effectorB,
    float3 anchorPositionMeters,
    float3 anchorNormal,
    float maxHeightMeters)
{
    float weightA = EvaluateEffectorWeight(effectorA, anchorPositionMeters);
    float weightB = EvaluateEffectorWeight(effectorB, anchorPositionMeters);
    float effW = max(weightA, weightB);
    if (effW <= 0.001)
    {
        return float4(0.0, 0.0, 0.0, effW);
    }

    float3 effCentre = (weightA >= weightB) ? effectorA.CentreSize.xyz : effectorB.CentreSize.xyz;
    float3 pushDir = normalize((anchorPositionMeters - effCentre) + anchorNormal * 0.35 + float3(0.0, 0.001, 0.0));
    float dispAmt = max(0.18, max(0.02, maxHeightMeters) * 0.72) * effW;
    float3 offset = (anchorNormal * 0.65 + pushDir * 0.55) * dispAmt;
    return float4(offset, effW);
}

//------------------------------------------------------------------------------------------------------------------------
//                                              BOUNDED FORCE GPU EVALUATION
//------------------------------------------------------------------------------------------------------------------------

/// Evaluates a single 64-byte BoundedForceGpuRecord. Returns xyz = acceleration or airstream vector, w = scalar damping rate.
public float4 EvaluateBoundedForceGpuRecord(BoundedForceGpuRecord rec, float3 worldPositionMeters, float3 velocityMps)
{
    float envelope = rec.ModelReachBox.w;
    if (envelope <= 1.0e-5)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }

    int modelCode = int(rec.ModelReachBox.x + 0.5);
    int reachCode = int(rec.ModelReachBox.y + 0.5);
    int falloffCode = int(rec.ModelReachBox.z + 0.5);
    float3 centre = rec.CentreRadius.xyz;
    float radius = max(0.05, rec.CentreRadius.w);
    float strength = rec.MotionParamsA.x;
    float bearing = rec.MotionParamsA.y;
    float height = max(0.5, rec.MotionParamsA.z);
    float age = rec.MotionParamsA.w;

    float3 d = worldPositionMeters - centre;
    float share = 0.0;
    if (reachCode == 0)
    {
        float sep = length(d);
        share = (sep >= radius) ? 0.0 : EvaluateBoundedFalloff(falloffCode, sep, radius);
    }
    else if (reachCode == 1)
    {
        if (d.y >= -min(15.0, height * 0.5) && d.y <= height * 1.3)
        {
            float sep = length(d.xz);
            if (sep < radius)
            {
                float taper = (d.y <= height) ? 1.0 : (1.0 - smoothstep(0.0, 1.0, (d.y - height) / (0.3 * height)));
                share = EvaluateBoundedFalloff(falloffCode, sep, radius) * taper;
            }
        }
    }
    else
    {
        float c = cos(bearing);
        float s = sin(bearing);
        float lx = d.x * c + d.z * s;
        float lz = -d.x * s + d.z * c;
        float hx = max(0.25, rec.MotionParamsB.x);
        float hz = max(0.25, rec.MotionParamsB.y);
        float qy = (d.y < 0.0) ? (-d.y / max(1.5, height * 0.5)) : (d.y / max(1.0, height));
        float q = max(max(abs(lx) / hx, abs(lz) / hz), qy);
        share = (q >= 1.0) ? 0.0 : EvaluateBoundedFalloff(falloffCode, q, 1.0);
    }

    if (share <= 0.0)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }

    float scale = strength * share * envelope;

    // 16: DragVolume
    if (modelCode == 16)
    {
        return float4(0.0, 0.0, 0.0, scale);
    }
    // 15: GravityWell
    if (modelCode == 15)
    {
        return float4(0.0, -scale, 0.0, 0.0);
    }
    // 13: LiftColumn
    if (modelCode == 13)
    {
        return float4(0.0, scale, 0.0, 0.0);
    }
    // 11: PointRepulsor
    if (modelCode == 11)
    {
        float sep = max(1.0e-3, length(d));
        return float4((d / sep) * scale, 0.0);
    }
    // 14: MagneticDipole
    if (modelCode == 14)
    {
        float clipped = max(length(d), 0.4);
        float3 u = d / clipped;
        float along = u.z * 3.0;
        float3 field = float3(along * u.x, along * u.y, along * u.z - 1.0);
        float len = max(1.0e-5, length(field));
        return float4((field / len) * scale, 0.0);
    }
    // 12: OrbitSpin
    if (modelCode == 12)
    {
        float sep = max(1.0e-3, length(d));
        float3 o = d / sep;
        float tLen = max(1.0e-5, length(float2(o.z, o.x)));
        return float4((-o.z / tLen) * scale, 0.0, (o.x / tLen) * scale, 0.0);
    }
    // 10: PointAttractor
    if (modelCode == 10)
    {
        float sep = max(1.0e-3, length(d));
        float3 o = d / sep;
        float tLen = max(1.0e-5, length(float2(o.z, o.x)));
        float turn = rec.MotionParamsB.y * share * envelope;
        return float4(-o.x * scale + (-o.z / tLen) * turn, -o.y * scale, -o.z * scale + (o.x / tLen) * turn, 0.0);
    }
    // 1: TwisterColumn
    if (modelCode == 1)
    {
        float spanH = max(1.5, height);
        float heightShare = clamp(d.y / spanH, 0.0, 1.0);
        float innerR = max(0.15, lerp(rec.MotionParamsB.x, rec.MotionParamsB.y, smoothstep(0.0, 1.0, heightShare)));
        float sep = length(d.xz);
        float rho = sep / innerR;
        float profile = (2.0 * rho) / (1.0 + rho * rho);
        float spinSign = (rec.MotionParamsB.w < 0.0) ? -1.0 : 1.0;
        float updraftMag = abs(rec.MotionParamsB.w);
        float tang = scale * profile * spinSign;
        float radial = -envelope * share * rec.MotionParamsB.z * profile;
        float up = envelope * share * updraftMag * exp(-0.42 * rho * rho);
        float2 u = (sep > 1.0e-5) ? (d.xz / sep) : float2(1.0, 0.0);
        return float4(u.y * tang + u.x * radial, up, -u.x * tang + u.y * radial, 0.0);
    }
    // 7: BlastWave
    if (modelCode == 7)
    {
        float initR = max(0.15, rec.MotionParamsB.x);
        float frontR = initR + max(0.0, rec.MotionParamsB.y) * age;
        float thick = max(0.15, rec.MotionParamsB.z);
        float sep = length(d);
        float fShare = (sep - frontR) / thick;
        if (abs(fShare) >= 3.2 || sep < 1.0e-4)
        {
            return float4(0.0, 0.0, 0.0, 0.0);
        }
        float atten = pow(initR / max(initR, frontR), 0.55);
        float outward = scale * atten * exp(-0.5 * fShare * fShare) / sep;
        return float4(d * outward, 0.0);
    }

    // Directional air stream fallback (WindGenerator / JetCorridor / GustFront / CurrentZone / WindPuff / ThermalPlume)
    float3 dir = float3(sin(bearing), (modelCode == 5) ? 1.0 : 0.0, -cos(bearing));
    return float4(dir * scale, 0.0);
}
