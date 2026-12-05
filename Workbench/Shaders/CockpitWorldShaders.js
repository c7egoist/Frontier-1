/*============================================================================================================================================
                                                  COCKPITWORLDSHADERS.JS
============================================================================================================================================*/
// 🧩 WebGL2 GLSL ES 3.00 shaders for 3D ControlVehicle + Track world pass and post-world CockpitSurfaceRasterization (LCD + Collimated HUD)

export const WorldGeometryVertexGlsl = `#version 300 es
precision highp float;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorRoughness; // rgb = base albedo, a = roughness (negative = emissive)

uniform mat4 uViewProj;
uniform mat4 uModel;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec4 vColorRoughness;

void main()
{
    vec4 wp = uModel * vec4(aPosition, 1.0);
    vWorldPos = wp.xyz;
    vWorldNormal = normalize(mat3(uModel) * aNormal);
    vColorRoughness = aColorRoughness;
    gl_Position = uViewProj * wp;
}
`;

export const WorldGeometryFragmentGlsl = `#version 300 es
precision highp float;

in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec4 vColorRoughness;

uniform vec3 uCameraWorldPos;
uniform int uIsTrackFloor;

out vec4 oFragColor;

void main()
{
    vec3 N = normalize(vWorldNormal);
    vec3 V = normalize(uCameraWorldPos - vWorldPos);

    if (uIsTrackFloor == 1)
    {
        // Procedural endless proving-ground asphalt + racing lane boundaries + apex kerbs + subtle 5m telemetry grid
        float roadHalfWidth = 7.5;
        float lateral = vWorldPos.y;
        float absLat = abs(lateral);
        vec3 asphalt = vec3(0.048, 0.052, 0.060);
        vec2 grid = abs(fract(vWorldPos.xy * 0.20) - 0.5);
        float gridLine = 1.0 - smoothstep(0.0, 0.018, min(grid.x, grid.y));

        vec3 col = asphalt + vec3(0.015, 0.022, 0.028) * gridLine;
        if (absLat < roadHalfWidth)
        {
            col = vec3(0.068, 0.073, 0.082);
            // Dashed center line
            float centerDash = step(0.45, fract(vWorldPos.x * 0.08)) * (1.0 - smoothstep(0.06, 0.11, absLat));
            col = mix(col, vec3(0.75, 0.78, 0.82), centerDash * 0.65);
            // Red/white FIA kerbs at +/- roadHalfWidth
            float kerbMask = smoothstep(roadHalfWidth - 0.55, roadHalfWidth - 0.48, absLat);
            float kerbStripe = step(0.5, fract(vWorldPos.x * 0.45));
            vec3 kerbCol = mix(vec3(0.86, 0.18, 0.18), vec3(0.90, 0.92, 0.94), kerbStripe);
            col = mix(col, kerbCol, kerbMask * 0.88);
        }

        float distFade = exp(-length(vWorldPos.xy - uCameraWorldPos.xy) * 0.0085);
        vec3 horizonFog = vec3(0.028, 0.036, 0.052);
        oFragColor = vec4(mix(horizonFog, col, distFade), 1.0);
        return;
    }

    if (vColorRoughness.a < 0.0)
    {
        // Pure emissive lamp / brake strip / pylon beacon
        oFragColor = vec4(vColorRoughness.rgb, 1.0);
        return;
    }

    vec3 baseCol = vColorRoughness.rgb;
    float rough  = clamp(vColorRoughness.a, 0.05, 1.0);

    vec3 sunDir = normalize(vec3(0.52, -0.38, 0.76));
    vec3 fillDir= normalize(vec3(-0.60, 0.45, 0.66));
    float ndl1  = max(dot(N, sunDir), 0.0);
    float ndl2  = max(dot(N, fillDir), 0.0);

    vec3 H = normalize(sunDir + V);
    float specPow = mix(180.0, 12.0, rough);
    float spec = pow(max(dot(N, H), 0.0), specPow) * mix(0.85, 0.08, rough);
    float fresnel = pow(1.0 - max(dot(N, V), 0.0), 4.0) * mix(0.45, 0.04, rough);

    vec3 skyEnv = mix(vec3(0.05, 0.06, 0.08), vec3(0.18, 0.24, 0.34), clamp(N.z * 0.5 + 0.5, 0.0, 1.0));
    vec3 lit = baseCol * (skyEnv * 0.95 + vec3(0.98, 0.96, 0.92) * ndl1 * 0.85 + vec3(0.35, 0.48, 0.68) * ndl2 * 0.35)
             + vec3(0.88, 0.94, 1.0) * (spec + fresnel * 0.55);

    oFragColor = vec4(lit, 1.0);
}
`;

