/*============================================================================================================================================
                                                     PARTICLEUNIFIEDCOMPUTE.SLANG
============================================================================================================================================*/
// 🧩 Unified GPU compute shader for all 102 ParticleEditor Final presets, Effectors A/B 3D displacement, Interactive 3D Ball, and BoundedForces
// Reference: Engine/ParticleSpace/ParticleUnifiedSimulator.cpp & Experimental/FluidEditor/Engine/ParticleCore/shaders.js

import ParticleUnifiedUniforms;
import BoundedForceEvaluation;

//------------------------------------------------------------------------------------------------------------------------
//                                                    DESCRIPTOR BINDINGS
//------------------------------------------------------------------------------------------------------------------------

[[vk::binding(0, 0)]] ConstantBuffer<ParticleGlobalUniformBlock>    gGlobal;
[[vk::binding(1, 0)]] ConstantBuffer<ParticleUnifiedUniformBlock>   gUniforms;
[[vk::binding(2, 0)]] ConstantBuffer<ParticleColourRampBuffer>      gRamp;
[[vk::binding(3, 0)]] RWStructuredBuffer<ParticleRecord>            gParticles;
[[vk::binding(4, 0)]] StructuredBuffer<BoundedForceGpuRecord>       gBoundedForces;

//------------------------------------------------------------------------------------------------------------------------
//                                                  MOGRAPH / GRID HELPERS
//------------------------------------------------------------------------------------------------------------------------

void EvaluateGridAnchor(uint idx, uint cap, out float3 outPos, out float3 outNorm)
{
    uint surf = uint(gUniforms.Mol2.x + 0.5);
    uint cols = max(2u, uint(gUniforms.Mol2.z + 0.5));
    uint rows = max(2u, uint(gUniforms.Mol2.w + 0.5));
    float spanX = max(0.4, (gUniforms.Phys4.x > 0.05) ? gUniforms.Phys4.x : gUniforms.Origin.w);
    float spanY = max(0.4, (gUniforms.Phys4.y > 0.05) ? gUniforms.Phys4.y : gUniforms.Origin.w);
    float spanZ = max(0.4, (gUniforms.Phys4.z > 0.05) ? gUniforms.Phys4.z : gUniforms.Origin.w);
    float R = max(0.45, (gUniforms.Origin.w > 0.25) ? gUniforms.Origin.w : spanX);

    float u = (float(idx % cols) + 0.5) / float(cols);
    float v = (float((idx / cols) % rows) + 0.5) / float(rows);
    float3 localPos = float3((u * 2.0 - 1.0) * spanX, 0.0, (v * 2.0 - 1.0) * spanZ);
    float3 localNorm = float3(0.0, 1.0, 0.0);

    if (surf == 1u)
    {
        float y = 1.0 - (2.0 * (float(idx) + 0.5) / float(max(1u, cap)));
        float rad = sqrt(max(0.0, 1.0 - y * y));
        float phi = float(idx) * 2.39996323;
        localNorm = float3(cos(phi) * rad, y, sin(phi) * rad);
        localPos = localNorm * R;
    }
    else if (surf == 2u)
    {
        float a = u * 6.2831853;
        float b = v * 6.2831853;
        float tube = R * 0.36;
        float ring = R + tube * cos(b);
        localPos = float3(cos(a) * ring, tube * sin(b), sin(a) * ring);
        localNorm = normalize(float3(cos(a) * cos(b), sin(b), sin(a) * cos(b)));
    }
    else if (surf == 3u)
    {
        float a = u * 6.2831853;
        localPos = float3(cos(a) * R, (v * 2.0 - 1.0) * spanY, sin(a) * R);
        localNorm = float3(cos(a), 0.0, sin(a));
    }

    outPos = gUniforms.Origin.xyz + localPos;
    outNorm = localNorm;
}

//------------------------------------------------------------------------------------------------------------------------
//                                                  UNIFIED STEP COMPUTE
//------------------------------------------------------------------------------------------------------------------------

