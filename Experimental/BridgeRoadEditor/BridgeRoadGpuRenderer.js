/*============================================================================================================================================
                                                BRIDGEROADGPURENDERER.JS
============================================================================================================================================*/
// WebGPU + WebGL2 Fallback PBR Civil Renderer with Analytic fwidth() Road Markings, True-Quad Wireframe Overlay, & Spline Gizmos.

import { clampScalar, vec3Sub, vec3Normalize, vec3Cross, vec3Dot } from "./SplineAlignmentMath.js";

const WgslShaderSource = /* wgsl */ `
struct SceneUniforms {
    viewProj     : mat4x4<f32>,
    invViewProj  : mat4x4<f32>,
    camPosTime   : vec4<f32>, // xyz = camPos, w = timeSec
    sunDirMode   : vec4<f32>, // xyz = sunDir, w = renderMode (0=Lit, 1=QuadWire, 2=UVCheck, 3=SeamAudit)
    skyHorizon   : vec4<f32>, // rgb = skyHorizon, w = exposure
    skyZenith    : vec4<f32>, // rgb = skyZenith, w = sunIntensity
};

@group(0) @binding(0) var<uniform> u : SceneUniforms;

struct VertIn {
    @location(0) pos      : vec3<f32>,
    @location(1) normal   : vec3<f32>,
    @location(2) uv       : vec2<f32>,
    @location(3) quadUv   : vec2<f32>,
    @location(4) matId    : f32,
    @location(5) color    : vec3<f32>,
    @location(6) mark4    : vec4<f32>,
    @location(7) extra2   : vec2<f32>,
};

struct VertOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos : vec3<f32>,
    @location(1) normal   : vec3<f32>,
    @location(2) uv       : vec2<f32>,
    @location(3) quadUv   : vec2<f32>,
    @location(4) matId    : f32,
    @location(5) color    : vec3<f32>,
    @location(6) mark4    : vec4<f32>,
    @location(7) extra2   : vec2<f32>,
};

@vertex
fn vsMain(in : VertIn) -> VertOut {
    var out : VertOut;
    out.clipPos = u.viewProj * vec4<f32>(in.pos, 1.0);
    out.worldPos = in.pos;
    out.normal = in.normal;
    out.uv = in.uv;
    out.quadUv = in.quadUv;
    out.matId = in.matId;
    out.color = in.color;
    out.mark4 = in.mark4;
    out.extra2 = in.extra2;
    return out;
}

fn hash21(p : vec2<f32>) -> f32 {
    var p3 = fract(vec3<f32>(p.x, p.y, p.x) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

fn valueNoise(p : vec2<f32>) -> f32 {
    let i = floor(p);
    let f = fract(p);
    let u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i + vec2<f32>(0.0, 0.0)), hash21(i + vec2<f32>(1.0, 0.0)), u.x),
        mix(hash21(i + vec2<f32>(0.0, 1.0)), hash21(i + vec2<f32>(1.0, 1.0)), u.x),
        u.y
    );
}

fn aaMask(dist : f32, halfWidth : f32, fw : f32) -> f32 {
    let w = max(fw, 0.008);
    return 1.0 - smoothstep(halfWidth - w, halfWidth + w, abs(dist));
}

fn evalArrowMask(lu : f32, ls : f32, kind : i32, fwU : f32, fwS : f32) -> f32 {
    var m = 0.0;
    // Straight arrow (kind 1, 4, 5)
    if (kind == 1 || kind == 4 || kind == 5) {
        let stem = aaMask(lu, 0.11, fwU) * select(0.0, 1.0, ls > -1.45 && ls < 0.65);
        let headT = clamp((1.65 - ls) / 1.15, 0.0, 1.0);
        let head = select(0.0, 1.0, ls >= 0.50 && ls <= 1.65 && abs(lu) < headT * 0.48);
        m = max(m, max(stem, head));
    }
    // Left-turn branch toward -lu (kind 2, 4)
    if (kind == 2 || kind == 4) {
        let stemL = aaMask(lu - 0.18, 0.10, fwU) * select(0.0, 1.0, ls > -1.45 && ls < 0.35);
        let armL = aaMask(ls - 0.25, 0.11, fwS) * select(0.0, 1.0, lu > -0.68 && lu < 0.26);
        let headLT = clamp((lu + 1.25) / 0.60, 0.0, 1.0);
        let headL = select(0.0, 1.0, lu >= -1.25 && lu <= -0.62 && abs(ls - 0.25) < headLT * 0.40);
        m = max(m, max(stemL, max(armL, headL)));
    }
    // Right-turn branch toward +lu (kind 3, 5)
    if (kind == 3 || kind == 5) {
        let stemR = aaMask(lu + 0.18, 0.10, fwU) * select(0.0, 1.0, ls > -1.45 && ls < 0.35);
        let armR = aaMask(ls - 0.25, 0.11, fwS) * select(0.0, 1.0, lu > -0.26 && lu < 0.68);
        let headRT = clamp((1.25 - lu) / 0.60, 0.0, 1.0);
        let headR = select(0.0, 1.0, lu >= 0.62 && lu <= 1.25 && abs(ls - 0.25) < headRT * 0.40);
        m = max(m, max(stemR, max(armR, headR)));
    }
    return m;
}

fn evalRoadMarkings(sM : f32, latM : f32, halfW : f32, mark4 : vec4<f32>, isJunction : bool, fwU : f32, fwS : f32) -> vec4<f32> {
    // Returns rgb + alpha of painted road marking (derivatives precomputed in uniform control flow)
    let centerCode  = i32(round(mark4.x));
    let lanes       = max(1.0, round(mark4.y));
    let appDist     = mark4.z;
    let flags       = i32(round(mark4.w));

    let edgeCode    = flags & 7;
    let crossCode   = (flags >> 3) & 7;
    let specialCode = (flags >> 6) & 7;
    let arrowCode   = (flags >> 9) & 7;
    let periodicBit = (flags >> 12) & 1;
    let juncCode    = (flags >> 13) & 3;

    var paintCol = vec3<f32>(0.0);
    var paintAlpha = 0.0;

    let whitePaint  = vec3<f32>(0.92, 0.92, 0.90);
    let yellowPaint = vec3<f32>(0.95, 0.73, 0.14);
    let rumbleDark  = vec3<f32>(0.06, 0.065, 0.072);

    if (isJunction) {
        let jRadius = max(4.5, halfW * 1.15);
        let rDist = length(vec2<f32>(sM, latM));
        if (juncCode == 2) {
            // Yellow Crosshatch "DO NOT BLOCK" Keep-Clear Box Grid
            let inBox = max(abs(sM), abs(latM)) < jRadius;
            let onBorder = abs(max(abs(sM), abs(latM)) - jRadius) < 0.14;
            if (inBox) {
                let d1 = aaMask(fract((sM + latM) * 0.42) - 0.5, 0.065, max(fwU, fwS) * 0.45);
                let d2 = aaMask(fract((sM - latM) * 0.42) - 0.5, 0.065, max(fwU, fwS) * 0.45);
                let aBox = max(d1, d2) * 0.88;
                if (aBox > paintAlpha) { paintCol = yellowPaint; paintAlpha = aBox; }
            }
            if (onBorder) {
                paintCol = yellowPaint;
                paintAlpha = max(paintAlpha, 0.92);
            }
        } else if (juncCode == 1) {
            // Dashed White Turning Guide Ring + Yellow Center Hub Ring
            let ringR = jRadius * 0.62;
            let ang = atan2(latM, sM);
            let ringDash = select(0.0, 1.0, fract(ang * 2.546) < 0.52);
            let aRing = aaMask(rDist - ringR, 0.075, max(fwU, fwS)) * ringDash * 0.85;
            if (aRing > paintAlpha) { paintCol = whitePaint; paintAlpha = aRing; }
            let aHub = aaMask(rDist - 1.25, 0.065, max(fwU, fwS)) * 0.80;
            if (aHub > paintAlpha) { paintCol = yellowPaint; paintAlpha = aHub; }
        }
        return vec4<f32>(paintCol, clamp(paintAlpha, 0.0, 1.0));
    }

    let suppressApproach = smoothstep(3.6, 4.4, appDist);
    let laneW = (halfW * 2.0) / lanes;
    let outerLaneEdge = halfW - min(1.85, laneW * 0.68);
    let innerFastCenter = select(halfW * 0.5, laneW * 0.5, lanes >= 4.0);

    // 1) Special Dedicated Corridor Surfaces & Stencils
    if (specialCode == 1 && latM > outerLaneEdge && latM < halfW - 0.15) {
        paintCol = vec3<f32>(0.09, 0.46, 0.26);
        paintAlpha = 0.82;
        // White buffer line + periodic bike lane diamond symbol
        let buf = aaMask(latM - outerLaneEdge, 0.06, fwU);
        if (buf > 0.05) { paintCol = whitePaint; paintAlpha = max(paintAlpha, buf); }
        let bikeS = (fract(sM / 18.0) - 0.5) * 18.0;
        let bikeU = latM - 0.5 * (outerLaneEdge + halfW - 0.15);
        let dDiamond = abs(bikeU) * 1.4 + abs(bikeS) * 0.55;
        if (dDiamond < 0.65 && dDiamond > 0.48) { paintCol = whitePaint; paintAlpha = 0.95; }
    } else if (specialCode == 2 && latM > outerLaneEdge && latM < halfW - 0.15) {
        paintCol = vec3<f32>(0.58, 0.13, 0.12);
        paintAlpha = 0.82;
        let buf = aaMask(latM - outerLaneEdge, 0.065, fwU);
        if (buf > 0.05) { paintCol = whitePaint; paintAlpha = max(paintAlpha, buf); }
        // Periodic white "BUS" transverse block bar + diamond stencil every 20m
        let busS = (fract(sM / 20.0) - 0.5) * 20.0;
        let busU = latM - 0.5 * (outerLaneEdge + halfW - 0.15);
        if (abs(busS) < 0.85 && abs(busU) < 0.42 && (abs(busS) > 0.68 || abs(busU) > 0.28 || abs(busS) < 0.14)) {
            paintCol = whitePaint; paintAlpha = 0.94;
        }
    } else if (specialCode == 3 && abs(latM) > halfW - 1.45) {
        // Gore / Shoulder Diagonal Chevrons
        let diag = fract((sM + abs(latM) * 1.45) * 0.55);
        if (diag < 0.38) {
            paintCol = whitePaint;
            paintAlpha = max(paintAlpha, 0.86);
        }
    } else if (specialCode == 4 && lanes >= 4.0) {
        // HOV Express Lane (inner right fast lane + double-white divider + periodic white HOV diamond)
        let hovCenter = innerFastCenter;
        let hovEdge = laneW;
        let dblBuf = max(aaMask(latM - (hovEdge - 0.08), 0.045, fwU), aaMask(latM - (hovEdge + 0.08), 0.045, fwU));
        if (dblBuf > paintAlpha) { paintCol = whitePaint; paintAlpha = dblBuf; }
        let hs = (fract(sM / 22.0) - 0.5) * 22.0;
        let hu = latM - hovCenter;
        let dHov = abs(hu) * 1.65 + abs(hs) * 0.52;
        if (dHov < 0.82 && dHov > 0.60) {
            paintCol = whitePaint; paintAlpha = max(paintAlpha, 0.94);
        }
    } else if (specialCode == 5) {
        // Optical Speed Warning Bars (transverse bars near lane edges)
        let phase = fract(sM * 0.22);
        if (phase < 0.14 && abs(latM) > 0.35 && abs(latM) < halfW - 0.35) {
            let edgeOnly = select(0.0, 1.0, fract((abs(latM)) / laneW) < 0.22 || fract((abs(latM)) / laneW) > 0.78);
            if (edgeOnly > 0.5) { paintCol = whitePaint; paintAlpha = max(paintAlpha, 0.88); }
        }
    }

    // 2) Centerline Striping (9 civil styles)
    let dashOn = select(0.0, 1.0, fract(sM * 0.10) < 0.36);
    if (centerCode == 1) {
        let a = max(aaMask(latM + 0.12, 0.055, fwU), aaMask(latM - 0.12, 0.055, fwU)) * suppressApproach;
        if (a > paintAlpha) { paintCol = yellowPaint; paintAlpha = a; }
    } else if (centerCode == 2) {
        let a = aaMask(latM, 0.06, fwU) * dashOn * suppressApproach;
        if (a > paintAlpha) { paintCol = yellowPaint; paintAlpha = a; }
    } else if (centerCode == 3) {
        let a = aaMask(latM, 0.06, fwU) * dashOn * suppressApproach;
        if (a > paintAlpha) { paintCol = whitePaint; paintAlpha = a; }
    } else if (centerCode == 4) {
        let a = max(aaMask(latM + 0.12, 0.055, fwU), aaMask(latM - 0.12, 0.055, fwU) * dashOn) * suppressApproach;
        if (a > paintAlpha) { paintCol = yellowPaint; paintAlpha = a; }
    } else if (centerCode == 5) {
        let a = max(aaMask(latM + 0.12, 0.055, fwU) * dashOn, aaMask(latM - 0.12, 0.055, fwU)) * suppressApproach;
        if (a > paintAlpha) { paintCol = yellowPaint; paintAlpha = a; }
    } else if (centerCode == 6) {
        let a = aaMask(latM, 0.065, fwU) * suppressApproach;
        if (a > paintAlpha) { paintCol = yellowPaint; paintAlpha = a; }
    } else if (centerCode == 7) {
        // Two-Way Left-Turn Lane (TWLTL): outer solid yellow + inner dashed yellow at +/- 1.35m
        let outY = max(aaMask(latM + 1.40, 0.05, fwU), aaMask(latM - 1.40, 0.05, fwU));
        let inY  = max(aaMask(latM + 1.18, 0.05, fwU), aaMask(latM - 1.18, 0.05, fwU)) * dashOn;
        let a = max(outY, inY) * suppressApproach;
        if (a > paintAlpha) { paintCol = yellowPaint; paintAlpha = a; }
    } else if (centerCode == 8) {
        // Diagonal Yellow Hatched Median (+/- 0.85m wide)
        let border = max(aaMask(latM + 0.85, 0.055, fwU), aaMask(latM - 0.85, 0.055, fwU)) * suppressApproach;
        let inMed = select(0.0, 1.0, abs(latM) < 0.80) * suppressApproach;
        let hatch = aaMask(fract((sM + latM * 1.1) * 0.45) - 0.5, 0.10, fwS) * inMed;
        let a = max(border, hatch);
        if (a > paintAlpha) { paintCol = yellowPaint; paintAlpha = a; }
    }

    // 3) Intermediate Lane Dividers
    let iLanes = i32(lanes);
    let centerClear = select(0.45, 1.55, centerCode >= 7);
    for (var l = 1; l < iLanes; l = l + 1) {
        let uLine = -halfW + f32(l) * laneW;
        if (abs(uLine) > centerClear) {
            let a = aaMask(latM - uLine, 0.05, fwU) * dashOn * suppressApproach;
            if (a > paintAlpha) { paintCol = whitePaint; paintAlpha = a; }
        }
    }

    // 4) Edge Lines, Milled Rumble Strips, & Parallel Parking Bay Ticks
    let edgeOffset = halfW - 0.24;
    if (edgeCode == 1 || edgeCode == 2) {
        let a = max(aaMask(latM - edgeOffset, 0.06, fwU), aaMask(latM + edgeOffset, 0.06, fwU));
        if (a > paintAlpha) { paintCol = whitePaint; paintAlpha = a; }
        if (edgeCode == 2) {
            // Tactile milled rumble strip grooves just outside white edge line
            let inRumble = abs(abs(latM) - (edgeOffset + 0.14)) < 0.09;
            if (inRumble && fract(sM * 2.6) < 0.45) {
                paintCol = rumbleDark; paintAlpha = max(paintAlpha, 0.72);
            }
        }
    } else if (edgeCode == 3) {
        let aL = aaMask(latM + edgeOffset, 0.06, fwU);
        let aR = aaMask(latM - edgeOffset, 0.06, fwU);
        if (aL > paintAlpha) { paintCol = yellowPaint; paintAlpha = aL; }
        if (aR > paintAlpha) { paintCol = whitePaint; paintAlpha = aR; }
    } else if (edgeCode == 4) {
        let a = max(
            max(aaMask(latM - edgeOffset, 0.05, fwU), aaMask(latM - (edgeOffset - 0.16), 0.05, fwU)),
            max(aaMask(latM + edgeOffset, 0.05, fwU), aaMask(latM + (edgeOffset - 0.16), 0.05, fwU))
        );
        if (a > paintAlpha) { paintCol = whitePaint; paintAlpha = a; }
    } else if (edgeCode == 5) {
        // Parallel Parking Bay Stall T-ticks along outer 2.1m curb zone
        let bayLine = max(aaMask(latM - (halfW - 2.1), 0.05, fwU), aaMask(latM + (halfW - 2.1), 0.05, fwU)) * dashOn;
        let stallTick = aaMask(fract(sM / 6.0) - 0.5, 0.014, fwS * 0.18) * select(0.0, 1.0, abs(latM) > halfW - 2.1 && abs(latM) < halfW - 0.12);
        let a = max(bayLine, stallTick) * suppressApproach;
        if (a > paintAlpha) { paintCol = whitePaint; paintAlpha = a; }
    }

    // 5) Junction Approach Crosswalks, Stop Bars, Yield Shark Teeth & Ped Zig-Zags
    if (appDist < 15.0 && abs(latM) < halfW - 0.30) {
        if ((crossCode == 1 || crossCode == 2 || crossCode == 5) && appDist > 0.6 && appDist < 3.4) {
            let stripe = aaMask(fract(latM * 1.1) - 0.5, 0.24, fwU * 1.1);
            if (stripe > paintAlpha) { paintCol = whitePaint; paintAlpha = stripe; }
            if (crossCode == 2) {
                let rail = max(aaMask(appDist - 0.72, 0.12, fwS), aaMask(appDist - 3.28, 0.12, fwS));
                if (rail > paintAlpha) { paintCol = whitePaint; paintAlpha = rail; }
            }
        }
        if (crossCode == 5 && appDist > 4.8 && appDist < 14.5) {
            // Advance Pedestrian Zig-Zag Warning Stripes along outer edges
            let zig = (abs(fract(appDist * 0.45) - 0.5) * 2.0 - 0.5) * 0.38;
            let aZ = max(aaMask(abs(latM) - (halfW - 0.65 + zig), 0.055, fwU), 0.0);
            if (aZ > paintAlpha) { paintCol = whitePaint; paintAlpha = aZ; }
        }
        if (crossCode == 1 || crossCode == 2 || crossCode == 3 || crossCode == 5) {
            let stopM = aaMask(appDist - 4.4, 0.24, fwS);
            if (stopM > paintAlpha) { paintCol = whitePaint; paintAlpha = stopM; }
        }
        if (crossCode == 4 && appDist > 3.9 && appDist < 4.7) {
            let toothU = abs(fract(latM * 1.25) - 0.5) * 2.0;
            let toothH = (appDist - 3.9) / 0.8;
            if (toothU < toothH) { paintCol = whitePaint; paintAlpha = 0.92; }
        }
    }

    // 6) Directional Lane Arrows (at junction approach AND periodic along roadway)
    if (arrowCode > 0 && abs(latM) < halfW - 0.35 && abs(latM) > select(0.0, 1.45, centerCode >= 7)) {
        let laneLocal = fract((latM + halfW) / laneW) - 0.5;
        let lu = laneLocal * laneW;
        let isTwoWay = (centerCode != 3) && (centerCode != 0);
        let dirSign = select(1.0, select(-1.0, 1.0, latM >= 0.0), isTwoWay);
        let effKind = select(arrowCode, 1, arrowCode == 6);

        var showArrow = false;
        var ls = 0.0;
        if (appDist > 6.2 && appDist < 10.6) {
            showArrow = true;
            ls = (8.4 - appDist) * dirSign;
        } else if (periodicBit == 1 && appDist > 16.0) {
            let cycleS = (fract(sM / 34.0) - 0.5) * 34.0;
            if (abs(cycleS) < 2.2) {
                showArrow = true;
                ls = cycleS * dirSign;
            }
        }
        if (showArrow) {
            let aArr = evalArrowMask(lu * dirSign, ls, effKind, fwU, fwS);
            if (aArr > paintAlpha) { paintCol = whitePaint; paintAlpha = aArr; }
        }
    }

    return vec4<f32>(paintCol, clamp(paintAlpha, 0.0, 1.0));
}

@fragment
fn fsMain(in : VertOut) -> @location(0) vec4<f32> {
    // Compute screen-space derivatives in unconditional uniform control flow (WGSL requirement)
    let fwS = fwidth(in.uv.x);
    let fwU = fwidth(in.uv.y);
    let fwQ = max(fwidth(in.quadUv.x), fwidth(in.quadUv.y));

    let N = normalize(in.normal);
    let V = normalize(u.camPosTime.xyz - in.worldPos);
    let L = normalize(u.sunDirMode.xyz);
    let H = normalize(L + V);
    let renderMode = i32(round(u.sunDirMode.w));
    let matId = i32(round(in.matId));

    // Mode 2: UV Checker Inspection
    if (renderMode == 2 && (matId == 0 || matId == 10)) {
        let cx = floor(in.uv.x);
        let cy = floor(in.uv.y);
        let chk = (i32(cx) + i32(cy)) & 1;
        let col = select(vec3<f32>(0.18, 0.22, 0.27), vec3<f32>(0.78, 0.82, 0.86), chk == 0);
        return vec4<f32>(col, 1.0);
    }

    // Base PBR material properties
    var albedo = in.color;
    var roughness = 0.65;
    var metallic = 0.0;
    var emissive = vec3<f32>(0.0);

    if (matId == 0 || matId == 10) {
        // Asphalt aggregate & tire track wear
        let grain = valueNoise(in.worldPos.xy * 18.0) * 0.055 + valueNoise(in.worldPos.xy * 3.5) * 0.035;
        let wear = 1.0 - 0.14 * exp(-pow(abs(in.uv.y) * 0.45, 2.0));
        albedo = vec3<f32>(0.125, 0.130, 0.140) * wear + vec3<f32>(grain);
        roughness = 0.78 - grain * 1.4;

        // Road markings (zero overlapping geometry!)
        let mark = evalRoadMarkings(in.uv.x, in.uv.y, in.extra2.x, in.mark4, matId == 10, fwU, fwS);
        albedo = mix(albedo, mark.rgb, mark.a);
        roughness = mix(roughness, 0.42, mark.a);

        // Expansion joints every 24m
        if (matId == 0 && fract(in.uv.x / 24.0) < 0.008) {
            albedo *= 0.45;
            roughness = 0.35;
        }
    } else if (matId == 1 || matId == 2 || matId == 3 || matId == 6) {
        // Architectural weathered concrete + formwork seams
        let cNoise = valueNoise(in.worldPos.xy * 2.5 + in.worldPos.z * 1.7) * 0.08;
        let slabLine = select(1.0, 0.82, matId == 2 && fract(in.uv.x * 0.5) < 0.03);
        albedo = (in.color + vec3<f32>(cNoise - 0.04)) * slabLine;
        roughness = 0.82;
    } else if (matId == 4 || matId == 5) {
        // Painted / galvanized steel & stay cables
        metallic = 0.82;
        roughness = select(0.36, 0.24, matId == 5);
    } else if (matId == 7 || matId == 8) {
        // Valley grass & stratified cliff rock
        let n1 = valueNoise(in.worldPos.xy * 0.18);
        let n2 = valueNoise(in.worldPos.xy * 0.9);
        albedo = in.color * (0.78 + n1 * 0.32 + n2 * 0.14);
        roughness = 0.92;
    } else if (matId == 9) {
        // Animated Fresnel river water
        let t = u.camPosTime.w;
        let w1 = valueNoise(in.worldPos.xy * 0.55 + vec2<f32>(t * 0.35, t * 0.12));
        let w2 = valueNoise(in.worldPos.xy * 1.4 - vec2<f32>(t * 0.22, t * 0.45));
        let waveN = normalize(vec3<f32>((w1 - 0.5) * 0.16, (w2 - 0.5) * 0.16, 1.0));
        let fresnel = pow(1.0 - max(dot(waveN, V), 0.0), 4.0);
        let reflectDir = reflect(-V, waveN);
        let skyRef = mix(u.skyHorizon.rgb, u.skyZenith.rgb, clamp(reflectDir.z * 1.2, 0.0, 1.0));
        let sunSpec = pow(max(dot(waveN, normalize(L + V)), 0.0), 180.0) * 2.8;
        let waterCol = mix(vec3<f32>(0.04, 0.15, 0.21), skyRef, clamp(fresnel * 0.85 + 0.12, 0.0, 1.0)) + vec3<f32>(1.0, 0.92, 0.78) * sunSpec;
        return vec4<f32>(waterCol, 1.0);
    } else if (matId == 11) {
        emissive = vec3<f32>(1.0, 0.88, 0.62) * 2.2;
    }

    // Topology Audit mode overrides color cleanly
    if (renderMode == 3) {
        if (matId == 10) { albedo = vec3<f32>(0.18, 0.78, 0.52); }
        else if (matId == 0) { albedo = vec3<f32>(0.24, 0.56, 0.88); }
        else if (matId == 3 || matId == 4 || matId == 5) { albedo = vec3<f32>(0.88, 0.68, 0.24); }
        else { albedo = vec3<f32>(0.24, 0.26, 0.30); }
        roughness = 0.65;
        metallic = 0.1;
    }

    // PBR Direct Sun + Hemisphere Sky Bounce + Contact AO
    let NdotL = max(dot(N, L), 0.0);
    let NdotV = max(dot(N, V), 0.001);
    let NdotH = max(dot(N, H), 0.0);

    let f0 = mix(vec3<f32>(0.04), albedo, metallic);
    let F = f0 + (vec3<f32>(1.0) - f0) * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    let a = roughness * roughness;
    let a2 = a * a;
    let denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    let D = a2 / max(3.14159 * denom * denom, 0.0001);
    let spec = (D * F) / max(4.0 * NdotL * NdotV, 0.05);

    let sunCol = vec3<f32>(1.0, 0.95, 0.88) * u.skyZenith.w;
    let skyBounce = mix(vec3<f32>(0.18, 0.17, 0.15), u.skyHorizon.rgb * 0.55, N.z * 0.5 + 0.5);
    let diff = albedo * (1.0 - metallic);
    var lit = diff * (sunCol * NdotL + skyBounce) + spec * sunCol * NdotL + emissive;

    // Atmospheric aerial perspective haze
    let distM = length(u.camPosTime.xyz - in.worldPos);
    let fog = 1.0 - exp(-distM * 0.0022);
    lit = mix(lit, u.skyHorizon.rgb, clamp(fog * 0.65, 0.0, 0.78));

    // True-Quad Wireframe Overlay (QuadMode 1 or Topology Audit 3) — hides internal triangle diagonal!
    if (renderMode == 1 || renderMode == 3) {
        let qd = min(min(in.quadUv.x, 1.0 - in.quadUv.x), min(in.quadUv.y, 1.0 - in.quadUv.y));
        let wire = 1.0 - smoothstep(0.0, max(0.015, fwQ * 1.45), qd);
        let wireCol = select(vec3<f32>(0.12, 0.82, 0.96), vec3<f32>(0.04, 0.06, 0.08), renderMode == 3);
        lit = mix(lit, wireCol, wire * 0.82);
    }

    // ACES Filmic Tone Map + Gamma
    let x = lit * u.skyHorizon.w;
    let ac = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
    let gamma = pow(clamp(ac, vec3<f32>(0.0), vec3<f32>(1.0)), vec3<f32>(1.0 / 2.2));
    return vec4<f32>(gamma, 1.0);
}
`;

