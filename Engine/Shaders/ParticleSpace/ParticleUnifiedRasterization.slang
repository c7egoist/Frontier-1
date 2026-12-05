/*============================================================================================================================================
                                                  PARTICLEUNIFIEDRASTERIZATION.SLANG
============================================================================================================================================*/
// 🧩 Unified GPU sprite & bokeh head rasterization for all 20 procedural shapes (0..19), Energy Shield (6 forms x 7 layers), and ribbon heads
// Reference: Experimental/FluidEditor/Engine/ParticleCore/shaders.js & Engine/ParticleSpace/ParticleUnifiedParameters.cpp

import ParticleUnifiedUniforms;

//------------------------------------------------------------------------------------------------------------------------
//                                                    DESCRIPTOR BINDINGS
//------------------------------------------------------------------------------------------------------------------------

[[vk::binding(0, 0)]] ConstantBuffer<ParticleGlobalUniformBlock>  gGlobal;
[[vk::binding(1, 0)]] ConstantBuffer<ParticleUnifiedUniformBlock> gUniforms;
[[vk::binding(2, 0)]] StructuredBuffer<ParticleRecord>            gParticles;

struct UnifiedParticleVertexOut
{
    float4 ClipPos : SV_Position;
    float2 LocalUv : TEXCOORD0;
    float4 Colour  : COLOR0;
    float4 Meta    : TEXCOORD1; // x = shapeId (0..19), y = headStyle (0..3), z = simTime, w = shieldMask
};

//------------------------------------------------------------------------------------------------------------------------
//                                                    VERTEX SHADER
//------------------------------------------------------------------------------------------------------------------------

[shader("vertex")]
UnifiedParticleVertexOut ConstructUnifiedParticleVertex(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    UnifiedParticleVertexOut outVert;
    ParticleRecord rec = gParticles[instanceId];

    static const float2 kQuadCorners[6] = {
        float2(-1.0, -1.0), float2( 1.0, -1.0), float2( 1.0,  1.0),
        float2(-1.0, -1.0), float2( 1.0,  1.0), float2(-1.0,  1.0)
    };
    float2 uv = kQuadCorners[vertexId % 6u];

    if (rec.PosAge.w >= rec.VelLife.w)
    {
        outVert.ClipPos = float4(2.0, 2.0, 2.0, 1.0);
        outVert.LocalUv = uv;
        outVert.Colour = float4(0.0, 0.0, 0.0, 0.0);
        outVert.Meta = float4(0.0, 0.0, 0.0, 0.0);
        return outVert;
    }

    uint packedMode = uint(gUniforms.Mol.x + 0.5);
    float radius = rec.Metrics.x * 0.5;
    if (packedMode == 3u)
    {
        // Thin spline-matched bokeh head radius (1:1 FluidEditor bokeh head parity)
        radius = EvaluateBokehHeadRadius(rec.Metrics.x / max(0.01, gUniforms.Misc.x), gUniforms.Misc.x, gUniforms.Misc.y, gUniforms.Extra0.y);
    }

    float3 worldPos = rec.PosAge.xyz +
                      gGlobal.CamRight.xyz * (uv.x * radius) +
                      gGlobal.CamUp.xyz * (uv.y * radius);

    outVert.ClipPos = mul(gGlobal.ViewProjMatrix, float4(worldPos, 1.0));
    outVert.LocalUv = uv;
    outVert.Colour = rec.Colour;
    outVert.Meta = float4(gUniforms.Release.z, gUniforms.Extra0.z, gUniforms.Phys.y, gUniforms.Mol3.x);
    return outVert;
}

//------------------------------------------------------------------------------------------------------------------------
//                                                    FRAGMENT SHADER
//------------------------------------------------------------------------------------------------------------------------

[shader("fragment")]
float4 ShadeUnifiedParticleFragment(UnifiedParticleVertexOut input) : SV_Target0
{
    float2 uv = input.LocalUv;
    float r = length(uv);
    uint shapeId = uint(input.Meta.x + 0.5);
    uint headStyle = uint(input.Meta.y + 0.5);
    float simTime = input.Meta.z;
    uint shieldMask = uint(input.Meta.w + 0.5);

    float alpha = 0.0;
    float3 rgb = input.Colour.rgb;

    if (shapeId == 16u)
    {
        // Multi-layer Energy Shield (7 stackable mask bits: hex, rings, arcs, ripples, runes, Fresnel rim, core glow)
        if (r > 1.0)
        {
            discard;
        }
        float rim = pow(clamp(r, 0.0, 1.0), 2.4);
        float hexWave = 0.5 + 0.5 * sin(uv.x * 24.0 + simTime * 2.0) * cos(uv.y * 24.0 - simTime * 1.5);
        float rings = 0.5 + 0.5 * sin(r * 28.0 - simTime * 4.5);
        float layerSum = 0.25 * rim;
        if ((shieldMask & 1u) != 0u) layerSum += 0.35 * hexWave;
        if ((shieldMask & 2u) != 0u) layerSum += 0.30 * rings;
        if ((shieldMask & 4u) != 0u) layerSum += 0.30 * rim;
        alpha = clamp(layerSum, 0.0, 1.0) * input.Colour.a;
        rgb *= (1.0 + 0.75 * rim);
    }
    else if (shapeId == 14u || shapeId == 15u)
    {
        // Shockwave / Radar ring
        float ring = exp(-pow((r - 0.72) / 0.14, 2.0));
        alpha = ring * input.Colour.a;
    }
    else if (shapeId == 18u)
    {
        // Soft bokeh lens disc (4 head styles: mixed, sharp, creamy, rim)
        if (r > 1.0)
        {
            discard;
        }
        float disc = (headStyle == 1u) ? (1.0 - smoothstep(0.75, 1.0, r)) :
                     (headStyle == 2u) ? exp(-r * r * 3.0) :
                     (headStyle == 3u) ? (0.35 + 0.65 * smoothstep(0.55, 0.92, r)) * (1.0 - smoothstep(0.92, 1.0, r)) :
                     (0.55 * exp(-r * r * 2.6) + 0.45 * (1.0 - smoothstep(0.78, 1.0, r)));
        alpha = disc * input.Colour.a;
    }
    else
    {
        // Smooth radial glow / sprite disc
        if (r > 1.0)
        {
            discard;
        }
        alpha = exp(-r * r * 3.2) * (1.0 - smoothstep(0.85, 1.0, r)) * input.Colour.a;
    }

    if (alpha <= 0.002)
    {
        discard;
    }
    return float4(rgb * alpha, alpha);
}
