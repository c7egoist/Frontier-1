/*============================================================================================================================================
                                                  VEHICLESTUDIOSHOWCASE.JS
============================================================================================================================================*/
// 🧩 Dedicated WebGL2 4x-MSAA 3D ControlVehicle Studio & Highway Showcase Renderer
//    Decodes Content/Geometry/Vehicles/ControlVehicle{Body,Rim,Tyre}.face and renders live interactive 3D views for:
//      - Android Home Screen (alpha-composited 3D hero stage with contact shadow & live headlamps)
//      - Car Settings -> Lights & ambient (live 3D headlamp cones, amber DRL, welcome light carpet & cabin ambient)
//      - Car Settings -> Air suspension (live spring-smoothed -20mm / 0mm / +30mm 3D body ride-height over 3D wheels)
//      - Car Settings -> Seats & cabin + Climate (X-ray translucent ControlVehicle body shell + articulating 3D seats)
//      - Surround Cameras & 60-FPS 3D Apex GT Rush highway chase racer

import { HmiPageId } from "../Units/CenterConsoleHmiEncoder.js";
import { GraphicalInterfaceWidgets } from "./GraphicalInterfaceWidgets.js";

const VehicleHeightRebase  = 0.11285;
const VehicleGroundLift    = 0.53;
const RimToHubScale        = 0.34460 / 0.344818;
const BodyCreaseCosine     = Math.cos(38.0 * Math.PI / 180.0);
const CornerNormalsPresent = 1;