const WgslGizmoSource = /* wgsl */ `
struct GizmoUniforms {
    viewProj : mat4x4<f32>,
};
@group(0) @binding(0) var<uniform> gu : GizmoUniforms;

struct GIn {
    @location(0) pos : vec3<f32>,
    @location(1) col : vec3<f32>,
};
struct GOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) col : vec3<f32>,
};

@vertex
fn vsGizmo(in : GIn) -> GOut {
    var out : GOut;
    out.clipPos = gu.viewProj * vec4<f32>(in.pos, 1.0);
    out.col = in.col;
    return out;
}

@fragment
fn fsGizmo(in : GOut) -> @location(0) vec4<f32> {
    return vec4<f32>(in.col, 1.0);
}
`;

//------------------------------------------------------------------------------------------------------------------------
//                                  WEBGL2 FALLBACK SHADERS (MATHEMATICAL PARITY)
//------------------------------------------------------------------------------------------------------------------------

const GlslVertSource = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in vec2 aQuadUv;
layout(location = 4) in float aMatId;
layout(location = 5) in vec3 aColor;
layout(location = 6) in vec4 aMark4;
layout(location = 7) in vec2 aExtra2;

uniform mat4 uViewProj;
out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUv;
out vec2 vQuadUv;
out float vMatId;
out vec3 vColor;
out vec4 vMark4;
out vec2 vExtra2;

