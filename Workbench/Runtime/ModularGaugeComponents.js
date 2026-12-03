/*============================================================================================================================================
                                                  MODULARGAUGECOMPONENTS.JS
============================================================================================================================================*/
// 🧩 Second-order spring/peak solvers & composable GPU shader UI components mirroring ModularGaugeComponents.cpp

import { PrimitiveCategory } from "./ProceduralTypefaceBuilder.js";

export class SpringDamperSolver
{
    constructor(naturalFreqRad = 22.0, dampingRatio = 0.82, initial = 0.0)
    {
        this.omega = naturalFreqRad;
        this.zeta  = dampingRatio;
        this.pos   = initial;
        this.vel   = 0.0;
    }

    reset(val)
    {
        this.pos = val;
        this.vel = 0.0;
    }

    advance(target, dt)
    {
        const clamped = Math.min(Math.max(dt, 0.0), 0.1);
        const steps   = Math.max(1, Math.ceil(clamped / 0.004));
        const subDt   = clamped / steps;
        const w2      = this.omega * this.omega;
        const damp    = 2.0 * this.zeta * this.omega;
        for (let i = 0; i < steps; i++)
        {
            const acc = w2 * (target - this.pos) - damp * this.vel;
            this.vel += acc * subDt;
            this.pos += this.vel * subDt;
        }
        return this.pos;
    }
}

export class PeakHoldTracker
{
    constructor(holdDurationSec = 1.25, decayPerSec = 1150.0)
    {
        this.holdDuration = holdDurationSec;
        this.decayRate    = decayPerSec;
        this.peak         = 0.0;
        this.timer        = 0.0;
    }

    advance(sample, dt)
    {
        if (sample >= this.peak)
        {
            this.peak  = sample;
            this.timer = this.holdDuration;
        }
        else if (this.timer > 0.0)
        {
            this.timer = Math.max(0.0, this.timer - dt);
        }
        else
        {
            this.peak = Math.max(sample, this.peak - this.decayRate * dt);
        }
        return this.peak;
    }
}

export function resolveProfileAccent(profile)
{
    switch (profile)
    {
        case 0: return [0.32, 0.78, 0.98, 1.0]; // Comfort Cyan
        case 1: return [0.24, 0.84, 0.55, 1.0]; // Sport Emerald (#3dd68c)
        case 2: return [0.98, 0.68, 0.18, 1.0]; // Track Amber
        default:return [0.96, 0.34, 0.52, 1.0]; // Drift Magenta-Coral
    }
}