// Post-World 3D Diegetic LCD + Collimated Windshield Optical HUD Shader (mirrors CockpitSurfaceRasterization.slang 1:1)
export const CockpitSurfaceVertexGlsl = `#version 300 es
precision highp float;

uniform mat4 uViewProj;
uniform vec3 uQuadCenter;
uniform vec3 uQuadRight;
uniform vec3 uQuadUp;
uniform vec2 uHalfSizeMeters;

out vec3 vWorldPos;
out vec2 vQuadUv;

void main()
{
    const vec2 kCorners[6] = vec2[6](
        vec2(-1.0, -1.0),
        vec2( 1.0, -1.0),
        vec2( 1.0,  1.0),
        vec2(-1.0, -1.0),
        vec2( 1.0,  1.0),
        vec2(-1.0,  1.0)
    );
    vec2 c = kCorners[gl_VertexID % 6];
    vec3 wp = uQuadCenter
            + uQuadRight * (c.x * uHalfSizeMeters.x)
            + uQuadUp    * (c.y * uHalfSizeMeters.y);

    vWorldPos = wp;
    // WebGL FBO texture has top of encoded UI at v = 1.0 and bottom at v = 0.0
    vQuadUv   = vec2(c.x * 0.5 + 0.5, c.y * 0.5 + 0.5);
    gl_Position = uViewProj * vec4(wp, 1.0);
}
`;

export const CockpitSurfaceFragmentGlsl = `#version 300 es
precision highp float;

in vec3 vWorldPos;
in vec2 vQuadUv;

uniform sampler2D uDisplayTex;
uniform vec3 uCameraWorldPos;
uniform vec3 uSurfaceNormal;
uniform int uCollimatedMode;
uniform vec3 uVirtualOrigin;
uniform vec3 uVirtualRight;
uniform vec3 uVirtualUp;
uniform vec3 uVirtualNormal;
uniform vec2 uVirtualHalfMeters;
uniform float uLuminanceGain;
uniform float uGlassTintOpacity;

out vec4 oFragColor;

void main()
{
    vec3 viewRay = normalize(vWorldPos - uCameraWorldPos);

    if (uCollimatedMode == 1)
    {
        float denom = dot(viewRay, uVirtualNormal);
        float tHit  = dot(uVirtualOrigin - uCameraWorldPos, uVirtualNormal) /
                      (abs(denom) > 1.0e-5 ? denom : -1.0e-5);
        if (tHit <= 0.0) discard;

        vec3 virtPt = uCameraWorldPos + viewRay * tHit;
        vec3 rel    = virtPt - uVirtualOrigin;
        vec2 virtUv = vec2(
            dot(rel, uVirtualRight) / max(2.0 * uVirtualHalfMeters.x, 1.0e-4) + 0.5,
            dot(rel, uVirtualUp)    / max(2.0 * uVirtualHalfMeters.y, 1.0e-4) + 0.5
        );

        vec2 glassEdge = min(vQuadUv, 1.0 - vQuadUv);
        float combinerMask = smoothstep(0.0, 0.035, min(glassEdge.x, glassEdge.y));

        vec4 hudTex = vec4(0.0);
        if (virtUv.x >= 0.0 && virtUv.x <= 1.0 && virtUv.y >= 0.0 && virtUv.y <= 1.0)
        {
            hudTex = texture(uDisplayTex, virtUv);
        }

        float cosInc = abs(dot(-viewRay, normalize(uSurfaceNormal)));
        float fresnel = 0.03 + 0.14 * pow(1.0 - cosInc, 4.0);
        vec3 glassTint = vec3(0.05, 0.12, 0.16) * (uGlassTintOpacity * fresnel * combinerMask);
        vec3 projRgb   = hudTex.rgb * uLuminanceGain * combinerMask;
        float alpha    = clamp(uGlassTintOpacity * combinerMask * 0.25, 0.0, 0.35);

        oFragColor = vec4(projRgb + glassTint, alpha);
        return;
    }

    vec4 uiSample = texture(uDisplayTex, vQuadUv);
    vec2 edgeD = min(vQuadUv, 1.0 - vQuadUv);
    float bevelMask = smoothstep(0.0, 0.015, min(edgeD.x, edgeD.y));
    float rimLine   = smoothstep(0.020, 0.012, min(edgeD.x, edgeD.y)) * bevelMask;

    float cosView = clamp(dot(-viewRay, normalize(uSurfaceNormal)), 0.0, 1.0);
    float antiGlare = (0.018 + 0.06 * pow(1.0 - cosView, 5.0)) * (1.0 - uGlassTintOpacity * 0.5);

    vec3 chassisCol = vec3(0.016, 0.018, 0.022);
    vec3 screenCol  = chassisCol * (1.0 - uiSample.a) + uiSample.rgb * uLuminanceGain;
    screenCol += vec3(0.04, 0.055, 0.075) * antiGlare;
    screenCol  = mix(vec3(0.07, 0.08, 0.10), screenCol, bevelMask);
    screenCol += vec3(0.12, 0.18, 0.22) * rimLine * 0.42;

    oFragColor = vec4(screenCol, 1.0);
}
`;