void main() {
    gl_Position = uViewProj * vec4(aPos, 1.0);
    vWorldPos = aPos;
    vNormal = aNormal;
    vUv = aUv;
    vQuadUv = aQuadUv;
    vMatId = aMatId;
    vColor = aColor;
    vMark4 = aMark4;
    vExtra2 = aExtra2;
}`;

const GlslFragSource = `#version 300 es
precision highp float;
uniform vec4 uCamPosTime;
uniform vec4 uSunDirMode;
uniform vec4 uSkyHorizon;
uniform vec4 uSkyZenith;

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;
in vec2 vQuadUv;
in float vMatId;
in vec3 vColor;
in vec4 vMark4;
in vec2 vExtra2;
out vec4 fragColor;

float hash21(vec2 p) {
    vec3 p3 = fract(vec3(p.x, p.y, p.x) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float valueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i + vec2(0.0, 0.0)), hash21(i + vec2(1.0, 0.0)), u.x),
        mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), u.x),
        u.y
    );
}

float aaMask(float dist, float hw, float fw) {
    float w = max(fw, 0.008);
    return 1.0 - smoothstep(hw - w, hw + w, abs(dist));
}

float evalArrowMask(float lu, float ls, int kind, float fwU, float fwS) {
    float m = 0.0;
    if (kind == 1 || kind == 4 || kind == 5) {
        float stem = aaMask(lu, 0.11, fwU) * ((ls > -1.45 && ls < 0.65) ? 1.0 : 0.0);
        float headT = clamp((1.65 - ls) / 1.15, 0.0, 1.0);
        float head = (ls >= 0.50 && ls <= 1.65 && abs(lu) < headT * 0.48) ? 1.0 : 0.0;
        m = max(m, max(stem, head));
    }
    if (kind == 2 || kind == 4) {
        float stemL = aaMask(lu - 0.18, 0.10, fwU) * ((ls > -1.45 && ls < 0.35) ? 1.0 : 0.0);
        float armL = aaMask(ls - 0.25, 0.11, fwS) * ((lu > -0.68 && lu < 0.26) ? 1.0 : 0.0);
        float headLT = clamp((lu + 1.25) / 0.60, 0.0, 1.0);
        float headL = (lu >= -1.25 && lu <= -0.62 && abs(ls - 0.25) < headLT * 0.40) ? 1.0 : 0.0;
        m = max(m, max(stemL, max(armL, headL)));
    }
    if (kind == 3 || kind == 5) {
        float stemR = aaMask(lu + 0.18, 0.10, fwU) * ((ls > -1.45 && ls < 0.35) ? 1.0 : 0.0);
        float armR = aaMask(ls - 0.25, 0.11, fwS) * ((lu > -0.26 && lu < 0.68) ? 1.0 : 0.0);
        float headRT = clamp((1.25 - lu) / 0.60, 0.0, 1.0);
        float headR = (lu >= 0.62 && lu <= 1.25 && abs(ls - 0.25) < headRT * 0.40) ? 1.0 : 0.0;
        m = max(m, max(stemR, max(armR, headR)));
    }
    return m;
}