export const GaugeComponents = {
    appendRoundedPanel(buf, p)
    {
        const pCol = p.primaryColor   || [0.09, 0.10, 0.12, 0.92];
        const sCol = p.secondaryColor || [0.22, 0.25, 0.30, 0.95];
        buf.appendRaw(
            p.centerX, p.centerY, 0.5 * p.widthPx, 0.5 * p.heightPx,
            pCol[0], pCol[1], pCol[2], pCol[3],
            sCol[0], sCol[1], sCol[2], sCol[3],
            PrimitiveCategory.RoundedBox, p.rotationRad || 0.0, p.cornerRadiusPx ?? 10.0, p.borderThicknessPx ?? 0.0,
            p.gradientMode ?? 0.0, p.haloRadiusPx ?? 0.0, p.dotMatrixPitchPx ?? 0.0, p.chamferCorners ? 1.0 : 0.0
        );
    },

    appendOrientedBar(buf, x0, y0, x1, y1, thicknessPx, color, cornerRadiusPx = 1.0, haloRadiusPx = 0.0)
    {
        const dx  = x1 - x0;
        const dy  = y1 - y0;
        const len = Math.hypot(dx, dy);
        if (len < 0.25) return;
        this.appendRoundedPanel(buf, {
            centerX: 0.5 * (x0 + x1),
            centerY: 0.5 * (y0 + y1),
            widthPx: len,
            heightPx: thicknessPx,
            cornerRadiusPx,
            rotationRad: Math.atan2(dy, dx),
            haloRadiusPx,
            primaryColor: color,
            secondaryColor: color,
        });
    },

    appendCircularArc(buf, p)
    {
        const bound = p.outerRadiusPx + (p.haloRadiusPx || 0.0) + 4.0;
        const c0 = p.startColor;
        const c1 = p.endColor || c0;
        buf.appendRaw(
            p.centerX, p.centerY, bound, bound,
            c0[0], c0[1], c0[2], c0[3],
            c1[0], c1[1], c1[2], c1[3],
            PrimitiveCategory.SweptCircularArc, p.filigreeMode || 0.0, p.innerRadiusPx, p.outerRadiusPx,
            p.startAngleRad, p.sweepAngleRad, p.haloRadiusPx || 0.0, p.roundCaps ? 1.0 : 0.0
        );
    },

    appendPolarTickRing(buf, p)
    {
        const bound = p.outerRadiusPx + 4.0;
        const nCol = p.normalTickColor  || [0.78, 0.82, 0.88, 0.90];
        const rCol = p.redlineTickColor || [0.96, 0.32, 0.32, 1.00];
        const redF = Math.min(0.995, Math.max(0.0, p.redlineStartFrac ?? 0.82));
        buf.appendRaw(
            p.centerX, p.centerY, bound, bound,
            nCol[0], nCol[1], nCol[2], nCol[3],
            rCol[0], rCol[1], rCol[2], rCol[3],
            PrimitiveCategory.PolarTickRing, p.tickHalfWidthPx ?? 1.4, p.majorInnerRadiusPx, p.outerRadiusPx,
            p.startAngleRad, p.sweepAngleRad, p.totalTickCount, (p.majorTickStride ?? 5) + redF
        );
    },

    appendTaperedNeedle(buf, p)
    {
        const nCol = p.needleColor || [1.0, 0.36, 0.28, 1.0];
        const tCol = p.trailColor  || [0.24, 0.84, 0.55, 0.30];
        const bCol = p.bossColor   || [0.12, 0.14, 0.17, 1.0];

        if (Math.abs(p.trailSweepRad || 0.0) > 0.015 && tCol[3] > 0.01)
        {
            this.appendCircularArc(buf, {
                centerX: p.centerX,
                centerY: p.centerY,
                innerRadiusPx: Math.max(p.innerStartRadiusPx ?? 18.0, p.tipRadiusPx * 0.55),
                outerRadiusPx: p.tipRadiusPx * 0.98,
                startAngleRad: p.angleRad - p.trailSweepRad,
                sweepAngleRad: p.trailSweepRad,
                haloRadiusPx: 6.0,
                startColor: [tCol[0], tCol[1], tCol[2], 0.02],
                endColor: tCol,
            });
        }

        const bound = p.tipRadiusPx + 10.0;
        buf.appendRaw(
            p.centerX, p.centerY, bound, bound,
            nCol[0], nCol[1], nCol[2], nCol[3],
            tCol[0], tCol[1], tCol[2], tCol[3],
            PrimitiveCategory.TaperedNeedle, p.angleRad, p.rootHalfWidthPx ?? 4.2, p.tipRadiusPx,
            0.0, 0.0, p.innerStartRadiusPx ?? 18.0, p.tipHalfWidthPx ?? 1.1
        );

        const bossR = p.bossRadiusPx ?? 16.0;
        if (bossR > 1.0)
        {
            this.appendRoundedPanel(buf, {
                centerX: p.centerX,
                centerY: p.centerY,
                widthPx: bossR * 2.0,
                heightPx: bossR * 2.0,
                cornerRadiusPx: bossR,
                borderThicknessPx: 2.0,
                haloRadiusPx: 4.0,
                primaryColor: bCol,
                secondaryColor: [nCol[0], nCol[1], nCol[2], 0.85],
            });
        }
    },

    appendChevronSignal(buf, cx, cy, armLen, strokeHw, apexOffset, rotRad, haloRad, col)
    {
        const b = Math.max(armLen, Math.abs(apexOffset)) + strokeHw + haloRad + 4.0;
        buf.appendRaw(
            cx, cy, b, b,
            col[0], col[1], col[2], col[3],
            col[0], col[1], col[2], col[3],
            PrimitiveCategory.ChevronSignal, rotRad, armLen, strokeHw,
            apexOffset, haloRad, 0.0, 0.0
        );
    },

    appendQuadraticBezier(buf, ax, ay, bx, by, cx, cy, halfThick, startCol, endCol)
    {
        const pad  = halfThick + 6.0;
        const minX = Math.min(ax, bx, cx) - pad;
        const maxX = Math.max(ax, bx, cx) + pad;
        const minY = Math.min(ay, by, cy) - pad;
        const maxY = Math.max(ay, by, cy) + pad;
        const midX = 0.5 * (minX + maxX);
        const midY = 0.5 * (minY + maxY);
        buf.appendRaw(
            midX, midY, 0.5 * (maxX - minX), 0.5 * (maxY - minY),
            startCol[0], startCol[1], startCol[2], startCol[3],
            endCol[0], endCol[1], endCol[2], endCol[3],
            PrimitiveCategory.QuadraticBezierCurve, ax - midX, ay - midY, halfThick,
            bx - midX, by - midY, cx - midX, cy - midY
        );
    },

    measureTextWidth(typeface, text, capHeightPx, spacingPx = 0.0, horizontalScale = 1.0)
    {
        if (!text || text.length === 0) return 0.0;
        let w = 0.0;
        for (let i = 0; i < text.length; i++)
        {
            w += typeface.metric(text[i]).advanceRatio * capHeightPx * horizontalScale;
            if (i + 1 < text.length) w += spacingPx;
        }
        return w;
    },

    appendText(buf, typeface, text, anchorX, centerY, capHeightPx, primaryCol, align = "left", spacingPx = 0.0, weightBias = 0.0, haloStrength = 0.0, haloCol = [0, 0, 0, 0], horizontalScale = 1.0)
    {
        if (!text || text.length === 0) return;
        const runW = this.measureTextWidth(typeface, text, capHeightPx, spacingPx, horizontalScale);
        let curX = anchorX;
        if (align === "center") curX -= 0.5 * runW;
        else if (align === "right") curX -= runW;

        const defaultRatio    = 1.0 / 0.72;
        const customFont      = Boolean(typeface.customActive);
        const effectiveWeight = (customFont && weightBias < 0.0) ? (weightBias * 0.22) : weightBias;

        for (let i = 0; i < text.length; i++)
        {
            const m         = typeface.metric(text[i]);
            const adv       = m.advanceRatio * capHeightPx * horizontalScale;
            const quadHalfY = 0.5 * capHeightPx * (m.quadHeightRatio ?? defaultRatio);
            const quadHalfX = 0.5 * capHeightPx * (m.quadWidthRatio ?? defaultRatio) * horizontalScale;
            if (m.populated)
            {
                buf.appendRaw(
                    curX + 0.5 * adv, centerY, quadHalfX, quadHalfY,
                    primaryCol[0], primaryCol[1], primaryCol[2], primaryCol[3],
                    haloCol[0], haloCol[1], haloCol[2], haloCol[3],
                    PrimitiveCategory.MsdfCharacter, 0.0, m.uvMinX, m.uvMinY,
                    m.uvMaxX, m.uvMaxY, effectiveWeight, haloStrength
                );
            }
            curX += adv + spacingPx;
        }
    },

    appendRollingSpeed(buf, typeface, speedVal, cx, cy, capHeightPx, digitCol, haloStrength = 0.0, haloCol = [0, 0, 0, 0])
    {
        const clamped  = Math.max(0.0, Math.min(999.0, speedVal));
        const baseInt  = Math.floor(clamped);
        const fracOnes = clamped - baseInt;
        const hundreds = Math.floor(baseInt / 100) % 10;
        const tens     = Math.floor(baseInt / 10) % 10;
        const ones     = baseInt % 10;
        const nextOnes = (ones + 1) % 10;

        const zeroRatio = typeface.customActive
            ? Math.max(0.76, typeface.metric("0").advanceRatio * 1.05)
            : 0.76;
        const pitch = capHeightPx * zeroRatio;
        const clipH = capHeightPx * 0.54;

        buf.pushClipRegion(cx - pitch * 1.85, cy - clipH, cx + pitch * 1.85, cy + clipH);

        const drawDigit = (d, slotX, offY, alphaScale) => {
            const col = [digitCol[0], digitCol[1], digitCol[2], digitCol[3] * alphaScale];
            this.appendText(buf, typeface, String(d % 10), slotX, cy + offY, capHeightPx, col, "center", 0.0, 0.04, haloStrength, haloCol);
        };

        if (baseInt >= 100) drawDigit(hundreds, cx - pitch, 0.0, 1.0);
        else drawDigit(0, cx - pitch, 0.0, 0.12);

        if (baseInt >= 10)
        {
            const tensFrac = (ones === 9) ? fracOnes : 0.0;
            drawDigit(tens, cx, -tensFrac * capHeightPx * 1.05, 1.0);
            if (tensFrac > 0.02) drawDigit((tens + 1) % 10, cx, (1.0 - tensFrac) * capHeightPx * 1.05, 1.0);
        }
        else drawDigit(0, cx, 0.0, 0.12);

        drawDigit(ones, cx + pitch, -fracOnes * capHeightPx * 1.05, 1.0);
        if (fracOnes > 0.02) drawDigit(nextOnes, cx + pitch, (1.0 - fracOnes) * capHeightPx * 1.05, 1.0);

        buf.popClipRegion();
    },

    appendSegmentedMeter(buf, cx, cy, widthPx, heightPx, segments, activeRatio, gapPx, radiusPx, vertical, startCol, endCol)
    {
        buf.appendRaw(
            cx, cy, 0.5 * widthPx, 0.5 * heightPx,
            startCol[0], startCol[1], startCol[2], startCol[3],
            endCol[0], endCol[1], endCol[2], endCol[3],
            PrimitiveCategory.SegmentedMeter, 0.0, segments, activeRatio,
            gapPx, radiusPx, vertical ? 1.0 : 0.0, 0.0
        );
    },

    appendCollimatedReticle(buf, cx, cy, outerR, strokeHw, dotX, dotY, dotR, ringCol, dotCol)
    {
        const b = outerR * 1.18 + dotR + 6.0;
        buf.appendRaw(
            cx, cy, b, b,
            ringCol[0], ringCol[1], ringCol[2], ringCol[3],
            dotCol[0], dotCol[1], dotCol[2], dotCol[3],
            PrimitiveCategory.CollimatedReticle, 0.0, outerR, strokeHw,
            dotX, dotY, dotR, 0.0
        );
    },

    appendOscilloscopeStrip(buf, cx, cy, widthPx, heightPx, rowV, halfWidthPx, underfillAlpha, lowCol, highCol)
    {
        buf.appendRaw(
            cx, cy, 0.5 * widthPx, 0.5 * heightPx,
            lowCol[0], lowCol[1], lowCol[2], lowCol[3],
            highCol[0], highCol[1], highCol[2], highCol[3],
            PrimitiveCategory.OscilloscopeStrip, 0.0, rowV, halfWidthPx,
            underfillAlpha, 0.0, 0.0, 0.0
        );
    },

    appendAuxiliaryCameraRegion(buf, cx, cy, widthPx, heightPx, radiusPx, guideLines, tintCol = [1, 1, 1, 1])
    {
        buf.appendRaw(
            cx, cy, 0.5 * widthPx, 0.5 * heightPx,
            tintCol[0], tintCol[1], tintCol[2], tintCol[3],
            tintCol[0], tintCol[1], tintCol[2], tintCol[3],
            PrimitiveCategory.AuxiliaryCameraRegion, 0.0, radiusPx, guideLines ? 1.0 : 0.0,
            0.0, 0.0, 0.0, 0.0
        );
    },

    appendStudioMeshViewport(buf, cx, cy, widthPx, heightPx, radiusPx, transparentStage = false, vignetteStrength = 0.0, tintCol = [1, 1, 1, 1])
    {
        buf.appendRaw(
            cx, cy, 0.5 * widthPx, 0.5 * heightPx,
            tintCol[0], tintCol[1], tintCol[2], tintCol[3],
            tintCol[0], tintCol[1], tintCol[2], tintCol[3],
            PrimitiveCategory.AuxiliaryCameraRegion, 0.0, radiusPx, vignetteStrength,
            transparentStage ? 1.0 : 0.0, 1.0, 0.0, 0.0
        );
    },

    appendChassisSilhouette(buf, cx, cy, widthPx, heightPx, fillCol, outlineCol)
    {
        buf.appendRaw(
            cx, cy, 0.5 * widthPx, 0.5 * heightPx,
            fillCol[0], fillCol[1], fillCol[2], fillCol[3],
            outlineCol[0], outlineCol[1], outlineCol[2], outlineCol[3],
            PrimitiveCategory.ChassisThermalZone, 0.0, 0.0, 0.0,
            0.0, 0.0, 0.0, 0.0
        );
    },

    appendComplicationGlyph(buf, variant, cx, cy, widthPx, heightPx, primaryCol, secondaryCol = [1, 1, 1, 1], rotRad = 0.0, paramA = 0.0, paramB = 0.0, paramC = 0.0, paramD = 0.0)
    {
        buf.appendRaw(
            cx, cy, 0.5 * widthPx, 0.5 * heightPx,
            primaryCol[0], primaryCol[1], primaryCol[2], primaryCol[3],
            secondaryCol[0], secondaryCol[1], secondaryCol[2], secondaryCol[3],
            PrimitiveCategory.ComplicationGlyph, rotRad, variant, paramA,
            paramB, paramC, paramD, 0.0
        );
    },

    appendInteractiveButton(buf, typeface, cx, cy, w, h, label, sublabel, active, hovered, accentCol)
    {
        const bg = active
            ? [accentCol[0] * 0.22, accentCol[1] * 0.24, accentCol[2] * 0.24, 0.96]
            : (hovered ? [0.16, 0.18, 0.22, 0.96] : [0.10, 0.11, 0.14, 0.92]);
        const border = active
            ? accentCol
            : (hovered ? [0.45, 0.50, 0.58, 0.95] : [0.22, 0.25, 0.30, 0.85]);

        this.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy, widthPx: w, heightPx: h,
            cornerRadiusPx: 10.0,
            borderThicknessPx: active ? 2.0 : 1.2,
            haloRadiusPx: active ? 8.0 : (hovered ? 4.0 : 0.0),
            primaryColor: bg,
            secondaryColor: border,
        });

        const textCol = active ? [0.98, 1.0, 0.99, 1.0] : [0.86, 0.89, 0.93, 0.96];
        if (!sublabel)
        {
            this.appendText(buf, typeface, label, cx, cy, 15.0, textCol, "center", 0.8, 0.02);
        }
        else
        {
            this.appendText(buf, typeface, label, cx, cy - 8.0, 14.5, textCol, "center", 0.7, 0.02);
            const subCol = active ? accentCol : [0.58, 0.62, 0.69, 0.92];
            this.appendText(buf, typeface, sublabel, cx, cy + 11.0, 11.0, subCol, "center", 0.5);
        }
    },
};
