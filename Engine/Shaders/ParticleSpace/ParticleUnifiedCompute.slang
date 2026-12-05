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

    // Bounded-lifecycle redo: death is a transition, spawning is dead-slots-only.
    // Previous shader: `if (dead) return;` — dead slots were never respawned on GPU (ReleaseCount /
    // RingHead uniforms were packed but never read), so after the first generation died no new smoke
    // was ever added; and dead records kept stale position/velocity forever.
    // Now: a dead slot inside this frame's release ring window [RingHead, RingHead+ReleaseCount) is
    // respawned in place (same hash chain as CPU ReleaseParticleBatch); a dead slot outside the window
    // is parked below the world with transparent colour and never integrated again. Live slots in the
    // window are NEVER overwritten — exactly mirroring the CPU ring-scan allocator, so CPU/GPU agree.
    {
        bool isDead = (rec.PosAge.w >= rec.VelLife.w) || (rec.VelLife.w <= 0.01);
        if (isDead)
        {
            uint releaseCount = uint(gUniforms.Phys3.w + 0.5);
            uint ringHead     = uint(gUniforms.Phys4.w + 0.5);
            uint headMod      = (cap > 0u) ? (ringHead % cap) : 0u;
            uint slotOffset   = (cap > 0u) ? ((idx + cap - headMod) % cap) : 0u;
            uint windowSize   = min(releaseCount, cap);
            bool ringMode     = (packedMode < 4u) || (packedMode == 16u);
            bool inWindow     = ringMode && (releaseCount > 0u) && (slotOffset < windowSize);
            if (inWindow)
            {
                // Deterministic spawn, mirroring CPU ReleaseParticleBatch (hash chain + cone launch).
                uint st = HashU32(idx * 2654435761u + uint(gUniforms.Release.y + 0.5) * 40503u + 12345u);
                float r0 = NextRandom(st);
                float r1 = NextRandom(st);
                float r2 = NextRandom(st);
                float r3 = NextRandom(st);
                float r4 = NextRandom(st);
                float r5 = NextRandom(st);
                float r6 = NextRandom(st);

                float3 dirN = normalize(gUniforms.Dir.xyz + float3(1.0e-6, 0.0, 0.0));
                float3 upRef = (abs(dirN.y) > 0.95) ? float3(1.0, 0.0, 0.0) : float3(0.0, 1.0, 0.0);
                float3 basisT = normalize(cross(upRef, dirN));
                float3 basisB = cross(dirN, basisT);

                float3 spawnPos = gUniforms.Origin.xyz;
                uint shape = uint(gUniforms.Phys3.y + 0.5);
                float radius = max(0.0, gUniforms.Origin.w);
                if (shape == 1u)
                {
                    float z = r0 * 2.0 - 1.0;
                    float a = r1 * 6.2831853;
                    float ss = sqrt(max(0.0, 1.0 - z * z));
                    float rr = radius * pow(r2, 0.3333333);
                    spawnPos += float3(ss * cos(a) * rr, z * rr, ss * sin(a) * rr);
                }
                else if (shape == 2u)
                {
                    float a = r0 * 6.2831853;
                    float rr = radius * sqrt(r1);
                    spawnPos += float3(cos(a) * rr, 0.0, sin(a) * rr);
                }
                else if (shape == 3u || shape == 4u)
                {
                    spawnPos += float3((r0 * 2.0 - 1.0) * gUniforms.Phys4.x,
                                       (r1 * 2.0 - 1.0) * gUniforms.Phys4.y,
                                       (r2 * 2.0 - 1.0) * gUniforms.Phys4.z);
                }

                float species = gUniforms.Phys.w;
                float life = lerp(gUniforms.Life.x, gUniforms.Life.y, r3);
                float3 spawnVel;
                if (species >= 2.5 && species <= 4.5)
                {
                    // Immortal molecular species: CPU uses a temperature-scaled random cube; Temperature
                    // is not packed in the uniform ABI, so the GPU mirror uses the cone launch with
                    // infinite life (CPU records remain authoritative when uploaded).
                    life = 1.0e9;
                    float cosT = 1.0 - r4 * (1.0 - cos(gUniforms.Dir.w));
                    float sinT = sqrt(max(0.0, 1.0 - cosT * cosT));
                    float phi = r5 * 6.2831853;
                    float spd = lerp(gUniforms.Speed.x, gUniforms.Speed.y, r6);
                    float3 local = float3(sinT * cos(phi), sinT * sin(phi), cosT);
                    spawnVel = (basisT * local.x + basisB * local.y + dirN * local.z) * spd;
                }
                else
                {
                    float cosT = 1.0 - r4 * (1.0 - cos(gUniforms.Dir.w));
                    float sinT = sqrt(max(0.0, 1.0 - cosT * cosT));
                    float phi = r5 * 6.2831853;
                    float spd = lerp(gUniforms.Speed.x, gUniforms.Speed.y, r6);
                    float3 local = float3(sinT * cos(phi), sinT * sin(phi), cosT);
                    spawnVel = (basisT * local.x + basisB * local.y + dirN * local.z) * spd;
                }

                ParticleRecord spawned;
                spawned.PosAge = float4(spawnPos, 0.0);
                spawned.VelLife = float4(spawnVel, max(life, 0.05));
                spawned.Colour = EvaluateParticleRampColour(gUniforms, gRamp, 0.0);
                float initSize = gUniforms.Life.z * gUniforms.Misc.x;
                spawned.Metrics = float4(initSize, r0 * 6.2831853, (r1 - 0.5) * 4.0, float(idx));
                spawned.Auxiliary = float4(0.0, 0.0, 0.0, 0.0);
                gParticles[idx] = spawned;
                return;
            }

            // Park dead: below world, zero velocity/colour. Idempotent; rasterizer also discards
            // age >= lifetime, so dead smoke can never ghost even if a stale record is drawn.
            rec.PosAge = float4(0.0, -10000.0, 0.0, rec.VelLife.w);
            rec.VelLife = float4(0.0, 0.0, 0.0, rec.VelLife.w);
            rec.Colour = float4(0.0, 0.0, 0.0, 0.0);
            rec.Metrics.x = 0.0;
            gParticles[idx] = rec;
            return;
        }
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

    // Death transition (bounded-lifecycle redo): park instead of writing a stale corpse record.
    // The slot becomes eligible for ring-window respawn on a later frame (see spawn block above).
    if (rec.PosAge.w >= rec.VelLife.w)
    {
        rec.PosAge = float4(0.0, -10000.0, 0.0, rec.VelLife.w);
        rec.VelLife = float4(0.0, 0.0, 0.0, rec.VelLife.w);
        rec.Colour = float4(0.0, 0.0, 0.0, 0.0);
        rec.Metrics.x = 0.0;
        gParticles[idx] = rec;
        return;
    }

    float lifeFrac = clamp(rec.PosAge.w / max(0.05, rec.VelLife.w), 0.0, 1.0);
    rec.Metrics.x = lerp(gUniforms.Life.z, gUniforms.Life.w, lifeFrac) * gUniforms.Misc.x;
    rec.Metrics.y += rec.Metrics.z * dt;
    rec.Colour = EvaluateParticleRampColour(gUniforms, gRamp, lifeFrac);
    gParticles[idx] = rec;
}