vec4 evalRoadMarkings(float sM, float latM, float halfW, vec4 mark4, bool isJunc, float fwU, float fwS) {
    int centerCode  = int(floor(mark4.x + 0.5));
    float lanes     = max(1.0, floor(mark4.y + 0.5));
    float appDist   = mark4.z;
    int flags       = int(floor(mark4.w + 0.5));
    int edgeCode    = flags & 7;
    int crossCode   = (flags >> 3) & 7;
    int specialCode = (flags >> 6) & 7;
    int arrowCode   = (flags >> 9) & 7;
    int periodicBit = (flags >> 12) & 1;
    int juncCode    = (flags >> 13) & 3;

    vec3 paintCol = vec3(0.0);
    float paintAlpha = 0.0;
    vec3 whiteP = vec3(0.92, 0.92, 0.90);
    vec3 yellowP = vec3(0.95, 0.73, 0.14);
    vec3 rumbleDark = vec3(0.06, 0.065, 0.072);

    if (isJunc) {
        float jRadius = max(4.5, halfW * 1.15);
        float rDist = length(vec2(sM, latM));
        if (juncCode == 2) {
            bool inBox = max(abs(sM), abs(latM)) < jRadius;
            bool onBorder = abs(max(abs(sM), abs(latM)) - jRadius) < 0.14;
            if (inBox) {
                float d1 = aaMask(fract((sM + latM) * 0.42) - 0.5, 0.065, max(fwU, fwS) * 0.45);
                float d2 = aaMask(fract((sM - latM) * 0.42) - 0.5, 0.065, max(fwU, fwS) * 0.45);
                float aBox = max(d1, d2) * 0.88;
                if (aBox > paintAlpha) { paintCol = yellowP; paintAlpha = aBox; }
            }
            if (onBorder) { paintCol = yellowP; paintAlpha = max(paintAlpha, 0.92); }
        } else if (juncCode == 1) {
            float ringR = jRadius * 0.62;
            float ang = atan(latM, sM);
            float ringDash = (fract(ang * 2.546) < 0.52) ? 1.0 : 0.0;
            float aRing = aaMask(rDist - ringR, 0.075, max(fwU, fwS)) * ringDash * 0.85;
            if (aRing > paintAlpha) { paintCol = whiteP; paintAlpha = aRing; }
            float aHub = aaMask(rDist - 1.25, 0.065, max(fwU, fwS)) * 0.80;
            if (aHub > paintAlpha) { paintCol = yellowP; paintAlpha = aHub; }
        }
        return vec4(paintCol, clamp(paintAlpha, 0.0, 1.0));
    }

    float sup = smoothstep(3.6, 4.4, appDist);
    float laneW = (halfW * 2.0) / lanes;
    float outerE = halfW - min(1.85, laneW * 0.68);
    float innerFastC = (lanes >= 4.0) ? (laneW * 0.5) : (halfW * 0.5);

    if (specialCode == 1 && latM > outerE && latM < halfW - 0.15) {
        paintCol = vec3(0.09, 0.46, 0.26); paintAlpha = 0.82;
        float buf = aaMask(latM - outerE, 0.06, fwU);
        if (buf > 0.05) { paintCol = whiteP; paintAlpha = max(paintAlpha, buf); }
        float bikeS = (fract(sM / 18.0) - 0.5) * 18.0;
        float bikeU = latM - 0.5 * (outerE + halfW - 0.15);
        float dDia = abs(bikeU) * 1.4 + abs(bikeS) * 0.55;
        if (dDia < 0.65 && dDia > 0.48) { paintCol = whiteP; paintAlpha = 0.95; }
    } else if (specialCode == 2 && latM > outerE && latM < halfW - 0.15) {
        paintCol = vec3(0.58, 0.13, 0.12); paintAlpha = 0.82;
        float buf = aaMask(latM - outerE, 0.065, fwU);
        if (buf > 0.05) { paintCol = whiteP; paintAlpha = max(paintAlpha, buf); }
        float busS = (fract(sM / 20.0) - 0.5) * 20.0;
        float busU = latM - 0.5 * (outerE + halfW - 0.15);
        if (abs(busS) < 0.85 && abs(busU) < 0.42 && (abs(busS) > 0.68 || abs(busU) > 0.28 || abs(busS) < 0.14)) {
            paintCol = whiteP; paintAlpha = 0.94;
        }
    } else if (specialCode == 3 && abs(latM) > halfW - 1.45 && fract((sM + abs(latM) * 1.45) * 0.55) < 0.38) {
        paintCol = whiteP; paintAlpha = max(paintAlpha, 0.86);
    } else if (specialCode == 4 && lanes >= 4.0) {
        float hovEdge = laneW;
        float dblBuf = max(aaMask(latM - (hovEdge - 0.08), 0.045, fwU), aaMask(latM - (hovEdge + 0.08), 0.045, fwU));
        if (dblBuf > paintAlpha) { paintCol = whiteP; paintAlpha = dblBuf; }
        float hs = (fract(sM / 22.0) - 0.5) * 22.0;
        float hu = latM - innerFastC;
        float dHov = abs(hu) * 1.65 + abs(hs) * 0.52;
        if (dHov < 0.82 && dHov > 0.60) { paintCol = whiteP; paintAlpha = max(paintAlpha, 0.94); }
    } else if (specialCode == 5) {
        if (fract(sM * 0.22) < 0.14 && abs(latM) > 0.35 && abs(latM) < halfW - 0.35) {
            float lf = fract(abs(latM) / laneW);
            if (lf < 0.22 || lf > 0.78) { paintCol = whiteP; paintAlpha = max(paintAlpha, 0.88); }
        }
    }

    float dashOn = fract(sM * 0.10) < 0.36 ? 1.0 : 0.0;
    if (centerCode == 1) {
        float a = max(aaMask(latM + 0.12, 0.055, fwU), aaMask(latM - 0.12, 0.055, fwU)) * sup;
        if (a > paintAlpha) { paintCol = yellowP; paintAlpha = a; }
    } else if (centerCode == 2) {
        float a = aaMask(latM, 0.06, fwU) * dashOn * sup;
        if (a > paintAlpha) { paintCol = yellowP; paintAlpha = a; }
    } else if (centerCode == 3) {
        float a = aaMask(latM, 0.06, fwU) * dashOn * sup;
        if (a > paintAlpha) { paintCol = whiteP; paintAlpha = a; }
    } else if (centerCode == 4) {
        float a = max(aaMask(latM + 0.12, 0.055, fwU), aaMask(latM - 0.12, 0.055, fwU) * dashOn) * sup;
        if (a > paintAlpha) { paintCol = yellowP; paintAlpha = a; }
    } else if (centerCode == 5) {
        float a = max(aaMask(latM + 0.12, 0.055, fwU) * dashOn, aaMask(latM - 0.12, 0.055, fwU)) * sup;
        if (a > paintAlpha) { paintCol = yellowP; paintAlpha = a; }
    } else if (centerCode == 6) {
        float a = aaMask(latM, 0.065, fwU) * sup;
        if (a > paintAlpha) { paintCol = yellowP; paintAlpha = a; }
    } else if (centerCode == 7) {
        float outY = max(aaMask(latM + 1.40, 0.05, fwU), aaMask(latM - 1.40, 0.05, fwU));
        float inY  = max(aaMask(latM + 1.18, 0.05, fwU), aaMask(latM - 1.18, 0.05, fwU)) * dashOn;
        float a = max(outY, inY) * sup;
        if (a > paintAlpha) { paintCol = yellowP; paintAlpha = a; }
    } else if (centerCode == 8) {
        float border = max(aaMask(latM + 0.85, 0.055, fwU), aaMask(latM - 0.85, 0.055, fwU)) * sup;
        float inMed = (abs(latM) < 0.80 ? 1.0 : 0.0) * sup;
        float hatch = aaMask(fract((sM + latM * 1.1) * 0.45) - 0.5, 0.10, fwS) * inMed;
        float a = max(border, hatch);
        if (a > paintAlpha) { paintCol = yellowP; paintAlpha = a; }
    }

    int iLanes = int(lanes);
    float centerClear = (centerCode >= 7) ? 1.55 : 0.45;
    for (int l = 1; l < 6; l++) {
        if (l >= iLanes) break;
        float uLine = -halfW + float(l) * laneW;
        if (abs(uLine) > centerClear) {
            float a = aaMask(latM - uLine, 0.05, fwU) * dashOn * sup;
            if (a > paintAlpha) { paintCol = whiteP; paintAlpha = a; }
        }
    }

    float edgeOff = halfW - 0.24;
    if (edgeCode == 1 || edgeCode == 2) {
        float a = max(aaMask(latM - edgeOff, 0.06, fwU), aaMask(latM + edgeOff, 0.06, fwU));
        if (a > paintAlpha) { paintCol = whiteP; paintAlpha = a; }
        if (edgeCode == 2 && abs(abs(latM) - (edgeOff + 0.14)) < 0.09 && fract(sM * 2.6) < 0.45) {
            paintCol = rumbleDark; paintAlpha = max(paintAlpha, 0.72);
        }
    } else if (edgeCode == 3) {
        float aL = aaMask(latM + edgeOff, 0.06, fwU);
        float aR = aaMask(latM - edgeOff, 0.06, fwU);
        if (aL > paintAlpha) { paintCol = yellowP; paintAlpha = aL; }
        if (aR > paintAlpha) { paintCol = whiteP; paintAlpha = aR; }
    } else if (edgeCode == 4) {
        float a = max(
            max(aaMask(latM - edgeOff, 0.05, fwU), aaMask(latM - (edgeOff - 0.16), 0.05, fwU)),
            max(aaMask(latM + edgeOff, 0.05, fwU), aaMask(latM + (edgeOff - 0.16), 0.05, fwU))
        );
        if (a > paintAlpha) { paintCol = whiteP; paintAlpha = a; }
    } else if (edgeCode == 5) {
        float bayLine = max(aaMask(latM - (halfW - 2.1), 0.05, fwU), aaMask(latM + (halfW - 2.1), 0.05, fwU)) * dashOn;
        float stallTick = aaMask(fract(sM / 6.0) - 0.5, 0.014, fwS * 0.18) * ((abs(latM) > halfW - 2.1 && abs(latM) < halfW - 0.12) ? 1.0 : 0.0);
        float a = max(bayLine, stallTick) * sup;
        if (a > paintAlpha) { paintCol = whiteP; paintAlpha = a; }
    }

    if (appDist < 15.0 && abs(latM) < halfW - 0.30) {
        if ((crossCode == 1 || crossCode == 2 || crossCode == 5) && appDist > 0.6 && appDist < 3.4) {
            float stripe = aaMask(fract(latM * 1.1) - 0.5, 0.24, fwU * 1.1);
            if (stripe > paintAlpha) { paintCol = whiteP; paintAlpha = stripe; }
            if (crossCode == 2) {
                float rail = max(aaMask(appDist - 0.72, 0.12, fwS), aaMask(appDist - 3.28, 0.12, fwS));
                if (rail > paintAlpha) { paintCol = whiteP; paintAlpha = rail; }
            }
        }
        if (crossCode == 5 && appDist > 4.8 && appDist < 14.5) {
            float zig = (abs(fract(appDist * 0.45) - 0.5) * 2.0 - 0.5) * 0.38;
            float aZ = max(aaMask(abs(latM) - (halfW - 0.65 + zig), 0.055, fwU), 0.0);
            if (aZ > paintAlpha) { paintCol = whiteP; paintAlpha = aZ; }
        }
        if (crossCode == 1 || crossCode == 2 || crossCode == 3 || crossCode == 5) {
            float stopM = aaMask(appDist - 4.4, 0.24, fwS);
            if (stopM > paintAlpha) { paintCol = whiteP; paintAlpha = stopM; }
        }
        if (crossCode == 4 && appDist > 3.9 && appDist < 4.7) {
            float tU = abs(fract(latM * 1.25) - 0.5) * 2.0;
            if (tU < (appDist - 3.9) / 0.8) { paintCol = whiteP; paintAlpha = 0.92; }
        }
    }

    if (arrowCode > 0 && abs(latM) < halfW - 0.35 && abs(latM) > (centerCode >= 7 ? 1.45 : 0.0)) {
        float lu = (fract((latM + halfW) / laneW) - 0.5) * laneW;
        bool isTwoWay = (centerCode != 3) && (centerCode != 0);
        float dirSign = isTwoWay ? (latM >= 0.0 ? 1.0 : -1.0) : 1.0;
        int effKind = (arrowCode == 6) ? 1 : arrowCode;
        bool showArrow = false;
        float ls = 0.0;
        if (appDist > 6.2 && appDist < 10.6) {
            showArrow = true;
            ls = (8.4 - appDist) * dirSign;
        } else if (periodicBit == 1 && appDist > 16.0) {
            float cycleS = (fract(sM / 34.0) - 0.5) * 34.0;
            if (abs(cycleS) < 2.2) { showArrow = true; ls = cycleS * dirSign; }
        }
        if (showArrow) {
            float aArr = evalArrowMask(lu * dirSign, ls, effKind, fwU, fwS);
            if (aArr > paintAlpha) { paintCol = whiteP; paintAlpha = aArr; }
        }
    }

    return vec4(paintCol, clamp(paintAlpha, 0.0, 1.0));
}

