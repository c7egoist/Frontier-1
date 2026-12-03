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

export const VehiclePaintPresets = Object.freeze([
    { id: 0, label: "Liquid Cobalt",    rgb: [0.44, 0.50, 0.58], rough: 0.13, hex: "#708094" },
    { id: 1, label: "Alpine Pearl",     rgb: [0.89, 0.91, 0.94], rough: 0.11, hex: "#e3e8f0" },
    { id: 2, label: "Midnight Sapphire",rgb: [0.10, 0.27, 0.72], rough: 0.12, hex: "#1a45b8" },
    { id: 3, label: "Signal Ember",     rgb: [0.94, 0.33, 0.09], rough: 0.14, hex: "#f05417" },
    { id: 4, label: "Corsa Crimson",    rgb: [0.82, 0.10, 0.14], rough: 0.12, hex: "#d11924" },
    { id: 5, label: "Racing Emerald",   rgb: [0.08, 0.38, 0.23], rough: 0.15, hex: "#14613b" },
    { id: 6, label: "Obsidian Matte",   rgb: [0.10, 0.11, 0.14], rough: 0.34, hex: "#1a1c24" },
    { id: 7, label: "Champagne Gold",   rgb: [0.78, 0.65, 0.42], rough: 0.16, hex: "#c7a66b" },
]);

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

out vec3  vWorldPos;
out vec3  vWorldNormal;
out vec4  vColorRoughness;
out float vFamily;