const StudioAxleMounts = [
    { mount: [ 1.7274,  1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: false, front: true  },
    { mount: [ 1.7274, -1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: true,  front: true  },
    { mount: [-1.6686,  1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: false, front: false },
    { mount: [-1.6686, -1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: true,  front: false },
];

//------------------------------------------------------------------------------------------------------------------------
//                                           COLUMN-MAJOR MAT4 HELPERS
//------------------------------------------------------------------------------------------------------------------------

function mat4Identity()
{
    const m = new Float32Array(16);
    m[0] = m[5] = m[10] = m[15] = 1.0;
    return m;
}

function mat4Multiply(a, b)
{
    const out = new Float32Array(16);
    for (let col = 0; col < 4; col++)
    {
        for (let row = 0; row < 4; row++)
        {
            out[col * 4 + row] =
                a[0 * 4 + row] * b[col * 4 + 0] +
                a[1 * 4 + row] * b[col * 4 + 1] +
                a[2 * 4 + row] * b[col * 4 + 2] +
                a[3 * 4 + row] * b[col * 4 + 3];
        }
    }
    return out;
}

function mat4Translate(x, y, z)
{
    const m = mat4Identity();
    m[12] = x; m[13] = y; m[14] = z;
    return m;
}

function mat4Scale(sx, sy, sz)
{
    const m = mat4Identity();
    m[0] = sx; m[5] = sy; m[10] = sz;
    return m;
}

function mat4RotateX(rad)
{
    const m = mat4Identity(), c = Math.cos(rad), s = Math.sin(rad);
    m[5] = c; m[6] = s; m[9] = -s; m[10] = c;
    return m;
}

function mat4RotateY(rad)
{
    const m = mat4Identity(), c = Math.cos(rad), s = Math.sin(rad);
    m[0] = c; m[2] = -s; m[8] = s; m[10] = c;
    return m;
}

function mat4RotateZ(rad)
{
    const m = mat4Identity(), c = Math.cos(rad), s = Math.sin(rad);
    m[0] = c; m[1] = s; m[4] = -s; m[5] = c;
    return m;
}

function mat4Perspective(fovYRad, aspect, near, far)
{
    const f  = 1.0 / Math.tan(0.5 * fovYRad);
    const nf = 1.0 / (near - far);
    const m  = new Float32Array(16);
    m[0]  = f / aspect;
    m[5]  = f;
    m[10] = (far + near) * nf;
    m[11] = -1.0;
    m[14] = (2.0 * far * near) * nf;
    return m;
}

function mat4LookAt(eye, center, up)
{
    let fx = center[0] - eye[0], fy = center[1] - eye[1], fz = center[2] - eye[2];
    const fl = Math.hypot(fx, fy, fz) || 1.0;
    fx /= fl; fy /= fl; fz /= fl;

    let sx = fy * up[2] - fz * up[1];
    let sy = fz * up[0] - fx * up[2];
    let sz = fx * up[1] - fy * up[0];
    const sl = Math.hypot(sx, sy, sz) || 1.0;
    sx /= sl; sy /= sl; sz /= sl;

    const ux = sy * fz - sz * fy;
    const uy = sz * fx - sx * fz;
    const uz = sx * fy - sy * fx;

    const m = mat4Identity();
    m[0] = sx;  m[4] = sy;  m[8]  = sz;  m[12] = -(sx * eye[0] + sy * eye[1] + sz * eye[2]);
    m[1] = ux;  m[5] = uy;  m[9]  = uz;  m[13] = -(ux * eye[0] + uy * eye[1] + uz * eye[2]);
    m[2] = -fx; m[6] = -fy; m[10] = -fz; m[14] =  (fx * eye[0] + fy * eye[1] + fz * eye[2]);
    return m;
}

//------------------------------------------------------------------------------------------------------------------------
//                                           STUDIO GLSL ES 3.00 SHADERS
//------------------------------------------------------------------------------------------------------------------------

const StudioVertexGlsl = `#version 300 es
precision highp float;

layout(location = 0) in vec3  aPosition;
layout(location = 1) in vec3  aNormal;
layout(location = 2) in vec4  aColorRoughness;
layout(location = 3) in float aFamily;

uniform mat4 uViewProj;
uniform mat4 uModel;
uniform int  uPassKind;

out vec3  vWorldPos;
out vec3  vWorldNormal;
out vec4  vColorRoughness;
out float vFamily;

void main()
{
    if (uPassKind == 2)
    {
        vec2 ndc        = sign(aPosition.xy);
        vWorldPos       = vec3(ndc, 0.0);
        vWorldNormal    = vec3(0.0, 0.0, 1.0);
        vColorRoughness = aColorRoughness;
        vFamily         = aFamily;
        gl_Position     = vec4(ndc, 0.9999, 1.0);
        return;
    }
    vec4 wp         = uModel * vec4(aPosition, 1.0);
    vWorldPos       = wp.xyz;
    vWorldNormal    = normalize(mat3(uModel) * aNormal);
    vColorRoughness = aColorRoughness;
    vFamily         = aFamily;
    gl_Position     = uViewProj * wp;
}
`;

const StudioFragmentGlsl = `#version 300 es
precision highp float;

in vec3  vWorldPos;
in vec3  vWorldNormal;
in vec4  vColorRoughness;
in float vFamily;

uniform vec3  uCameraPos;
uniform int   uPassKind;         // 0 = solid/translucent mesh, 1 = studio/highway floor
uniform int   uFloorMode;        // 1 = Home transparent, 2 = Lighting, 3 = Suspension, 4 = Surround, 5 = Outrun, 6 = Cutaway, 7 = Drift Arena, 8 = Slalom Bay
uniform int   uHeadlampMode;     // 0 = Off, 1 = Low, 2 = Matrix, 3 = Laser
uniform int   uAmberDrl;         // 0 / 1
uniform int   uWelcomeCarpet;    // 0 / 1
uniform vec3  uAccentRgb;
uniform vec3  uPaintOverride;    // rgb > 0 overrides family-6 body paint
uniform float uMeshAlpha;        // 1.0 solid, < 1.0 X-ray shell
uniform float uRoadScroll;
uniform float uPlayerY;
uniform vec2  uPlayerPos;
uniform int   uTargetZone;
uniform float uBoostGlow;
uniform float uScanMode;         // 0 = solid obsidian, 1 = Ref 3 cyan laser-scan X-ray sweep, 2 = Ref 2 emerald-cyan holographic blueprint
uniform float uScanTime;
uniform float uSteerRad;         // Live steering angle in radians for 3D floor radar arc & pointer ray
uniform vec2  uTorqueTraction;   // (torqueFrac01, tractionFrac01) for 3D floor chassis turntable gauges
uniform vec4  uZoneTemps;        // (FL, FR, RL, RR) effective temperatures in Celsius for 3D cabin thermal floor

out vec4 oFragColor;

vec3 evaluateThermalColor(float tempC)
{
    float t = clamp((tempC - 16.0) / 12.0, 0.0, 1.0);
    vec3 coolCol = vec3(0.08, 0.72, 0.98);
    vec3 midCol  = vec3(0.14, 0.86, 0.60);
    vec3 warmCol = vec3(0.98, 0.34, 0.14);
    return (t < 0.5) ? mix(coolCol, midCol, t * 2.0) : mix(midCol, warmCol, (t - 0.5) * 2.0);
}

float boxContactShadow(vec2 p, vec2 halfExt, float softness)
{
    vec2 d = abs(p) - halfExt;
    float sd = length(max(d, vec2(0.0))) + min(max(d.x, d.y), 0.0);
    return 1.0 - smoothstep(-softness * 0.35, softness, sd);
}

vec4 evaluateHeadlampGroundPool(vec2 p)
{
    vec3 beamTint = (uAmberDrl == 1 && uHeadlampMode == 1)
        ? vec3(1.00, 0.76, 0.28)
        : ((uHeadlampMode == 3) ? vec3(0.76, 0.93, 1.00) : vec3(0.90, 0.96, 1.00));

    float totalI = 0.0;
    if (uHeadlampMode > 0)
    {
        float reach = (uHeadlampMode == 1) ? 4.4 : ((uHeadlampMode == 2) ? 6.6 : 9.2);
        float spread = (uHeadlampMode == 1) ? 0.34 : ((uHeadlampMode == 2) ? 0.44 : 0.26);
        for (int side = -1; side <= 1; side += 2)
        {
            vec2 lampOrigin = vec2(3.02, float(side) * 0.84);
            vec2 rel = p - lampOrigin;
            if (rel.x > -0.15)
            {
                float fwd = max(rel.x, 0.0);
                float coneHalfW = 0.20 + fwd * spread;
                float latNorm = abs(rel.y - float(side) * fwd * 0.05) / coneHalfW;
                float coneMask = (1.0 - smoothstep(0.62, 1.05, latNorm))
                               * smoothstep(-0.10, 0.35, rel.x)
                               * exp(-fwd / reach);
                if (uHeadlampMode == 2)
                {
                    float matrixSeg = 0.88 + 0.12 * cos(rel.y * 9.0);
                    coneMask *= matrixSeg;
                }
                else if (uHeadlampMode == 3)
                {
                    float laserCore = (1.0 - smoothstep(0.0, 0.24, latNorm)) * exp(-fwd / 11.5) * 0.85;
                    coneMask = coneMask * 0.72 + laserCore;
                }
                totalI += coneMask;
            }
        }
    }

    vec3 glowRgb = beamTint * clamp(totalI, 0.0, 1.35);
    float glowA  = clamp(totalI * 0.72, 0.0, 0.85);

    // Amber DRL near-nose glow
    if (uAmberDrl == 1)
    {
        float drlPool = exp(-length((p - vec2(3.18, 0.0)) * vec2(1.1, 0.65)) * 1.65) * 0.48;
        glowRgb += vec3(1.00, 0.66, 0.14) * drlPool;
        glowA    = max(glowA, drlPool * 0.65);
    }

    // Welcome Light Carpet along both doors
    if (uWelcomeCarpet == 1)
    {
        float sideY = abs(p.y);
        if (sideY > 1.22 && sideY < 2.55 && p.x > -1.55 && p.x < 1.45)
        {
            float outDist = (sideY - 1.22) / 1.33;
            float env = sin(clamp(outDist, 0.0, 1.0) * 3.14159)
                      * smoothstep(-1.55, -1.05, p.x)
                      * (1.0 - smoothstep(0.95, 1.45, p.x));
            float chev = step(0.42, fract((p.x - sideY * 0.65) * 2.8));
            float carpetI = env * (0.32 + 0.68 * chev) * 0.78;
            glowRgb += uAccentRgb * carpetI;
            glowA    = max(glowA, carpetI * 0.75);
        }
    }

    // Subtle ruby taillight rear floor bounce
    float rearPool = exp(-length((p - vec2(-3.28, 0.0)) * vec2(1.15, 0.72)) * 1.65) * 0.34;
    glowRgb += vec3(0.98, 0.16, 0.22) * rearPool;
    glowA    = max(glowA, rearPool * 0.45);

    return vec4(glowRgb, glowA);
}

void main()
{
    if (uPassKind == 2)
    {
        float ndcX = vWorldPos.x;
        float ndcY = vWorldPos.y;
        float skyT = clamp(ndcY * 0.5 + 0.5, 0.0, 1.0);
        float asp  = 1232.0 / 608.0;
        if (uFloorMode == 11)
        {
            // Lush Rayman-style Golden-Hour Sunset -> Deep Emerald-Teal Twilight Sky + Sun Disc + Valley Mist!
            float horizon = pow(1.0 - skyT, 1.75);
            vec3 bg = vec3(
                0.055 + 0.10 * (1.0 - skyT) + 0.82 * horizon,
                0.220 + 0.26 * (1.0 - skyT) + 0.42 * horizon,
                0.340 + 0.14 * (1.0 - skyT) - 0.08 * horizon
            );
            float sunD    = length(vec2((ndcX - 0.56) * asp, ndcY - 0.44));
            float sunCore = clamp(1.0 - (sunD - 0.12) / 0.06, 0.0, 1.0);
            float sunHalo = exp(-sunD * 2.4) * 0.48;
            bg += vec3(0.98 * (sunCore * 0.85 + sunHalo), 0.86 * (sunCore * 0.80 + sunHalo * 0.82), 0.48 * (sunCore * 0.60 + sunHalo * 0.45));
            float mistWave = sin(ndcX * 4.5 + uRoadScroll * 0.08) * 0.06 - 0.58;
            if (ndcY < mistWave)
            {
                float mt = clamp((mistWave - ndcY) * 2.2, 0.0, 1.0);
                bg = mix(bg, vec3(0.08, 0.34, 0.42), mt);
            }
            oFragColor = vec4(min(bg, vec3(1.0)), 1.0);
            return;
        }
        else if (uFloorMode == 12)
        {
            // Deep Cyber-Violet Warp Tunnel Abyss with blazing center portal glow
            float rad  = length(vec2(ndcX * asp, ndcY));
            float core = exp(-rad * 2.8);
            oFragColor = vec4(0.030 + 0.24 * core, 0.024 + 0.55 * core, 0.085 + 0.78 * core, 1.0);
            return;
        }
        oFragColor = vec4(0.024 + 0.032 * skyT, 0.034 + 0.048 * skyT, 0.052 + 0.074 * skyT, 1.0);
        return;
    }

    if (uPassKind == 1)
    {
        if (uFloorMode == 13)
        {
            // Game 5: Orbit Prism Breaker 3D Isometric Neon Arena Floor
            vec2 p = vWorldPos.xy;
            if (abs(p.x) > 7.2 || abs(p.y) > 7.2) discard;
            vec3 col = vec3(0.038, 0.046, 0.072);
            vec2 g = abs(p - round(p));
            float grid = max(clamp(1.0 - g.x / 0.035, 0.0, 1.0), clamp(1.0 - g.y / 0.035, 0.0, 1.0)) * 0.22;
            col += vec3(0.16, 0.62, 0.95) * grid;
            float border = max(
                clamp(1.0 - abs(abs(p.x) - 6.6) / 0.18, 0.0, 1.0),
                clamp(1.0 - abs(p.y - 6.6) / 0.18, 0.0, 1.0));
            col += vec3(0.24, 0.88, 0.98) * border;
            float orbD = length(p - uPlayerPos);
            float orbG = exp(-orbD * 0.95) * 0.45;
            col += vec3(0.96, 0.42, 0.98) * orbG;
            oFragColor = vec4(min(col, vec3(1.0)), 1.0);
            return;
        }
        vec2 p = vWorldPos.xy;
        float radial = length(p * vec2(0.58, 0.88));
        float edgeFade = 1.0 - smoothstep(4.2, 6.8, radial);

        float bodyOcc = boxContactShadow(p, vec2(2.88, 1.06), 0.72) * 0.78;
        float wheelOcc = 0.0;
        vec2 mounts[4] = vec2[4](
            vec2( 1.7274,  1.0475),
            vec2( 1.7274, -1.0475),
            vec2(-1.6686,  1.0475),
            vec2(-1.6686, -1.0475)
        );
        for (int i = 0; i < 4; i++)
        {
            wheelOcc = max(wheelOcc, 1.0 - smoothstep(0.18, 0.62, length((p - mounts[i]) * vec2(1.0, 1.55))));
        }
        float shadow = clamp(max(bodyOcc, wheelOcc * 0.92), 0.0, 0.92) * edgeFade;

        if (uFloorMode == 1)
        {
            // Android Home Screen: seamless premultiplied alpha floor shadow + studio turntable ring + live beam pool
            float ringDist = abs(length(p * vec2(0.60, 0.95)) - 2.65);
            float ringAlpha = (1.0 - smoothstep(0.012, 0.055, ringDist)) * 0.28 * edgeFade;
            vec4 pool = evaluateHeadlampGroundPool(p) * edgeFade;

            float outA = clamp(max(shadow * 0.82, max(ringAlpha, pool.a)), 0.0, 0.92);
            vec3 shadowTint = vec3(0.012, 0.016, 0.028);
            vec3 premulRgb = shadowTint * (shadow * 0.82) * (1.0 - pool.a * 0.6)
                           + uAccentRgb * ringAlpha
                           + pool.rgb * 0.72;
            oFragColor = vec4(premulRgb, outA);
            return;
        }

        if (uFloorMode == 5)
        {
            // Game 0: Wangan Outrun GT — Matte-Obsidian Midnight Expressway + Ember Guardrails
            float roadHalfW = 5.15;
            float absY = abs(p.y);
            vec3 col = vec3(0.030, 0.032, 0.040);
            if (absY < roadHalfW)
            {
                col = vec3(0.056, 0.058, 0.070);
                for (int d = -1; d <= 1; d += 2)
                {
                    float divY = float(d) * 1.68;
                    float dash = step(0.45, fract(p.x * 0.12 + uRoadScroll)) * (1.0 - smoothstep(0.05, 0.11, abs(p.y - divY)));
                    col = mix(col, vec3(0.92, 0.94, 0.98), dash * 0.82);
                }
                float kerb = smoothstep(roadHalfW - 0.36, roadHalfW - 0.24, absY);
                float stripe = step(0.5, fract(p.x * 0.55 + uRoadScroll * 2.0));
                vec3 kerbCol = mix(uAccentRgb, vec3(0.94, 0.96, 0.99), stripe);
                col = mix(col, kerbCol, kerb * 0.92);
            }
            else
            {
                vec2 grid = abs(fract(p * 0.25 + vec2(uRoadScroll, 0.0)) - 0.5);
                float gLine = 1.0 - smoothstep(0.0, 0.022, min(grid.x, grid.y));
                col += uAccentRgb * gLine * 0.16;
            }
            float playerShadow = boxContactShadow(p - vec2(0.0, uPlayerY), vec2(2.85, 1.05), 0.65);
            col *= (1.0 - playerShadow * 0.76);
            if (uBoostGlow > 0.01)
            {
                float boostPool = exp(-length((p - vec2(-3.35, uPlayerY)) * vec2(0.55, 1.25)) * 0.85) * uBoostGlow;
                col += uAccentRgb * boostPool * 1.15;
            }
            float fog = exp(-length(p - uCameraPos.xy) * 0.017);
            vec3 duskHorizon = vec3(0.075, 0.058, 0.068);
            oFragColor = vec4(mix(duskHorizon, col, fog), 1.0);
            return;
        }

        if (uFloorMode == 7)
        {
            // Game 1: Touge Drift Arena — Circular Obsidian Skidpad + Rubber Grooves + 4 Glowing Apex Clipping Zones
            float r = length(p);
            vec3 col = vec3(0.036, 0.038, 0.045);
            if (r > 6.0 && r < 15.2)
            {
                col = vec3(0.062, 0.065, 0.076);
                // Heated twin-tyre drift rubber grooves around nominal 10.6 m drift line
                float groove1 = exp(-pow((r - 9.85) * 3.2, 2.0)) * 0.38;
                float groove2 = exp(-pow((r - 11.25) * 3.2, 2.0)) * 0.38;
                col *= (1.0 - (groove1 + groove2));

                // Inner & outer ember-white kerbs
                float innerKerb = 1.0 - smoothstep(0.0, 0.26, abs(r - 6.2));
                float outerKerb = 1.0 - smoothstep(0.0, 0.26, abs(r - 14.8));
                float seg = step(0.5, fract(atan(p.y, p.x) * 9.5493));
                vec3 kCol = mix(uAccentRgb, vec3(0.94, 0.96, 0.99), seg);
                col = mix(col, kCol, clamp(innerKerb + outerKerb, 0.0, 1.0) * 0.88);
            }
            // 4 Apex Clipping Zones at 0, 90, 180, 270 deg on radius 10.6 m
            for (int z = 0; z < 4; z++)
            {
                float ang = float(z) * 1.5707963;
                vec2 zc   = vec2(cos(ang), sin(ang)) * 10.6;
                float zd  = length(p - zc);
                float ring = 1.0 - smoothstep(0.04, 0.18, abs(zd - 2.35));
                float fill = (1.0 - smoothstep(0.0, 2.35, zd)) * 0.28;
                vec3 zCol  = (z == uTargetZone) ? uAccentRgb * 1.35 : vec3(0.42, 0.46, 0.54);
                col += zCol * (ring * 0.95 + ((z == uTargetZone) ? fill * 1.2 : fill * 0.25));
            }
            // Heated tyre glow right under the drifting player car
            float carGlow = exp(-length(p - uPlayerPos) * 0.55) * 0.42;
            col += uAccentRgb * carGlow;
            float fog = exp(-length(p - uCameraPos.xy) * 0.018);
            oFragColor = vec4(mix(vec3(0.055, 0.050, 0.058), col, fog), 1.0);
            return;
        }

        if (uFloorMode == 8)
        {
            // Game 2: Parktronic Slalom & Precision Bay — Metric Laser Deck + Ultrasonic Floor Rings + Target Bay
            vec3 col = vec3(0.042, 0.045, 0.054);
            if (abs(p.y) < 6.8 && p.x > -16.5 && p.x < 16.5)
            {
                col = vec3(0.064, 0.068, 0.080);
                vec2 g = abs(fract(p * 0.5) - 0.5);
                float gMask = 1.0 - smoothstep(0.0, 0.022, min(g.x, g.y));
                col += vec3(0.18, 0.20, 0.25) * gMask * 0.35;
                float laneWall = 1.0 - smoothstep(0.0, 0.16, abs(abs(p.y) - 6.5));
                col = mix(col, uAccentRgb, laneWall * 0.78);
            }
            // Target Parking Bay at (12.8, 0.0)
            vec2 bayRel = abs(p - vec2(12.8, 0.0));
            float bayBox = max(bayRel.x - 3.3, bayRel.y - 1.75);
            float bayBorder = 1.0 - smoothstep(0.0, 0.14, abs(bayBox));
            float bayFill   = (1.0 - smoothstep(-0.2, 0.0, bayBox)) * (0.24 + 0.12 * sin(uRoadScroll * 6.28318));
            col += vec3(0.26, 0.94, 0.66) * (bayBorder * 0.95 + bayFill);

            // Live Ultrasonic Concentric Rings around the player ControlVehicle
            float pd = length(p - uPlayerPos);
            if (pd > 2.2 && pd < 6.6)
            {
                float wave = 1.0 - smoothstep(0.0, 0.09, abs(fract(pd * 0.9 - uRoadScroll) - 0.5));
                col += uAccentRgb * wave * (1.0 - (pd - 2.2) / 4.4) * 0.45;
            }
            float fog = exp(-length(p - uCameraPos.xy) * 0.018);
            oFragColor = vec4(mix(vec3(0.045, 0.048, 0.058), col, fog), 1.0);
            return;
        }

        // Studio cyclorama floor (Modes 2, 3, 4, 6) — Matte-Obsidian Vignette Studio
        vec3 baseFloor = mix(vec3(0.044, 0.046, 0.055), vec3(0.092, 0.096, 0.112), exp(-radial * 0.36));

        if (uFloorMode == 3)
        {
            // Air Suspension studio: precision chassis grid & glowing 4-wheel contact rings
            vec2 g = abs(fract(p * 1.0) - 0.5);
            float gMask = (1.0 - smoothstep(0.0, 0.022, min(g.x, g.y))) * exp(-radial * 0.35);
            baseFloor += uAccentRgb * gMask * 0.11;
            for (int i = 0; i < 4; i++)
            {
                float wr = abs(length(p - mounts[i]) - 0.62);
                float wGlow = (1.0 - smoothstep(0.01, 0.05, wr)) * 0.65;
                baseFloor += uAccentRgb * wGlow;
            }
        }
        else if (uFloorMode == 4)
        {
            // 100% 3D WORLD-FLOOR ULTRASONIC & LIDAR SENSOR RANGE STAGE (moves & tilts with vehicle/camera!)
            vec2 g = abs(fract(p * 0.5) - 0.5);
            float gMask = (1.0 - smoothstep(0.0, 0.015, min(g.x, g.y))) * exp(-radial * 0.16);
            baseFloor = vec3(0.040, 0.043, 0.050) + vec3(0.18, 0.22, 0.28) * gMask * 0.30;

            float radCar = length(p);
            float ang    = atan(p.y, p.x); // 0 = nose (+X), +PI/2 = left (+Y), +-PI = tail (-X)

            // 4 concentric 3D ground ultrasonic range rings (25cm, 50cm, 75cm, 100cm bands)
            for (int ri = 0; ri < 4; ri++)
            {
                float targetR  = 2.85 + float(ri) * 1.00;
                float ringMask = 1.0 - smoothstep(0.014, 0.052, abs(radCar - targetR));
                baseFloor += vec3(0.32, 0.76, 0.90) * ringMask * (0.28 + float(ri) * 0.04);
            }

            // 12 radial cardinal bearing ticks around outer 100cm ring (R = 5.85)
            float cardAng = abs(fract(ang / 0.52359877 + 0.5) - 0.5) * 0.52359877;
            if (radCar > 5.62 && radCar < 6.02 && cardAng < 0.014)
            {
                baseFloor += vec3(0.58, 0.68, 0.78) * 0.45;
            }

            // Animated expanding radar sweep pulse wave on the 3D floor
            float sweepR    = 2.65 + fract(uScanTime * 0.34) * 3.45;
            float sweepRing = (1.0 - smoothstep(0.0, 0.16, abs(radCar - sweepR))) * (1.0 - (sweepR - 2.65) / 3.45);
            baseFloor += vec3(0.18, 0.86, 0.98) * sweepRing * 0.36;

            // Forward emerald long-range LiDAR & ultrasonic clear-zone fan (+X is nose)
            if (radCar > 2.60 && radCar < 5.75 && abs(ang) < 0.56)
            {
                float coneEdge = 1.0 - smoothstep(0.38, 0.56, abs(ang));
                float fadeOut  = 1.0 - smoothstep(2.60, 5.75, radCar);
                float outerRim = 1.0 - smoothstep(0.0, 0.07, abs(radCar - 5.70));
                baseFloor += vec3(0.14, 0.88, 0.62) * (coneEdge * fadeOut * 0.34 + coneEdge * outerRim * 0.68);
            }

            // Front-left pulsing crimson ultrasonic obstacle detection wedge (+Y is left)
            float angFL = abs(ang - 0.88);
            if (radCar > 2.55 && radCar < 4.95 && angFL < 0.36)
            {
                float obsEdge  = 1.0 - smoothstep(0.24, 0.36, angFL);
                float obsFill  = (1.0 - smoothstep(2.55, 4.95, radCar)) * 0.48;
                float obsRim   = (1.0 - smoothstep(0.0, 0.08, abs(radCar - 4.90))) * 0.92;
                float pulse    = 0.80 + 0.20 * sin(uScanTime * 4.5);
                baseFloor += vec3(0.96, 0.16, 0.26) * obsEdge * (obsFill + obsRim) * pulse;
            }

            // Rear amber parking proximity sector (-X is tail)
            float angRear = abs(abs(ang) - 3.14159265);
            if (radCar > 2.55 && radCar < 4.45 && angRear < 0.50)
            {
                float rearEdge = 1.0 - smoothstep(0.34, 0.50, angRear);
                float rearFill = (1.0 - smoothstep(2.55, 4.45, radCar)) * 0.32;
                float rearRim  = (1.0 - smoothstep(0.0, 0.075, abs(radCar - 4.40))) * 0.82;
                baseFloor += vec3(0.98, 0.58, 0.14) * rearEdge * (rearFill + rearRim);
            }

            // 3D FLOOR GRADUATED STEERING ARC + ACTIVE CRIMSON STEERING SWEEP & POINTER RAY (ahead of nose)
            if (radCar > 6.08 && radCar < 6.68 && abs(ang) < 0.62)
            {
                float tickStep = 0.055;
                float tickFrac = abs(fract(ang / tickStep + 0.5) - 0.5) * tickStep;
                float isMajor  = step(0.88, cos(ang / (tickStep * 4.0) * 6.2831853));
                float tInner   = mix(6.34, 6.18, isMajor);
                if (radCar > tInner && radCar < 6.60 && tickFrac < 0.008)
                {
                    baseFloor += vec3(0.68, 0.74, 0.82) * mix(0.32, 0.62, isMajor);
                }
                // Active crimson steering sweep wedge from 0 to -uSteerRad (right = -Y, left = +Y)
                float sAng = clamp(-uSteerRad, -0.58, 0.58);
                float loS = min(0.0, sAng);
                float hiS = max(0.0, sAng);
                if (ang >= loS && ang <= hiS && radCar > 6.22 && radCar < 6.56)
                {
                    baseFloor += vec3(0.95, 0.16, 0.26) * 0.92;
                }
                // Zero-center crimson tick along +X
                if (abs(ang) < 0.009 && radCar > 6.08 && radCar < 6.68)
                {
                    baseFloor += vec3(0.96, 0.20, 0.30) * 0.95;
                }
            }
            // Live crimson steering pointer ray on the 3D floor from nose to steering arc
            float sRayAng = clamp(-uSteerRad, -0.58, 0.58);
            if (radCar > 2.65 && radCar < 6.68 && abs(ang - sRayAng) < (0.011 * 4.5 / max(radCar, 2.5)))
            {
                baseFloor += vec3(0.96, 0.18, 0.28) * 0.92;
            }

            // 3D FLOOR REAR HEADING COMPASS TICK ARC behind tail
            if (radCar > 6.14 && radCar < 6.58 && angRear < 0.52)
            {
                float cTick = abs(fract((angRear) / 0.055 + 0.5) - 0.5) * 0.055;
                if (cTick < 0.008 && radCar > 6.24 && radCar < 6.48)
                {
                    baseFloor += vec3(0.58, 0.64, 0.72) * 0.46;
                }
                if (angRear < 0.014 && radCar > 6.16 && radCar < 6.56)
                {
                    baseFloor += vec3(0.96, 0.18, 0.28) * 0.95;
                }
            }
        }
        else if (uFloorMode == 9)
        {
            // 100% 3D WORLD-FLOOR CHASSIS TURNTABLE + CURVED TORQUE (LEFT) & TRACTION (RIGHT) ARCS
            vec2 g = abs(fract(p * 0.5) - 0.5);
            float gMask = (1.0 - smoothstep(0.0, 0.014, min(g.x, g.y))) * exp(-radial * 0.20);
            baseFloor = vec3(0.040, 0.043, 0.050) + vec3(0.16, 0.22, 0.28) * gMask * 0.26;

            float radCar = length(p);
            float ang    = atan(p.y, p.x);

            // Inner & outer holographic precision turntable rings
            float rInner = 1.0 - smoothstep(0.012, 0.045, abs(radCar - 3.18));
            float rOuter = 1.0 - smoothstep(0.012, 0.045, abs(radCar - 3.92));
            baseFloor += vec3(0.32, 0.72, 0.88) * (rInner * 0.34 + rOuter * 0.22);

            // Subtle 36-tick radial degree ring on the 3D floor
            float dTick = abs(fract(ang / 0.1745329 + 0.5) - 0.5) * 0.1745329;
            if (radCar > 3.82 && radCar < 4.02 && dTick < 0.009)
            {
                baseFloor += vec3(0.45, 0.55, 0.65) * 0.38;
            }

            // Left flank (+Y) 3D Floor TORQUE arc (ang in [0.78, 2.36], R in [3.38, 3.68])
            if (radCar > 3.38 && radCar < 3.68 && ang > 0.78 && ang < 2.36)
            {
                float tProg = (2.36 - ang) / 1.58; // 0 at rear -> 1 toward front
                float edgeSmooth = smoothstep(3.38, 3.42, radCar) * (1.0 - smoothstep(3.64, 3.68, radCar));
                vec3 trackCol = vec3(0.14, 0.16, 0.20);
                vec3 fillCol  = mix(vec3(0.58, 0.66, 0.76), vec3(0.26, 0.88, 0.98), tProg);
                float filled  = step(tProg, clamp(uTorqueTraction.x, 0.05, 1.0));
                baseFloor = mix(baseFloor, mix(trackCol, fillCol, filled), edgeSmooth * 0.88);
            }

            // Right flank (-Y) 3D Floor TRACTION arc (ang in [-2.36, -0.78], R in [3.38, 3.68])
            if (radCar > 3.38 && radCar < 3.68 && ang < -0.78 && ang > -2.36)
            {
                float gProg = (ang + 2.36) / 1.58; // 0 at rear -> 1 toward front
                float edgeSmooth = smoothstep(3.38, 3.42, radCar) * (1.0 - smoothstep(3.64, 3.68, radCar));
                vec3 trackCol = vec3(0.14, 0.16, 0.20);
                vec3 fillCol  = mix(vec3(0.88, 0.82, 0.72), vec3(0.96, 0.54, 0.14), gProg);
                float filled  = step(gProg, clamp(uTorqueTraction.y, 0.05, 1.0));
                baseFloor = mix(baseFloor, mix(trackCol, fillCol, filled), edgeSmooth * 0.88);
            }

            // 4 warm-amber cardinal floor markers around vehicle nose, tail, left, right
            vec2 cardPts[4] = vec2[4](vec2(3.04, 0.0), vec2(-3.04, 0.0), vec2(0.0, 2.35), vec2(0.0, -2.35));
            for (int ci = 0; ci < 4; ci++)
            {
                float cd = length(p - cardPts[ci]);
                baseFloor += vec3(0.98, 0.56, 0.14) * (1.0 - smoothstep(0.06, 0.16, cd)) * 0.90;
            }
        }
        else if (uFloorMode == 10)
        {
            // 100% 3D WORLD-FLOOR 4-ZONE CABIN THERMAL HEATMAP (locked to the 4 physical seats in 3D space!)
            vec2 g = abs(fract(p * 0.5) - 0.5);
            float gMask = (1.0 - smoothstep(0.0, 0.015, min(g.x, g.y))) * exp(-radial * 0.22);
            baseFloor = vec3(0.042, 0.045, 0.054) + vec3(0.16, 0.20, 0.26) * gMask * 0.26;

            vec2 seatPos[4] = vec2[4](
                vec2( 0.52,  0.62), // FL Driver (+X front, +Y left)
                vec2( 0.52, -0.62), // FR Passenger
                vec2(-0.78,  0.62), // RL Rear Left
                vec2(-0.78, -0.62)  // RR Rear Right
            );
            float temps[4] = float[4](uZoneTemps.x, uZoneTemps.y, uZoneTemps.z, uZoneTemps.w);
            vec3 thermSum = vec3(0.0);
            float weightSum = 0.0;
            for (int zi = 0; zi < 4; zi++)
            {
                float d = length(p - seatPos[zi]);
                float w = exp(-d * d * 0.72);
                vec3 tc = evaluateThermalColor(temps[zi]);
                thermSum += tc * w;
                weightSum += w;
                // Concentric 3D floor thermal contour isolines radiating from each seat
                float iso1 = (1.0 - smoothstep(0.015, 0.055, abs(d - 0.72))) * 0.35;
                float iso2 = (1.0 - smoothstep(0.015, 0.055, abs(d - 1.28))) * 0.22;
                baseFloor += tc * (iso1 + iso2);
            }
            float envMask = clamp(weightSum * 0.58, 0.0, 0.85);
            vec3 blendedTherm = thermSum / max(weightSum, 0.001);
            baseFloor += blendedTherm * envMask * 0.62;

            // Subtle cabin footprint border on 3D floor
            float cabinBox = abs(max(abs(p.x + 0.10) - 1.85, abs(p.y) - 1.38));
            baseFloor += vec3(0.32, 0.72, 0.86) * (1.0 - smoothstep(0.015, 0.055, cabinBox)) * 0.30;
        }

        bool isTelemetryFloor = (uFloorMode == 4 || uFloorMode == 9 || uFloorMode == 10);
        baseFloor *= (1.0 - shadow * (isTelemetryFloor ? 0.45 : 0.78));
        if (!isTelemetryFloor)
        {
            vec4 pool = evaluateHeadlampGroundPool(p);
            baseFloor += pool.rgb * ((uFloorMode == 2) ? 0.95 : 0.42);
            float ring = (1.0 - smoothstep(0.015, 0.06, abs(length(p * vec2(0.56, 0.92)) - 2.75))) * 0.22;
            baseFloor += uAccentRgb * ring;
        }

        float distFade = exp(-radial * (isTelemetryFloor ? 0.045 : 0.14));
        vec3 cycBg = vec3(0.042, 0.044, 0.052);
        oFragColor = vec4(mix(cycBg, baseFloor, distFade), 1.0);
        return;
    }

    // --- 3D MESH SHADING (ControlVehicle Body, Canopy, Rims, Tyres & Sculpted Cockpit Seats) ---
    int fam = int(vFamily + 0.5);

    // Emissive Headlamps (fam 13) & Taillights (fam 14) & Exhaust/Accent (vColorRoughness.a < 0)
    if (fam == 13)
    {
        if (uHeadlampMode == 0 && uAmberDrl == 0)
        {
            oFragColor = vec4(0.16, 0.20, 0.28, uMeshAlpha);
            return;
        }
        vec3 lampCol = (uAmberDrl == 1)
            ? vec3(1.00, 0.70, 0.16)
            : ((uHeadlampMode == 3) ? vec3(0.82, 0.96, 1.00) : vec3(0.95, 0.98, 1.00));
        oFragColor = vec4(lampCol * uMeshAlpha, uMeshAlpha);
        return;
    }
    if (fam == 14)
    {
        vec3 tailCol = vec3(1.00, 0.16, 0.20);
        oFragColor = vec4(tailCol * uMeshAlpha, uMeshAlpha);
        return;
    }
    if (vColorRoughness.a < 0.0)
    {
        oFragColor = vec4(vColorRoughness.rgb * uMeshAlpha, uMeshAlpha);
        return;
    }

    vec3 N = normalize(vWorldNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);
    float ndv = max(dot(N, V), 0.0);

    vec3 albedo = vColorRoughness.rgb;
    float rough = clamp(vColorRoughness.a, 0.04, 1.0);

    if (fam == 6)
    {
        // Metallic Liquid Silver-Cobalt Clearcoat (or per-car override in Arcade mode)
        if (uPaintOverride.r >= 0.0)
        {
            albedo = uPaintOverride;
        }
        else
        {
            albedo = mix(vec3(0.42, 0.48, 0.57), uAccentRgb * 0.62 + vec3(0.24, 0.28, 0.34), 0.22);
        }
        rough = 0.13;
    }
    else if (fam == 7 || fam == 9)
    {
        // Tinted Canopy Glass subtly picking up Cabin Ambient fiber-optic hue
        albedo = mix(vec3(0.05, 0.08, 0.13), uAccentRgb * 0.34, 0.26);
        rough  = 0.06;
    }
    else if (fam == 10)
    {
        // Performance Brake Caliper synced to Material You / Motorsport Accent
        albedo = mix(uAccentRgb, vec3(0.98, 0.32, 0.26), 0.25);
        rough  = 0.20;
    }

    // Three-point Automotive Studio Lighting + Overhead Softbox Strip Reflection
    vec3 keyDir  = normalize(vec3( 0.56,  0.44, 0.70));
    vec3 rimDir  = normalize(vec3(-0.68, -0.42, 0.60));
    vec3 topDir  = vec3(0.0, 0.0, 1.0);

    float ndlKey = max(dot(N, keyDir), 0.0);
    float ndlRim = max(dot(N, rimDir), 0.0);
    float ndlTop = max(dot(N, topDir), 0.0);

    vec3 H1 = normalize(keyDir + V);
    vec3 H2 = normalize(rimDir + V);
    float specPow = mix(220.0, 14.0, rough);
    float spec1   = pow(max(dot(N, H1), 0.0), specPow) * mix(1.05, 0.08, rough);
    float spec2   = pow(max(dot(N, H2), 0.0), specPow * 0.65) * mix(0.62, 0.05, rough);

    // Studio overhead rectangular softbox reflection band along reflection vector R
    vec3 R = reflect(-V, N);
    float softboxBand = smoothstep(0.52, 0.86, R.z) * (1.0 - smoothstep(0.32, 0.78, abs(R.y))) * mix(0.75, 0.04, rough);
    float fresnel     = pow(1.0 - ndv, 4.0) * mix(0.68, 0.06, rough);

    vec3 envSky = mix(vec3(0.055, 0.058, 0.064), vec3(0.24, 0.25, 0.27), clamp(N.z * 0.5 + 0.5, 0.0, 1.0));
    vec3 lit = albedo * (envSky * 0.95 + vec3(1.00, 0.99, 0.97) * ndlKey * 0.88 + vec3(0.75, 0.78, 0.84) * ndlRim * 0.28 + vec3(0.62, 0.65, 0.70) * ndlTop * 0.24)
             + vec3(0.95, 0.97, 1.00) * (spec1 + softboxBand * 0.86)
             + vec3(0.84, 0.88, 0.94) * (spec2 + fresnel * 0.58);

    // Tone-map highlights smoothly so metallic reflections stay silky
    lit = lit / (vec3(1.0) + lit * 0.24);

    // Holographic wireframe grid helper (Refs 2 & 3)
    vec3 gFrac = abs(fract(vWorldPos * 6.5) - 0.5);
    float wireX = 1.0 - smoothstep(0.02, 0.065, min(gFrac.x, gFrac.y));
    float wireZ = 1.0 - smoothstep(0.02, 0.065, gFrac.z);
    float wireMask = clamp(max(wireX, wireZ * 0.75), 0.0, 1.0);
    bool isTyreOrWheel = (vFamily >= 4.5 && vFamily <= 5.5) || (vFamily >= 2.5 && vFamily <= 3.5);

    if (uScanMode > 0.5)
    {
        // Ref 3: Animated luminous cyan horizontal laser-scan sweep transitioning solid obsidian <-> glowing wireframe & cyan tyres
        float scanPos = sin(uScanTime * 1.10) * 2.45;
        float distToBeam = vWorldPos.x - scanPos;
        float scannedSide = smoothstep(-0.18, 0.22, distToBeam);
        float beamCore = exp(-abs(distToBeam) * 9.5);
        float beamHalo = exp(-abs(distToBeam) * 2.8);

        vec3 holoTint = (uScanMode > 1.5) ? vec3(0.16, 0.92, 0.66) : vec3(0.16, 0.74, 1.00);
        vec3 tyreGlow = (vWorldPos.y < 0.0) ? vec3(0.96, 0.52, 0.14) : vec3(0.16, 0.76, 1.00);
        vec3 xrayColor = isTyreOrWheel
            ? mix(lit * 0.45, tyreGlow, 0.55 + fresnel * 0.45) + tyreGlow * wireMask * 0.55
            : mix(lit * 0.22, holoTint, fresnel * 0.72 + wireMask * 0.52);

        vec3 finalRgb = mix(lit, xrayColor, (uScanMode > 1.5) ? 0.92 : scannedSide);
        finalRgb += vec3(0.32, 0.88, 1.00) * (beamCore * 1.55 + beamHalo * 0.32);

        if (uMeshAlpha < 0.999)
        {
            float shellA = clamp(mix(uMeshAlpha, 0.18 + fresnel * 0.55 + wireMask * 0.35 + beamCore * 0.65, scannedSide), 0.10, 0.94);
            oFragColor = vec4(finalRgb * shellA, shellA);
            return;
        }
        oFragColor = vec4(finalRgb, 1.0);
        return;
    }

    if (uMeshAlpha < 0.999)
    {
        // Clean obsidian X-Ray translucent ControlVehicle shell for Cabin Seating & Climate views
        float shellAlpha = clamp(uMeshAlpha + fresnel * 0.48 + wireMask * 0.14, 0.10, 0.82);
        vec3 xrayRgb = mix(lit, vec3(0.28, 0.78, 0.96), fresnel * 0.48 + wireMask * 0.22);
        oFragColor = vec4(xrayRgb * shellAlpha, shellAlpha);
        return;
    }

    oFragColor = vec4(lit, 1.0);
}
`;

//------------------------------------------------------------------------------------------------------------------------
//                                      FCT1 DECODER & SCULPTED SEAT BUILDERS
//------------------------------------------------------------------------------------------------------------------------

function decodeFaceArchive(bytes)
{
    const view  = new DataView(bytes);
    const magic = String.fromCharCode(view.getUint8(0), view.getUint8(1), view.getUint8(2), view.getUint8(3));
    if (magic !== "FCT1") throw new Error(`Unexpected geometry magic: ${magic}`);
    const vertexCount = view.getUint32(4, true);
    const faceCount   = view.getUint32(8, true);
    const flags       = view.getUint32(12, true);
    let offset        = 48;

    const positions = new Float32Array(bytes, offset, vertexCount * 3).slice();
    offset += vertexCount * 12;
    const faces     = new Uint32Array(bytes, offset, faceCount * 3).slice();
    offset += faceCount * 12;
    const families  = new Uint32Array(bytes, offset, faceCount).slice();
    offset += faceCount * 4;

    let cornerNormals = null;
    if (flags & CornerNormalsPresent)
    {
        cornerNormals = new Float32Array(bytes, offset, faceCount * 9).slice();
    }
    return { vertexCount, faceCount, positions, faces, families, cornerNormals };
}

function deriveCreasedNormals(archive)
{
    const { vertexCount, faceCount, positions, faces } = archive;
    const faceNormals = new Float32Array(faceCount * 3);
    const incidence   = Array.from({ length: vertexCount }, () => []);

    for (let f = 0; f < faceCount; f++)
    {
        const a = faces[f * 3] * 3, b = faces[f * 3 + 1] * 3, c = faces[f * 3 + 2] * 3;
        const e1x = positions[b] - positions[a], e1y = positions[b + 1] - positions[a + 1], e1z = positions[b + 2] - positions[a + 2];
        const e2x = positions[c] - positions[a], e2y = positions[c + 1] - positions[a + 1], e2z = positions[c + 2] - positions[a + 2];
        faceNormals[f * 3]     = e1y * e2z - e1z * e2y;
        faceNormals[f * 3 + 1] = e1z * e2x - e1x * e2z;
        faceNormals[f * 3 + 2] = e1x * e2y - e1y * e2x;
        incidence[faces[f * 3]].push(f);
        incidence[faces[f * 3 + 1]].push(f);
        incidence[faces[f * 3 + 2]].push(f);
    }

    const out = new Float32Array(faceCount * 9);
    for (let f = 0; f < faceCount; f++)
    {
        const fx = faceNormals[f * 3], fy = faceNormals[f * 3 + 1], fz = faceNormals[f * 3 + 2];
        const fl = Math.hypot(fx, fy, fz) || 1.0;
        for (let c = 0; c < 3; c++)
        {
            let sx = 0, sy = 0, sz = 0;
            for (const adj of incidence[faces[f * 3 + c]])
            {
                const ax = faceNormals[adj * 3], ay = faceNormals[adj * 3 + 1], az = faceNormals[adj * 3 + 2];
                const al = Math.hypot(ax, ay, az) || 1.0;
                if ((ax * fx + ay * fy + az * fz) / (al * fl) < BodyCreaseCosine) continue;
                sx += ax; sy += ay; sz += az;
            }
            const sl = Math.hypot(sx, sy, sz) || 1.0;
            out[f * 9 + c * 3]     = sx / sl;
            out[f * 9 + c * 3 + 1] = sy / sl;
            out[f * 9 + c * 3 + 2] = sz / sl;
        }
    }
    return out;
}

function resolveDefaultMaterial(fam)
{
    switch (fam)
    {
        case 6:  return [0.44, 0.50, 0.58, 0.14];
        case 7:  return [0.06, 0.10, 0.15, 0.06];
        case 8:  return [0.08, 0.09, 0.12, 0.48];
        case 9:  return [0.05, 0.08, 0.12, 0.08];
        case 12: return [0.34, 0.38, 0.44, 0.22];
        case 13: return [0.95, 0.98, 1.00, -1.0];
        case 14: return [0.98, 0.16, 0.20, -1.0];
        default: return [0.16, 0.18, 0.22, 0.34];
    }
}

function pushStudioTri(arr, p0, p1, p2, n0, n1, n2, colRough, fam = 0.0)
{
    for (const [p, n] of [[p0, n0], [p1, n1], [p2, n2]])
    {
        arr.push(p[0], p[1], p[2], n[0], n[1], n[2], colRough[0], colRough[1], colRough[2], colRough[3], fam);
    }
}

function appendStudioBox(arr, cx, cy, cz, hx, hy, hz, colRough, fam = 0.0, rightAxis = [1, 0, 0], fwdAxis = [0, 1, 0], upAxis = [0, 0, 1])
{
    const faces = [
        { n: upAxis,   u: rightAxis, v: fwdAxis,   s: [hx, hy, hz] },
        { n: [-upAxis[0], -upAxis[1], -upAxis[2]], u: [-rightAxis[0], -rightAxis[1], -rightAxis[2]], v: fwdAxis, s: [hx, hy, hz] },
        { n: rightAxis, u: [-fwdAxis[0], -fwdAxis[1], -fwdAxis[2]], v: upAxis, s: [hy, hz, hx] },
        { n: [-rightAxis[0], -rightAxis[1], -rightAxis[2]], u: fwdAxis, v: upAxis, s: [hy, hz, hx] },
        { n: fwdAxis,  u: rightAxis, v: upAxis,    s: [hx, hz, hy] },
        { n: [-fwdAxis[0], -fwdAxis[1], -fwdAxis[2]], u: [-rightAxis[0], -rightAxis[1], -rightAxis[2]], v: upAxis, s: [hx, hz, hy] },
    ];
    for (const f of faces)
    {
        const pt = (su, sv) => [
            cx + f.n[0] * f.s[2] + f.u[0] * su * f.s[0] + f.v[0] * sv * f.s[1],
            cy + f.n[1] * f.s[2] + f.u[1] * su * f.s[0] + f.v[1] * sv * f.s[1],
            cz + f.n[2] * f.s[2] + f.u[2] * su * f.s[0] + f.v[2] * sv * f.s[1],
        ];
        const a = pt(-1, -1), b = pt(1, -1), c = pt(1, 1), d = pt(-1, 1);
        pushStudioTri(arr, a, b, c, f.n, f.n, f.n, colRough, fam);
        pushStudioTri(arr, a, c, d, f.n, f.n, f.n, colRough, fam);
    }
}

function buildSculptedSeatMeshes()
{
    const leather   = [0.22, 0.25, 0.32, 0.36];
    const bolster   = [0.15, 0.18, 0.24, 0.30];
    const carbon    = [0.09, 0.10, 0.13, 0.22];
    const alloyTrim = [0.58, 0.64, 0.74, 0.18];

    // Seat Cushion around local hip origin (0, 0, 0)
    const cushion = [];
    appendStudioBox(cushion, 0.18,  0.00, -0.04, 0.26, 0.21, 0.045, leather);
    appendStudioBox(cushion, 0.20,  0.22,  0.00, 0.25, 0.045, 0.065, bolster);
    appendStudioBox(cushion, 0.20, -0.22,  0.00, 0.25, 0.045, 0.065, bolster);
    appendStudioBox(cushion, 0.16,  0.00, -0.11, 0.28, 0.20, 0.025, carbon);

    // Seat Backrest & Integrated GT Headrest pivoting around local hip origin (0, 0, 0) (+Z up prior to recline rotation)
    const backrest = [];
    appendStudioBox(backrest, -0.03,  0.00, 0.28, 0.045, 0.20, 0.27, leather);
    appendStudioBox(backrest,  0.01,  0.22, 0.26, 0.065, 0.045, 0.24, bolster);
    appendStudioBox(backrest,  0.01, -0.22, 0.26, 0.065, 0.045, 0.24, bolster);
    appendStudioBox(backrest, -0.02,  0.00, 0.56, 0.035, 0.14, 0.045, alloyTrim); // Harness collar
    appendStudioBox(backrest, -0.01,  0.00, 0.68, 0.045, 0.13, 0.10, leather);    // Sculpted headrest

    // Cabin Deck, Center Tunnel, Dashboard & Steering Rim for X-ray views
    const cabinDeck = [];
    appendStudioBox(cabinDeck, -0.15, 0.00, 0.44, 1.35, 0.84, 0.025, carbon);
    appendStudioBox(cabinDeck,  0.15, 0.00, 0.58, 0.78, 0.12, 0.11, bolster);
    appendStudioBox(cabinDeck,  0.92, 0.00, 0.98, 0.26, 0.78, 0.06, leather);
    appendStudioBox(cabinDeck,  0.62, 0.36, 1.02, 0.03, 0.15, 0.15, alloyTrim);

    // Golden 3D Octahedron Orb for Apex GT Rush
    const orbVerts = [];
    const top = [0, 0, 0.55], bot = [0, 0, -0.55];
    const ring = [[0.45, 0, 0], [0, 0.45, 0], [-0.45, 0, 0], [0, -0.45, 0]];
    const gold = [1.00, 0.84, 0.22, -1.0];
    for (let i = 0; i < 4; i++)
    {
        const a = ring[i], b = ring[(i + 1) % 4];
        const nTop = [a[0] + b[0], a[1] + b[1], 0.8];
        const nBot = [a[0] + b[0], a[1] + b[1], -0.8];
        pushStudioTri(orbVerts, a, b, top, nTop, nTop, nTop, gold, 0.0);
        pushStudioTri(orbVerts, b, a, bot, nBot, nBot, nBot, gold, 0.0);
    }

    // Studio / Highway Ground Quad (Z = 0)
    const floorVerts = [];
    const S = 140.0;
    const up = [0, 0, 1];
    const fc = [0.06, 0.07, 0.09, 0.8];
    pushStudioTri(floorVerts, [-S, -S, 0], [S, -S, 0], [S, S, 0], up, up, up, fc, 0.0);
    pushStudioTri(floorVerts, [-S, -S, 0], [S,  S, 0], [-S, S, 0], up, up, up, fc, 0.0);

    // 3D Pneumatic Air Strut & Slalom Pylon Unit Box (centered at 0,0,0, half-extents 0.5 -> scaled via uModel!)
    const unitColumn = [];
    appendStudioBox(unitColumn, 0.0, 0.0, 0.0, 0.5, 0.5, 0.5, [0.88, 0.90, 0.95, 0.18], 6.0);

    const emissiveBar = [];
    appendStudioBox(emissiveBar, 0.0, 0.0, 0.0, 0.5, 0.5, 0.5, [0.96, 0.36, 0.16, -1.0], 0.0);

    // Real 3D Helical Coil Spring Mesh (6.5 turns, unit height Z = -0.5..+0.5, radius R = 0.125 m, wire r = 0.024 m)
    const coilSpring = [];
    {
        const turns = 6.5;
        const steps = 78;
        const ringSides = 6;
        const coilR = 0.125;
        const wireR = 0.024;
        const springCol = [0.96, 0.58, 0.14, 0.22];
        const rings = [];
        for (let i = 0; i <= steps; i++)
        {
            const u = i / steps;
            const theta = u * turns * Math.PI * 2.0;
            const cx = Math.cos(theta) * coilR;
            const cy = Math.sin(theta) * coilR;
            const cz = -0.5 + u;
            const rx = Math.cos(theta);
            const ry = Math.sin(theta);
            // Frenet-like radial (rx, ry, 0) and vertical (0, 0, 1) frame
            const ring = [];
            for (let s = 0; s < ringSides; s++)
            {
                const phi = (s / ringSides) * Math.PI * 2.0;
                const cp = Math.cos(phi), sp = Math.sin(phi);
                const nx = rx * cp;
                const ny = ry * cp;
                const nz = sp;
                ring.push({
                    p: [cx + nx * wireR, cy + ny * wireR, cz + nz * wireR],
                    n: [nx, ny, nz],
                });
            }
            rings.push(ring);
        }
        for (let i = 0; i < steps; i++)
        {
            const r0 = rings[i], r1 = rings[i + 1];
            for (let s = 0; s < ringSides; s++)
            {
                const sn = (s + 1) % ringSides;
                pushStudioTri(coilSpring, r0[s].p, r1[s].p, r1[sn].p, r0[s].n, r1[s].n, r1[sn].n, springCol, 6.0);
                pushStudioTri(coilSpring, r0[s].p, r1[sn].p, r0[sn].p, r0[s].n, r1[sn].n, r0[sn].n, springCol, 6.0);
            }
        }
    }

    // Real 3D Unit Cylinder Mesh (radius 0.5, height Z = -0.5..+0.5) for Twin-Tube Dampers, Piston Rods, Perches & Driveshaft
    const unitCylinder = [];
    {
        const segs = 14;
        const cylCol = [0.76, 0.80, 0.86, 0.16];
        for (let s = 0; s < segs; s++)
        {
            const a0 = (s / segs) * Math.PI * 2.0;
            const a1 = ((s + 1) / segs) * Math.PI * 2.0;
            const c0 = Math.cos(a0), s0 = Math.sin(a0);
            const c1 = Math.cos(a1), s1 = Math.sin(a1);
            const p00 = [0.5 * c0, 0.5 * s0, -0.5], p01 = [0.5 * c1, 0.5 * s1, -0.5];
            const p10 = [0.5 * c0, 0.5 * s0,  0.5], p11 = [0.5 * c1, 0.5 * s1,  0.5];
            const n0  = [c0, s0, 0.0], n1 = [c1, s1, 0.0];
            pushStudioTri(unitCylinder, p00, p01, p11, n0, n1, n1, cylCol, 6.0);
            pushStudioTri(unitCylinder, p00, p11, p10, n0, n1, n0, cylCol, 6.0);
            pushStudioTri(unitCylinder, [0, 0,  0.5], p10, p11, [0, 0,  1], [0, 0,  1], [0, 0,  1], cylCol, 6.0);
            pushStudioTri(unitCylinder, [0, 0, -0.5], p01, p00, [0, 0, -1], [0, 0, -1], [0, 0, -1], cylCol, 6.0);
        }
    }

    return {
        seatCushion:  new Float32Array(cushion),
        seatBackrest: new Float32Array(backrest),
        cabinDeck:    new Float32Array(cabinDeck),
        bonusOrb:     new Float32Array(orbVerts),
        floorQuad:    new Float32Array(floorVerts),
        unitColumn:   new Float32Array(unitColumn),
        emissiveBar:  new Float32Array(emissiveBar),
        coilSpring:   new Float32Array(coilSpring),
        unitCylinder: new Float32Array(unitCylinder),
    };
}

function compileStudioProgram(gl, vsSrc, fsSrc)
{
    const compile = (type, src) => {
        const s = gl.createShader(type);
        gl.shaderSource(s, src);
        gl.compileShader(s);
        if (!gl.getShaderParameter(s, gl.COMPILE_STATUS))
        {
            const log = gl.getShaderInfoLog(s);
            gl.deleteShader(s);
            throw new Error(`VehicleStudioShowcase shader error:\n${log}`);
        }
        return s;
    };
    const vs = compile(gl.VERTEX_SHADER, vsSrc);
    const fs = compile(gl.FRAGMENT_SHADER, fsSrc);
    const p  = gl.createProgram();
    gl.attachShader(p, vs);
    gl.attachShader(p, fs);
    gl.linkProgram(p);
    gl.deleteShader(vs);
    gl.deleteShader(fs);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS))
    {
        throw new Error(`VehicleStudioShowcase link error:\n${gl.getProgramInfoLog(p)}`);
    }
    return p;
}

function uploadStudioMesh(gl, interleaved11)
{
    const vao = gl.createVertexArray();
    const vbo = gl.createBuffer();
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
    gl.bufferData(gl.ARRAY_BUFFER, interleaved11, gl.STATIC_DRAW);
    const stride = 44; // 11 * 4 bytes
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 3, gl.FLOAT, false, stride, 0);
    gl.enableVertexAttribArray(1);
    gl.vertexAttribPointer(1, 3, gl.FLOAT, false, stride, 12);
    gl.enableVertexAttribArray(2);
    gl.vertexAttribPointer(2, 4, gl.FLOAT, false, stride, 24);
    gl.enableVertexAttribArray(3);
    gl.vertexAttribPointer(3, 1, gl.FLOAT, false, stride, 40);
    gl.bindVertexArray(null);
    return { vao, vbo, vertexCount: Math.floor(interleaved11.length / 11) };
}

//------------------------------------------------------------------------------------------------------------------------
//                                           VEHICLESTUDIOSHOWCASE CLASS
//------------------------------------------------------------------------------------------------------------------------

export class VehicleStudioShowcase
{
    constructor(gl, width = 1024, height = 576)
    {
        this.gl              = gl;
        this.width           = width;
        this.height          = height;
        this.ready           = false;
        this.prog            = null;
        this.msaaFbo         = null;
        this.resolveFbo      = null;
        this.outputTex       = null;
        this.meshes          = {};

        // Smooth animated studio camera & chassis springs
        this.camYaw          = 0.60;
        this.camPitch        = 0.19;
        this.camDist         = 9.40;
        this.camTarget       = [0.05, 0.0, 0.78];
        this.bodyRideZ       = 0.0;
        this.wheelSpinRad    = 0.0;
        this.arcadeSmoothY   = 0.0;
        this.seededCamera    = false;
    }

    async initialize()
    {
        const gl = this.gl;
        this.prog = compileStudioProgram(gl, StudioVertexGlsl, StudioFragmentGlsl);

        // Resolved RGBA8 output texture bound as uAuxCameraFeed
        this.outputTex = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, this.outputTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, this.width, this.height, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);

        this.resolveFbo = gl.createFramebuffer();
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.resolveFbo);
        gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, this.outputTex, 0);

        // 4x MSAA offscreen renderbuffer for razor-sharp wheel spokes & bodywork silhouettes
        const maxSamples = gl.getParameter(gl.MAX_SAMPLES) || 4;
        const samples    = Math.min(4, maxSamples);
        this.msaaFbo     = gl.createFramebuffer();
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.msaaFbo);

        this.msaaColorRb = gl.createRenderbuffer();
        gl.bindRenderbuffer(gl.RENDERBUFFER, this.msaaColorRb);
        gl.renderbufferStorageMultisample(gl.RENDERBUFFER, samples, gl.RGBA8, this.width, this.height);
        gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, this.msaaColorRb);

        this.msaaDepthRb = gl.createRenderbuffer();
        gl.bindRenderbuffer(gl.RENDERBUFFER, this.msaaDepthRb);
        gl.renderbufferStorageMultisample(gl.RENDERBUFFER, samples, gl.DEPTH_COMPONENT24, this.width, this.height);
        gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.RENDERBUFFER, this.msaaDepthRb);
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);

        // Load actual ControlVehicle 3D binary meshes
        const [bodyBuf, rimBuf, tyreBuf] = await Promise.all([
            fetch("Content/Geometry/Vehicles/ControlVehicleBody.face").then(r => r.arrayBuffer()),
            fetch("Content/Geometry/Vehicles/ControlVehicleRim.face").then(r => r.arrayBuffer()),
            fetch("Content/Geometry/Vehicles/ControlVehicleTyre.face").then(r => r.arrayBuffer()),
        ]);

        const body = decodeFaceArchive(bodyBuf);
        const rim  = decodeFaceArchive(rimBuf);
        const tyre = decodeFaceArchive(tyreBuf);
        const bodyNormals = deriveCreasedNormals(body);

        const bodySolidVerts  = [];
        const bodyCanopyVerts = [];
        for (let f = 0; f < body.faceCount; f++)
        {
            const fam = body.families[f];
            const col = resolveDefaultMaterial(fam);
            const dst = (fam === 7 || fam === 9) ? bodyCanopyVerts : bodySolidVerts;
            for (let c = 0; c < 3; c++)
            {
                const vi = body.faces[f * 3 + c] * 3;
                const ni = f * 9 + c * 3;
                dst.push(
                    body.positions[vi],
                    body.positions[vi + 1],
                    body.positions[vi + 2] - VehicleHeightRebase + VehicleGroundLift,
                    bodyNormals[ni],
                    bodyNormals[ni + 1],
                    bodyNormals[ni + 2],
                    col[0], col[1], col[2], col[3],
                    fam
                );
            }
        }

        const buildWheelVerts = (mirror) => {
            const out   = [];
            const order = mirror ? [0, 2, 1] : [0, 1, 2];
            const sign  = mirror ? -1.0 : 1.0;
            const appendArchive = (arch, scale, matFn) => {
                const norms = arch.cornerNormals || deriveCreasedNormals(arch);
                for (let f = 0; f < arch.faceCount; f++)
                {
                    const fam = arch.families[f];
                    const col = matFn(fam);
                    for (const c of order)
                    {
                        const vi = arch.faces[f * 3 + c] * 3;
                        const ni = f * 9 + c * 3;
                        out.push(
                            arch.positions[vi] * scale,
                            arch.positions[vi + 1] * scale * sign,
                            arch.positions[vi + 2] * scale,
                            norms[ni],
                            norms[ni + 1] * sign,
                            norms[ni + 2],
                            col[0], col[1], col[2], col[3],
                            fam
                        );
                    }
                }
            };
            appendArchive(tyre, 1.0, () => [0.075, 0.082, 0.095, 0.76]);
            appendArchive(rim, RimToHubScale, fam => fam === 10 ? [0.24, 0.84, 0.56, 0.20] : [0.64, 0.68, 0.75, 0.16]);
            return new Float32Array(out);
        };

        // Extract crisp 3D architectural wireframe crease edges from ControlVehicleBody.face (ghost holographic wireframe!)
        const bodyWireVerts = [];
        {
            const edgeMap = new Map();
            for (let f = 0; f < body.faceCount; f++)
            {
                const a = body.faces[f * 3], b = body.faces[f * 3 + 1], c = body.faces[f * 3 + 2];
                const ax = body.positions[a * 3], ay = body.positions[a * 3 + 1], az = body.positions[a * 3 + 2];
                const bx = body.positions[b * 3], by = body.positions[b * 3 + 1], bz = body.positions[b * 3 + 2];
                const cx = body.positions[c * 3], cy = body.positions[c * 3 + 1], cz = body.positions[c * 3 + 2];
                const e1x = bx - ax, e1y = by - ay, e1z = bz - az;
                const e2x = cx - ax, e2y = cy - ay, e2z = cz - az;
                let nx = e1y * e2z - e1z * e2y;
                let ny = e1z * e2x - e1x * e2z;
                let nz = e1x * e2y - e1y * e2x;
                const nl = Math.hypot(nx, ny, nz) || 1.0;
                nx /= nl; ny /= nl; nz /= nl;

                const pairs = [[a, b], [b, c], [c, a]];
                for (const [u, v] of pairs)
                {
                    const lo = u < v ? u : v;
                    const hi = u < v ? v : u;
                    const key = lo * 100000 + hi;
                    const prev = edgeMap.get(key);
                    if (!prev)
                    {
                        edgeMap.set(key, { lo, hi, nx, ny, nz, keep: false, count: 1 });
                    }
                    else
                    {
                        prev.count++;
                        const dot = prev.nx * nx + prev.ny * ny + prev.nz * nz;
                        if (dot < 0.90) prev.keep = true; // Keep dihedral creases > ~25 deg
                    }
                }
            }
            for (const e of edgeMap.values())
            {
                if (!e.keep && e.count >= 2) continue;
                for (const vi of [e.lo * 3, e.hi * 3])
                {
                    bodyWireVerts.push(
                        body.positions[vi],
                        body.positions[vi + 1],
                        body.positions[vi + 2] - VehicleHeightRebase + VehicleGroundLift,
                        0.0, 0.0, 1.0,
                        0.28, 0.90, 0.98, -1.0, // roughness < 0 => pure luminous holographic wireframe!
                        0.0
                    );
                }
            }
        }

        const props = buildSculptedSeatMeshes();
        this.meshes = {
            bodySolid:     uploadStudioMesh(gl, new Float32Array(bodySolidVerts)),
            bodyCanopy:    uploadStudioMesh(gl, new Float32Array(bodyCanopyVerts)),
            bodyWireframe: uploadStudioMesh(gl, new Float32Array(bodyWireVerts)),
            wheelLeft:     uploadStudioMesh(gl, buildWheelVerts(false)),
            wheelRight:    uploadStudioMesh(gl, buildWheelVerts(true)),
            seatCushion:   uploadStudioMesh(gl, props.seatCushion),
            seatBackrest:  uploadStudioMesh(gl, props.seatBackrest),
            cabinDeck:     uploadStudioMesh(gl, props.cabinDeck),
            bonusOrb:      uploadStudioMesh(gl, props.bonusOrb),
            floorQuad:     uploadStudioMesh(gl, props.floorQuad),
            unitColumn:    uploadStudioMesh(gl, props.unitColumn),
            emissiveBar:   uploadStudioMesh(gl, props.emissiveBar),
            coilSpring:    uploadStudioMesh(gl, props.coilSpring),
            unitCylinder:  uploadStudioMesh(gl, props.unitCylinder),
        };

        this.ready = true;
    }

    static requiresStudioViewport(config)
    {
        const page = config.activePage;
        if (page === HmiPageId.AppLauncherHome && !config.launcherAllAppsOpen) return true;
        return (
            page === HmiPageId.VehicleDynamics ||
            page === HmiPageId.VehicleCustomizerApp ||
            page === HmiPageId.CabinClimate ||
            page === HmiPageId.CameraTelemetry ||
            page === HmiPageId.ArcadeRacerApp
        );
    }

    drawVehicleInstance(
        uModelLoc, uPaintLoc, uAlphaLoc,
        pos, yawRad, rollRad, bodyLiftZ, wheelSpin, paintOverride, xrayShell,
        pitchRad = 0.0, frontSteerRad = 0.0, showSuspensionStruts = false, wireframeGhost = false)
    {
        const gl = this.gl;
        const wheelGroundBase = mat4Multiply(mat4Translate(pos[0], pos[1], pos[2]), mat4RotateZ(yawRad));

        // 4 Sculpted 3D Wheels (ControlVehicleRim + ControlVehicleTyre) stay planted on road Z = 0!
        gl.uniform3fv(uPaintLoc, [-1, -1, -1]);
        gl.uniform1f(uAlphaLoc, 1.0);
        for (const axle of StudioAxleMounts)
        {
            let wm = mat4Multiply(wheelGroundBase, mat4Translate(axle.mount[0], axle.mount[1], axle.mount[2]));
            if (axle.front && Math.abs(frontSteerRad) > 1e-4)
                wm = mat4Multiply(wm, mat4RotateZ(frontSteerRad));
            wm = mat4Multiply(wm, mat4RotateY(wheelSpin));
            gl.uniformMatrix4fv(uModelLoc, false, wm);
            const wMesh = axle.mirror ? this.meshes.wheelRight : this.meshes.wheelLeft;
            gl.bindVertexArray(wMesh.vao);
            gl.drawArrays(gl.TRIANGLES, 0, wMesh.vertexCount);
        }

        // REAL 3D HELICAL COILOVER SUSPENSION + DOUBLE-WISHBONE CONTROL ARMS + INTERNAL 3D AWD DRIVETRAIN
        if (showSuspensionStruts)
        {
            const rotY90 = mat4RotateY(Math.PI * 0.5);
            const rotX90 = mat4RotateX(Math.PI * 0.5);

            // 1. Real 3D Internal AWD Drivetrain & Chassis Subframe (visible through ghost wireframe chassis!)
            const axleFrontX = StudioAxleMounts[0].mount[0];
            const axleRearX  = StudioAxleMounts[2].mount[0];
            const axleZ      = 0.44 + bodyLiftZ * 0.35;
            const driveLen   = Math.abs(axleFrontX - axleRearX);
            const driveMidX  = 0.5 * (axleFrontX + axleRearX);

            // Glowing emerald-cyan central torque-tube driveshaft
            let shaftM = mat4Multiply(wheelGroundBase, mat4Translate(driveMidX, 0.0, axleZ + 0.04));
            shaftM     = mat4Multiply(shaftM, rotY90);
            shaftM     = mat4Multiply(shaftM, mat4Scale(0.11, 0.11, driveLen));
            gl.uniform3fv(uPaintLoc, wireframeGhost ? [0.18, 0.94, 0.72] : [0.58, 0.64, 0.72]);
            gl.uniformMatrix4fv(uModelLoc, false, shaftM);
            gl.bindVertexArray(this.meshes.unitCylinder.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitCylinder.vertexCount);

            // Front & Rear Half-Shafts / Subframe Crossmembers
            for (const axX of [axleFrontX, axleRearX])
            {
                let axM = mat4Multiply(wheelGroundBase, mat4Translate(axX, 0.0, axleZ));
                axM     = mat4Multiply(axM, rotX90);
                axM     = mat4Multiply(axM, mat4Scale(0.09, 0.09, 1.88));
                gl.uniform3fv(uPaintLoc, wireframeGhost ? [0.16, 0.86, 0.76] : [0.52, 0.56, 0.64]);
                gl.uniformMatrix4fv(uModelLoc, false, axM);
                gl.bindVertexArray(this.meshes.unitCylinder.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitCylinder.vertexCount);
            }

            // Engine & Front Transaxle Block + Rear Differential Housing
            let engM = mat4Multiply(wheelGroundBase, mat4Translate(axleFrontX - 0.16, 0.0, axleZ + 0.20));
            engM     = mat4Multiply(engM, mat4Scale(0.86, 0.62, 0.42));
            gl.uniform3fv(uPaintLoc, wireframeGhost ? [0.14, 0.78, 0.60] : [0.36, 0.40, 0.46]);
            gl.uniformMatrix4fv(uModelLoc, false, engM);
            gl.bindVertexArray(this.meshes.unitColumn.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitColumn.vertexCount);

            let diffM = mat4Multiply(wheelGroundBase, mat4Translate(axleRearX, 0.0, axleZ + 0.05));
            diffM     = mat4Multiply(diffM, mat4Scale(0.42, 0.40, 0.28));
            gl.uniform3fv(uPaintLoc, wireframeGhost ? [0.18, 0.90, 0.68] : [0.42, 0.46, 0.52]);
            gl.uniformMatrix4fv(uModelLoc, false, diffM);
            gl.bindVertexArray(this.meshes.unitColumn.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitColumn.vertexCount);

            // 2. Real 3D Helical Coilover Springs + Twin-Tube Dampers + Double-Wishbone Control Arms on all 4 corners!
            for (const axle of StudioAxleMounts)
            {
                const signY   = axle.mirror ? -1.0 : 1.0;
                const hubZ    = axle.mount[2];
                const topZ    = Math.max(hubZ + 0.24, 1.04 + bodyLiftZ + (axle.front ? -pitchRad : pitchRad) * 1.7);
                const spanZ   = Math.max(0.22, topZ - hubZ);
                const strutY  = axle.mount[1] - signY * 0.22;

                // Compression ratio [0..1] tints the real 3D coil spring from cool titanium-amber to hot motorsport orange!
                const comp01  = Math.max(0.0, Math.min(1.0, (0.76 - spanZ) / 0.44));
                const coilRgb = wireframeGhost
                    ? [0.96, 0.56 - 0.16 * comp01, 0.16]
                    : [0.96, 0.62 - 0.28 * comp01, 0.14];

                // Central lower twin-tube damper body (fixed to upright)
                let damLow = mat4Multiply(wheelGroundBase, mat4Translate(axle.mount[0], strutY, hubZ + spanZ * 0.26));
                damLow     = mat4Multiply(damLow, mat4Scale(0.11, 0.11, spanZ * 0.52));
                gl.uniform3fv(uPaintLoc, [0.28, 0.31, 0.36]);
                gl.uniformMatrix4fv(uModelLoc, false, damLow);
                gl.bindVertexArray(this.meshes.unitCylinder.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitCylinder.vertexCount);

                // Telescoping chrome damper piston rod (extends/retracts inside cylinder)
                let damRod = mat4Multiply(wheelGroundBase, mat4Translate(axle.mount[0], strutY, hubZ + spanZ * 0.68));
                damRod     = mat4Multiply(damRod, mat4Scale(0.055, 0.055, spanZ * 0.62));
                gl.uniform3fv(uPaintLoc, [0.88, 0.91, 0.96]);
                gl.uniformMatrix4fv(uModelLoc, false, damRod);
                gl.bindVertexArray(this.meshes.unitCylinder.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitCylinder.vertexCount);

                // Upper & Lower CNC Spring Perch Collars
                const coilBotZ = hubZ + spanZ * 0.18;
                const coilTopZ = topZ - spanZ * 0.08;
                const coilMidZ = 0.5 * (coilBotZ + coilTopZ);
                const coilLen  = Math.max(0.14, coilTopZ - coilBotZ);
                for (const pZ of [coilBotZ, coilTopZ])
                {
                    let perchM = mat4Multiply(wheelGroundBase, mat4Translate(axle.mount[0], strutY, pZ));
                    perchM     = mat4Multiply(perchM, mat4Scale(0.28, 0.28, 0.045));
                    gl.uniform3fv(uPaintLoc, [0.72, 0.76, 0.82]);
                    gl.uniformMatrix4fv(uModelLoc, false, perchM);
                    gl.bindVertexArray(this.meshes.unitCylinder.vao);
                    gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitCylinder.vertexCount);
                }

                // REAL 3D HELICAL COIL SPRING (scales along Z so all 6.5 physical helical turns compress & expand live!)
                let coilM = mat4Multiply(wheelGroundBase, mat4Translate(axle.mount[0], strutY, coilMidZ));
                coilM     = mat4Multiply(coilM, mat4Scale(1.0, 1.0, coilLen));
                gl.uniform3fv(uPaintLoc, coilRgb);
                gl.uniformMatrix4fv(uModelLoc, false, coilM);
                gl.bindVertexArray(this.meshes.coilSpring.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.coilSpring.vertexCount);

                // Articulated Double-Wishbone Lower & Upper Control Arms linking hub to chassis subframe
                const innerY = strutY - signY * 0.42;
                const midArmY = 0.5 * (strutY + innerY);
                const armSpanY = Math.abs(strutY - innerY);
                const armDropZ = (bodyLiftZ * 0.55);
                const armTiltX = Math.atan2(armDropZ, armSpanY) * signY;
                for (const zOff of [-0.08, 0.22])
                {
                    let armM = mat4Multiply(wheelGroundBase, mat4Translate(axle.mount[0], midArmY, hubZ + zOff + armDropZ * 0.5));
                    armM     = mat4Multiply(armM, mat4RotateX(armTiltX));
                    armM     = mat4Multiply(armM, mat4Scale(0.18, armSpanY, 0.042));
                    gl.uniform3fv(uPaintLoc, [0.62, 0.66, 0.74]);
                    gl.uniformMatrix4fv(uModelLoc, false, armM);
                    gl.bindVertexArray(this.meshes.unitColumn.vao);
                    gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitColumn.vertexCount);
                }
            }
        }

        // Sprung Chassis Transform (heaves vertically by bodyLiftZ, pitches by pitchRad, rolls by rollRad!)
        let bodyMat = mat4Multiply(wheelGroundBase, mat4Translate(0.0, 0.0, bodyLiftZ));
        if (Math.abs(pitchRad) > 1e-4)
            bodyMat = mat4Multiply(bodyMat, mat4RotateY(pitchRad));
        if (Math.abs(rollRad) > 1e-4)
            bodyMat = mat4Multiply(bodyMat, mat4RotateX(rollRad));

        gl.uniformMatrix4fv(uModelLoc, false, bodyMat);
        gl.uniform3fv(uPaintLoc, paintOverride || [-1, -1, -1]);

        if (xrayShell || wireframeGhost)
        {
            gl.enable(gl.BLEND);
            gl.blendFuncSeparate(gl.ONE, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
            gl.depthMask(false);
            gl.enable(gl.CULL_FACE);
            gl.cullFace(gl.BACK);

            // Translucent ghost Fresnel holographic chassis shell
            gl.uniform1f(uAlphaLoc, wireframeGhost ? 0.14 : 0.20);
            gl.bindVertexArray(this.meshes.bodySolid.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.bodySolid.vertexCount);

            gl.uniform1f(uAlphaLoc, wireframeGhost ? 0.10 : 0.14);
            gl.bindVertexArray(this.meshes.bodyCanopy.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.bodyCanopy.vertexCount);

            // Real 3D Holographic Wireframe Chassis Crease Lines (gl.LINES)
            if (wireframeGhost && this.meshes.bodyWireframe)
            {
                gl.disable(gl.CULL_FACE);
                gl.uniform1f(uAlphaLoc, 0.72);
                gl.bindVertexArray(this.meshes.bodyWireframe.vao);
                gl.drawArrays(gl.LINES, 0, this.meshes.bodyWireframe.vertexCount);
            }

            gl.disable(gl.CULL_FACE);
            gl.depthMask(true);
            gl.disable(gl.BLEND);
        }
        else
        {
            gl.uniform1f(uAlphaLoc, 1.0);
            gl.bindVertexArray(this.meshes.bodySolid.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.bodySolid.vertexCount);
            gl.bindVertexArray(this.meshes.bodyCanopy.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.bodyCanopy.vertexCount);
        }
    }

    drawArticulatedCabinInterior(uModelLoc, uPaintLoc, uAlphaLoc, bodyLiftZ, config)
    {
        const gl = this.gl;
        gl.uniform3fv(uPaintLoc, [-1, -1, -1]);
        gl.uniform1f(uAlphaLoc, 1.0);

        const deckMat = mat4Translate(0.0, 0.0, bodyLiftZ);
        gl.uniformMatrix4fv(uModelLoc, false, deckMat);
        gl.bindVertexArray(this.meshes.cabinDeck.vao);
        gl.drawArrays(gl.TRIANGLES, 0, this.meshes.cabinDeck.vertexCount);

        const slideM     = ((config.seatSlideNormalized ?? 0.5) - 0.5) * 0.28;
        const reclineDeg = config.seatReclineDegrees ?? 20.0;
        const reclineRad = (reclineDeg - 16.0) * (Math.PI / 180.0);
        const preset     = config.seatingPreset ?? 0;

        // Front Driver (+Y = +0.36) & Passenger (-Y = -0.36) 3D Bucket Seats
        const frontHeats = [config.driverSeatHeatLevel ?? 0, config.passengerSeatHeatLevel ?? 0];
        const frontYs    = [0.36, -0.36];
        for (let s = 0; s < 2; s++)
        {
            const heatTint = frontHeats[s] > 0 ? [0.78, 0.34, 0.18] : [-1, -1, -1];
            gl.uniform3fv(uPaintLoc, heatTint);

            const hipMat = mat4Translate(0.04 - slideM, frontYs[s], 0.58 + bodyLiftZ);
            gl.uniformMatrix4fv(uModelLoc, false, hipMat);
            gl.bindVertexArray(this.meshes.seatCushion.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.seatCushion.vertexCount);

            const backMat = mat4Multiply(hipMat, mat4RotateY(-reclineRad));
            gl.uniformMatrix4fv(uModelLoc, false, backMat);
            gl.bindVertexArray(this.meshes.seatBackrest.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.seatBackrest.vertexCount);
        }

        // Rear 2+2 Sculpted Seats (fold flat forward in CargoFlatFold, lounge recline in CampRelax)
        gl.uniform3fv(uPaintLoc, [-1, -1, -1]);
        const rearFoldRad = (preset === 2) ? (76.0 * Math.PI / 180.0) : ((preset === 3) ? (-34.0 * Math.PI / 180.0) : (-8.0 * Math.PI / 180.0));
        for (const ry of [0.32, -0.32])
        {
            const rHip = mat4Multiply(mat4Translate(-0.88, ry, 0.60 + bodyLiftZ), mat4Scale(0.88, 0.88, 0.88));
            gl.uniformMatrix4fv(uModelLoc, false, rHip);
            gl.bindVertexArray(this.meshes.seatCushion.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.seatCushion.vertexCount);

            const rBack = mat4Multiply(rHip, mat4RotateY(-rearFoldRad));
            gl.uniformMatrix4fv(uModelLoc, false, rBack);
            gl.bindVertexArray(this.meshes.seatBackrest.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.seatBackrest.vertexCount);
        }
    }

    render(dt, reading, config, viewportAspect = 16.0 / 9.0)
    {
        if (!this.ready) return null;

        const gl   = this.gl;
        const page = config.activePage;
        const speedMps = (reading.speedKph ?? 0.0) / 3.6;
        this.wheelSpinRad = (this.wheelSpinRad + dt * speedMps / 0.5085) % (Math.PI * 2.0);

        // Continuous Pneumatic Air Suspension Heave & Pitch (-45 mm .. +65 mm + Active Bounce Demo!)
        const heaveM    = config.suspensionHeaveMeters ?? (((config.rideHeightMillimeters ?? 0.0) / 45.0) * 0.21);
        const bodyPitch = config.suspensionPitchRad ?? 0.0;
        const blend     = Math.min(1.0, dt * 14.0);
        this.bodyRideZ += (heaveM - this.bodyRideZ) * blend;

        // Resolve camera preset & studio floor mode
        let floorMode  = 2;
        let goalYaw    = 0.60;
        let goalPitch  = 0.19;
        let goalDist   = 9.40;
        let goalTarget = [0.05, 0.0, 0.78];
        let fovDeg     = 30.0;
        let xrayCabin  = false;
        let scanMode   = 0.0;

        const userYaw   = config.vehicleStudioYawRad ?? 0.0;
        const userPitch = config.vehicleStudioPitchRad ?? 0.0;

        let wireframeGhost = false;
        if (page === HmiPageId.AppLauncherHome)
        {
            floorMode      = 1; // Transparent alpha-composited Android Home centerpiece
            goalYaw        = 0.58 + userYaw;
            goalPitch      = Math.max(0.05, Math.min(0.68, 0.18 + userPitch));
            goalDist       = 8.65;
            goalTarget     = [0.06, 0.0, 0.74];
            fovDeg         = 25.0;
            viewportAspect = 1060.0 / 424.0;
        }
        else if (page === HmiPageId.VehicleDynamics)
        {
            // Real 3D Ghost Holographic Wireframe Chassis + 3D Floor Turntable Torque/Traction Gauges!
            floorMode      = 9;
            wireframeGhost = true;
            goalYaw        = Math.PI + userYaw;
            goalPitch      = Math.max(0.18, Math.min(1.48, 1.24 + userPitch));
            goalDist       = 15.6;
            goalTarget     = [0.0, 0.0, 0.45];
            fovDeg         = 28.0;
            viewportAspect = 560.0 / 492.0;
            scanMode       = 2.0;
        }
        else if (page === HmiPageId.VehicleCustomizerApp)
        {
            const sec      = config.customizerSection ?? 0;
            viewportAspect = 1232.0 / 388.0;
            if (sec === 0)
            {
                floorMode  = 2; // Lighting studio
                goalYaw    = 0.56 + userYaw;
                goalPitch  = Math.max(0.08, Math.min(0.82, 0.34 + userPitch));
                goalDist   = 9.60;
                goalTarget = [0.95, 0.0, 0.62];
                fovDeg     = 22.0;
            }
            else if (sec === 1)
            {
                floorMode      = 3; // Air Suspension: ghost translucent body + real 3D helical coil springs & double-wishbones!
                wireframeGhost = true;
                goalYaw        = 1.26 + userYaw;
                goalPitch      = Math.max(0.05, Math.min(0.62, 0.16 + userPitch));
                goalDist       = 7.85;
                goalTarget     = [0.04, 0.0, 0.74];
                fovDeg         = 21.5;
            }
            else
            {
                floorMode  = 6; // Ref 3: Animated Cyan Laser-Scan X-Ray Cabin Cutaway
                xrayCabin  = true;
                scanMode   = 1.0;
                goalYaw    = 1.18 + userYaw;
                goalPitch  = Math.max(0.10, Math.min(0.85, 0.31 + userPitch));
                goalDist   = 7.45;
                goalTarget = [-0.08, 0.0, 0.82];
                fovDeg     = 22.5;
            }
        }
        else if (page === HmiPageId.CabinClimate)
        {
            // Top-down 3D X-Ray Ghost Cabin + 3D World-Floor 4-Zone Thermal Heatmap (locked to seats!)
            floorMode      = 10;
            xrayCabin      = true;
            wireframeGhost = true;
            goalYaw        = Math.PI + userYaw;
            goalPitch      = Math.max(0.25, Math.min(1.48, 1.28 + userPitch));
            goalDist       = 11.4;
            goalTarget     = [0.0, 0.0, 0.55];
            fovDeg         = 25.0;
            viewportAspect = 656.0 / 412.0;
        }
        else if (page === HmiPageId.CameraTelemetry)
        {
            // ONE Unified Top-Down 3D Holographic Wireframe Vehicle + 100% 3D World-Floor Sensor & Steering Stage!
            floorMode      = 4;
            wireframeGhost = true;
            scanMode       = 2.0;
            goalYaw        = Math.PI + userYaw;
            goalPitch      = Math.max(0.25, Math.min(1.52, 1.44 + userPitch));
            goalDist       = 25.5;
            goalTarget     = [0.0, 0.0, 0.35];
            fovDeg         = 28.0;
            viewportAspect = 900.0 / 536.0;
        }
        else if (page === HmiPageId.ArcadeRacerApp)
        {
            const gameMode = config.arcadeSelectedGame ?? 0;
            if (gameMode === 1)      floorMode = 7;
            else if (gameMode === 2) floorMode = 8;
            else if (gameMode === 3) floorMode = 11;
            else if (gameMode === 4) floorMode = 12;
            else if (gameMode === 5) floorMode = 13;
            else                     floorMode = 5;
            fovDeg         = (gameMode === 0) ? 38.0 : ((gameMode === 4) ? 54.0 : 34.0);
            viewportAspect = 1232.0 / 608.0;
        }

        if (!this.seededCamera)
        {
            this.camYaw       = goalYaw;
            this.camPitch     = goalPitch;
            this.camDist      = goalDist;
            this.camTarget    = [...goalTarget];
            this.seededCamera = true;
        }
        else
        {
            const cBlend = Math.min(1.0, dt * 11.0);
            this.camYaw      += (goalYaw - this.camYaw) * cBlend;
            this.camPitch    += (goalPitch - this.camPitch) * cBlend;
            this.camDist     += (goalDist - this.camDist) * cBlend;
            this.camTarget[0]+= (goalTarget[0] - this.camTarget[0]) * cBlend;
            this.camTarget[1]+= (goalTarget[1] - this.camTarget[1]) * cBlend;
            this.camTarget[2]+= (goalTarget[2] - this.camTarget[2]) * cBlend;
        }

        const accentRgba = GraphicalInterfaceWidgets.queryAmbientAccentTint(config.cabinAmbientColorIndex ?? 0);
        const accentRgb  = [accentRgba[0], accentRgba[1], accentRgba[2]];

        gl.bindFramebuffer(gl.FRAMEBUFFER, this.msaaFbo);
        gl.viewport(0, 0, this.width, this.height);
        gl.enable(gl.DEPTH_TEST);
        gl.depthMask(true);

        if (floorMode === 1)
        {
            gl.clearColor(0.0, 0.0, 0.0, 0.0);
        }
        else if (floorMode === 5 || floorMode === 7 || floorMode === 8)
        {
            gl.clearColor(0.065, 0.052, 0.062, 1.0);
        }
        else
        {
            gl.clearColor(0.042, 0.044, 0.052, 1.0);
        }
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

        gl.useProgram(this.prog);
        const uViewProjLoc   = gl.getUniformLocation(this.prog, "uViewProj");
        const uModelLoc      = gl.getUniformLocation(this.prog, "uModel");
        const uCamPosLoc     = gl.getUniformLocation(this.prog, "uCameraPos");
        const uPassLoc       = gl.getUniformLocation(this.prog, "uPassKind");
        const uFloorLoc      = gl.getUniformLocation(this.prog, "uFloorMode");
        const uHeadLoc       = gl.getUniformLocation(this.prog, "uHeadlampMode");
        const uAmberLoc      = gl.getUniformLocation(this.prog, "uAmberDrl");
        const uCarpetLoc     = gl.getUniformLocation(this.prog, "uWelcomeCarpet");
        const uAccentLoc     = gl.getUniformLocation(this.prog, "uAccentRgb");
        const uPaintLoc      = gl.getUniformLocation(this.prog, "uPaintOverride");
        const uAlphaLoc      = gl.getUniformLocation(this.prog, "uMeshAlpha");
        const uScrollLoc     = gl.getUniformLocation(this.prog, "uRoadScroll");
        const uPlayerYLoc    = gl.getUniformLocation(this.prog, "uPlayerY");
        const uPlayerPosLoc  = gl.getUniformLocation(this.prog, "uPlayerPos");
        const uTargetZoneLoc = gl.getUniformLocation(this.prog, "uTargetZone");
        const uBoostLoc      = gl.getUniformLocation(this.prog, "uBoostGlow");
        const uScanModeLoc   = gl.getUniformLocation(this.prog, "uScanMode");
        const uScanTimeLoc   = gl.getUniformLocation(this.prog, "uScanTime");
        const uSteerRadLoc   = gl.getUniformLocation(this.prog, "uSteerRad");
        const uTorqueTrLoc   = gl.getUniformLocation(this.prog, "uTorqueTraction");
        const uZoneTempsLoc  = gl.getUniformLocation(this.prog, "uZoneTemps");

        gl.uniform1i(uFloorLoc, floorMode);
        gl.uniform1i(uHeadLoc, config.headlampMode ?? 2);
        gl.uniform1i(uAmberLoc, config.daytimeSignatureAmber ? 1 : 0);
        gl.uniform1i(uCarpetLoc, config.welcomeLightCarpetActive ? 1 : 0);
        gl.uniform3fv(uAccentLoc, accentRgb);
        gl.uniform2f(uPlayerPosLoc, 0.0, 0.0);
        gl.uniform1i(uTargetZoneLoc, config.arcadeDriftTargetZone ?? 0);
        gl.uniform1f(uScanModeLoc, scanMode);
        gl.uniform1f(uScanTimeLoc, reading.elapsedSeconds ?? 0.0);

        const steerDegLive = (reading.steeringNormalized ?? 0.0) * 32.0 + 18.0 * Math.cos((reading.elapsedSeconds ?? 0.0) * 0.4);
        gl.uniform1f(uSteerRadLoc, (steerDegLive / 35.0) * 0.56);
        const torqueFrac = Math.min(1.0, Math.max(0.18, (reading.engineTorqueNm ?? 320.0) / 680.0));
        const gripFrac   = Math.min(1.0, Math.max(0.25, 0.84 - Math.abs(reading.steeringNormalized ?? 0.0) * 0.25));
        gl.uniform2f(uTorqueTrLoc, torqueFrac, gripFrac);
        const drvT = (config.driverCabinCelsius ?? 21.0) + (config.driverSeatHeatLevel ?? 0) * 1.4;
        const pasT = (config.passengerCabinCelsius ?? 21.5) + (config.passengerSeatHeatLevel ?? 0) * 1.4;
        const avgT = 0.5 * ((config.driverCabinCelsius ?? 21.0) + (config.passengerCabinCelsius ?? 21.5));
        gl.uniform4f(uZoneTempsLoc, drvT, pasT, 0.65 * (config.driverCabinCelsius ?? 21.0) + 0.35 * avgT, 0.65 * (config.passengerCabinCelsius ?? 21.5) + 0.35 * avgT);

        if (floorMode === 5)
        {
            // --- GAME 0: WANGAN OUTRUN GT (3D HIGHWAY NIGHT WEAVER + TWIN NITRO PLUMES) ---
            const targetLaneY = config.arcadeLateralMeters ?? (-( (config.arcadePlayerLane ?? 1) - 1.0 ) * 3.35);
            const prevY       = this.arcadeSmoothY;
            this.arcadeSmoothY += (targetLaneY - this.arcadeSmoothY) * Math.min(1.0, dt * 14.0);
            const latVel      = (this.arcadeSmoothY - prevY) / Math.max(dt, 1e-3);
            const boostActive = (config.arcadeBoostRemainingSec ?? 0.0) > 0.0;

            const eye    = [-10.2, this.arcadeSmoothY * 0.52, 3.35];
            const target = [ 12.5, this.arcadeSmoothY * 0.28, 0.78];
            const vp     = mat4Multiply(mat4Perspective(fovDeg * Math.PI / 180.0, viewportAspect, 0.25, 180.0), mat4LookAt(eye, target, [0, 0, 1]));

            gl.uniformMatrix4fv(uViewProjLoc, false, vp);
            gl.uniform3fv(uCamPosLoc, eye);
            gl.uniform1f(uScrollLoc, config.arcadeRoadScrollPhase ?? 0.0);
            gl.uniform1f(uPlayerYLoc, this.arcadeSmoothY);
            gl.uniform1f(uBoostLoc, boostActive ? 1.0 : 0.0);

            gl.disable(gl.BLEND);
            gl.uniform1i(uPassLoc, 1);
            gl.uniformMatrix4fv(uModelLoc, false, mat4Identity());
            gl.bindVertexArray(this.meshes.floorQuad.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.floorQuad.vertexCount);

            gl.uniform1i(uPassLoc, 0);
            const arcadeSpin = ((reading.elapsedSeconds ?? 0.0) * (boostActive ? 28.0 : 18.0)) % (Math.PI * 2.0);
            const playerYaw  = Math.max(-0.24, Math.min(0.24, latVel * 0.028));
            const playerRoll = Math.max(-0.15, Math.min(0.15, -latVel * 0.018));
            this.drawVehicleInstance(
                uModelLoc, uPaintLoc, uAlphaLoc,
                [0.0, this.arcadeSmoothY, 0.0], playerYaw, playerRoll, -0.04, arcadeSpin,
                [0.82, 0.84, 0.88], false, boostActive ? -0.022 : 0.0, playerYaw * 0.85, false);

            // 3D Twin Nitro Exhaust Flame Plumes when boosting!
            if (boostActive)
            {
                for (const exY of [-0.52, 0.52])
                {
                    let flameM = mat4Multiply(mat4Translate(-3.35, this.arcadeSmoothY + exY, 0.58), mat4Scale(1.15, 0.14, 0.12));
                    gl.uniformMatrix4fv(uModelLoc, false, flameM);
                    gl.bindVertexArray(this.meshes.emissiveBar.vao);
                    gl.drawArrays(gl.TRIANGLES, 0, this.meshes.emissiveBar.vertexCount);
                }
            }

            const rivalColors = [
                [0.92, 0.24, 0.18],
                [0.24, 0.62, 0.94],
                [0.92, 0.72, 0.22],
            ];
            const obsLanes = config.arcadeObstacleLane || [0, 2, 1];
            const obsProgs = config.arcadeObstacleProgress || [0.12, 0.46, 0.78];
            for (let i = 0; i < 3; i++)
            {
                const prog = obsProgs[i];
                if (prog < 0.0 || prog > 1.08) continue;
                const rx = 54.0 * (0.90 - prog);
                const ry = -(obsLanes[i] - 1.0) * 3.35;
                this.drawVehicleInstance(
                    uModelLoc, uPaintLoc, uAlphaLoc,
                    [rx, ry, 0.0], 0.0, 0.0, 0.0, arcadeSpin * 0.8,
                    rivalColors[i], false);
            }

            const orbProg = config.arcadeEnergyOrbProgress ?? 0.5;
            if (orbProg >= 0.0 && orbProg <= 1.04)
            {
                const ox = 54.0 * (0.90 - orbProg);
                const oy = -((config.arcadeEnergyOrbLane ?? 1) - 1.0) * 3.35;
                const orbM = mat4Multiply(mat4Translate(ox, oy, 1.05), mat4RotateZ((reading.elapsedSeconds ?? 0.0) * 3.2));
                gl.uniformMatrix4fv(uModelLoc, false, orbM);
                gl.uniform3fv(uPaintLoc, [-1, -1, -1]);
                gl.uniform1f(uAlphaLoc, 1.0);
                gl.bindVertexArray(this.meshes.bonusOrb.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.bonusOrb.vertexCount);
            }
        }
        else if (floorMode === 7)
        {
            // --- GAME 1: TOUGE DRIFT ARENA (REAL SLIP-ANGLE POWERSLIDE + 4 APEX CLIPPING ZONES) ---
            const px      = config.arcadeDriftPosX ?? 0.0;
            const py      = config.arcadeDriftPosY ?? -10.6;
            const heading = config.arcadeDriftHeadingRad ?? 0.48;
            const velAng  = Math.atan2(config.arcadeDriftVelY ?? 0.0, config.arcadeDriftVelX ?? 1.0);

            const eye = [
                px - Math.cos(velAng - 0.32) * 11.8,
                py - Math.sin(velAng - 0.32) * 11.8,
                5.4,
            ];
            const target = [px + Math.cos(velAng) * 3.2, py + Math.sin(velAng) * 3.2, 0.75];
            const vp = mat4Multiply(mat4Perspective(fovDeg * Math.PI / 180.0, viewportAspect, 0.25, 160.0), mat4LookAt(eye, target, [0, 0, 1]));

            gl.uniformMatrix4fv(uViewProjLoc, false, vp);
            gl.uniform3fv(uCamPosLoc, eye);
            gl.uniform1f(uScrollLoc, config.arcadeRoadScrollPhase ?? 0.0);
            gl.uniform2f(uPlayerPosLoc, px, py);

            gl.disable(gl.BLEND);
            gl.uniform1i(uPassLoc, 1);
            gl.uniformMatrix4fv(uModelLoc, false, mat4Identity());
            gl.bindVertexArray(this.meshes.floorQuad.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.floorQuad.vertexCount);

            gl.uniform1i(uPassLoc, 0);
            // Center illuminated Gymkhana Apex Tower + 4 Clipping Zone Pylons
            let centerTower = mat4Multiply(mat4Translate(0.0, 0.0, 1.4), mat4Scale(1.1, 1.1, 2.8));
            gl.uniform3fv(uPaintLoc, [0.18, 0.20, 0.24]);
            gl.uniform1f(uAlphaLoc, 1.0);
            gl.uniformMatrix4fv(uModelLoc, false, centerTower);
            gl.bindVertexArray(this.meshes.unitColumn.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitColumn.vertexCount);

            let topBeacon = mat4Multiply(mat4Translate(0.0, 0.0, 2.95), mat4Scale(1.25, 1.25, 0.24));
            gl.uniformMatrix4fv(uModelLoc, false, topBeacon);
            gl.bindVertexArray(this.meshes.emissiveBar.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.emissiveBar.vertexCount);

            for (let z = 0; z < 4; z++)
            {
                const ang = z * 0.5 * Math.PI;
                const zx  = Math.cos(ang) * 6.35;
                const zy  = Math.sin(ang) * 6.35;
                const activeZ = ((config.arcadeDriftTargetZone ?? 0) % 4) === z;
                let pm = mat4Multiply(mat4Translate(zx, zy, activeZ ? 0.85 : 0.55), mat4Scale(0.28, 0.28, activeZ ? 1.7 : 1.1));
                gl.uniformMatrix4fv(uModelLoc, false, pm);
                gl.bindVertexArray(activeZ ? this.meshes.emissiveBar.vao : this.meshes.unitColumn.vao);
                gl.drawArrays(gl.TRIANGLES, 0, activeZ ? this.meshes.emissiveBar.vertexCount : this.meshes.unitColumn.vertexCount);
            }

            // Drifting 3D ControlVehicle with counter-steered front wheels (-0.52 rad) & body roll!
            const spin = ((reading.elapsedSeconds ?? 0.0) * 26.0) % (Math.PI * 2.0);
            this.drawVehicleInstance(
                uModelLoc, uPaintLoc, uAlphaLoc,
                [px, py, 0.0], heading, 0.075, -0.05, spin,
                [0.95, 0.35, 0.16], false, -0.015, -0.52, false);
        }
        else if (floorMode === 8)
        {
            // --- GAME 2: PARKTRONIC SLALOM & TARGET BAY (3D OBSTACLE PYLONS + PRECISION MANEUVERING) ---
            const px      = config.arcadeSlalomPosX ?? -13.0;
            const py      = config.arcadeSlalomPosY ?? -2.4;
            const heading = config.arcadeSlalomHeadingRad ?? 0.0;
            const steer   = -((config.arcadePlayerLane ?? 1) - 1) * 0.42;

            const eye    = [px - 10.6, py * 0.55 - 4.2, 6.8];
            const target = [px + 4.8,  py * 0.35,       0.65];
            const vp     = mat4Multiply(mat4Perspective(fovDeg * Math.PI / 180.0, viewportAspect, 0.25, 160.0), mat4LookAt(eye, target, [0, 0, 1]));

            gl.uniformMatrix4fv(uViewProjLoc, false, vp);
            gl.uniform3fv(uCamPosLoc, eye);
            gl.uniform1f(uScrollLoc, config.arcadeRoadScrollPhase ?? 0.0);
            gl.uniform2f(uPlayerPosLoc, px, py);

            gl.disable(gl.BLEND);
            gl.uniform1i(uPassLoc, 1);
            gl.uniformMatrix4fv(uModelLoc, false, mat4Identity());
            gl.bindVertexArray(this.meshes.floorQuad.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.floorQuad.vertexCount);

            gl.uniform1i(uPassLoc, 0);
            gl.uniform1f(uAlphaLoc, 1.0);
            const stageShift = ((config.arcadeSlalomStageIndex ?? 0) % 3) * 0.85;
            const pylons = [
                [-5.0,  2.1 - stageShift],
                [ 1.2, -2.2 + stageShift],
                [ 7.2,  1.9 - stageShift * 0.5],
            ];
            for (const [ox, oy] of pylons)
            {
                let baseM = mat4Multiply(mat4Translate(ox, oy, 0.65), mat4Scale(0.42, 0.42, 1.30));
                gl.uniform3fv(uPaintLoc, [0.22, 0.24, 0.28]);
                gl.uniformMatrix4fv(uModelLoc, false, baseM);
                gl.bindVertexArray(this.meshes.unitColumn.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitColumn.vertexCount);

                let capM = mat4Multiply(mat4Translate(ox, oy, 1.42), mat4Scale(0.46, 0.46, 0.28));
                gl.uniformMatrix4fv(uModelLoc, false, capM);
                gl.bindVertexArray(this.meshes.emissiveBar.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.emissiveBar.vertexCount);
            }

            // Target Parking Bay Corner Bollards at (12.8 +- 3.2, +- 1.75)
            for (const bx of [9.6, 16.0])
            {
                for (const by of [-1.75, 1.75])
                {
                    let bm = mat4Multiply(mat4Translate(bx, by, 0.45), mat4Scale(0.22, 0.22, 0.90));
                    gl.uniform3fv(uPaintLoc, [0.26, 0.92, 0.64]);
                    gl.uniformMatrix4fv(uModelLoc, false, bm);
                    gl.bindVertexArray(this.meshes.unitColumn.vao);
                    gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitColumn.vertexCount);
                }
            }

            const slalomSpin = ((reading.elapsedSeconds ?? 0.0) * (config.arcadeSlalomReverseGear ? -8.0 : 8.0)) % (Math.PI * 2.0);
            this.drawVehicleInstance(
                uModelLoc, uPaintLoc, uAlphaLoc,
                [px, py, 0.0], heading, 0.0, 0.0, slalomSpin,
                [0.78, 0.82, 0.88], false, 0.0, steer, false);
        }
        else if (floorMode === 11)
        {
            //================================================================================================================
            // GAME 3: LUMINA SPRINTS 2.5D ("3D IN 2D") — RAYMAN-INSPIRED PLATFORMER STARRING PIPA IN SUNGLASS CANOPY!
            //================================================================================================================
            const scrollX  = config.arcadeLuminaScrollX ?? 2.2;
            const playerZ  = config.arcadeLuminaPlayerZ ?? 1.40;
            const phase    = config.arcadeLuminaAnimPhase ?? 0.0;
            const grounded = Boolean(config.arcadeLuminaGrounded ?? true);
            const gliding  = Boolean(config.arcadeLuminaGliding ?? false);
            const dashSec  = config.arcadeLuminaDashSec ?? 0.0;
            const chimeM   = config.arcadeLuminaChimeMask ?? 0;
            const beetleM  = config.arcadeLuminaBeetleMask ?? 0;
            const period   = 48.0;
            const baseCyc  = Math.floor(scrollX / period);

            const camZ   = 2.65 + Math.max(0.0, Math.min(2.2, playerZ * 0.32));
            const eye    = [scrollX + 3.2, -15.6, camZ + 1.35];
            const target = [scrollX + 4.0,   0.0, camZ];
            const vp     = mat4Multiply(mat4Perspective(fovDeg * Math.PI / 180.0, viewportAspect, 0.25, 160.0), mat4LookAt(eye, target, [0, 0, 1]));

            gl.uniformMatrix4fv(uViewProjLoc, false, vp);
            gl.uniform3fv(uCamPosLoc, eye);
            gl.uniform1f(uScrollLoc, scrollX);

            // 1. Fullscreen Golden-Hour Sunset Sky + Sun Disc + Valley Mist backdrop pass
            gl.disable(gl.BLEND);
            gl.depthMask(false);
            gl.uniform1i(uPassLoc, 2);
            gl.uniformMatrix4fv(uModelLoc, false, mat4Identity());
            gl.bindVertexArray(this.meshes.floorQuad.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.floorQuad.vertexCount);
            gl.depthMask(true);

            // 2. 3D-in-2D Scene Geometry Pass
            gl.uniform1i(uPassLoc, 0);
            gl.uniform1f(uAlphaLoc, 1.0);
            const drawBox = (pos, yaw, pitch, rollX, col, scl, useCyl = false) => {
                let m = mat4Translate(pos[0], pos[1], pos[2]);
                if (yaw   !== 0.0) m = mat4Multiply(m, mat4RotateZ(yaw));
                if (pitch !== 0.0) m = mat4Multiply(m, mat4RotateY(pitch));
                if (rollX !== 0.0) m = mat4Multiply(m, mat4RotateX(rollX));
                m = mat4Multiply(m, mat4Scale(scl[0], scl[1], scl[2]));
                gl.uniformMatrix4fv(uModelLoc, false, m);
                gl.uniform3fv(uPaintLoc, col);
                const mesh = useCyl ? this.meshes.unitCylinder : this.meshes.unitColumn;
                gl.bindVertexArray(mesh.vao);
                gl.drawArrays(gl.TRIANGLES, 0, mesh.vertexCount);
            };

            // Background 3D Parallax Carved Limestone & Crystal Aqueduct Arches + Floating Sky Islands
            const archBase = Math.floor(scrollX / 12.0) * 12.0;
            for (let ai = -1; ai <= 6; ai++)
            {
                const archX = archBase + ai * 12.0;
                drawBox([archX - 3.6, 10.5, 1.5], 0, 0, 0, [0.42, 0.48, 0.56], [1.4, 1.4, 8.8]);
                drawBox([archX + 3.6, 10.5, 1.5], 0, 0, 0, [0.42, 0.48, 0.56], [1.4, 1.4, 8.8]);
                drawBox([archX,       10.5, 6.1], 0, 0, 0, [0.64, 0.62, 0.54], [9.2, 1.8, 1.1]);
                drawBox([archX,       10.6, 1.8], 0, 0, 0, [0.16, 0.86, 0.88], [2.2, 0.35, 8.2]);
                const islZ = 6.8 + Math.sin(ai * 1.9) * 1.4;
                drawBox([archX + 6.0, 14.5, islZ],        0, 0, 0, [0.36, 0.42, 0.50], [4.2, 2.2, 1.2]);
                drawBox([archX + 6.0, 14.5, islZ + 0.68], 0, 0, 0, [0.18, 0.78, 0.54], [4.5, 2.4, 0.38]);
            }

            const kPlats = [
                [0.0, 10.6, 1.4], [12.2, 20.2, 2.4], [21.8, 28.8, 3.6], [30.4, 39.2, 2.0], [40.8, 47.4, 1.5],
            ];
            const kMushrooms = [[18.6, 2.4], [37.8, 2.0]];
            const kChimes = [
                [4.0, 2.6], [6.0, 3.1], [8.0, 2.6], [11.4, 4.2], [14.8, 3.6], [16.8, 4.0],
                [20.8, 5.4], [25.0, 4.9], [29.6, 4.5], [33.8, 3.2], [39.8, 4.8], [44.2, 2.8],
            ];
            const kBeetles = [[7.6, 1.4], [15.8, 2.4], [34.6, 2.0]];

            for (let cyc = baseCyc - 1; cyc <= baseCyc + 1; cyc++)
            {
                const offX = cyc * period;
                for (const [x0, x1, pz] of kPlats)
                {
                    const midX = offX + 0.5 * (x0 + x1);
                    const lenX = x1 - x0;
                    if (midX + lenX * 0.5 < scrollX - 10.0 || midX - lenX * 0.5 > scrollX + 20.0) continue;
                    drawBox([midX, 0.0, pz - 0.68], 0, 0, 0, [0.62, 0.50, 0.36], [lenX, 2.6, 1.05]);
                    drawBox([midX, 0.0, pz - 0.14], 0, 0, 0, [0.14, 0.82, 0.46], [lenX + 0.24, 2.85, 0.32]);
                    drawBox([midX, 0.0, pz - 1.95], 0, 0, 0, [0.38, 0.34, 0.32], [lenX * 0.46, 1.5, 1.75]);
                }
                for (const [mxOff, mz] of kMushrooms)
                {
                    const mx = offX + mxOff;
                    if (mx < scrollX - 8.0 || mx > scrollX + 20.0) continue;
                    drawBox([mx, 0.0,   mz + 0.28], 0,   0, 0, [0.94, 0.88, 0.74], [0.45, 0.45, 0.56], true);
                    drawBox([mx, 0.0,   mz + 0.64], 0,   0, 0, [0.96, 0.22, 0.28], [1.38, 1.38, 0.30], true);
                    drawBox([mx, -0.35, mz + 0.82], 0.4, 0, 0, [1.00, 0.96, 0.84], [0.30, 0.25, 0.10]);
                }
                for (let ci = 0; ci < kChimes.length; ci++)
                {
                    if (cyc === baseCyc && (chimeM & (1 << ci)) !== 0) continue;
                    const cx = offX + kChimes[ci][0];
                    if (cx < scrollX - 8.0 || cx > scrollX + 20.0) continue;
                    const bobZ = kChimes[ci][1] + Math.sin(phase * 1.4 + ci * 0.8) * 0.24;
                    const spin = phase * 1.2 + ci * 0.7;
                    drawBox([cx, 0.0, bobZ], spin,         0.785, 0, [1.00, 0.86, 0.20], [0.56, 0.56, 0.56]);
                    drawBox([cx, 0.0, bobZ], -spin * 1.5,  0.0,   0, [0.36, 0.98, 0.82], [0.30, 0.30, 0.82]);
                }
                for (let bi = 0; bi < kBeetles.length; bi++)
                {
                    if (cyc === baseCyc && (beetleM & (1 << bi)) !== 0) continue;
                    const bx = offX + kBeetles[bi][0] + Math.sin(phase * 0.45 + bi * 2.1) * 1.4;
                    if (bx < scrollX - 8.0 || bx > scrollX + 20.0) continue;
                    const bz = kBeetles[bi][1] + 0.44;
                    drawBox([bx,        0.0,   bz],        0.0, 0, 0, [0.24, 0.10, 0.34], [1.10, 0.86, 0.72]);
                    drawBox([bx,        0.0,   bz + 0.42], 0.3, 0, 0, [0.98, 0.58, 0.14], [0.52, 0.32, 0.28]);
                    drawBox([bx - 0.52, -0.24, bz + 0.08], 0.0, 0, 0, [1.00, 0.20, 0.28], [0.18, 0.18, 0.18]);
                }
            }

            // 3. ORIGINAL CHARACTER: "PIPA" THE FLOATING CERAMIC-JADE & GOLD LANTERN-SPRITE!
            const px   = scrollX;
            const pz   = playerZ;
            const runS = Math.sin(phase * 2.4);
            const runC = Math.cos(phase * 2.4);
            const bob  = grounded ? Math.abs(runS) * 0.14 : 0.0;
            const tilt = (dashSec > 0.0) ? 0.45 : (gliding ? -0.18 : 0.14);

            drawBox([px,        0.0,   pz + 0.72 + bob], 0,     tilt,  0, [0.12, 0.80, 0.70], [0.68, 0.62, 0.82], true);
            drawBox([px + 0.22, -0.26, pz + 0.74 + bob], 0.785, 0.785, 0, [1.00, 0.88, 0.24], [0.32, 0.16, 0.32]);

            const headZ = pz + 1.56 + bob * 1.15;
            drawBox([px + 0.08,  0.0,  headZ],        0, tilt * 0.5, 0, [0.98, 0.95, 0.88], [0.68, 0.66, 0.60], true);
            drawBox([px + 0.36, -0.18, headZ + 0.06], 0, 0,          0, [0.06, 0.16, 0.24], [0.14, 0.16, 0.22]);
            drawBox([px + 0.41, -0.18, headZ + 0.10], 0, 0,          0, [0.34, 0.98, 0.90], [0.08, 0.10, 0.10]);
            drawBox([px + 0.05,  0.0,  headZ + 0.42], 0, 0,          0, [1.00, 0.82, 0.22], [0.72, 0.72, 0.10], true);

            const rotorYaw = gliding ? (phase * 8.0) : 0.25;
            for (const side of [-1, 1])
            {
                const lx = px + Math.cos(rotorYaw) * (side * 0.62);
                const ly = Math.sin(rotorYaw) * (side * 0.62);
                drawBox([lx, ly, headZ + 0.54], rotorYaw, gliding ? 0.05 : (side * 0.35), 0, [0.16, 0.92, 0.58], [0.92, 0.34, 0.10]);
            }
            for (let si = 1; si <= 3; si++)
            {
                const sx = px - 0.34 - si * 0.36;
                const sz = pz + 1.08 + bob + Math.sin(phase * 3.2 - si * 0.9) * 0.16;
                drawBox([sx, 0.08, sz], 0, 0.15 * Math.cos(phase * 3.0), 0, [0.98, 0.38 + si * 0.08, 0.24], [0.38, 0.16, 0.20]);
            }
            const handReach = (dashSec > 0.0) ? 1.15 : (0.38 + runC * 0.32);
            drawBox([px + handReach,       -0.52, pz + 0.78 + bob],  0.3, 0, 0, [1.00, 0.84, 0.24], [0.34, 0.30, 0.30]);
            drawBox([px - handReach * 0.6,  0.52, pz + 0.72 + bob], -0.3, 0, 0, [1.00, 0.84, 0.24], [0.32, 0.28, 0.28]);
            if (dashSec > 0.0)
            {
                drawBox([px + 1.38, -0.15, pz + 0.84],  phase * 5.0, 0.785, 0, [1.00, 0.88, 0.24], [0.58, 0.58, 0.58]);
                drawBox([px + 1.38, -0.15, pz + 0.84], -phase * 6.5, 0.0,   0, [0.32, 0.98, 0.88], [0.38, 0.38, 0.76]);
            }
            drawBox([px + runS * 0.44, -0.26, pz + 0.18 + Math.max(0.0,  runC) * 0.24], 0,  runS * 0.35, 0, [0.98, 0.46, 0.20], [0.46, 0.28, 0.24]);
            drawBox([px - runS * 0.44,  0.26, pz + 0.18 + Math.max(0.0, -runC) * 0.24], 0, -runS * 0.35, 0, [0.98, 0.46, 0.20], [0.46, 0.28, 0.24]);
        }
        else if (floorMode === 12)
        {
            //================================================================================================================
            // GAME 4: HYPER WARP TUBE — 3D OCTAGONAL NEON WARP-TUNNEL RUNNER (+X forward)
            //================================================================================================================
            const eye    = [-5.2, 0.0, 0.0];
            const target = [26.0, 0.0, 0.0];
            const vp     = mat4Multiply(mat4Perspective(fovDeg * Math.PI / 180.0, viewportAspect, 0.25, 160.0), mat4LookAt(eye, target, [0, 0, 1]));

            gl.uniformMatrix4fv(uViewProjLoc, false, vp);
            gl.uniform3fv(uCamPosLoc, eye);

            gl.disable(gl.BLEND);
            gl.depthMask(false);
            gl.uniform1i(uPassLoc, 2);
            gl.uniformMatrix4fv(uModelLoc, false, mat4Identity());
            gl.bindVertexArray(this.meshes.floorQuad.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.floorQuad.vertexCount);
            gl.depthMask(true);

            gl.uniform1i(uPassLoc, 0);
            gl.uniform1f(uAlphaLoc, 1.0);
            const drawTubeBox = (pos, rollX, col, scl) => {
                let m = mat4Translate(pos[0], pos[1], pos[2]);
                if (rollX !== 0.0) m = mat4Multiply(m, mat4RotateX(rollX));
                m = mat4Multiply(m, mat4Scale(scl[0], scl[1], scl[2]));
                gl.uniformMatrix4fv(uModelLoc, false, m);
                gl.uniform3fv(uPaintLoc, col);
                gl.bindVertexArray(this.meshes.unitColumn.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitColumn.vertexCount);
            };

            const tubeR    = 4.6;
            const depthOff = (config.arcadeWarpDepth ?? 0.0) % 4.0;
            for (let si = 0; si < 8; si++)
            {
                const a = si * 0.78539816;
                drawTubeBox([24.0, Math.cos(a) * tubeR, Math.sin(a) * tubeR], 0.0,
                    (si % 2 === 0) ? [0.16, 0.86, 0.98] : [0.88, 0.24, 0.92], [56.0, 0.16, 0.16]);
            }
            for (let di = 0; di < 10; di++)
            {
                const rx = 4.0 + di * 4.0 - depthOff;
                for (let si = 0; si < 8; si++)
                {
                    const a = (si + 0.5) * 0.78539816;
                    drawTubeBox([rx, Math.cos(a) * tubeR, Math.sin(a) * tubeR], a, [0.20, 0.58, 0.88], [0.14, 0.22, 3.6]);
                }
            }
            const ringZ = config.arcadeWarpRingZ ?? [14.0, 26.0, 38.0, 50.0];
            const gapS  = config.arcadeWarpGapSector ?? [0, 3, 6, 1];
            for (let ri = 0; ri < 4; ri++)
            {
                const rz = ringZ[ri];
                if (rz < 0.0 || rz > 48.0) continue;
                const gap  = gapS[ri] % 8;
                const gap2 = (gap + 1) % 8;
                for (let si = 0; si < 8; si++)
                {
                    const isGap = (si === gap || si === gap2);
                    const a = (si + 0.5) * 0.78539816;
                    const rMid = isGap ? (tubeR - 0.15) : (tubeR - 1.15);
                    drawTubeBox([rz, Math.cos(a) * rMid, Math.sin(a) * rMid], a,
                        isGap ? [0.14, 0.94, 0.62] : [0.98, 0.18, 0.30],
                        isGap ? [0.24, 0.22, 3.2] : [0.42, 1.95, 3.3]);
                }
            }
            const pa = config.arcadeWarpAngleRad ?? 0.0;
            const pr = tubeR - 1.05;
            const shipCol = (config.arcadeWarpPhaseSec ?? 0.0) > 0.0 ? [1.0, 0.88, 0.28] : [0.22, 0.94, 0.98];
            drawTubeBox([1.4, Math.cos(pa) * pr, Math.sin(pa) * pr], pa, shipCol, [1.95, 0.55, 1.35]);
            drawTubeBox([0.4, Math.cos(pa) * pr, Math.sin(pa) * pr], pa, [0.98, 0.34, 0.88], [0.55, 0.38, 0.65]);
        }
        else if (floorMode === 13)
        {
            //================================================================================================================
            // GAME 5: ORBIT PRISM BREAKER — 3D ISOMETRIC CRYSTAL BRICK BREAKER
            //================================================================================================================
            const eye    = [0.0, -16.8, 13.8];
            const target = [0.0,  -0.4,  0.2];
            const vp     = mat4Multiply(mat4Perspective(fovDeg * Math.PI / 180.0, viewportAspect, 0.25, 160.0), mat4LookAt(eye, target, [0, 0, 1]));

            gl.uniformMatrix4fv(uViewProjLoc, false, vp);
            gl.uniform3fv(uCamPosLoc, eye);
            gl.uniform2f(uPlayerPosLoc, config.arcadePrismBallX ?? 0.0, config.arcadePrismBallY ?? -3.4);

            gl.disable(gl.BLEND);
            gl.uniform1i(uPassLoc, 1);
            gl.uniformMatrix4fv(uModelLoc, false, mat4Identity());
            gl.bindVertexArray(this.meshes.floorQuad.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.floorQuad.vertexCount);

            gl.uniform1i(uPassLoc, 0);
            gl.uniform1f(uAlphaLoc, 1.0);
            const drawPrismBox = (pos, yaw, pitch, col, scl) => {
                let m = mat4Translate(pos[0], pos[1], pos[2]);
                if (yaw   !== 0.0) m = mat4Multiply(m, mat4RotateZ(yaw));
                if (pitch !== 0.0) m = mat4Multiply(m, mat4RotateY(pitch));
                m = mat4Multiply(m, mat4Scale(scl[0], scl[1], scl[2]));
                gl.uniformMatrix4fv(uModelLoc, false, m);
                gl.uniform3fv(uPaintLoc, col);
                gl.bindVertexArray(this.meshes.unitColumn.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitColumn.vertexCount);
            };

            const rowCols = [
                [0.16, 0.92, 0.64], [0.18, 0.82, 0.98], [0.98, 0.68, 0.18], [0.96, 0.26, 0.72],
            ];
            const mask = config.arcadePrismBrickMask ?? 0x00FFFFFF;
            for (let rw = 0; rw < 4; rw++)
            {
                for (let cl = 0; cl < 6; cl++)
                {
                    if ((mask & (1 << (rw * 6 + cl))) === 0) continue;
                    drawPrismBox([-5.0 + cl * 2.0, 1.4 + rw * 1.25, 0.46], 0, 0, rowCols[rw], [1.78, 0.92, 0.68]);
                }
            }
            drawPrismBox([config.arcadePrismPaddleX ?? 0.0, -5.2, 0.42], 0, 0, [0.24, 0.90, 0.98], [3.85, 0.65, 0.52]);
            drawPrismBox([config.arcadePrismBallX ?? 0.0, config.arcadePrismBallY ?? -3.4, 0.55],
                (reading.elapsedSeconds ?? 0.0) * 4.0, 0.785, [1.00, 0.88, 0.32], [0.66, 0.66, 0.66]);
        }
        else
        {
            // --- 3D CONTROLVEHICLE STUDIO STAGE ---
            const cp = Math.cos(this.camPitch), sp = Math.sin(this.camPitch);
            const cy = Math.cos(this.camYaw),   sy = Math.sin(this.camYaw);
            const eye = [
                this.camTarget[0] + this.camDist * cp * cy,
                this.camTarget[1] + this.camDist * cp * sy,
                this.camTarget[2] + this.camDist * sp,
            ];
            const vp = mat4Multiply(
                mat4Perspective(fovDeg * Math.PI / 180.0, viewportAspect, 0.25, 80.0),
                mat4LookAt(eye, this.camTarget, [0, 0, 1]));

            gl.uniformMatrix4fv(uViewProjLoc, false, vp);
            gl.uniform3fv(uCamPosLoc, eye);
            gl.uniform1f(uScrollLoc, 0.0);
            gl.uniform1f(uPlayerYLoc, 0.0);
            gl.uniform1f(uBoostLoc, 0.0);

            // 1. Studio Ground / Contact Shadow Pass
            gl.uniform1i(uPassLoc, 1);
            gl.uniformMatrix4fv(uModelLoc, false, mat4Identity());
            if (floorMode === 1)
            {
                gl.enable(gl.BLEND);
                gl.blendFuncSeparate(gl.ONE, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
                gl.depthMask(false);
                gl.bindVertexArray(this.meshes.floorQuad.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.floorQuad.vertexCount);
                gl.depthMask(true);
                gl.disable(gl.BLEND);
            }
            else
            {
                gl.disable(gl.BLEND);
                gl.bindVertexArray(this.meshes.floorQuad.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.floorQuad.vertexCount);
            }

            // 2. 3D ControlVehicle + Optional Articulating 3D Cabin Seats & Pneumatic Air Struts
            gl.uniform1i(uPassLoc, 0);
            if (xrayCabin)
            {
                this.drawArticulatedCabinInterior(uModelLoc, uPaintLoc, uAlphaLoc, this.bodyRideZ, config);
            }
            const showStruts = (floorMode === 3 || page === HmiPageId.VehicleDynamics);
            const liveFrontSteer = (floorMode === 4) ? Math.max(-0.48, Math.min(0.48, -((steerDegLive / 35.0) * 0.45))) : 0.0;
            this.drawVehicleInstance(
                uModelLoc, uPaintLoc, uAlphaLoc,
                [0.0, 0.0, 0.0], 0.0, 0.0, this.bodyRideZ, this.wheelSpinRad,
                null, xrayCabin, bodyPitch, liveFrontSteer, showStruts, wireframeGhost);
        }

        // Resolve 4x MSAA renderbuffer -> outputTex
        gl.bindFramebuffer(gl.READ_FRAMEBUFFER, this.msaaFbo);
        gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, this.resolveFbo);
        gl.blitFramebuffer(
            0, 0, this.width, this.height,
            0, 0, this.width, this.height,
            gl.COLOR_BUFFER_BIT, gl.LINEAR);
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.disable(gl.DEPTH_TEST);

        return this.outputTex;
    }
}