void main() {
    float fwS = fwidth(vUv.x);
    float fwU = fwidth(vUv.y);
    float fwQ = max(fwidth(vQuadUv.x), fwidth(vQuadUv.y));
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPosTime.xyz - vWorldPos);
    vec3 L = normalize(uSunDirMode.xyz);
    vec3 H = normalize(L + V);
    int renderMode = int(floor(uSunDirMode.w + 0.5));
    int matId = int(floor(vMatId + 0.5));

    if (renderMode == 2 && (matId == 0 || matId == 10)) {
        int chk = (int(floor(vUv.x)) + int(floor(vUv.y))) & 1;
        fragColor = vec4(chk == 0 ? vec3(0.18, 0.22, 0.27) : vec3(0.78, 0.82, 0.86), 1.0);
        return;
    }

    vec3 albedo = vColor;
    float roughness = 0.65;
    float metallic = 0.0;
    vec3 emissive = vec3(0.0);

    if (matId == 0 || matId == 10) {
        float grain = valueNoise(vWorldPos.xy * 18.0) * 0.055 + valueNoise(vWorldPos.xy * 3.5) * 0.035;
        float wear = 1.0 - 0.14 * exp(-pow(abs(vUv.y) * 0.45, 2.0));
        albedo = vec3(0.125, 0.130, 0.140) * wear + vec3(grain);
        roughness = 0.78 - grain * 1.4;
        vec4 mark = evalRoadMarkings(vUv.x, vUv.y, vExtra2.x, vMark4, matId == 10, fwU, fwS);
        albedo = mix(albedo, mark.rgb, mark.a);
        roughness = mix(roughness, 0.42, mark.a);
        if (matId == 0 && fract(vUv.x / 24.0) < 0.008) albedo *= 0.45;
    } else if (matId == 1 || matId == 2 || matId == 3 || matId == 6) {
        float cN = valueNoise(vWorldPos.xy * 2.5 + vWorldPos.z * 1.7) * 0.08;
        float slab = (matId == 2 && fract(vUv.x * 0.5) < 0.03) ? 0.82 : 1.0;
        albedo = (vColor + vec3(cN - 0.04)) * slab;
        roughness = 0.82;
    } else if (matId == 4 || matId == 5) {
        metallic = 0.82;
        roughness = (matId == 5) ? 0.24 : 0.36;
    } else if (matId == 7 || matId == 8) {
        float n1 = valueNoise(vWorldPos.xy * 0.18);
        float n2 = valueNoise(vWorldPos.xy * 0.9);
        albedo = vColor * (0.78 + n1 * 0.32 + n2 * 0.14);
        roughness = 0.92;
    } else if (matId == 9) {
        float t = uCamPosTime.w;
        float w1 = valueNoise(vWorldPos.xy * 0.55 + vec2(t * 0.35, t * 0.12));
        float w2 = valueNoise(vWorldPos.xy * 1.4 - vec2(t * 0.22, t * 0.45));
        vec3 waveN = normalize(vec3((w1 - 0.5) * 0.16, (w2 - 0.5) * 0.16, 1.0));
        float fresnel = pow(1.0 - max(dot(waveN, V), 0.0), 4.0);
        vec3 refDir = reflect(-V, waveN);
        vec3 skyRef = mix(uSkyHorizon.rgb, uSkyZenith.rgb, clamp(refDir.z * 1.2, 0.0, 1.0));
        float sunSpec = pow(max(dot(waveN, normalize(L + V)), 0.0), 180.0) * 2.8;
        vec3 waterCol = mix(vec3(0.04, 0.15, 0.21), skyRef, clamp(fresnel * 0.85 + 0.12, 0.0, 1.0)) + vec3(1.0, 0.92, 0.78) * sunSpec;
        fragColor = vec4(waterCol, 1.0);
        return;
    } else if (matId == 11) {
        emissive = vec3(1.0, 0.88, 0.62) * 2.2;
    }

    if (renderMode == 3) {
        if (matId == 10) albedo = vec3(0.18, 0.78, 0.52);
        else if (matId == 0) albedo = vec3(0.24, 0.56, 0.88);
        else if (matId == 3 || matId == 4 || matId == 5) albedo = vec3(0.88, 0.68, 0.24);
        else albedo = vec3(0.24, 0.26, 0.30);
        roughness = 0.65;
        metallic = 0.1;
    }

    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.001);
    float NdotH = max(dot(N, H), 0.0);
    vec3 f0 = mix(vec3(0.04), albedo, metallic);
    vec3 F = f0 + (vec3(1.0) - f0) * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    float a = roughness * roughness;
    float a2 = a * a;
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float D = a2 / max(3.14159 * denom * denom, 0.0001);
    vec3 spec = (D * F) / max(4.0 * NdotL * NdotV, 0.05);

    vec3 sunCol = vec3(1.0, 0.95, 0.88) * uSkyZenith.w;
    vec3 skyBounce = mix(vec3(0.18, 0.17, 0.15), uSkyHorizon.rgb * 0.55, N.z * 0.5 + 0.5);
    vec3 lit = albedo * (1.0 - metallic) * (sunCol * NdotL + skyBounce) + spec * sunCol * NdotL + emissive;
    float fog = 1.0 - exp(-length(uCamPosTime.xyz - vWorldPos) * 0.0022);
    lit = mix(lit, uSkyHorizon.rgb, clamp(fog * 0.65, 0.0, 0.78));

    if (renderMode == 1 || renderMode == 3) {
        float qd = min(min(vQuadUv.x, 1.0 - vQuadUv.x), min(vQuadUv.y, 1.0 - vQuadUv.y));
        float wire = 1.0 - smoothstep(0.0, max(0.015, fwQ * 1.45), qd);
        vec3 wireCol = (renderMode == 3) ? vec3(0.04, 0.06, 0.08) : vec3(0.12, 0.82, 0.96);
        lit = mix(lit, wireCol, wire * 0.82);
    }

    vec3 x = lit * uSkyHorizon.w;
    vec3 ac = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
    fragColor = vec4(pow(clamp(ac, vec3(0.0), vec3(1.0)), vec3(1.0 / 2.2)), 1.0);
}`;

const GlslGizmoVert = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aCol;
uniform mat4 uViewProj;
out vec3 vCol;
void main() {
    gl_Position = uViewProj * vec4(aPos, 1.0);
    vCol = aCol;
}`;