[shader("compute")]
[numthreads(64, 1, 1)]
void StepUnifiedParticles(uint3 dispatchThreadId : SV_DispatchThreadID)
{
    uint idx = dispatchThreadId.x;
    uint cap = uint(gUniforms.Phys3.x + 0.5);
    if (idx >= cap)
    {
        return;
    }

    uint packedMode = uint(gUniforms.Mol.x + 0.5);
    float dt = gUniforms.Phys.x;
    float simTime = gUniforms.Phys.y;

    // 13: Mograph / Effector Grids — live Effector A/B 3D displacement even when paused (dt == 0)
    if (packedMode == 13u)
    {
        float3 anchorPos;
        float3 anchorNorm;
        EvaluateGridAnchor(idx, cap, anchorPos, anchorNorm);

        EffectorVolumeGpuRecord effA;
        effA.CentreSize = gUniforms.Extra1;
        effA.ShapeEnable = float4(gUniforms.Extra3.x, (gUniforms.Extra1.w > 0.01) ? 1.0 : 0.0, 0.0, 0.0);

        EffectorVolumeGpuRecord effB;
        effB.CentreSize = gUniforms.Extra2;
        effB.ShapeEnable = float4(gUniforms.Extra3.y, (gUniforms.Extra2.w > 0.01) ? 1.0 : 0.0, 0.0, 0.0);

        float maxH = max(0.02, gUniforms.Mol3.z);
        float4 disp = EvaluateDualEffectorDisplacement(effA, effB, anchorPos, anchorNorm, maxH);
        float3 outPos = anchorPos + disp.xyz;

        float effMode = gUniforms.Mol3.x;
        float w = disp.w;
        if (effMode < 4.5)
        {
            float freq = max(0.15, gUniforms.Mol.y);
            float spd = max(0.0, gUniforms.Mol.z);
            float3 dVec = (anchorPos - gUniforms.Origin.xyz) * freq;
            float wave = 0.5 + 0.5 * sin(dVec.x * 1.35 + dVec.y * 1.55 - simTime * spd * 1.55);
            w = (gUniforms.Extra3.w > 0.5 || disp.w > 0.001) ? lerp(wave * 0.35, 1.0, disp.w) : wave;
        }
        w = pow(clamp(w, 0.0, 1.0), max(0.45, gUniforms.Mol.w));

        float cellW = max(0.008, gUniforms.Life.z * gUniforms.Misc.x);
        float minFrac = clamp(gUniforms.Mol3.y, 0.0, 0.95);
        float latSize = cellW * lerp(minFrac, 1.0 + maxH * 0.45, w);
        float cubeH = (uint(gUniforms.Mol2.y + 0.5) == 2u) ? lerp(cellW * minFrac, maxH, w) : latSize;

        ParticleRecord outRec;
        outRec.PosAge = float4(outPos, simTime);
        outRec.VelLife = float4(0.0, 0.0, 0.0, 1.0e9);
        outRec.Colour = EvaluateParticleRampColour(gUniforms, gRamp, w);
        outRec.Colour.a *= lerp(0.45, 1.0, smoothstep(0.0, 0.22, w));
        outRec.Metrics = float4(latSize, gUniforms.Mol2.y, w, float(idx));
        outRec.Auxiliary = float4(anchorNorm, cubeH);
        gParticles[idx] = outRec;
        return;
    }

    if (dt <= 0.0)
    {
        return;
    }

    ParticleRecord rec = gParticles[idx];
    if (rec.PosAge.w >= rec.VelLife.w)
    {
        return;
    }

    float3 pos = rec.PosAge.xyz;
    float3 vel = rec.VelLife.xyz;

    // Gravity + buoyancy + drag
    vel.y += (-9.81 * gUniforms.Speed.w + gUniforms.Phys2.z) * dt;
    float dragDecay = exp(-max(0.0, gUniforms.Speed.z) * dt);
    vel *= dragDecay;

    // Interactive 3D Ball impulse
    if (gGlobal.BallPosRadius.w > 0.04)
    {
        float3 dBall = pos - gGlobal.BallPosRadius.xyz;
        float dist = length(dBall);
        float hitR = gGlobal.BallPosRadius.w + rec.Metrics.x * 0.5;
        if (dist > 1.0e-4 && dist < hitR)
        {
            float3 n = dBall / dist;
            pos = gGlobal.BallPosRadius.xyz + n * hitR;
            vel = vel * 0.4 + gGlobal.BallVelImpulse.xyz * 0.65 + n * (3.5 * gGlobal.BallVelImpulse.w);
        }
    }

    pos += vel * dt;
    if (pos.y < 0.0 && gUniforms.Phys2.y > 0.0)
    {
        pos.y = 0.0;
        vel.y = abs(vel.y) * gUniforms.Phys2.y;
        vel.xz *= 0.88;
    }

    rec.PosAge = float4(pos, rec.PosAge.w + dt);
    rec.VelLife.xyz = vel;
    float lifeFrac = clamp(rec.PosAge.w / max(0.05, rec.VelLife.w), 0.0, 1.0);
    rec.Metrics.x = lerp(gUniforms.Life.z, gUniforms.Life.w, lifeFrac) * gUniforms.Misc.x;
    rec.Metrics.y += rec.Metrics.z * dt;
    rec.Colour = EvaluateParticleRampColour(gUniforms, gRamp, lifeFrac);
    gParticles[idx] = rec;
}