void main()
{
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
uniform vec3  uPrevPaintColor;
uniform float uPrevPaintRoughness;
uniform vec3  uNewPaintColor;
uniform float uNewPaintRoughness;
uniform vec3  uPaintWaveOrigin;
uniform float uPaintWaveRadius;
uniform float uPaintWaveActive;
uniform float uScanlineActive;
uniform float uScanlinePosX;
uniform float uWheelHighlightMask; // Bitmask (1,2,4,8) or float flag >0.5 for TPMS wheel glow
uniform float uTimeSec;

out vec4 oFragColor;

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
    if (uPassKind == 1)
    {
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

        if (uFloorMode == 9 || uFloorMode == 10)
        {
            // Mode 9 = Sensors & Parktronic Ultrasonic Concentric Radar; Mode 10 = Top-Down TPMS Thermal Stage
            vec3 col = mix(vec3(0.025, 0.028, 0.036), vec3(0.055, 0.062, 0.078), exp(-radial * 0.22));
            col *= (1.0 - shadow * 0.85);
            float dist = length(p * vec2(0.76, 1.0));
            for (int rIdx = 1; rIdx <= 4; rIdx++)
            {
                float rr = 2.0 + float(rIdx) * 0.72;
                float ringMask = 1.0 - smoothstep(0.012, 0.045, abs(dist - rr));
                vec3 rCol = (uFloorMode == 9 && rIdx == 1) ? vec3(1.0, 0.34, 0.20) : uAccentRgb;
                col += rCol * ringMask * (0.55 - float(rIdx) * 0.09);
            }
            if (uFloorMode == 10)
            {
                for (int i = 0; i < 4; i++)
                {
                    float wr = abs(length(p - mounts[i]) - 0.60);
                    float wGlow = (1.0 - smoothstep(0.01, 0.06, wr)) * 0.75;
                    col += vec3(1.0, 0.56, 0.16) * wGlow;
                }
            }
            float edgeFade = exp(-radial * 0.12);
            oFragColor = vec4(mix(vec3(0.022, 0.025, 0.032), col, edgeFade), 1.0);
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
            // Surround camera proving-ground lane
            float absLat = abs(p.y);
            if (absLat < 4.6)
            {
                baseFloor = vec3(0.072, 0.080, 0.096);
                float laneEdge = smoothstep(4.30, 4.42, absLat) * (1.0 - smoothstep(4.48, 4.58, absLat));
                baseFloor = mix(baseFloor, vec3(0.84, 0.88, 0.94), laneEdge * 0.75);
            }
        }

        baseFloor *= (1.0 - shadow * 0.78);
        vec4 pool = evaluateHeadlampGroundPool(p);
        baseFloor += pool.rgb * ((uFloorMode == 2) ? 0.95 : 0.42);

        float ring = (1.0 - smoothstep(0.015, 0.06, abs(length(p * vec2(0.56, 0.92)) - 2.75))) * 0.22;
        baseFloor += uAccentRgb * ring;

        float distFade = exp(-radial * 0.14);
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
    float paintWaveEdge = 0.0;

    if (fam == 6)
    {
        // Metallic Clearcoat + Drag-and-Drop Expanding Circle Paint Transition Wave!
        if (uPaintOverride.r >= 0.0)
        {
            albedo = uPaintOverride;
            rough  = 0.13;
        }
        else if (uPaintWaveActive > 0.5)
        {
            float wDist = length(vWorldPos - uPaintWaveOrigin);
            float wMask = smoothstep(uPaintWaveRadius - 0.14, uPaintWaveRadius + 0.04, wDist);
            albedo = mix(uNewPaintColor, uPrevPaintColor, wMask);
            rough  = mix(uNewPaintRoughness, uPrevPaintRoughness, wMask);
            paintWaveEdge = exp(-pow((wDist - uPaintWaveRadius) / 0.095, 2.0));
        }
        else
        {
            albedo = uNewPaintColor;
            rough  = uNewPaintRoughness;
        }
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

    vec3 envSky = mix(vec3(0.07, 0.09, 0.14), vec3(0.28, 0.35, 0.48), clamp(N.z * 0.5 + 0.5, 0.0, 1.0));
    vec3 lit = albedo * (envSky * 0.95 + vec3(1.00, 0.98, 0.95) * ndlKey * 0.88 + uAccentRgb * ndlRim * 0.34 + vec3(0.55, 0.66, 0.84) * ndlTop * 0.25)
             + vec3(0.94, 0.97, 1.00) * (spec1 + softboxBand * 0.82)
             + mix(vec3(0.80, 0.90, 1.00), uAccentRgb, 0.35) * (spec2 + fresnel * 0.65);

    if (paintWaveEdge > 0.01)
    {
        vec3 waveGlow = mix(uNewPaintColor * 1.45 + vec3(0.35), vec3(1.0), 0.38);
        lit += waveGlow * paintWaveEdge * 1.65;
    }

    if (uWheelHighlightMask > 0.5 && (fam == 8 || fam == 10 || fam == 12))
    {
        float pulse = 0.65 + 0.35 * sin(uTimeSec * 5.2);
        lit += vec3(1.00, 0.54, 0.14) * (0.42 + fresnel * 0.95) * pulse;
    }

    // Tone-map highlights smoothly so metallic reflections stay silky
    lit = lit / (vec3(1.0) + lit * 0.24);

    if (uScanlineActive > 0.5 && (fam == 6 || fam == 7 || fam == 9))
    {
        float scanBand = exp(-pow((vWorldPos.x - uScanlinePosX) / 0.085, 2.0));
        float gridX = 1.0 - smoothstep(0.0, 0.025, abs(fract(vWorldPos.x * 4.0) - 0.5));
        float gridY = 1.0 - smoothstep(0.0, 0.025, abs(fract(vWorldPos.y * 4.0) - 0.5));
        float wireGrid = max(gridX, gridY);
        if (vWorldPos.x < uScanlinePosX)
        {
            float xrayA = clamp(0.18 + fresnel * 0.55 + wireGrid * 0.28, 0.12, 0.78);
            vec3 scanTint = mix(lit * 0.45, vec3(0.18, 0.78, 1.00), 0.52 + wireGrid * 0.35);
            scanTint += vec3(0.32, 0.92, 1.00) * scanBand * 1.65;
            oFragColor = vec4(scanTint * xrayA, xrayA);
            return;
        }
        lit += vec3(0.28, 0.90, 1.00) * scanBand * 1.50;
    }

    if (uMeshAlpha < 0.999)
    {
        // X-Ray translucent ControlVehicle shell for Cabin Seating & Climate views
        float shellAlpha = clamp(uMeshAlpha + fresnel * 0.48, 0.08, 0.82);
        vec3 xrayRgb = mix(lit, uAccentRgb * 0.85 + vec3(0.35), fresnel * 0.55);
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

    return {
        seatCushion:  new Float32Array(cushion),
        seatBackrest: new Float32Array(backrest),
        cabinDeck:    new Float32Array(cabinDeck),
        bonusOrb:     new Float32Array(orbVerts),
        floorQuad:    new Float32Array(floorVerts),
        unitColumn:   new Float32Array(unitColumn),
        emissiveBar:  new Float32Array(emissiveBar),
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

        const props = buildSculptedSeatMeshes();
        this.meshes = {
            bodySolid:    uploadStudioMesh(gl, new Float32Array(bodySolidVerts)),
            bodyCanopy:   uploadStudioMesh(gl, new Float32Array(bodyCanopyVerts)),
            wheelLeft:    uploadStudioMesh(gl, buildWheelVerts(false)),
            wheelRight:   uploadStudioMesh(gl, buildWheelVerts(true)),
            seatCushion:  uploadStudioMesh(gl, props.seatCushion),
            seatBackrest: uploadStudioMesh(gl, props.seatBackrest),
            cabinDeck:    uploadStudioMesh(gl, props.cabinDeck),
            bonusOrb:     uploadStudioMesh(gl, props.bonusOrb),
            floorQuad:    uploadStudioMesh(gl, props.floorQuad),
            unitColumn:   uploadStudioMesh(gl, props.unitColumn),
            emissiveBar:  uploadStudioMesh(gl, props.emissiveBar),
        };

        this.ready = true;
    }

    static requiresStudioViewport(config)
    {
        if (config.osLifecycleMode === "screensaver") return true;
        const page = config.activePage;
        if (page === HmiPageId.AppLauncherHome && !config.launcherAllAppsOpen) return true;
        return (
            page === HmiPageId.VehicleCustomizerApp ||
            page === HmiPageId.VehicleDynamics ||
            page === HmiPageId.CabinClimate ||
            page === HmiPageId.CameraTelemetry ||
            page === HmiPageId.ArcadeRacerApp ||
            page === HmiPageId.VehicleSensorsApp ||
            page === HmiPageId.TyreDiagnosticsApp
        );
    }

    projectViewportDropToVehicle3D(vpNormU, vpNormV)
    {
        if (!this.lastEye || !this.lastTarget) return [0.35, 0.45, 0.92];
        const eye = this.lastEye;
        const tgt = this.lastTarget;
        const fwd = normalize3([tgt[0] - eye[0], tgt[1] - eye[1], tgt[2] - eye[2]]);
        const right = normalize3(cross3(fwd, [0, 0, 1]));
        const up = cross3(right, fwd);
        const halfH = Math.tan((this.lastFovRad ?? 0.45) * 0.5);
        const halfW = halfH * (this.lastAspect ?? 1.77);
        const ndcX = (vpNormU * 2.0) - 1.0;
        const ndcY = 1.0 - (vpNormV * 2.0);
        const dir = normalize3([
            fwd[0] + right[0] * ndcX * halfW + up[0] * ndcY * halfH,
            fwd[1] + right[1] * ndcX * halfW + up[1] * ndcY * halfH,
            fwd[2] + right[2] * ndcX * halfW + up[2] * ndcY * halfH,
        ]);

        // Ray-AABB intersection against ControlVehicle body envelope
        const bMin = [-2.42, -1.08, 0.25 + this.bodyRideZ];
        const bMax = [ 2.42,  1.08, 1.44 + this.bodyRideZ];
        let tNear = -1e9;
        let tFar  =  1e9;
        for (let k = 0; k < 3; k++)
        {
            const invD = Math.abs(dir[k]) > 1e-6 ? (1.0 / dir[k]) : 1e6;
            let t0 = (bMin[k] - eye[k]) * invD;
            let t1 = (bMax[k] - eye[k]) * invD;
            if (t0 > t1) { const tmp = t0; t0 = t1; t1 = tmp; }
            tNear = Math.max(tNear, t0);
            tFar  = Math.min(tFar, t1);
        }
        if (tNear <= tFar && tFar > 0.1)
        {
            const tHit = tNear > 0.1 ? tNear : tFar;
            return [
                Math.max(-2.35, Math.min(2.35, eye[0] + dir[0] * tHit)),
                Math.max(-1.05, Math.min(1.05, eye[1] + dir[1] * tHit)),
                Math.max(0.28,  Math.min(1.42, eye[2] + dir[2] * tHit)),
            ];
        }
        // Fallback: intersect Z = 0.85 plane
        const tZ = Math.abs(dir[2]) > 1e-4 ? (0.85 - eye[2]) / dir[2] : this.camDist;
        return [
            Math.max(-2.2, Math.min(2.2, eye[0] + dir[0] * tZ)),
            Math.max(-1.0, Math.min(1.0, eye[1] + dir[1] * tZ)),
            0.88,
        ];
    }

    drawVehicleInstance(
        uModelLoc, uPaintLoc, uAlphaLoc,
        pos, yawRad, rollRad, bodyLiftZ, wheelSpin, paintOverride, xrayShell,
        pitchRad = 0.0, frontSteerRad = 0.0, showSuspensionStruts = false,
        rearSteerRad = 0.0, highlightWheelIndex = -1, uWheelHighlightLoc = null)
    {
        const gl = this.gl;
        const wheelGroundBase = mat4Multiply(mat4Translate(pos[0], pos[1], pos[2]), mat4RotateZ(yawRad));

        // 4 Sculpted 3D Wheels (ControlVehicleRim + ControlVehicleTyre) stay planted on road Z = 0!
        gl.uniform3fv(uPaintLoc, [-1, -1, -1]);
        gl.uniform1f(uAlphaLoc, 1.0);
        for (let wi = 0; wi < StudioAxleMounts.length; wi++)
        {
            const axle = StudioAxleMounts[wi];
            if (uWheelHighlightLoc)
                gl.uniform1f(uWheelHighlightLoc, (highlightWheelIndex === wi) ? 1.0 : 0.0);
            let wm = mat4Multiply(wheelGroundBase, mat4Translate(axle.mount[0], axle.mount[1], axle.mount[2]));
            if (axle.front && Math.abs(frontSteerRad) > 1e-4)
                wm = mat4Multiply(wm, mat4RotateZ(frontSteerRad));
            else if (!axle.front && Math.abs(rearSteerRad) > 1e-4)
                wm = mat4Multiply(wm, mat4RotateZ(rearSteerRad));
            wm = mat4Multiply(wm, mat4RotateY(wheelSpin));
            gl.uniformMatrix4fv(uModelLoc, false, wm);
            const wMesh = axle.mirror ? this.meshes.wheelRight : this.meshes.wheelLeft;
            gl.bindVertexArray(wMesh.vao);
            gl.drawArrays(gl.TRIANGLES, 0, wMesh.vertexCount);
        }
        if (uWheelHighlightLoc) gl.uniform1f(uWheelHighlightLoc, 0.0);

        // Optional 3D Telescoping Pneumatic Air-Spring Struts + Live Sill Clearance Laser Datum
        if (showSuspensionStruts)
        {
            for (const axle of StudioAxleMounts)
            {
                const signY  = axle.mirror ? -1.0 : 1.0;
                const hubZ   = axle.mount[2];
                const topZ   = Math.max(hubZ + 0.16, 0.94 + bodyLiftZ + (axle.front ? -pitchRad : pitchRad) * 1.7);
                const spanZ  = Math.max(0.12, topZ - hubZ);
                const midZ   = 0.5 * (hubZ + topZ);
                const strutY = axle.mount[1] - signY * 0.18;

                // Lower titanium damper housing
                let lowM = mat4Multiply(wheelGroundBase, mat4Translate(axle.mount[0], strutY, hubZ + spanZ * 0.25));
                lowM     = mat4Multiply(lowM, mat4Scale(0.11, 0.11, spanZ * 0.52));
                gl.uniform3fv(uPaintLoc, [0.72, 0.76, 0.84]);
                gl.uniformMatrix4fv(uModelLoc, false, lowM);
                gl.bindVertexArray(this.meshes.unitColumn.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitColumn.vertexCount);

                // Glowing pneumatic air spring sleeve (compresses/extends dynamically with bodyLiftZ!)
                let airM = mat4Multiply(wheelGroundBase, mat4Translate(axle.mount[0], strutY, midZ + spanZ * 0.16));
                airM     = mat4Multiply(airM, mat4Scale(0.16, 0.16, spanZ * 0.44));
                gl.uniformMatrix4fv(uModelLoc, false, airM);
                gl.bindVertexArray(this.meshes.emissiveBar.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.emissiveBar.vertexCount);
            }

            // Live glowing sill-height laser bar vs fixed ground reference bar on camera-facing flank
            for (const sideY of [1.30, -1.30])
            {
                // Fixed 0-mm baseline datum bar on floor (Z = 0.02 m)
                let refM = mat4Multiply(wheelGroundBase, mat4Translate(0.03, sideY, 0.02));
                refM     = mat4Multiply(refM, mat4Scale(2.35, 0.03, 0.02));
                gl.uniform3fv(uPaintLoc, [0.55, 0.60, 0.68]);
                gl.uniformMatrix4fv(uModelLoc, false, refM);
                gl.bindVertexArray(this.meshes.unitColumn.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.unitColumn.vertexCount);

                // Moving rocker-sill clearance laser bar (rises & drops with bodyLiftZ!)
                const sillZ = Math.max(0.08, 0.31 + bodyLiftZ);
                let sillM = mat4Multiply(wheelGroundBase, mat4Translate(0.03, sideY, sillZ));
                sillM     = mat4Multiply(sillM, mat4Scale(2.35, 0.035, 0.025));
                gl.uniformMatrix4fv(uModelLoc, false, sillM);
                gl.bindVertexArray(this.meshes.emissiveBar.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.emissiveBar.vertexCount);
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

        if (xrayShell)
        {
            gl.enable(gl.BLEND);
            gl.blendFuncSeparate(gl.ONE, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
            gl.depthMask(false);
            gl.enable(gl.CULL_FACE);
            gl.cullFace(gl.BACK);

            gl.uniform1f(uAlphaLoc, 0.20);
            gl.bindVertexArray(this.meshes.bodySolid.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.bodySolid.vertexCount);

            gl.uniform1f(uAlphaLoc, 0.14);
            gl.bindVertexArray(this.meshes.bodyCanopy.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.bodyCanopy.vertexCount);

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

        const userYaw   = config.vehicleStudioYawRad ?? 0.0;
        const userPitch = config.vehicleStudioPitchRad ?? 0.0;

        if (config.osLifecycleMode === "screensaver")
        {
            floorMode      = 1; // Transparent dark OLED ambient slow-orbit silhouette
            goalYaw        = ((reading.elapsedSeconds ?? 0.0) * 0.14) % (Math.PI * 2.0);
            goalPitch      = 1.24;
            goalDist       = 8.85;
            goalTarget     = [0.0, 0.0, 0.55];
            fovDeg         = 24.0;
            viewportAspect = 1280.0 / 640.0;
        }
        else if (page === HmiPageId.AppLauncherHome)
        {
            floorMode      = 1; // Transparent alpha-composited Android Home centerpiece
            const hp       = config.homePageIndex ?? 0;
            goalYaw        = (hp === 2 ? 0.76 : 0.58) + userYaw;
            goalPitch      = Math.max(0.05, Math.min(0.68, (hp === 2 ? 0.22 : 0.18) + userPitch));
            goalDist       = (hp === 2) ? 8.35 : 8.65;
            goalTarget     = [0.06, 0.0, 0.74];
            fovDeg         = 25.0;
            viewportAspect = (hp === 2) ? (620.0 / 340.0) : (1060.0 / 424.0);
        }
        else if (page === HmiPageId.VehicleCustomizerApp)
        {
            const sec      = config.customizerSection ?? 0;
            viewportAspect = 952.0 / 304.0;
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
                floorMode  = 3; // Air Suspension low side-quarter profile showing wheel-arch travel & 3D air struts!
                goalYaw    = 1.38 + userYaw;
                goalPitch  = Math.max(0.03, Math.min(0.58, 0.09 + userPitch));
                goalDist   = 7.95;
                goalTarget = [0.04, 0.0, 0.78];
                fovDeg     = 21.0;
            }
            else if (sec === 2)
            {
                floorMode  = 6; // Cabin Seating X-Ray Cutaway
                xrayCabin  = true;
                goalYaw    = 1.18 + userYaw;
                goalPitch  = Math.max(0.10, Math.min(0.85, 0.31 + userPitch));
                goalDist   = 7.45;
                goalTarget = [-0.08, 0.0, 0.82];
                fovDeg     = 22.5;
            }
            else
            {
                floorMode      = 2; // Paint & Material Drag-and-Drop Studio
                viewportAspect = 952.0 / 336.0;
                goalYaw        = 0.62 + userYaw;
                goalPitch      = Math.max(0.06, Math.min(0.82, 0.25 + userPitch));
                goalDist       = 8.20;
                goalTarget     = [0.08, 0.0, 0.76];
                fovDeg         = 22.0;
            }
        }
        else if (page === HmiPageId.VehicleSensorsApp)
        {
            floorMode      = 9; // Sensors, Doors, Parktronic & X-Ray Scanline Cutaway
            goalYaw        = (config.sensorXrayActive ? 0.85 : 0.72) + userYaw;
            goalPitch      = Math.max(0.12, Math.min(1.42, (config.sensorOverheadMode ? 1.32 : 0.42) + userPitch));
            goalDist       = 8.35;
            goalTarget     = [0.0, 0.0, 0.68];
            fovDeg         = 24.0;
            viewportAspect = 836.0 / 436.0;
        }
        else if (page === HmiPageId.TyreDiagnosticsApp)
        {
            floorMode      = 10; // Top-down / elevated TPMS 4-Wheel Diagnostic Stage
            goalYaw        = Math.PI * 0.5 + userYaw;
            goalPitch      = Math.max(0.25, Math.min(1.46, 1.38 + userPitch));
            goalDist       = 8.10;
            goalTarget     = [0.0, 0.0, 0.60];
            fovDeg         = 25.0;
            viewportAspect = 640.0 / 440.0;
        }
        else if (page === HmiPageId.VehicleDynamics)
        {
            floorMode      = 1; // Seamless transparent isometric stage over topographic dark contour backdrop
            xrayCabin      = true;
            goalYaw        = 0.74 + userYaw;
            goalPitch      = Math.max(0.16, Math.min(1.38, 0.44 + userPitch));
            goalDist       = 8.35;
            goalTarget     = [0.02, 0.0, 0.68];
            fovDeg         = 24.0;
            viewportAspect = 820.0 / 430.0;
        }
        else if (page === HmiPageId.CabinClimate)
        {
            floorMode      = 6;
            xrayCabin      = true;
            goalYaw        = 1.32 + userYaw;
            goalPitch      = 0.42;
            goalDist       = 7.40;
            goalTarget     = [-0.02, 0.0, 0.88];
            fovDeg         = 22.5;
            viewportAspect = 600.0 / 332.0;
        }
        else if (page === HmiPageId.CameraTelemetry)
        {
            floorMode      = 1; // Seamless matte-obsidian alpha-composited stage inside orbital radar rings
            viewportAspect = 760.0 / 500.0;
            const src = config.cameraSource ?? 2;
            if (src === 0)      { goalYaw = 0.42 + userYaw;           goalPitch = Math.max(0.12, Math.min(1.42, 0.30 + userPitch)); goalDist = 8.1; goalTarget = [0.35, 0.0, 0.72]; }
            else if (src === 1) { goalYaw = Math.PI - 0.42 + userYaw; goalPitch = Math.max(0.12, Math.min(1.42, 0.28 + userPitch)); goalDist = 8.1; goalTarget = [-0.30, 0.0, 0.72]; }
            else                { goalYaw = Math.PI * 0.5 + userYaw;  goalPitch = Math.max(0.45, Math.min(1.52, 1.48 + userPitch)); goalDist = 8.6; goalTarget = [0.0, 0.0, 0.56]; }
            fovDeg = 24.0;
        }
        else if (page === HmiPageId.ArcadeRacerApp)
        {
            const gameMode = config.arcadeSelectedGame ?? 0;
            floorMode      = (gameMode === 1) ? 7 : ((gameMode === 2) ? 8 : 5);
            fovDeg         = (gameMode === 0) ? 38.0 : 34.0;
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

        gl.uniform1i(uFloorLoc, floorMode);
        gl.uniform1i(uHeadLoc, config.headlampMode ?? 2);
        gl.uniform1i(uAmberLoc, config.daytimeSignatureAmber ? 1 : 0);
        gl.uniform1i(uCarpetLoc, config.welcomeLightCarpetActive ? 1 : 0);
        gl.uniform3fv(uAccentLoc, accentRgb);
        gl.uniform2f(uPlayerPosLoc, 0.0, 0.0);
        gl.uniform1i(uTargetZoneLoc, config.arcadeDriftTargetZone ?? 0);

        const prevPaint = VehiclePaintPresets[config.prevPaintPresetIndex ?? 0] ?? VehiclePaintPresets[0];
        const newPaint  = VehiclePaintPresets[config.vehiclePaintPresetIndex ?? 0] ?? VehiclePaintPresets[0];
        gl.uniform3fv(gl.getUniformLocation(this.prog, "uPrevPaintColor"), prevPaint.rgb);
        gl.uniform1f(gl.getUniformLocation(this.prog, "uPrevPaintRoughness"), prevPaint.rough);
        gl.uniform3fv(gl.getUniformLocation(this.prog, "uNewPaintColor"), newPaint.rgb);
        gl.uniform1f(gl.getUniformLocation(this.prog, "uNewPaintRoughness"), newPaint.rough);
        gl.uniform3fv(gl.getUniformLocation(this.prog, "uPaintWaveOrigin"), config.paintWaveOrigin ?? [0.2, 0.4, 0.85]);
        gl.uniform1f(gl.getUniformLocation(this.prog, "uPaintWaveRadius"), config.paintWaveRadius ?? 6.5);
        gl.uniform1f(gl.getUniformLocation(this.prog, "uPaintWaveActive"), config.paintWaveActive ? 1.0 : 0.0);
        gl.uniform1f(gl.getUniformLocation(this.prog, "uScanlineActive"), config.sensorXrayActive ? 1.0 : 0.0);
        gl.uniform1f(gl.getUniformLocation(this.prog, "uScanlinePosX"), config.sensorScanlineX ?? 0.0);
        const uWheelHighlightLoc = gl.getUniformLocation(this.prog, "uWheelHighlightMask");
        gl.uniform1f(uWheelHighlightLoc, 0.0);
        gl.uniform1f(gl.getUniformLocation(this.prog, "uTimeSec"), reading.elapsedSeconds ?? 0.0);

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
                null, false, boostActive ? -0.022 : 0.0, playerYaw * 0.85, false);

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
                null, false, -0.015, -0.52, false);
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
                null, false, 0.0, steer, false);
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

            this.lastEye     = [...eye];
            this.lastTarget  = [...this.camTarget];
            this.lastFovRad  = fovDeg * Math.PI / 180.0;
            this.lastAspect  = viewportAspect;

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
            const showStruts     = (floorMode === 3);
            const frontSteerRad  = (config.studioFrontSteerDegrees ?? 0.0) * (Math.PI / 180.0);
            const rearSteerRad   = (config.studioRearSteerDegrees ?? 0.0) * (Math.PI / 180.0);
            const highlightWheel = (floorMode === 10) ? (config.selectedTyreIndex ?? 0) : -1;
            this.drawVehicleInstance(
                uModelLoc, uPaintLoc, uAlphaLoc,
                [0.0, 0.0, 0.0], 0.0, 0.0, this.bodyRideZ, this.wheelSpinRad,
                null, xrayCabin, bodyPitch, frontSteerRad, showStruts,
                rearSteerRad, highlightWheel, uWheelHighlightLoc);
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