const GlslGizmoFrag = `#version 300 es
precision highp float;
in vec3 vCol;
out vec4 fragColor;
void main() {
    fragColor = vec4(vCol, 1.0);
}`;

function mat4Perspective(fovRad, aspect, near, far)
{
    const f = 1.0 / Math.tan(fovRad * 0.5);
    const nf = 1.0 / (near - far);
    return new Float32Array([
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, far * nf, -1,
        0, 0, far * near * nf, 0,
    ]);
}

function mat4LookAt(eye, target, up)
{
    const f = vec3Normalize(vec3Sub(target, eye));
    const s = vec3Normalize(vec3Cross(f, up));
    const u = vec3Cross(s, f);
    return new Float32Array([
        s[0], u[0], -f[0], 0,
        s[1], u[1], -f[1], 0,
        s[2], u[2], -f[2], 0,
        -vec3Dot(s, eye), -vec3Dot(u, eye), vec3Dot(f, eye), 1,
    ]);
}

function mat4Mul(a, b)
{
    const out = new Float32Array(16);
    for (let c = 0; c < 4; c++)
    {
        for (let r = 0; r < 4; r++)
        {
            out[c * 4 + r] =
                a[0 * 4 + r] * b[c * 4 + 0] +
                a[1 * 4 + r] * b[c * 4 + 1] +
                a[2 * 4 + r] * b[c * 4 + 2] +
                a[3 * 4 + r] * b[c * 4 + 3];
        }
    }
    return out;
}

export class BridgeRoadGpuRenderer
{
    constructor(canvasEl, onBackendStatus)
    {
        this.canvasEl = canvasEl;
        this.onBackendStatus = onBackendStatus;
        this.backend = "init";
        this.indexCount = 0;
        this.gizmoVertCount = 0;
        this.timeSec = 0.0;
        this.lastViewProj = new Float32Array(16);
        this.lastCamPos = [0, -80, 42];
    }

    async initialize()
    {
        if (navigator.gpu)
        {
            try
            {
                const adapter = await navigator.gpu.requestAdapter();
                if (adapter)
                {
                    this.device = await adapter.requestDevice();
                    this.ctx = this.canvasEl.getContext("webgpu");
                    this.format = navigator.gpu.getPreferredCanvasFormat();
                    this.ctx.configure({ device: this.device, format: this.format, alphaMode: "opaque" });
                    const ok = await this._initWebGpuPipeline();
                    if (ok)
                    {
                        this.backend = "WebGPU";
                        this.onBackendStatus?.("WebGPU");
                        return;
                    }
                }
            }
            catch (err)
            {
                console.warn("WebGPU unavailable, falling back to WebGL2:", err);
            }
        }

        const gl = this.canvasEl.getContext("webgl2", { antialias: true, powerPreference: "high-performance" });
        if (gl)
        {
            this.gl = gl;
            this._initWebGl2();
            this.backend = "WebGL2";
            this.onBackendStatus?.("WebGL2");
        }
        else
        {
            this.backend = "NoGPU";
            this.onBackendStatus?.("NoGPU");
        }
    }

    async _initWebGpuPipeline()
    {
        const d = this.device;
        this.uniformBuffer = d.createBuffer({
            size: 192,
            usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST,
        });
        this.gizmoUniformBuffer = d.createBuffer({
            size: 64,
            usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST,
        });

        const module = d.createShaderModule({ code: WgslShaderSource });
        const mainInfo = await module.getCompilationInfo();
        const mainErrs = mainInfo.messages.filter((m) => m.type === "error");
        if (mainErrs.length > 0)
        {
            console.error("WGSL main shader errors:", mainErrs);
            return false;
        }

        this.mainPipeline = d.createRenderPipeline({
            layout: "auto",
            vertex: {
                module,
                entryPoint: "vsMain",
                buffers: [{
                    arrayStride: 80,
                    attributes: [
                        { shaderLocation: 0, offset: 0,  format: "float32x3" },
                        { shaderLocation: 1, offset: 12, format: "float32x3" },
                        { shaderLocation: 2, offset: 24, format: "float32x2" },
                        { shaderLocation: 3, offset: 32, format: "float32x2" },
                        { shaderLocation: 4, offset: 40, format: "float32" },
                        { shaderLocation: 5, offset: 44, format: "float32x3" },
                        { shaderLocation: 6, offset: 56, format: "float32x4" },
                        { shaderLocation: 7, offset: 72, format: "float32x2" },
                    ],
                }],
            },
            fragment: {
                module,
                entryPoint: "fsMain",
                targets: [{ format: this.format }],
            },
            primitive: { topology: "triangle-list", cullMode: "back" },
            depthStencil: { depthWriteEnabled: true, depthCompare: "less", format: "depth24plus" },
        });

        this.mainBindGroup = d.createBindGroup({
            layout: this.mainPipeline.getBindGroupLayout(0),
            entries: [{ binding: 0, resource: { buffer: this.uniformBuffer } }],
        });

        const gMod = d.createShaderModule({ code: WgslGizmoSource });
        const gInfo = await gMod.getCompilationInfo();
        const gErrs = gInfo.messages.filter((m) => m.type === "error");
        if (gErrs.length > 0)
        {
            console.error("WGSL gizmo shader errors:", gErrs);
            return false;
        }

        this.gizmoPipeline = d.createRenderPipeline({
            layout: "auto",
            vertex: {
                module: gMod,
                entryPoint: "vsGizmo",
                buffers: [{
                    arrayStride: 24,
                    attributes: [
                        { shaderLocation: 0, offset: 0,  format: "float32x3" },
                        { shaderLocation: 1, offset: 12, format: "float32x3" },
                    ],
                }],
            },
            fragment: { module: gMod, entryPoint: "fsGizmo", targets: [{ format: this.format }] },
            primitive: { topology: "line-list" },
            depthStencil: { depthWriteEnabled: false, depthCompare: "always", format: "depth24plus" },
        });
        this.gizmoBindGroup = d.createBindGroup({
            layout: this.gizmoPipeline.getBindGroupLayout(0),
            entries: [{ binding: 0, resource: { buffer: this.gizmoUniformBuffer } }],
        });
        return true;
    }

    _compileGlShader(gl, type, src)
    {
        const s = gl.createShader(type);
        gl.shaderSource(s, src);
        gl.compileShader(s);
        if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
        return s;
    }

    _linkGlProgram(gl, vs, fs)
    {
        const p = gl.createProgram();
        gl.attachShader(p, this._compileGlShader(gl, gl.VERTEX_SHADER, vs));
        gl.attachShader(p, this._compileGlShader(gl, gl.FRAGMENT_SHADER, fs));
        gl.linkProgram(p);
        if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p));
        return p;
    }

    _initWebGl2()
    {
        const gl = this.gl;
        this.glProg = this._linkGlProgram(gl, GlslVertSource, GlslFragSource);
        this.glGizmoProg = this._linkGlProgram(gl, GlslGizmoVert, GlslGizmoFrag);
        this.glVao = gl.createVertexArray();
        this.glVbo = gl.createBuffer();
        this.glIbo = gl.createBuffer();
        this.glGizmoVao = gl.createVertexArray();
        this.glGizmoVbo = gl.createBuffer();

        gl.bindVertexArray(this.glVao);
        gl.bindBuffer(gl.ARRAY_BUFFER, this.glVbo);
        const stride = 80;
        gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, stride, 0);
        gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, stride, 12);
        gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 2, gl.FLOAT, false, stride, 24);
        gl.enableVertexAttribArray(3); gl.vertexAttribPointer(3, 2, gl.FLOAT, false, stride, 32);
        gl.enableVertexAttribArray(4); gl.vertexAttribPointer(4, 1, gl.FLOAT, false, stride, 40);
        gl.enableVertexAttribArray(5); gl.vertexAttribPointer(5, 3, gl.FLOAT, false, stride, 44);
        gl.enableVertexAttribArray(6); gl.vertexAttribPointer(6, 4, gl.FLOAT, false, stride, 56);
        gl.enableVertexAttribArray(7); gl.vertexAttribPointer(7, 2, gl.FLOAT, false, stride, 72);
        gl.bindVertexArray(null);

        gl.bindVertexArray(this.glGizmoVao);
        gl.bindBuffer(gl.ARRAY_BUFFER, this.glGizmoVbo);
        gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 24, 0);
        gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 24, 12);
        gl.bindVertexArray(null);
    }

    uploadGeometry(gpuBuffers)
    {
        this.indexCount = gpuBuffers.indices.length;
        if (this.indexCount === 0) return;

        if (this.backend === "WebGPU")
        {
            const d = this.device;
            this.vbo?.destroy();
            this.ibo?.destroy();
            this.vbo = d.createBuffer({
                size: gpuBuffers.vertexData.byteLength,
                usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST,
            });
            d.queue.writeBuffer(this.vbo, 0, gpuBuffers.vertexData);
            this.ibo = d.createBuffer({
                size: gpuBuffers.indices.byteLength,
                usage: GPUBufferUsage.INDEX | GPUBufferUsage.COPY_DST,
            });
            d.queue.writeBuffer(this.ibo, 0, gpuBuffers.indices);
        }
        else if (this.backend === "WebGL2")
        {
            const gl = this.gl;
            gl.bindBuffer(gl.ARRAY_BUFFER, this.glVbo);
            gl.bufferData(gl.ARRAY_BUFFER, gpuBuffers.vertexData, gl.DYNAMIC_DRAW);
            gl.bindVertexArray(this.glVao);
            gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.glIbo);
            gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, gpuBuffers.indices, gl.DYNAMIC_DRAW);
            gl.bindVertexArray(null);
        }
    }

    uploadGizmoLines(lineFloatArray)
    {
        this.gizmoVertCount = lineFloatArray.length / 6;
        if (this.gizmoVertCount === 0) return;

        if (this.backend === "WebGPU")
        {
            const d = this.device;
            if (!this.gizmoVbo || this.gizmoVbo.size < lineFloatArray.byteLength)
            {
                this.gizmoVbo?.destroy();
                this.gizmoVbo = d.createBuffer({
                    size: Math.max(4096, lineFloatArray.byteLength),
                    usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST,
                });
            }
            d.queue.writeBuffer(this.gizmoVbo, 0, lineFloatArray);
        }
        else if (this.backend === "WebGL2")
        {
            const gl = this.gl;
            gl.bindBuffer(gl.ARRAY_BUFFER, this.glGizmoVbo);
            gl.bufferData(gl.ARRAY_BUFFER, lineFloatArray, gl.DYNAMIC_DRAW);
        }
    }

    renderFrame(dtSec, cameraState, viewSettings)
    {
        this.timeSec += dtSec;
        const w = Math.max(1, this.canvasEl.width);
        const h = Math.max(1, this.canvasEl.height);
        const aspect = w / h;

        const { eye, target, up, fovDeg } = cameraState;
        const proj = mat4Perspective((fovDeg || 48) * Math.PI / 180.0, aspect, 0.5, 1200.0);
        const view = mat4LookAt(eye, target, up || [0, 0, 1]);
        const viewProj = mat4Mul(proj, view);
        this.lastViewProj = viewProj;
        this.lastCamPos = eye;

        const lightingPresets = {
            golden: {
                sunDir: vec3Normalize([0.65, -0.45, 0.38]),
                skyHoriz: [0.85, 0.64, 0.48],
                skyZen: [0.22, 0.36, 0.58],
                sunStrength: 3.1,
                exposure: 1.05,
            },
            noon: {
                sunDir: vec3Normalize([0.42, -0.35, 0.84]),
                skyHoriz: [0.68, 0.78, 0.88],
                skyZen: [0.20, 0.42, 0.78],
                sunStrength: 3.4,
                exposure: 0.95,
            },
            overcast: {
                sunDir: vec3Normalize([0.25, -0.25, 0.92]),
                skyHoriz: [0.58, 0.63, 0.68],
                skyZen: [0.36, 0.41, 0.47],
                sunStrength: 1.8,
                exposure: 1.15,
            },
            bluehour: {
                sunDir: vec3Normalize([-0.55, 0.42, 0.22]),
                skyHoriz: [0.32, 0.36, 0.52],
                skyZen: [0.08, 0.11, 0.22],
                sunStrength: 1.6,
                exposure: 1.35,
            },
        };
        const lp = lightingPresets[viewSettings.timeOfDay || "golden"] || lightingPresets.golden;
        const modeNum = viewSettings.renderMode ?? 0;

        if (this.backend === "WebGPU")
        {
            if (!this.depthTex || this.depthW !== w || this.depthH !== h)
            {
                this.depthTex?.destroy();
                this.depthTex = this.device.createTexture({
                    size: [w, h],
                    format: "depth24plus",
                    usage: GPUTextureUsage.RENDER_ATTACHMENT,
                });
                this.depthW = w;
                this.depthH = h;
            }

            const uArr = new Float32Array(48);
            uArr.set(viewProj, 0);
            // camPosTime at offset 32 floats
            uArr[32] = eye[0]; uArr[33] = eye[1]; uArr[34] = eye[2]; uArr[35] = this.timeSec;
            // sunDirMode at offset 36
            uArr[36] = lp.sunDir[0]; uArr[37] = lp.sunDir[1]; uArr[38] = lp.sunDir[2]; uArr[39] = modeNum;
            // skyHorizon at offset 40
            uArr[40] = lp.skyHoriz[0]; uArr[41] = lp.skyHoriz[1]; uArr[42] = lp.skyHoriz[2]; uArr[43] = lp.exposure;
            // skyZenith at offset 44
            uArr[44] = lp.skyZen[0]; uArr[45] = lp.skyZen[1]; uArr[46] = lp.skyZen[2]; uArr[47] = lp.sunStrength;

            this.device.queue.writeBuffer(this.uniformBuffer, 0, uArr);
            this.device.queue.writeBuffer(this.gizmoUniformBuffer, 0, viewProj);

            const enc = this.device.createCommandEncoder();
            const pass = enc.beginRenderPass({
                colorAttachments: [{
                    view: this.ctx.getCurrentTexture().createView(),
                    clearValue: { r: lp.skyHoriz[0] * 0.72, g: lp.skyHoriz[1] * 0.74, b: lp.skyHoriz[2] * 0.78, a: 1.0 },
                    loadOp: "clear",
                    storeOp: "store",
                }],
                depthStencilAttachment: {
                    view: this.depthTex.createView(),
                    depthClearValue: 1.0,
                    depthLoadOp: "clear",
                    depthStoreOp: "store",
                },
            });

            if (this.indexCount > 0 && this.vbo && this.ibo)
            {
                pass.setPipeline(this.mainPipeline);
                pass.setBindGroup(0, this.mainBindGroup);
                pass.setVertexBuffer(0, this.vbo);
                pass.setIndexBuffer(this.ibo, "uint32");
                pass.drawIndexed(this.indexCount);
            }

            if (viewSettings.showGizmos && this.gizmoVertCount > 0 && this.gizmoVbo)
            {
                pass.setPipeline(this.gizmoPipeline);
                pass.setBindGroup(0, this.gizmoBindGroup);
                pass.setVertexBuffer(0, this.gizmoVbo);
                pass.draw(this.gizmoVertCount);
            }

            pass.end();
            this.device.queue.submit([enc.finish()]);
        }
        else if (this.backend === "WebGL2")
        {
            const gl = this.gl;
            gl.viewport(0, 0, w, h);
            gl.clearColor(lp.skyHoriz[0] * 0.72, lp.skyHoriz[1] * 0.74, lp.skyHoriz[2] * 0.78, 1.0);
            gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
            gl.enable(gl.DEPTH_TEST);
            gl.enable(gl.CULL_FACE);

            if (this.indexCount > 0)
            {
                gl.useProgram(this.glProg);
                gl.uniformMatrix4fv(gl.getUniformLocation(this.glProg, "uViewProj"), false, viewProj);
                gl.uniform4f(gl.getUniformLocation(this.glProg, "uCamPosTime"), eye[0], eye[1], eye[2], this.timeSec);
                gl.uniform4f(gl.getUniformLocation(this.glProg, "uSunDirMode"), lp.sunDir[0], lp.sunDir[1], lp.sunDir[2], modeNum);
                gl.uniform4f(gl.getUniformLocation(this.glProg, "uSkyHorizon"), lp.skyHoriz[0], lp.skyHoriz[1], lp.skyHoriz[2], lp.exposure);
                gl.uniform4f(gl.getUniformLocation(this.glProg, "uSkyZenith"), lp.skyZen[0], lp.skyZen[1], lp.skyZen[2], lp.sunStrength);

                gl.bindVertexArray(this.glVao);
                gl.drawElements(gl.TRIANGLES, this.indexCount, gl.UNSIGNED_INT, 0);
            }

            if (viewSettings.showGizmos && this.gizmoVertCount > 0)
            {
                gl.disable(gl.DEPTH_TEST);
                gl.useProgram(this.glGizmoProg);
                gl.uniformMatrix4fv(gl.getUniformLocation(this.glGizmoProg, "uViewProj"), false, viewProj);
                gl.bindVertexArray(this.glGizmoVao);
                gl.drawArrays(gl.LINES, 0, this.gizmoVertCount);
                gl.enable(gl.DEPTH_TEST);
            }
            gl.bindVertexArray(null);
        }
    }

    // Projects a 3D world point to normalized screen [0..1] for interactive spline handle clicking
    projectToScreen(worldPos)
    {
        const m = this.lastViewProj;
        const x = worldPos[0], y = worldPos[1], z = worldPos[2];
        const cx = m[0] * x + m[4] * y + m[8] * z + m[12];
        const cy = m[1] * x + m[5] * y + m[9] * z + m[13];
        const cw = m[3] * x + m[7] * y + m[11] * z + m[15];
        if (cw <= 0.01) return null;
        return {
            nx: (cx / cw) * 0.5 + 0.5,
            ny: 0.5 - (cy / cw) * 0.5,
            depth: cw,
        };
    }
}
