/*============================================================================================================================================
                                                  REUSABLECLUSTERWIDGETS.JS
============================================================================================================================================*/
// 🧩 Modular reusable WebGL2 automotive gauge, dial, ribbon, gear, status & telemetry UI widgets mirroring ReusableClusterWidgets.cpp

import { GaugeComponents } from "./ModularGaugeComponents.js";

const kPi       = Math.PI;
const kDegToRad = Math.PI / 180.0;

export const ReusableClusterWidgets = {
    resolveDriveProfileTitle(profile)
    {
        const titles = ["COMFORT", "SPORT", "TRACK", "DRIFT"];
        return titles[profile] || "SPORT";
    },

    formatTransmissionGearLabel(activeGear)
    {
        if (activeGear < 0) return "R";
        if (activeGear === 0) return "N";
        return String(Math.min(99, Math.max(1, Math.round(activeGear))));
    },

    convertDigitsToChiseledCodes(str)
    {
        let out = "";
        for (let i = 0; i < str.length; i++)
        {
            const ch   = str[i];
            const code = ch.charCodeAt(0);
            if (code >= 48 && code <= 57) out += String.fromCharCode(16 + (code - 48));
            else if (ch === "R") out += String.fromCharCode(26);
            else if (ch === "N") out += String.fromCharCode(27);
            else out += ch;
        }
        return out;
    },

    appendFuelDispenserIcon(buf, cx, cy, scale, foregroundTint, cutoutTint, enableLeftDoorArrow)
    {
        if (enableLeftDoorArrow)
        {
            GaugeComponents.appendChevronSignal(
                buf, cx - 15.5 * scale, cy + 1.0 * scale,
                4.2 * scale, 1.5 * scale, 2.8 * scale, kPi, 0.0, foregroundTint);
        }
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy,
            widthPx: 15.0 * scale, heightPx: 22.0 * scale,
            cornerRadiusPx: 2.4 * scale,
            primaryColor: foregroundTint, secondaryColor: foregroundTint,
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy - 5.2 * scale,
            widthPx: 10.2 * scale, heightPx: 6.6 * scale,
            cornerRadiusPx: 1.2 * scale,
            primaryColor: cutoutTint, secondaryColor: cutoutTint,
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy + 11.6 * scale,
            widthPx: 19.0 * scale, heightPx: 2.6 * scale,
            cornerRadiusPx: 1.0 * scale,
            primaryColor: foregroundTint, secondaryColor: foregroundTint,
        });
        GaugeComponents.appendQuadraticBezier(
            buf,
            cx + 7.2 * scale, cy - 1.5 * scale,
            cx + 14.5 * scale, cy + 8.5 * scale,
            cx + 12.2 * scale, cy - 6.5 * scale,
            1.15 * scale, foregroundTint, foregroundTint);
        GaugeComponents.appendOrientedBar(
            buf,
            cx + 12.2 * scale, cy - 6.5 * scale,
            cx + 9.2 * scale, cy - 10.2 * scale,
            2.1 * scale, foregroundTint, 0.8 * scale);
    },

    appendCoolantThermometerIcon(buf, cx, cy, scale, foregroundTint)
    {
        GaugeComponents.appendOrientedBar(buf, cx, cy - 11.5 * scale, cx, cy + 2.5 * scale, 2.6 * scale, foregroundTint, 1.2 * scale);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy + 3.2 * scale,
            widthPx: 6.4 * scale, heightPx: 6.4 * scale,
            cornerRadiusPx: 3.2 * scale,
            primaryColor: foregroundTint, secondaryColor: foregroundTint,
        });
        for (let i = 0; i < 3; i++)
        {
            const ty = cy - (9.5 - i * 3.8) * scale;
            GaugeComponents.appendOrientedBar(buf, cx + 1.2 * scale, ty, cx + 5.8 * scale, ty, 1.6 * scale, foregroundTint, 0.6 * scale);
        }
        for (let row = 0; row < 2; row++)
        {
            const wy = cy + (7.8 + row * 4.2) * scale;
            GaugeComponents.appendQuadraticBezier(buf, cx - 11.5 * scale, wy, cx - 5.8 * scale, wy - 2.4 * scale, cx, wy, 1.05 * scale, foregroundTint, foregroundTint);
            GaugeComponents.appendQuadraticBezier(buf, cx, wy, cx + 5.8 * scale, wy + 2.4 * scale, cx + 11.5 * scale, wy, 1.05 * scale, foregroundTint, foregroundTint);
        }
    },

    appendSegmentedLevelBar(buf, desc)
    {
        const clampedFill  = Math.max(0.0, Math.min(1.0, desc.normalizedFill01));
        const segmentCount = desc.segmentCount ?? 4;
        const activeTint   = desc.activeTint   || [0.84, 0.87, 0.91, 0.98];
        const inactiveTint = desc.inactiveTint || [0.24, 0.26, 0.30, 0.90];

        for (let i = 0; i < segmentCount; i++)
        {
            const lit = (clampedFill * segmentCount > i + 0.15);
            const col = lit ? activeTint : inactiveTint;
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: desc.originX + i * desc.segmentPitchPx,
                centerY: desc.centerY,
                widthPx: desc.segmentWidthPx,
                heightPx: desc.segmentHeightPx,
                cornerRadiusPx: 1.0,
                primaryColor: col,
                secondaryColor: col,
            });
        }
        const underlineY = desc.centerY + (desc.underlineOffsetY ?? 8.0);
        if (desc.enableLeftUnderline)
        {
            GaugeComponents.appendOrientedBar(buf, desc.leftUnderlineStartX, underlineY, desc.leftUnderlineEndX, underlineY, 3.2, desc.leftUnderlineTint, 0.8);
        }
        if (desc.enableRightUnderline)
        {
            GaugeComponents.appendOrientedBar(buf, desc.rightUnderlineStartX, underlineY, desc.rightUnderlineEndX, underlineY, 3.2, desc.rightUnderlineTint, 0.8);
        }
    },

    appendCurvedFlankGauge(buf, desc)
    {
        const spanRad = desc.bottomAngleRad - desc.topAngleRad;
        GaugeComponents.appendCircularArc(buf, {
            centerX: desc.arcCenterX,
            centerY: desc.arcCenterY,
            innerRadiusPx: desc.arcRadiusPx - 1.5,
            outerRadiusPx: desc.arcRadiusPx + 1.5,
            startAngleRad: desc.topAngleRad,
            sweepAngleRad: spanRad,
            startColor: desc.trackTint,
            endColor: desc.trackTint,
        });
        for (const er of [desc.topAngleRad, desc.bottomAngleRad])
        {
            const ex = desc.arcCenterX + Math.cos(er) * desc.arcRadiusPx;
            const ey = desc.arcCenterY + Math.sin(er) * desc.arcRadiusPx;
            GaugeComponents.appendOrientedBar(buf, ex + desc.tickLeftOffsetPx, ey, ex + desc.tickRightOffsetPx, ey, 2.0, desc.trackTint, 0.6);
        }
        if (!desc.suppressNearZero || desc.normalizedFill01 > 0.01)
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: desc.arcCenterX,
                centerY: desc.arcCenterY,
                innerRadiusPx: desc.arcRadiusPx - desc.fillHalfWidthPx,
                outerRadiusPx: desc.arcRadiusPx + desc.fillHalfWidthPx,
                startAngleRad: desc.bottomAngleRad,
                sweepAngleRad: -spanRad * desc.normalizedFill01,
                haloRadiusPx: desc.fillGlareRadiusPx,
                startColor: desc.activeFillTint,
                endColor: desc.activeFillTint,
            });
        }
    },

    appendCurvedSegmentArc(buf, desc)
    {
        const clampedRatio = Math.max(0.0, Math.min(1.0, desc.normalizedFill01));
        const segmentCount = desc.segmentCount ?? 4;
        const inactiveTint = desc.inactiveTint || [0.12, 0.20, 0.26, 0.85];
        for (let seg = 0; seg < segmentCount; seg++)
        {
            const a0  = (desc.originAngleDeg + seg * desc.stepAngleDeg) * kDegToRad;
            const lit = (clampedRatio * segmentCount > seg + 0.15);
            const col = lit ? desc.activeTint : inactiveTint;
            GaugeComponents.appendCircularArc(buf, {
                centerX: desc.centerX,
                centerY: desc.centerY,
                innerRadiusPx: desc.innerRadiusPx,
                outerRadiusPx: desc.outerRadiusPx,
                startAngleRad: a0,
                sweepAngleRad: desc.segmentSweepDeg * kDegToRad,
                haloRadiusPx: lit ? 4.0 : 0.0,
                startColor: col,
                endColor: col,
            });
        }
    },

    appendAdjacentGearRow(buf, typeface, activeGear, cx, cy, activeTint, adjacentTint)
    {
        let prevG = "";
        const curG = this.formatTransmissionGearLabel(activeGear);
        let nextG = "";
        if (activeGear === 0) { prevG = "R"; nextG = "1"; }
        else if (activeGear < 0) { nextG = "N"; }
        else
        {
            prevG = this.formatTransmissionGearLabel(activeGear - 1);
            if (activeGear < 8) nextG = this.formatTransmissionGearLabel(activeGear + 1);
        }
        if (prevG) GaugeComponents.appendText(buf, typeface, prevG, cx - 38.0, cy + 2.0, 18.0, adjacentTint, "center", 0.0, 0.0, 0.0, [0, 0, 0, 0], 0.72);
        GaugeComponents.appendText(buf, typeface, curG, cx, cy, 34.0, activeTint, "center", 0.0, 0.04, 0.0, [0, 0, 0, 0], 0.72);
        if (nextG) GaugeComponents.appendText(buf, typeface, nextG, cx + 38.0, cy + 2.0, 18.0, adjacentTint, "center", 0.0, 0.0, 0.0, [0, 0, 0, 0], 0.72);
    },

    appendConcentricSportDial(buf, typeface, desc)
    {
        const dialCx     = desc.centerX;
        const dialCy     = desc.centerY;
        const sportCoral = desc.accentTint || [0.95, 0.31, 0.21, 1.0];

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: dialCx, centerY: dialCy, widthPx: 464.0, heightPx: 464.0,
            cornerRadiusPx: 232.0, gradientMode: 3.0,
            primaryColor: [0.125, 0.155, 0.192, 0.65], secondaryColor: [0.050, 0.058, 0.072, 0.0],
        });

        GaugeComponents.appendCircularArc(buf, {
            centerX: dialCx, centerY: dialCy, innerRadiusPx: 216.0, outerRadiusPx: 218.0,
            startAngleRad: 142.0 * kDegToRad, sweepAngleRad: 256.0 * kDegToRad,
            startColor: [0.25, 0.31, 0.38, 0.80], endColor: [0.25, 0.31, 0.38, 0.80],
        });
        for (const endDeg of [142.0, 398.0])
        {
            const rad = endDeg * kDegToRad;
            GaugeComponents.appendOrientedBar(
                buf,
                dialCx + Math.cos(rad) * 209.0, dialCy + Math.sin(rad) * 209.0,
                dialCx + Math.cos(rad) * 218.0, dialCy + Math.sin(rad) * 218.0,
                1.6, [0.27, 0.34, 0.41, 0.82], 0.6);
        }

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: dialCx, centerY: dialCy, widthPx: 372.0, heightPx: 372.0,
            cornerRadiusPx: 186.0, borderThicknessPx: 1.6, gradientMode: 3.0,
            primaryColor: [0.094, 0.114, 0.142, 0.96], secondaryColor: [0.15, 0.19, 0.24, 0.72],
        });

        const slateRing = [0.45, 0.55, 0.63, 0.95];
        GaugeComponents.appendCircularArc(buf, {
            centerX: dialCx, centerY: dialCy, innerRadiusPx: 168.5, outerRadiusPx: 172.5,
            startAngleRad: 136.0 * kDegToRad, sweepAngleRad: 268.0 * kDegToRad,
            startColor: slateRing, endColor: slateRing,
        });
        for (const endDeg of [136.0, 404.0])
        {
            const rad = endDeg * kDegToRad;
            GaugeComponents.appendOrientedBar(
                buf,
                dialCx + Math.cos(rad) * 158.0, dialCy + Math.sin(rad) * 158.0,
                dialCx + Math.cos(rad) * 172.5, dialCy + Math.sin(rad) * 172.5,
                2.4, slateRing, 0.8);
        }

        GaugeComponents.appendCircularArc(buf, {
            centerX: dialCx, centerY: dialCy, innerRadiusPx: 175.0, outerRadiusPx: 194.0,
            startAngleRad: 114.0 * kDegToRad, sweepAngleRad: 21.0 * kDegToRad,
            startColor: [0.45, 0.54, 0.62, 0.92], endColor: [0.49, 0.58, 0.66, 0.95],
        });

        const maxRpm    = Math.max(1000.0, desc.maximumRpm);
        const rpmEff    = Math.max(0.0, Math.min(1.0, (desc.smoothedRpm - 750.0) / Math.max(1000.0, maxRpm - 750.0)));
        const startRad  = 135.5 * kDegToRad;
        const sweepRad  = 268.5 * kDegToRad;
        const needleRad = startRad + sweepRad * rpmEff;

        if (rpmEff > 0.012)
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: dialCx, centerY: dialCy, innerRadiusPx: 166.5, outerRadiusPx: 174.0,
                startAngleRad: startRad, sweepAngleRad: sweepRad * rpmEff, haloRadiusPx: 6.0,
                startColor: [0.56, 0.72, 0.86, 0.92], endColor: sportCoral,
            });
        }

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: dialCx, centerY: dialCy - 157.0, widthPx: 4.2, heightPx: 4.2,
            cornerRadiusPx: 2.1, primaryColor: sportCoral, secondaryColor: sportCoral,
        });
        GaugeComponents.appendText(
            buf, typeface, this.resolveDriveProfileTitle(desc.driveProfile),
            dialCx, dialCy - 134.0, 21.0, sportCoral, "center", 1.0, 0.03, 0.28, sportCoral, 0.72);

        const brkTint = [0.22, 0.27, 0.33, 0.88];
        GaugeComponents.appendOrientedBar(buf, dialCx - 58.0, dialCy - 86.0, dialCx + 58.0, dialCy - 86.0, 1.5, brkTint, 0.5);
        GaugeComponents.appendOrientedBar(buf, dialCx - 58.0, dialCy - 86.0, dialCx - 58.0, dialCy - 79.0, 1.5, brkTint, 0.5);
        GaugeComponents.appendOrientedBar(buf, dialCx + 58.0, dialCy - 86.0, dialCx + 58.0, dialCy - 79.0, 1.5, brkTint, 0.5);

        GaugeComponents.appendOrientedBar(buf, dialCx - 58.0, dialCy + 70.0, dialCx + 58.0, dialCy + 70.0, 1.5, brkTint, 0.5);
        GaugeComponents.appendOrientedBar(buf, dialCx - 58.0, dialCy + 63.0, dialCx - 58.0, dialCy + 70.0, 1.5, brkTint, 0.5);
        GaugeComponents.appendOrientedBar(buf, dialCx + 58.0, dialCy + 63.0, dialCx + 58.0, dialCy + 70.0, 1.5, brkTint, 0.5);

        GaugeComponents.appendOrientedBar(buf, dialCx - 142.0, dialCy - 2.0, dialCx - 86.0, dialCy - 2.0, 1.5, brkTint, 0.5);
        GaugeComponents.appendOrientedBar(buf, dialCx + 86.0, dialCy - 2.0, dialCx + 142.0, dialCy - 2.0, 1.5, brkTint, 0.5);

        GaugeComponents.appendText(
            buf, typeface, String(Math.max(0, Math.round(desc.smoothedSpeedKph))),
            dialCx, dialCy - 16.0, 96.0, [0.98, 0.99, 1.0, 1.0],
            "center", 1.5, 0.038, 0.16, [0.75, 0.86, 0.98, 0.5], 0.66);
        GaugeComponents.appendText(
            buf, typeface, "km/h",
            dialCx, dialCy + 46.0, 17.5, [0.84, 0.88, 0.93, 0.94],
            "center", 1.8, 0.0, 0.0, [0, 0, 0, 0], 0.82);

        this.appendAdjacentGearRow(
            buf, typeface, desc.activeGear, dialCx, dialCy + 143.0,
            [0.98, 0.99, 1.0, 1.0], [0.34, 0.40, 0.47, 0.88]);

        GaugeComponents.appendTaperedNeedle(buf, {
            centerX: dialCx, centerY: dialCy, angleRad: needleRad,
            innerStartRadiusPx: 130.0, tipRadiusPx: 205.0,
            rootHalfWidthPx: 3.4, tipHalfWidthPx: 2.2, bossRadiusPx: 0.0,
            needleColor: sportCoral, trailColor: [sportCoral[0], sportCoral[1], sportCoral[2], 0.0],
        });
    },

    appendLateralLoadTarget(buf, typeface, desc)
    {
        const gCx        = desc.centerX;
        const gCy        = desc.centerY;
        const outerGR    = desc.outerRadiusPx;
        const sportCoral = desc.accentTint || [0.95, 0.31, 0.21, 1.0];

        GaugeComponents.appendText(
            buf, typeface, "G METER", desc.titleAnchorX, desc.titleCenterY, 27.0,
            [0.96, 0.98, 1.0, 1.0], "left", 2.2, 0.025, 0.0, [0, 0, 0, 0], 0.75);

        for (const r of [outerGR, outerGR * 0.67, outerGR * 0.34])
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: gCx, centerY: gCy, innerRadiusPx: r - 0.7, outerRadiusPx: r + 0.7,
                startAngleRad: 0.0, sweepAngleRad: 6.2830,
                startColor: [0.18, 0.22, 0.27, 0.88], endColor: [0.18, 0.22, 0.27, 0.88],
            });
        }
        const axisCol = [0.32, 0.38, 0.45, 0.88];
        GaugeComponents.appendOrientedBar(buf, gCx - outerGR - 12.0, gCy, gCx + outerGR + 12.0, gCy, 1.3, axisCol, 0.5);
        GaugeComponents.appendOrientedBar(buf, gCx, gCy - outerGR - 12.0, gCx, gCy + outerGR + 12.0, 1.3, axisCol, 0.5);

        const fmtComma1 = (v) => {
            const tenths = Math.max(0, Math.min(99, Math.round(Math.abs(v) * 10)));
            return `${Math.floor(tenths / 10)},${tenths % 10}`;
        };
        const dimG = [0.43, 0.49, 0.56, 0.92];
        GaugeComponents.appendText(buf, typeface, fmtComma1(Math.max(0.0, -desc.smoothedLongitudinalG)), gCx, gCy - outerGR - 28.0, 17.5, dimG, "center", 0.6, 0.0, 0.0, [0, 0, 0, 0], 0.76);
        GaugeComponents.appendText(buf, typeface, fmtComma1(Math.max(0.0,  desc.smoothedLongitudinalG)), gCx, gCy + outerGR + 28.0, 17.5, dimG, "center", 0.6, 0.0, 0.0, [0, 0, 0, 0], 0.76);
        GaugeComponents.appendText(buf, typeface, fmtComma1(Math.max(0.0, -desc.smoothedLateralG)),      gCx - outerGR - 20.0, gCy, 17.5, dimG, "right",  0.6, 0.0, 0.0, [0, 0, 0, 0], 0.76);
        GaugeComponents.appendText(buf, typeface, fmtComma1(Math.max(0.0,  desc.smoothedLateralG)),      gCx + outerGR + 20.0, gCy, 17.5, dimG, "left",   0.6, 0.0, 0.0, [0, 0, 0, 0], 0.76);

        const puckX = gCx + Math.max(-1.5, Math.min(1.5, desc.smoothedLateralG)) * (outerGR / 1.5);
        const puckY = gCy - Math.max(-1.5, Math.min(1.5, desc.smoothedLongitudinalG)) * (outerGR / 1.5);
        GaugeComponents.appendCircularArc(buf, {
            centerX: puckX, centerY: puckY, innerRadiusPx: 16.5, outerRadiusPx: 18.4,
            startAngleRad: 0.0, sweepAngleRad: 6.2830,
            startColor: sportCoral, endColor: sportCoral,
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: puckX, centerY: puckY, widthPx: 23.0, heightPx: 23.0,
            cornerRadiusPx: 11.5, haloRadiusPx: 9.0,
            primaryColor: sportCoral, secondaryColor: sportCoral,
        });

        const peakHund = Math.max(0, Math.min(999, Math.round(desc.peakCombinedG * 100)));
        const maxGStr  = `${Math.floor(peakHund / 100)},${String(peakHund % 100).padStart(2, "0")} G`;
        GaugeComponents.appendText(buf, typeface, "MAX", gCx - 38.0, desc.peakReadoutCenterY, 18.0, sportCoral, "right", 1.4, 0.025, 0.0, [0, 0, 0, 0], 0.76);
        GaugeComponents.appendText(buf, typeface, maxGStr, gCx - 22.0, desc.peakReadoutCenterY - 3.0, 27.5, [0.97, 0.98, 1.0, 1.0], "left", 1.6, 0.035, 0.0, [0, 0, 0, 0], 0.74);
    },

    appendVerticalIndicatorColumn(buf, desc)
    {
        const midIdx = 0.5 * Math.max(0, desc.totalCount - 1);
        for (let d = 0; d < desc.totalCount; d++)
        {
            const active = (d === desc.activeIndex);
            const col    = active ? [0.98, 0.99, 1.0, 1.0] : [0.36, 0.42, 0.48, 0.85];
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: desc.centerX,
                centerY: desc.centerY + (d - midIdx) * desc.verticalStepPx,
                widthPx: active ? 8.5 : 7.0,
                heightPx: active ? 8.5 : 7.0,
                cornerRadiusPx: 4.5,
                haloRadiusPx: active ? 4.0 : 0.0,
                primaryColor: col,
                secondaryColor: col,
            });
        }
    },

    evaluateCurvedRibbonRails(uRaw)
    {
        const u = Math.max(0.0, Math.min(7.0, uRaw));
        if (u <= 2.5)
        {
            const t = u / 2.5;
            return {
                tx: 62.0  + (227.0 - 62.0)  * t,
                ty: 382.0 + (172.0 - 382.0) * t,
                bx: 88.0  + (278.0 - 88.0)  * t,
                by: 404.0 + (224.0 - 404.0) * t,
            };
        }
        if (u <= 4.0)
        {
            const t  = (u - 2.5) / 1.5;
            const om = 1.0 - t;
            return {
                tx: om * om * 227.0 + 2.0 * om * t * 325.0 + t * t * 434.0,
                ty: om * om * 172.0 + 2.0 * om * t * 48.0  + t * t * 48.0,
                bx: om * om * 278.0 + 2.0 * om * t * 350.0 + t * t * 434.0,
                by: om * om * 224.0 + 2.0 * om * t * 156.0 + t * t * 156.0,
            };
        }
        const dx = (u - 4.0) * 204.0;
        return { tx: 434.0 + dx, ty: 48.0, bx: 434.0 + dx, by: 156.0 };
    },

    appendCurvedRibbonTachometer(buf, typeface, desc)
    {
        const rpmUnits    = Math.max(0.0, Math.min(7.0, desc.smoothedRpm / 1000.0));
        const orangeRail  = [0.90, 0.45, 0.17, 0.98];
        const dimRampRail = [0.36, 0.20, 0.10, 0.72];
        const greyCell    = [0.45, 0.47, 0.51, 0.90];

        for (let cell = 4; cell < 7; cell++)
        {
            const xl = 434.0 + (cell - 4) * 204.0 + 4.0;
            const xr = 434.0 + (cell - 3) * 204.0 - 4.0;
            GaugeComponents.appendOrientedBar(buf, xl, 48.0,  xr, 48.0,  1.6, greyCell, 0.5);
            GaugeComponents.appendOrientedBar(buf, xl, 156.0, xr, 156.0, 1.6, greyCell, 0.5);
            GaugeComponents.appendOrientedBar(buf, xl, 48.0,  xl, 156.0, 1.5, greyCell, 0.5);
            GaugeComponents.appendOrientedBar(buf, xr, 48.0,  xr, 156.0, 1.5, greyCell, 0.5);
        }

        if (rpmUnits > 0.04)
        {
            const curvedEnd = Math.min(rpmUnits, 4.0);
            const steps     = 24;
            for (let s = 0; s < steps; s++)
            {
                const u0 = curvedEnd * (s / steps);
                const u1 = curvedEnd * ((s + 1) / steps);
                if (u1 - u0 < 0.01) continue;
                const p0 = this.evaluateCurvedRibbonRails(u0);
                const p1 = this.evaluateCurvedRibbonRails(u1);
                const mx0 = 0.5 * (p0.tx + p0.bx), my0 = 0.5 * (p0.ty + p0.by);
                const mx1 = 0.5 * (p1.tx + p1.bx), my1 = 0.5 * (p1.ty + p1.by);
                const sdx = mx1 - mx0, sdy = my1 - my0;
                const spanLen = Math.hypot(sdx, sdy) + 1.5;
                const rotAng  = Math.atan2(sdy, sdx);
                const nx      = -Math.sin(rotAng), ny = Math.cos(rotAng);
                const perp0   = Math.abs((p0.bx - p0.tx) * nx + (p0.by - p0.ty) * ny);
                const perp1   = Math.abs((p1.bx - p1.tx) * nx + (p1.by - p1.ty) * ny);
                const bandH   = Math.max(6.0, Math.min(perp0, perp1) - 8.0);
                const fade    = Math.max(0.08, Math.min(1.0, (u1 - 0.8) / 2.8));
                const col     = [0.42 * fade, 0.28 * fade, 0.16 * fade, 0.90 * fade];

                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: 0.5 * (mx0 + mx1), centerY: 0.5 * (my0 + my1),
                    widthPx: spanLen, heightPx: bandH, cornerRadiusPx: 2.0,
                    rotationRad: rotAng, dotMatrixPitchPx: 4.5,
                    primaryColor: col, secondaryColor: col,
                });
            }

            if (rpmUnits > 4.0)
            {
                const hw  = Math.max(2.0, (rpmUnits - 4.0) * 204.0);
                const col = [0.44, 0.30, 0.17, 0.95];
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: 434.0 + 0.5 * hw, centerY: 102.0,
                    widthPx: hw, heightPx: 102.0, cornerRadiusPx: 1.5,
                    dotMatrixPitchPx: 4.5, primaryColor: col, secondaryColor: col,
                });
            }
        }

        for (let band = 0; band < 7; band++)
        {
            const b0       = band + 0.035;
            const b1       = band + 1.0 - 0.035;
            const subSteps = 6;
            for (let st = 0; st < subSteps; st++)
            {
                const u0   = b0 + (b1 - b0) * (st / subSteps);
                const u1   = b0 + (b1 - b0) * ((st + 1) / subSteps);
                const p0   = this.evaluateCurvedRibbonRails(u0);
                const p1   = this.evaluateCurvedRibbonRails(u1);
                const midU = 0.5 * (u0 + u1);
                if (midU <= rpmUnits)
                {
                    const w    = Math.max(0.26, Math.min(1.0, (midU - 0.2) / 2.8));
                    const pCol = [orangeRail[0] * w, orangeRail[1] * w, orangeRail[2] * w, 0.55 + 0.45 * w];
                    GaugeComponents.appendOrientedBar(buf, p0.tx, p0.ty, p1.tx, p1.ty, 1.6 + 1.1 * w, pCol, 1.0, 2.5 * w);
                    GaugeComponents.appendOrientedBar(buf, p0.bx, p0.by, p1.bx, p1.by, 1.6 + 1.1 * w, pCol, 1.0, 2.5 * w);
                }
                else if (band < 4)
                {
                    GaugeComponents.appendOrientedBar(buf, p0.tx, p0.ty, p1.tx, p1.ty, 1.5, dimRampRail, 0.6);
                    GaugeComponents.appendOrientedBar(buf, p0.bx, p0.by, p1.bx, p1.by, 1.5, dimRampRail, 0.6);
                }
            }
            const divU = band + 1.0;
            if (divU < 6.9 && divU < rpmUnits - 0.04)
            {
                const dp = this.evaluateCurvedRibbonRails(divU);
                GaugeComponents.appendOrientedBar(buf, dp.tx, dp.ty + 5.0, dp.bx, dp.by - 5.0, 2.2, [0.05, 0.04, 0.04, 0.88], 0.5);
            }
        }

        {
            const cp     = this.evaluateCurvedRibbonRails(rpmUnits);
            const midX   = 0.5 * (cp.tx + cp.bx);
            const midY   = 0.5 * (cp.ty + cp.by);
            const barLen = Math.hypot(cp.bx - cp.tx, cp.by - cp.ty);
            const barAng = Math.atan2(cp.by - cp.ty, cp.bx - cp.tx) - 0.5 * kPi;

            GaugeComponents.appendRoundedPanel(buf, {
                centerX: midX - 3.0, centerY: midY,
                widthPx: 26.0, heightPx: barLen + 10.0,
                cornerRadiusPx: 6.0, rotationRad: barAng, haloRadiusPx: 20.0,
                primaryColor: [1.0, 0.56, 0.16, 0.44], secondaryColor: [1.0, 0.56, 0.16, 0.44],
            });
            const hdx = -Math.cos(barAng) * 20.0;
            const hdy = -Math.sin(barAng) * 20.0;
            GaugeComponents.appendOrientedBar(buf, cp.tx + hdx, cp.ty + hdy, cp.tx + 4.0, cp.ty, 3.2, [1.0, 0.72, 0.32, 0.98], 1.0, 6.0);
            GaugeComponents.appendOrientedBar(buf, cp.bx + hdx, cp.by + hdy, cp.bx + 4.0, cp.by, 3.2, [1.0, 0.72, 0.32, 0.98], 1.0, 6.0);
            GaugeComponents.appendOrientedBar(buf, cp.tx, cp.ty, cp.bx, cp.by, 11.5, [1.0, 0.99, 0.96, 1.0], 1.6, 11.0);
        }

        for (let sc = 1; sc <= 7; sc++)
        {
            const sp = this.evaluateCurvedRibbonRails(sc);
            let nCol = [0.85, 0.87, 0.91, 0.96];
            if (sc === 1)      nCol = [0.30, 0.32, 0.36, 0.90];
            else if (sc === 2) nCol = [0.45, 0.48, 0.52, 0.92];
            else if (sc === 3) nCol = [0.66, 0.69, 0.74, 0.95];
            else if (sc === 7) nCol = [0.82, 0.18, 0.18, 1.00];
            GaugeComponents.appendText(
                buf, typeface, this.convertDigitsToChiseledCodes(String(sc)),
                sp.bx + (sc <= 3 ? -8.0 : 0.0), sp.by + (sc <= 2 ? 28.0 : 26.0),
                sc <= 2 ? 22.0 : 25.0, nCol, "center", 0.0, 0.01, 0.0, [0, 0, 0, 0], 1.04);
        }

        const flashOn = Boolean(desc.redlineAlertActive);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 1146.0, centerY: 102.0, widthPx: 184.0, heightPx: 108.0,
            cornerRadiusPx: 1.5, borderThicknessPx: 2.0, dotMatrixPitchPx: 4.4,
            haloRadiusPx: flashOn ? 14.0 : 0.0,
            primaryColor: flashOn ? [0.78, 0.14, 0.16, 0.98] : [0.38, 0.07, 0.08, 0.96],
            secondaryColor: flashOn ? [1.00, 0.26, 0.24, 1.00] : [0.66, 0.13, 0.14, 0.98],
        });
        const roundedRpm = Math.max(0, Math.round(desc.smoothedRpm / 10.0) * 10);
        GaugeComponents.appendText(
            buf, typeface, this.convertDigitsToChiseledCodes(String(roundedRpm)),
            1224.0, 84.0, 36.0, [0.96, 0.97, 0.99, 1.0], "right", 2.8, -0.010, 0.0, [0, 0, 0, 0], 1.02);
        GaugeComponents.appendText(
            buf, typeface, "RPM", 1224.0, 130.0, 21.0, [0.88, 0.90, 0.94, 0.96], "right", 2.0, -0.010, 0.0, [0, 0, 0, 0], 1.06);
    },

    appendEllipticalProfileSelector(buf, typeface, desc)
    {
        const drumCx   = desc.centerX;
        const drumCy   = desc.centerY;
        const drumRx   = desc.radiusX;
        const drumRy   = desc.radiusY;
        const drumWire = [0.45, 0.47, 0.52, 0.88];

        GaugeComponents.appendQuadraticBezier(buf, drumCx, drumCy - drumRy, drumCx - drumRx, drumCy - drumRy, drumCx - drumRx, drumCy, 1.25, drumWire, drumWire);
        GaugeComponents.appendQuadraticBezier(buf, drumCx - drumRx, drumCy, drumCx - drumRx, drumCy + drumRy, drumCx, drumCy + drumRy, 1.25, drumWire, drumWire);
        GaugeComponents.appendQuadraticBezier(buf, drumCx, drumCy - drumRy, drumCx + drumRx, drumCy - drumRy, drumCx + drumRx, drumCy, 1.25, drumWire, drumWire);
        GaugeComponents.appendQuadraticBezier(buf, drumCx + drumRx, drumCy, drumCx + drumRx, drumCy + drumRy, drumCx, drumCy + drumRy, 1.25, drumWire, drumWire);

        const drumTriplets = [
            ["D", "N", "S"],
            ["N", "S", "T"],
            ["S", "T", "D"],
            ["T", "D", "N"],
        ];
        const [upperM, mainM, lowerM] = drumTriplets[desc.driveProfile] || drumTriplets[1];
        GaugeComponents.appendOrientedBar(buf, drumCx - 24.0, drumCy - 48.0, drumCx - 15.0, drumCy - 48.0, 2.0, drumWire, 0.5);
        GaugeComponents.appendOrientedBar(buf, drumCx - 24.0, drumCy + 48.0, drumCx - 15.0, drumCy + 48.0, 2.0, drumWire, 0.5);
        GaugeComponents.appendText(buf, typeface, upperM, drumCx + 2.0, drumCy - 48.0, 22.0, [0.48, 0.50, 0.55, 0.90], "center", 0.0, -0.01, 0.0, [0, 0, 0, 0], 1.05);
        GaugeComponents.appendText(buf, typeface, lowerM, drumCx + 2.0, drumCy + 48.0, 22.0, [0.48, 0.50, 0.55, 0.90], "center", 0.0, -0.01, 0.0, [0, 0, 0, 0], 1.05);

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: drumCx + 2.0, centerY: drumCy, widthPx: 66.0, heightPx: 56.0,
            cornerRadiusPx: 11.0, borderThicknessPx: 2.2, dotMatrixPitchPx: 4.2, chamferCorners: true,
            primaryColor: [0.42, 0.20, 0.07, 0.96], secondaryColor: [0.82, 0.42, 0.16, 0.98],
        });
        GaugeComponents.appendText(buf, typeface, mainM, drumCx + 2.0, drumCy, 32.0, [0.98, 0.99, 1.0, 1.0], "center", 0.0, 0.03, 0.0, [0, 0, 0, 0], 1.08);
    },

    appendOctagonalGearGraphic(buf, activeGear, cx, cy, hw, hh, strokePx, color)
    {
        const ht  = 0.5 * strokePx;
        const bev = strokePx * 1.15;
        const L   = cx - hw + ht;
        const R   = cx + hw - ht;
        const T   = cy - hh + ht;
        const B   = cy + hh - ht;
        const M   = cy - 4.0;
        const seg = (x0, y0, x1, y1) => {
            const dx  = x1 - x0;
            const dy  = y1 - y0;
            const len = Math.hypot(dx, dy);
            if (len < 0.25) return;
            const ux  = dx / len;
            const uy  = dy / len;
            const ext = strokePx * 0.36;
            GaugeComponents.appendOrientedBar(buf, x0 - ux * ext, y0 - uy * ext, x1 + ux * ext, y1 + uy * ext, strokePx, color, 2.2, 0.0);
        };

        if (activeGear < 0)
        {
            seg(L, B, L, T); seg(L, T, R - bev, T); seg(R - bev, T, R, T + bev);
            seg(R, T + bev, R, M - bev * 0.65); seg(R, M - bev * 0.65, R - bev, M);
            seg(R - bev, M, L, M); seg(cx + 4.0, M, R, B);
            return;
        }
        if (activeGear === 0)
        {
            seg(L, B, L, T); seg(L, T, R, B); seg(R, B, R, T);
            return;
        }

        switch (Math.max(1, Math.min(8, Math.round(activeGear))))
        {
            case 1:
                seg(cx - hw * 0.38, T + 2.0, cx + 8.0, T);
                seg(cx + 8.0, T, cx + 8.0, B);
                seg(L + 8.0, B, R - 4.0, B);
                break;
            case 2:
                seg(L, T + bev, L + bev, T); seg(L + bev, T, R - bev, T); seg(R - bev, T, R, T + bev);
                seg(R, T + bev, R, M - 4.0); seg(R, M - 4.0, L, B - bev * 0.65);
                seg(L, B - bev * 0.65, L, B); seg(L, B, R, B);
                break;
            case 3:
                seg(L, T + bev, L + bev, T); seg(L + bev, T, R - bev, T); seg(R - bev, T, R, T + bev);
                seg(R, T + bev, R, M - bev * 0.6); seg(R, M - bev * 0.6, R - bev * 0.8, M);
                seg(cx - 14.0, M, R - bev * 0.8, M); seg(R - bev * 0.8, M, R, M + bev * 0.6);
                seg(R, M + bev * 0.6, R, B - bev); seg(R, B - bev, R - bev, B);
                seg(R - bev, B, L + bev, B); seg(L + bev, B, L, B - bev);
                break;
            case 4:
                seg(R - 14.0, B, R - 14.0, T);
                seg(R - 14.0, T, L, M + 22.0);
                seg(L, M + 22.0, R + 6.0, M + 22.0);
                break;
            case 5:
                seg(R - 2.0, T, L, T); seg(L, T, L, M); seg(L, M, R - bev, M);
                seg(R - bev, M, R, M + bev); seg(R, M + bev, R, B - bev);
                seg(R, B - bev, R - bev, B); seg(R - bev, B, L + bev, B);
                seg(L + bev, B, L, B - bev * 0.85);
                break;
            case 6:
                seg(R - 6.0, T + bev * 0.8, R - bev, T); seg(R - bev, T, L + bev, T);
                seg(L + bev, T, L, T + bev); seg(L, T + bev, L, B - bev);
                seg(L, B - bev, L + bev, B); seg(L + bev, B, R - bev, B);
                seg(R - bev, B, R, B - bev); seg(R, B - bev, R, M + bev);
                seg(R, M + bev, R - bev, M); seg(R - bev, M, L, M);
                break;
            case 7:
                seg(L, T + 14.0, L, T); seg(L, T, R, T); seg(R, T, cx - 10.0, B);
                break;
            default:
                seg(L + bev, T, R - bev, T); seg(R - bev, T, R, T + bev);
                seg(R, T + bev, R, M - bev * 0.6); seg(R, M - bev * 0.6, R - bev, M);
                seg(R - bev, M, L + bev, M); seg(L + bev, M, L, M - bev * 0.6);
                seg(L, M - bev * 0.6, L, T + bev); seg(L, T + bev, L + bev, T);
                seg(R - bev, M, R, M + bev * 0.6); seg(R, M + bev * 0.6, R, B - bev);
                seg(R, B - bev, R - bev, B); seg(R - bev, B, L + bev, B);
                seg(L + bev, B, L, B - bev); seg(L, B - bev, L, M + bev * 0.6);
                seg(L, M + bev * 0.6, L + bev, M);
                break;
        }
    },

    appendOctagonalGearReadout(buf, typeface, desc)
    {
        const guideTint = [0.78, 0.81, 0.86, 0.94];
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 394.0, centerY: desc.guideLineY, widthPx: 5.5, heightPx: 5.5, cornerRadiusPx: 0.8,
            primaryColor: [0.96, 0.97, 0.99, 1.0], secondaryColor: [0.96, 0.97, 0.99, 1.0],
        });
        GaugeComponents.appendSegmentedMeter(buf, 468.0, desc.guideLineY, 134.0, 2.2, 24, 1.0, 3.2, 0.8, false, guideTint, guideTint);
        GaugeComponents.appendSegmentedMeter(buf, 822.0, desc.guideLineY, 152.0, 2.2, 27, 1.0, 3.2, 0.8, false, guideTint, guideTint);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 906.0, centerY: desc.guideLineY, widthPx: 5.5, heightPx: 5.5, cornerRadiusPx: 0.8,
            primaryColor: [0.96, 0.97, 0.99, 1.0], secondaryColor: [0.96, 0.97, 0.99, 1.0],
        });

        if (typeface.customActive)
        {
            GaugeComponents.appendText(
                buf, typeface, this.formatTransmissionGearLabel(desc.activeGear),
                desc.centerX, desc.centerY, 168.0, [0.99, 0.99, 1.0, 1.0],
                "center", 0.0, 0.02, 0.0, [0, 0, 0, 0], 1.0);
        }
        else
        {
            this.appendOctagonalGearGraphic(buf, desc.activeGear, desc.centerX, desc.centerY, 66.0, 92.0, 21.5, [0.99, 0.99, 1.0, 1.0]);
        }
        GaugeComponents.appendText(buf, typeface, "GEAR", desc.centerX, desc.captionY, 24.0, [0.35, 0.37, 0.40, 0.92], "center", 7.5, -0.025, 0.0, [0, 0, 0, 0], 1.18);
    },

    appendLinearGearRow(buf, typeface, activeGear, originX, centerY, stepPx)
    {
        const prndm     = ["P", "R", "N", "D", "M"];
        const activeIdx = activeGear < 0 ? 1 : (activeGear === 0 ? 2 : 4);
        for (let i = 0; i < 5; i++)
        {
            const sel = (i === activeIdx);
            GaugeComponents.appendText(
                buf, typeface, prndm[i],
                originX + i * stepPx, centerY, sel ? 33.0 : 30.0,
                sel ? [0.99, 0.99, 1.0, 1.0] : [0.30, 0.32, 0.36, 0.90],
                "center", 0.0, sel ? 0.035 : -0.02, 0.0, [0, 0, 0, 0], 1.04);
        }
    },

    appendHorologicalMedallion(buf, typeface, desc)
    {
        const dialCx    = desc.centerX;
        const dialCy    = desc.centerY;
        const innerR    = desc.innerRadiusPx;
        const outerR    = desc.outerRadiusPx;
        const startRad  = 142.0 * kDegToRad;
        const fullSweep = 256.0 * kDegToRad;

        GaugeComponents.appendCircularArc(buf, {
            centerX: dialCx, centerY: dialCy, innerRadiusPx: outerR + 1.0, outerRadiusPx: outerR + 5.5,
            startAngleRad: 156.0 * kDegToRad, sweepAngleRad: 228.0 * kDegToRad,
            startColor: [0.09, 0.09, 0.11, 0.78], endColor: [0.07, 0.07, 0.09, 0.78],
        });

        GaugeComponents.appendCircularArc(buf, {
            centerX: dialCx, centerY: dialCy, innerRadiusPx: innerR, outerRadiusPx: outerR,
            startAngleRad: startRad, sweepAngleRad: fullSweep, filigreeMode: 1.0,
            startColor: [0.14, 0.17, 0.25, 0.98], endColor: [0.20, 0.24, 0.35, 0.98],
        });

        const speedSweep01 = desc.smoothedSpeedKph / 240.0;
        const rpmIdleSweep = (desc.smoothedSpeedKph < 4.0) ? (desc.smoothedRpm / 8000.0) : 0.0;
        const activeFrac   = Math.max(0.0, Math.min(1.0, Math.max(speedSweep01, rpmIdleSweep)));
        const activeSweep  = fullSweep * activeFrac;
        const needleRad    = startRad + activeSweep;

        if (activeFrac > 0.004)
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: dialCx, centerY: dialCy, innerRadiusPx: innerR, outerRadiusPx: outerR,
                startAngleRad: startRad, sweepAngleRad: activeSweep, filigreeMode: 2.0,
                startColor: [0.66, 0.52, 0.35, 1.0], endColor: [1.00, 0.90, 0.74, 1.0],
            });

            GaugeComponents.appendCircularArc(buf, {
                centerX: dialCx, centerY: dialCy, innerRadiusPx: outerR + 1.5, outerRadiusPx: outerR + 4.5,
                startAngleRad: startRad + 10.0 * kDegToRad, sweepAngleRad: Math.max(0.02, activeSweep - 10.0 * kDegToRad),
                haloRadiusPx: 5.5,
                startColor: [0.52, 0.41, 0.27, 0.45], endColor: [1.00, 0.99, 0.96, 1.0],
            });
        }

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: dialCx, centerY: dialCy, widthPx: innerR * 2.0 + 2.0, heightPx: innerR * 2.0 + 2.0,
            cornerRadiusPx: innerR + 1.0, gradientMode: 3.0,
            primaryColor: [0.035, 0.030, 0.032, 1.0], secondaryColor: [0.012, 0.010, 0.014, 1.0],
        });
        GaugeComponents.appendOrientedBar(
            buf,
            dialCx + Math.cos(needleRad) * (innerR - 16.0),
            dialCy + Math.sin(needleRad) * (innerR - 16.0),
            dialCx + Math.cos(needleRad) * (outerR + 4.2),
            dialCy + Math.sin(needleRad) * (outerR + 4.2),
            3.2, [1.00, 0.99, 0.96, 1.0], 1.2, 7.0);

        const spdStr = String(Math.max(0, Math.round(desc.smoothedSpeedKph)));
        GaugeComponents.appendText(
            buf, typeface, spdStr, dialCx, dialCy - 22.0, 84.0,
            [0.94, 0.88, 0.78, 0.98], "center", 7.5, -0.175, 0.08, [0.88, 0.72, 0.48, 0.35], 0.93);
        GaugeComponents.appendText(
            buf, typeface, "km/h", dialCx, dialCy + 42.0, 15.5,
            [0.52, 0.44, 0.34, 0.92], "center", 2.8, -0.075, 0.0, [0, 0, 0, 0], 0.96);

        const gVal = desc.activeGear ?? 0;
        const gSlots = ["R", "N", gVal > 0 ? this.formatTransmissionGearLabel(gVal) : "D"];
        const selSlot = gVal < 0 ? 0 : (gVal === 0 ? 1 : 2);
        for (let s = 0; s < 3; s++)
        {
            const sel = s === selSlot;
            GaugeComponents.appendText(
                buf, typeface, gSlots[s], dialCx + (s - 1) * 28.0, dialCy + 76.0,
                sel ? 19.0 : 14.5,
                sel ? [0.98, 0.90, 0.74, 1.0] : [0.38, 0.33, 0.27, 0.82],
                "center", 0.0, sel ? 0.02 : -0.02, 0.0, [0, 0, 0, 0], 0.94);
        }
    },

    appendNeonRadarDial(buf, desc)
    {
        const cx           = desc.centerX;
        const dialCy       = desc.centerY;
        const activeFrac01 = desc.normalizedSweep01;
        const redlineTail  = Boolean(desc.enableRedlineSector);
        const startRad     = 140.0 * kDegToRad;
        const fullSweep    = 260.0 * kDegToRad;
        const cobaltNeon   = [0.08, 0.52, 1.00, 1.0];
        const crimsonNeon  = [0.90, 0.15, 0.30, 1.0];

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: dialCy, widthPx: 354.0, heightPx: 354.0,
            cornerRadiusPx: 177.0, borderThicknessPx: 4.0, gradientMode: 3.0,
            primaryColor: [0.055, 0.088, 0.132, 0.98], secondaryColor: [0.12, 0.17, 0.24, 0.92],
        });

        if (activeFrac01 > 0.008)
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: cx, centerY: dialCy, innerRadiusPx: 74.0, outerRadiusPx: 162.0,
                startAngleRad: startRad, sweepAngleRad: fullSweep * activeFrac01,
                startColor: [0.04, 0.28, 0.78, 0.34],
                endColor: (redlineTail && activeFrac01 > 0.78) ? [0.92, 0.20, 0.36, 0.68] : [0.14, 0.84, 1.00, 0.68],
            });
        }

        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: dialCy, innerRadiusPx: 162.0, outerRadiusPx: 167.5,
            startAngleRad: startRad, sweepAngleRad: redlineTail ? (fullSweep * 0.73) : fullSweep,
            haloRadiusPx: 14.0, startColor: cobaltNeon, endColor: [0.14, 0.66, 1.00, 1.0],
        });
        if (redlineTail)
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: cx, centerY: dialCy, innerRadiusPx: 162.0, outerRadiusPx: 167.5,
                startAngleRad: startRad + fullSweep * 0.73, sweepAngleRad: fullSweep * 0.27,
                haloRadiusPx: 14.0, startColor: [0.62, 0.22, 0.58, 1.0], endColor: crimsonNeon,
            });
        }

        if (activeFrac01 > 0.008)
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: cx, centerY: dialCy, innerRadiusPx: 175.0, outerRadiusPx: 177.8,
                startAngleRad: startRad, sweepAngleRad: fullSweep * activeFrac01,
                haloRadiusPx: 3.5, startColor: [0.88, 0.96, 1.00, 0.92], endColor: [1.00, 1.00, 1.00, 1.0],
            });
        }

        const tickBlue = [0.16, 0.58, 1.00, 0.95];
        GaugeComponents.appendPolarTickRing(buf, {
            centerX: cx, centerY: dialCy, majorInnerRadiusPx: 148.0, outerRadiusPx: 160.5,
            startAngleRad: startRad, sweepAngleRad: fullSweep,
            totalTickCount: 46, majorTickStride: 5, tickHalfWidthPx: 1.45,
            redlineStartFrac: redlineTail ? 0.74 : 0.995,
            normalTickColor: tickBlue, redlineTickColor: redlineTail ? crimsonNeon : tickBlue,
        });

        const needleAng = startRad + fullSweep * activeFrac01;
        GaugeComponents.appendOrientedBar(
            buf,
            cx + Math.cos(needleAng) * 73.0, dialCy + Math.sin(needleAng) * 73.0,
            cx + Math.cos(needleAng) * 176.5, dialCy + Math.sin(needleAng) * 176.5,
            2.8, [0.95, 0.99, 1.00, 1.0], 1.0, 6.5);

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: dialCy, widthPx: 148.0, heightPx: 148.0,
            cornerRadiusPx: 74.0, borderThicknessPx: 6.0,
            primaryColor: [0.038, 0.062, 0.095, 1.0], secondaryColor: [0.068, 0.105, 0.155, 0.96],
        });
    },

    appendCurvedGearArc(buf, typeface, cx, cy, activeGear)
    {
        const cyanElectric = [0.16, 0.88, 1.00, 1.0];
        const prndLabels   = ["P", "R", "N", "D"];
        const activePrnd   = (activeGear < 0) ? 1 : (activeGear === 0 ? 2 : 3);
        for (let slot = 0; slot < 4; slot++)
        {
            const slotCenterDeg = 115.5 - slot * 17.0;
            const slotStartRad  = (slotCenterDeg - 7.0) * kDegToRad;
            const slotMidRad    = slotCenterDeg * kDegToRad;
            const selected      = (slot === activePrnd);
            const col           = selected ? cyanElectric : [0.14, 0.22, 0.30, 0.88];
            GaugeComponents.appendCircularArc(buf, {
                centerX: cx, centerY: cy, innerRadiusPx: 148.0, outerRadiusPx: 155.5,
                startAngleRad: slotStartRad, sweepAngleRad: 14.0 * kDegToRad, haloRadiusPx: selected ? 5.0 : 0.0,
                startColor: col, endColor: col,
            });
            GaugeComponents.appendText(
                buf, typeface, prndLabels[slot],
                cx + Math.cos(slotMidRad) * 133.0, cy + Math.sin(slotMidRad) * 133.0, 12.5,
                selected ? cyanElectric : [0.28, 0.36, 0.46, 0.88],
                "center", 0.0, selected ? 0.025 : 0.0, 0.0, [0, 0, 0, 0], 0.88);
        }
    },

    appendDirectionalHeaderStrip(buf, typeface, desc)
    {
        const turnLit  = [0.14, 0.92, 0.52, 1.0];
        const turnIdle = [0.16, 0.30, 0.30, 0.78];

        GaugeComponents.appendOrientedBar(buf, desc.centerX - 216.0, desc.centerY, desc.centerX - 203.0, desc.centerY, 6.0, desc.leftTurnLit ? turnLit : turnIdle, 1.0);
        GaugeComponents.appendChevronSignal(buf, desc.centerX - 219.0, desc.centerY, 7.5, 2.4, 4.8, kPi, desc.leftTurnLit ? 5.0 : 0.0, desc.leftTurnLit ? turnLit : turnIdle);

        GaugeComponents.appendOrientedBar(buf, desc.centerX + 203.0, desc.centerY, desc.centerX + 216.0, desc.centerY, 2.0, desc.rightTurnLit ? turnLit : turnIdle, 0.8);
        GaugeComponents.appendChevronSignal(buf, desc.centerX + 219.0, desc.centerY, 7.5, 1.8, 4.8, 0.0, desc.rightTurnLit ? 5.0 : 0.0, desc.rightTurnLit ? turnLit : turnIdle);

        GaugeComponents.appendText(
            buf, typeface, desc.statusHeadline,
            desc.centerX, desc.centerY, 13.0, [0.58, 0.68, 0.78, 0.94], "center", 0.9, -0.008, 0.0, [0, 0, 0, 0], 0.92);
        GaugeComponents.appendQuadraticBezier(buf, desc.centerX + 56.0, desc.centerY + 3.0, desc.centerX + 63.0, desc.centerY - 7.0, desc.centerX + 71.0, desc.centerY + 3.0, 1.1, [0.58, 0.68, 0.78, 0.9], [0.58, 0.68, 0.78, 0.9]);
        GaugeComponents.appendOrientedBar(buf, desc.centerX + 56.0, desc.centerY + 3.5, desc.centerX + 71.0, desc.centerY + 3.5, 1.4, [0.58, 0.68, 0.78, 0.9], 0.5);
    },

    appendIsoTelltaleStrip(buf, typeface, originX, centerY, stepPx)
    {
        const clusterLamps = [
            { kind:  0, sub: 2.0, col: [0.98, 0.24, 0.20, 0.92], glow: 0.62, txt: "" },
            { kind:  3, sub: 0.0, col: [0.98, 0.24, 0.20, 0.88], glow: 0.52, txt: "" },
            { kind:  5, sub: 0.0, col: [1.00, 0.64, 0.12, 0.92], glow: 0.58, txt: "" },
            { kind:  6, sub: 0.0, col: [0.98, 0.24, 0.20, 0.96], glow: 0.85, txt: "" },
            { kind:  0, sub: 0.0, col: [1.00, 0.64, 0.12, 0.96], glow: 0.85, txt: "ABS" },
            { kind: 11, sub: 1.0, col: [1.00, 0.64, 0.12, 0.90], glow: 0.58, txt: "" },
            { kind: 22, sub: 0.0, col: [0.18, 0.88, 0.34, 0.96], glow: 0.78, txt: "" },
            { kind: 14, sub: 0.0, col: [0.20, 0.62, 1.00, 0.96], glow: 0.78, txt: "" },
        ];
        for (let tIdx = 0; tIdx < clusterLamps.length; tIdx++)
        {
            const L  = clusterLamps[tIdx];
            const tx = originX + tIdx * stepPx;
            GaugeComponents.appendComplicationGlyph(buf, 28, tx, centerY, 32.0, 32.0, L.col, L.col, 0.0, L.glow, L.kind, L.sub);
            if (L.txt)
            {
                GaugeComponents.appendText(buf, typeface, L.txt, tx, centerY + 0.5, 6.2, L.col, "center", 0.4);
            }
        }
    },

    appendOilTemperatureIcon(buf, centerX, centerY, extentPx, foregroundTint)
    {
        GaugeComponents.appendComplicationGlyph(
            buf, 28, centerX, centerY + 4.5, extentPx, extentPx,
            foregroundTint, foregroundTint, 0.0, 0.15, 5, 0.0);

        const stemX = centerX - 3.0;
        GaugeComponents.appendOrientedBar(buf, stemX, centerY - 14.5, stemX, centerY - 2.0, 2.1, foregroundTint, 0.9, 0.0);
        GaugeComponents.appendOrientedBar(buf, stemX, centerY - 12.2, stemX + 4.4, centerY - 12.2, 1.4, foregroundTint, 0.5, 0.0);
        GaugeComponents.appendOrientedBar(buf, stemX, centerY - 8.5, stemX + 4.0, centerY - 8.5, 1.4, foregroundTint, 0.5, 0.0);
    },

    appendConcentricWingGauge(buf, typeface, desc)
    {
        const startRad     = desc.bottomAngleDeg * kDegToRad;
        const fullSweepRad = desc.sweepAngleDeg * kDegToRad;
        const fill01       = Math.max(0.0, Math.min(1.0, desc.fillFraction01 ?? 0.0));
        const warnSplit    = desc.highWarningZoneEnabled ? 0.76 : 1.0;

        GaugeComponents.appendCircularArc(buf, {
            centerX: desc.centerX, centerY: desc.centerY,
            innerRadiusPx: desc.innerRadiusPx, outerRadiusPx: desc.outerRadiusPx,
            startAngleRad: startRad, sweepAngleRad: fullSweepRad,
            startColor: [0.05, 0.055, 0.065, 0.85],
            endColor: [0.05, 0.055, 0.065, 0.85],
        });

        GaugeComponents.appendCircularArc(buf, {
            centerX: desc.centerX, centerY: desc.centerY,
            innerRadiusPx: desc.outerRadiusPx - 1.6, outerRadiusPx: desc.outerRadiusPx,
            startAngleRad: startRad, sweepAngleRad: fullSweepRad * warnSplit,
            startColor: [0.44, 0.47, 0.52, 0.88],
            endColor: [0.44, 0.47, 0.52, 0.88],
        });

        if (desc.highWarningZoneEnabled)
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: desc.centerX, centerY: desc.centerY,
                innerRadiusPx: desc.outerRadiusPx - 1.8, outerRadiusPx: desc.outerRadiusPx,
                startAngleRad: startRad + fullSweepRad * warnSplit,
                sweepAngleRad: fullSweepRad * (1.0 - warnSplit),
                haloRadiusPx: 1.5,
                startColor: [0.82, 0.10, 0.14, 0.95],
                endColor: [0.98, 0.14, 0.18, 1.00],
            });
        }

        if (fill01 > 0.008)
        {
            const hotAlert = Boolean(desc.highWarningZoneEnabled && fill01 > 0.80);
            let startColor = [0.68, 0.71, 0.76, 0.98];
            let endColor   = [0.90, 0.92, 0.95, 1.00];
            if (desc.lowWarningActive)
            {
                startColor = [0.94, 0.24, 0.18, 0.98];
                endColor   = [1.00, 0.38, 0.22, 1.00];
            }
            else if (hotAlert)
            {
                startColor = [0.82, 0.85, 0.90, 0.98];
                endColor   = [0.98, 0.16, 0.20, 1.00];
            }

            GaugeComponents.appendCircularArc(buf, {
                centerX: desc.centerX, centerY: desc.centerY,
                innerRadiusPx: desc.innerRadiusPx, outerRadiusPx: desc.outerRadiusPx - 0.6,
                startAngleRad: startRad, sweepAngleRad: fullSweepRad * fill01,
                haloRadiusPx: 1.2, startColor, endColor,
            });
        }

        for (let endIdx = 0; endIdx < 2; endIdx++)
        {
            const endAng = startRad + fullSweepRad * endIdx;
            const endRed = Boolean(endIdx === 1 && desc.highWarningZoneEnabled);
            GaugeComponents.appendOrientedBar(
                buf,
                desc.centerX + Math.cos(endAng) * (desc.innerRadiusPx - 5.5),
                desc.centerY + Math.sin(endAng) * (desc.innerRadiusPx - 5.5),
                desc.centerX + Math.cos(endAng) * desc.outerRadiusPx,
                desc.centerY + Math.sin(endAng) * desc.outerRadiusPx,
                1.5, endRed ? [0.92, 0.16, 0.20, 0.96] : [0.78, 0.81, 0.86, 0.92], 0.5, 0.0);
        }

        const marks = desc.scaleMarks || [];
        for (let i = 0; i < marks.length; i++)
        {
            const mark = marks[i];
            const ang  = startRad + fullSweepRad * mark.fraction01;
            const cosA = Math.cos(ang);
            const sinA = Math.sin(ang);
            const redM = Boolean(desc.highWarningZoneEnabled && mark.fraction01 >= 0.80);

            const tickIn  = desc.innerRadiusPx - 6.8;
            const tickOut = desc.innerRadiusPx - 0.5;
            GaugeComponents.appendOrientedBar(
                buf,
                desc.centerX + cosA * tickIn,  desc.centerY + sinA * tickIn,
                desc.centerX + cosA * tickOut, desc.centerY + sinA * tickOut,
                1.4, redM ? [0.92, 0.18, 0.22, 0.96] : [0.76, 0.80, 0.86, 0.92], 0.5, 0.0);

            if (mark.labelText)
            {
                const lblR = desc.innerRadiusPx - 11.5;
                GaugeComponents.appendText(
                    buf, typeface, mark.labelText,
                    desc.centerX + cosA * lblR, desc.centerY + sinA * lblR,
                    12.2, [0.91, 0.93, 0.97, 0.96],
                    desc.leftSideWing ? "left" : "right", 0.5, 0.008, 0.0, [0, 0, 0, 0], 0.88);
            }
        }
    },

    appendBrushedCentralTachometer(buf, typeface, desc)
    {
        const cx = desc.centerX;
        const cy = desc.centerY;

        // 1. Outer dark graphite binnacle housing ring (R = 220 px)
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy, widthPx: 440.0, heightPx: 440.0,
            cornerRadiusPx: 220.0, borderThicknessPx: 1.8, gradientMode: 1.0,
            primaryColor: [0.10, 0.105, 0.115, 1.0],
            secondaryColor: [0.03, 0.032, 0.038, 1.0],
        });

        // 2. Sculpted 3D dark anodized gunmetal-titanium bezel collar (R = 190..216 px)
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy, widthPx: 432.0, heightPx: 432.0,
            cornerRadiusPx: 216.0, borderThicknessPx: 1.5, gradientMode: 1.0,
            primaryColor: [0.30, 0.31, 0.33, 1.0],
            secondaryColor: [0.10, 0.105, 0.12, 1.0],
        });

        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: 213.2, outerRadiusPx: 215.0,
            startAngleRad: 205.0 * kDegToRad, sweepAngleRad: 130.0 * kDegToRad,
            startColor: [0.54, 0.56, 0.60, 0.48], endColor: [0.54, 0.56, 0.60, 0.48],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: 201.0, outerRadiusPx: 205.5,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi,
            startColor: [0.18, 0.19, 0.21, 0.44], endColor: [0.18, 0.19, 0.21, 0.44],
        });

        const seamAnglesDeg = [52.0, 128.0, 214.0, 326.0];
        for (let sIdx = 0; sIdx < seamAnglesDeg.length; sIdx++)
        {
            const sa = seamAnglesDeg[sIdx] * kDegToRad;
            GaugeComponents.appendOrientedBar(
                buf,
                cx + Math.cos(sa) * 191.0, cy + Math.sin(sa) * 191.0,
                cx + Math.cos(sa) * 216.0, cy + Math.sin(sa) * 216.0,
                1.2, [0.06, 0.07, 0.09, 0.78], 0.4, 0.0);
        }

        // 3. 11 Glowing Bezel Index Pips (0..9 ice-white, 10 crimson-red)
        for (let k = 0; k <= 10; k++)
        {
            const ang    = (90.0 + k * 30.0) * kDegToRad;
            const redPip = k === 10;
            const pipCol = redPip ? [1.00, 0.15, 0.19, 1.00] : [0.96, 0.98, 1.00, 1.00];
            GaugeComponents.appendOrientedBar(
                buf,
                cx + Math.cos(ang) * 197.5, cy + Math.sin(ang) * 197.5,
                cx + Math.cos(ang) * 208.5, cy + Math.sin(ang) * 208.5,
                redPip ? 3.5 : 3.2, pipCol, 1.0, redPip ? 6.5 : 5.2);
        }

        // 4. Deep obsidian inner dial bowl (R = 190 px)
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy, widthPx: 380.0, heightPx: 380.0,
            cornerRadiusPx: 190.0, borderThicknessPx: 2.2, gradientMode: 3.0,
            primaryColor: [0.018, 0.022, 0.028, 1.0],
            secondaryColor: [0.068, 0.074, 0.088, 1.0],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: 148.0, outerRadiusPx: 186.0,
            startAngleRad: 218.0 * kDegToRad, sweepAngleRad: 104.0 * kDegToRad,
            startColor: [0.28, 0.31, 0.36, 0.08], endColor: [0.18, 0.20, 0.24, 0.04],
        });

        // 5. Redline crimson glow wash (8.7..10) & solid outer crimson redline band (9..10)
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: 132.0, outerRadiusPx: 186.0,
            startAngleRad: 350.0 * kDegToRad, sweepAngleRad: 40.0 * kDegToRad,
            startColor: [0.44, 0.02, 0.04, 0.26], endColor: [0.78, 0.05, 0.08, 0.56],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: 176.5, outerRadiusPx: 186.5,
            startAngleRad: 360.0 * kDegToRad, sweepAngleRad: 30.0 * kDegToRad,
            haloRadiusPx: 3.5,
            startColor: [0.94, 0.09, 0.13, 0.98], endColor: [1.00, 0.14, 0.18, 1.00],
        });

        // 6. Precision 0..10 x1000 RPM tick ring (90°..390°, 50 intervals = 200 RPM minor, 1000 RPM major)
        GaugeComponents.appendPolarTickRing(buf, {
            centerX: cx, centerY: cy,
            majorInnerRadiusPx: 172.0, outerRadiusPx: 186.5,
            startAngleRad: 90.0 * kDegToRad, sweepAngleRad: 300.0 * kDegToRad,
            totalTickCount: 51, majorTickStride: 5, tickHalfWidthPx: 1.65,
            redlineStartFrac: 0.895,
            normalTickColor: [0.95, 0.97, 1.00, 0.96],
            redlineTickColor: [1.00, 0.28, 0.30, 1.00],
        });

        for (let k = 0; k < 10; k++)
        {
            const halfAng = (105.0 + k * 30.0) * kDegToRad;
            GaugeComponents.appendOrientedBar(
                buf,
                cx + Math.cos(halfAng) * 158.0, cy + Math.sin(halfAng) * 158.0,
                cx + Math.cos(halfAng) * 167.0, cy + Math.sin(halfAng) * 167.0,
                1.15, [0.50, 0.54, 0.60, 0.68], 0.4, 0.0);
        }

        // 7. Bold 0..10 Tachometer Numerals & x1000 RPM inscription
        for (let k = 0; k <= 10; k++)
        {
            const ang  = (90.0 + k * 30.0) * kDegToRad;
            const numR = (k === 10) ? 142.0 : 150.5;
            GaugeComponents.appendText(
                buf, typeface, String(k),
                cx + Math.cos(ang) * numR, cy + Math.sin(ang) * numR,
                23.0, [0.97, 0.98, 1.00, 1.0], "center", 0.0, 0.020, 0.0, [0, 0, 0, 0], 0.90);
        }

        GaugeComponents.appendText(
            buf, typeface, "x1000", cx + 18.0, cy + 127.0, 10.4,
            [0.88, 0.91, 0.96, 0.94], "left", 0.5, 0.01, 0.0, [0, 0, 0, 0], 0.88);
        GaugeComponents.appendText(
            buf, typeface, "RPM", cx + 19.0, cy + 140.0, 10.4,
            [0.88, 0.91, 0.96, 0.94], "left", 0.8, 0.01, 0.0, [0, 0, 0, 0], 0.88);

        // 8. Illuminated Electric-Blue-Halo / White-Core Sword Needle (90°..390° across 0..10,000 RPM)
        const rpm01     = Math.max(0.0, Math.min(1.0, (desc.smoothedRpm || 0.0) / 10000.0));
        const needleRad = (90.0 + rpm01 * 300.0) * kDegToRad;
        const ncos      = Math.cos(needleRad);
        const nsin      = Math.sin(needleRad);
        const redNeedle = (desc.smoothedRpm || 0.0) >= 9000.0;
        const glowTint  = redNeedle ? [1.00, 0.18, 0.22, 0.88] : [0.18, 0.52, 1.00, 0.88];

        GaugeComponents.appendOrientedBar(
            buf,
            cx + ncos * 30.0,  cy + nsin * 30.0,
            cx + ncos * 184.0, cy + nsin * 184.0,
            5.4, glowTint, 2.5, 9.5);
        GaugeComponents.appendOrientedBar(
            buf,
            cx + ncos * 28.0,  cy + nsin * 28.0,
            cx + ncos * 185.0, cy + nsin * 185.0,
            2.6, [0.98, 0.99, 1.00, 1.0], 1.2, 1.8);

        // 9. Center Digital Speed (MPH), Divider, Gear Trio (R N 1), and TRIP A / miles
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy - 58.0, widthPx: 92.0, heightPx: 68.0,
            cornerRadiusPx: 34.0, gradientMode: 3.0,
            primaryColor: [0.018, 0.022, 0.028, 0.78],
            secondaryColor: [0.018, 0.022, 0.028, 0.0],
        });

        const speedMph = Math.max(0, Math.round((desc.smoothedSpeedKph || 0.0) * 0.621371));
        GaugeComponents.appendText(
            buf, typeface, String(speedMph), cx, cy - 76.0, 45.0,
            [0.96, 0.98, 1.00, 1.0], "center", 1.2, 0.012, 0.0, [0, 0, 0, 0], 0.92);
        GaugeComponents.appendText(
            buf, typeface, "MPH", cx, cy - 42.0, 11.8,
            [0.84, 0.87, 0.92, 0.95], "center", 1.6, 0.0, 0.0, [0, 0, 0, 0], 0.88);

        GaugeComponents.appendOrientedBar(
            buf, cx - 62.0, cy - 28.0, cx + 62.0, cy - 28.0,
            1.2, [0.54, 0.58, 0.64, 0.85], 0.5, 0.0);

        const activeGear = desc.activeGear ?? 0;
        const prevGear   = this.formatTransmissionGearLabel(Math.max(-1, Math.min(8, activeGear - 1)));
        const curGear    = this.formatTransmissionGearLabel(activeGear);
        const nextGear   = this.formatTransmissionGearLabel(Math.max(-1, Math.min(8, activeGear + 1)));

        if (activeGear > -1)
        {
            GaugeComponents.appendText(
                buf, typeface, prevGear, cx - 35.0, cy + 8.0, 18.5,
                [0.28, 0.31, 0.36, 0.82], "center", 0.0, 0.0, 0.0, [0, 0, 0, 0], 0.86);
        }
        GaugeComponents.appendText(
            buf, typeface, curGear, cx, cy + 6.0, 43.0,
            [0.98, 0.99, 1.00, 1.0], "center", 0.0, 0.028, 0.0, [0, 0, 0, 0], 0.92);
        if (activeGear < 8)
        {
            GaugeComponents.appendText(
                buf, typeface, nextGear, cx + 35.0, cy + 8.0, 18.5,
                [0.28, 0.31, 0.36, 0.82], "center", 0.0, 0.0, 0.0, [0, 0, 0, 0], 0.86);
        }

        GaugeComponents.appendText(
            buf, typeface, "TRIP A", cx - 24.0, cy + 60.0, 12.2,
            [0.88, 0.91, 0.96, 0.94], "right", 0.6, 0.0, 0.0, [0, 0, 0, 0], 0.88);

        const totalMiles = Math.max(0.0, (desc.odometerKm || 0.0) * 0.621371);
        const tripMiles  = (totalMiles < 0.05) ? 0.0 : (totalMiles % 400.0);
        GaugeComponents.appendText(
            buf, typeface, `${tripMiles.toFixed(1)} miles`, cx + 24.0, cy + 60.0, 12.6,
            [0.92, 0.95, 0.98, 0.96], "left", 0.5, 0.0, 0.0, [0, 0, 0, 0], 0.88);
        GaugeComponents.appendText(
            buf, typeface, `${Math.round(totalMiles)} miles`, cx + 24.0, cy + 79.0, 12.2,
            [0.88, 0.91, 0.96, 0.92], "left", 0.5, 0.0, 0.0, [0, 0, 0, 0], 0.88);
    },

    computeBootCalibrationReading(
        elapsedBootSeconds,
        totalBootDurationSeconds,
        themeId,
        liveReading,
        liveConfiguration,
        liveSmoothedRpm,
        liveSmoothedSpeedKph,
        liveSmoothedLateralG,
        liveSmoothedLongitudinalG,
        livePeakCombinedG)
    {
        const smoothStep01 = (edge0, edge1, x) => {
            const span = Math.max(edge1 - edge0, 1e-5);
            const t    = Math.max(0.0, Math.min(1.0, (x - edge0) / span));
            return t * t * (3.0 - 2.0 * t);
        };
        const easeInOutQuint = (x) => {
            const t = Math.max(0.0, Math.min(1.0, x));
            return t < 0.5 ? (16.0 * t * t * t * t * t) : (1.0 - Math.pow(-2.0 * t + 2.0, 5.0) * 0.5);
        };

        const startupBlackDurationSec = 2.35;
        const duration                = Math.max(totalBootDurationSeconds, 3.0);
        const liveCoolant             = liveReading.coolantCelsius ?? liveReading.coolantTempCelsius ?? 90.0;
        const liveFuel                = Math.max(0.0, Math.min(1.0, liveReading.fuelLevel01 ?? liveReading.fuelFraction01 ?? 0.7));
        const liveGear                = liveReading.activeGear ?? 0;
        const liveProfile             = liveConfiguration.driveProfile ?? 1;

        if (elapsedBootSeconds < 0.0 || elapsedBootSeconds >= duration)
        {
            return {
                activePhase: 0,
                bootSequenceActive: false,
                renderClusterSurface: true,
                elapsedBootSeconds: duration,
                overallProgress01: 1.0,
                clusterReveal01: 1.0,
                sweepEnvelope01: 0.0,
                liveBlend01: 1.0,
                calibratedRpm: liveSmoothedRpm,
                calibratedSpeedKph: liveSmoothedSpeedKph,
                calibratedCoolantCelsius: liveCoolant,
                calibratedFuel01: liveFuel,
                calibratedLateralG: liveSmoothedLateralG,
                calibratedLongitudinalG: liveSmoothedLongitudinalG,
                calibratedPeakG: livePeakCombinedG,
                calibratedGear: liveGear,
                calibratedDriveProfile: liveProfile,
                calibrationRedlineAlert: false,
            };
        }

        const t                 = elapsedBootSeconds;
        const overallProgress01 = Math.max(0.0, Math.min(1.0, t / duration));

        // Phase 1 [0.00..2.35s]: Pure black-screen per-cluster OS startup ONLY — cluster is NOT rendered yet!
        if (t < startupBlackDurationSec)
        {
            return {
                activePhase: 1, // BlackScreenStartup
                bootSequenceActive: true,
                renderClusterSurface: false,
                elapsedBootSeconds: t,
                overallProgress01,
                clusterReveal01: 0.0,
                sweepEnvelope01: 0.0,
                liveBlend01: 0.0,
                calibratedRpm: 0.0,
                calibratedSpeedKph: 0.0,
                calibratedCoolantCelsius: 40.0,
                calibratedFuel01: 0.0,
                calibratedLateralG: 0.0,
                calibratedLongitudinalG: 0.0,
                calibratedPeakG: 0.0,
                calibratedGear: 0,
                calibratedDriveProfile: liveProfile,
                calibrationRedlineAlert: false,
            };
        }

        // Phase 2 [2.35..2.83s]: Startup complete -> Cluster emerges cleanly from black
        // Phase 3 [2.83..4.00s]: Unobstructed full-scale gauge calibration settling into live telemetry
        const clusterReveal01 = smoothStep01(startupBlackDurationSec, startupBlackDurationSec + 0.48, t);
        const activePhase     = (t < startupBlackDurationSec + 0.48) ? 2 : 3;

        let sweep01 = 0.0;
        if (t >= 2.46 && t < 3.12)
            sweep01 = easeInOutQuint((t - 2.46) / 0.66);
        else if (t >= 3.12 && t < 3.88)
            sweep01 = 1.0 - easeInOutQuint((t - 3.12) / 0.76);

        const liveBlend   = smoothStep01(3.16, 3.94, t);
        const maxDialRpm  = themeId === 4
            ? 10000.0
            : ((themeId === 1 || themeId === 3)
                ? 9000.0
                : (themeId === 2 ? 8000.0 : Math.max(8000.0, liveReading.maximumRpm || 8500.0)));
        const maxDialSpeedKph = themeId === 4
            ? 320.0
            : (themeId === 3 ? 180.0 : (themeId === 1 ? 299.0 : 260.0));

        const calibratedRpm      = (sweep01 * maxDialRpm) * (1.0 - liveBlend) + liveSmoothedRpm * liveBlend;
        const calibratedSpeedKph = (sweep01 * maxDialSpeedKph) * (1.0 - liveBlend) + liveSmoothedSpeedKph * liveBlend;

        const barWake01                = smoothStep01(2.42, 3.05, t);
        const calibratedCoolantCelsius = (40.0 + barWake01 * (liveCoolant - 40.0)) * (1.0 - liveBlend) + liveCoolant * liveBlend;
        const calibratedFuel01         = (barWake01 * liveFuel) * (1.0 - liveBlend) + liveFuel * liveBlend;

        let orbitLatG = 0.0, orbitLonG = 0.0, orbitPeakG = 0.0;
        if (t >= 2.50 && t < 3.56)
        {
            const orbitPhase = (t - 2.50) / 1.06;
            const orbitAmp   = 0.75 * Math.sin(orbitPhase * kPi);
            const orbitAngle = -0.5 * kPi + orbitPhase * 2.0 * kPi;
            orbitLatG  = Math.cos(orbitAngle) * orbitAmp;
            orbitLonG  = Math.sin(orbitAngle) * orbitAmp;
            orbitPeakG = 0.75 * smoothStep01(2.50, 3.02, t);
        }

        return {
            activePhase,
            bootSequenceActive: true,
            renderClusterSurface: true,
            elapsedBootSeconds: t,
            overallProgress01,
            clusterReveal01,
            sweepEnvelope01: sweep01,
            liveBlend01: liveBlend,
            calibratedRpm,
            calibratedSpeedKph,
            calibratedCoolantCelsius,
            calibratedFuel01,
            calibratedLateralG: orbitLatG * (1.0 - liveBlend) + liveSmoothedLateralG * liveBlend,
            calibratedLongitudinalG: orbitLonG * (1.0 - liveBlend) + liveSmoothedLongitudinalG * liveBlend,
            calibratedPeakG: orbitPeakG * (1.0 - liveBlend) + livePeakCombinedG * liveBlend,
            calibratedGear: (t < 2.65) ? 0 : liveGear,
            calibratedDriveProfile: liveProfile,
            calibrationRedlineAlert: (t >= 3.00 && t <= 3.22),
        };
    },

    appendCheckSymbol(buf, centerX, centerY, extentPx, symbolTint)
    {
        const s  = extentPx;
        const x0 = centerX - 0.42 * s, y0 = centerY + 0.04 * s;
        const x1 = centerX - 0.10 * s, y1 = centerY + 0.36 * s;
        const x2 = centerX + 0.46 * s, y2 = centerY - 0.34 * s;
        const w  = Math.max(1.5, 0.19 * s);
        GaugeComponents.appendOrientedBar(buf, x0, y0, x1, y1, w, symbolTint, w * 0.45, 2.0);
        GaugeComponents.appendOrientedBar(buf, x1, y1, x2, y2, w, symbolTint, w * 0.45, 2.0);
    },

    // Bespoke Pure-Black OS Startup 01: Sport Chrono Motorsport Telemetry OS
    appendSportChronoStartupScreen(buf, typeface, elapsedBootSeconds)
    {
        const smoothStep01 = (e0, e1, x) => {
            const t = Math.max(0.0, Math.min(1.0, (x - e0) / Math.max(e1 - e0, 1e-5)));
            return t * t * (3.0 - 2.0 * t);
        };
        const easeInOutQuint = (x) => {
            const t = Math.max(0.0, Math.min(1.0, x));
            return t < 0.5 ? (16.0 * t * t * t * t * t) : (1.0 - Math.pow(-2.0 * t + 2.0, 5.0) * 0.5);
        };
        const scaleAlpha = (rgba, aMul) => [rgba[0], rgba[1], rgba[2], Math.max(0.0, Math.min(1.0, rgba[3] * aMul))];

        const widthF  = buf.widthPx || 1280.0;
        const heightF = buf.heightPx || 480.0;
        const t       = elapsedBootSeconds;

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 0.5 * widthF, centerY: 0.5 * heightF, widthPx: widthF, heightPx: heightF,
            cornerRadiusPx: 18.0,
            primaryColor: [0.0, 0.0, 0.0, 1.0], secondaryColor: [0.0, 0.0, 0.0, 1.0],
        });

        const masterVis = smoothStep01(0.04, 0.28, t) * (1.0 - smoothStep01(2.08, 2.34, t));
        if (masterVis <= 0.005) return;

        const sportCoral     = [0.95, 0.31, 0.21, 1.00];
        const titaniumSilver = [0.72, 0.78, 0.86, 0.96];
        const slateMuted     = [0.42, 0.48, 0.56, 0.88];
        const nominalGreen   = [0.20, 0.92, 0.58, 1.00];

        const crestCx   = 0.5 * widthF;
        const crestCy   = 146.0;
        const ringSweep = easeInOutQuint(Math.max(0.0, Math.min(1.0, (t - 0.06) / 1.10)));

        GaugeComponents.appendCircularArc(buf, {
            centerX: crestCx, centerY: crestCy, innerRadiusPx: 54.0, outerRadiusPx: 55.6,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi,
            startColor: scaleAlpha([0.26, 0.30, 0.36, 0.75], masterVis),
            endColor: scaleAlpha([0.26, 0.30, 0.36, 0.75], masterVis),
        });
        GaugeComponents.appendPolarTickRing(buf, {
            centerX: crestCx, centerY: crestCy, majorInnerRadiusPx: 46.0, outerRadiusPx: 53.0,
            startAngleRad: -0.5 * kPi, sweepAngleRad: 2.0 * kPi,
            totalTickCount: 12, majorTickStride: 3, tickHalfWidthPx: 1.1,
            normalTickColor: scaleAlpha(titaniumSilver, 0.65 * masterVis),
            redlineTickColor: scaleAlpha(titaniumSilver, 0.65 * masterVis),
        });

        if (ringSweep > 0.005)
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: crestCx, centerY: crestCy, innerRadiusPx: 59.5, outerRadiusPx: 62.5,
                startAngleRad: -0.5 * kPi, sweepAngleRad: 2.0 * kPi * ringSweep,
                haloRadiusPx: 6.5, roundCaps: true,
                startColor: scaleAlpha(sportCoral, 0.35 * masterVis),
                endColor: scaleAlpha(sportCoral, masterVis),
            });
        }

        const crossCol = scaleAlpha([0.24, 0.28, 0.34, 0.65], masterVis);
        GaugeComponents.appendOrientedBar(buf, crestCx - 38.0, crestCy, crestCx + 38.0, crestCy, 1.0, crossCol, 0.4, 0.0);
        GaugeComponents.appendOrientedBar(buf, crestCx, crestCy - 38.0, crestCx, crestCy + 38.0, 1.0, crossCol, 0.4, 0.0);

        const handAng = -0.5 * kPi + 2.0 * kPi * ringSweep;
        GaugeComponents.appendOrientedBar(
            buf,
            crestCx - Math.cos(handAng) * 10.0, crestCy - Math.sin(handAng) * 10.0,
            crestCx + Math.cos(handAng) * 48.0, crestCy + Math.sin(handAng) * 48.0,
            2.2, scaleAlpha(sportCoral, masterVis), 1.0, 5.0);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: crestCx, centerY: crestCy, widthPx: 9.0, heightPx: 9.0,
            cornerRadiusPx: 4.5,
            primaryColor: scaleAlpha([0.96, 0.98, 1.0, 1.0], masterVis),
            secondaryColor: scaleAlpha([0.96, 0.98, 1.0, 1.0], masterVis),
        });

        GaugeComponents.appendText(
            buf, typeface, "CHRONO  //  TELEMETRY  OS",
            crestCx, 238.0, 19.0, scaleAlpha([0.96, 0.98, 1.0, 1.0], masterVis), "center", 3.2, 0.015, 0.0, [0, 0, 0, 0], 0.90);
        GaugeComponents.appendText(
            buf, typeface, "WEISSACH POWERTRAIN & INERTIAL DIAGNOSTICS  -  v4.2",
            crestCx, 263.0, 11.0, scaleAlpha(slateMuted, masterVis), "center", 1.8, 0.0, 0.0, [0, 0, 0, 0], 0.86);

        const stations = [
            { title: "FLAT-6 ECU",   metric: "SYNC 8500 RPM", cx: 230.0 },
            { title: "THERMAL LOOP", metric: "90^C / 4.2 BAR", cx: 503.0 },
            { title: "FUEL DIRECT",  metric: "RAIL 200 BAR",  cx: 777.0 },
            { title: "PASM G-LOAD",  metric: "3-AXIS ZEROED", cx: 1050.0 },
        ];
        for (let cIdx = 0; cIdx < 4; cIdx++)
        {
            const colStart = 0.30 + cIdx * 0.30;
            const colProg  = Math.max(0.0, Math.min(1.0, (t - colStart) / 0.34));
            const done     = colProg >= 1.0;
            const colLeft  = stations[cIdx].cx - 92.0;
            const colRight = stations[cIdx].cx + 92.0;

            if (cIdx > 0)
            {
                const sepX = 0.5 * (stations[cIdx - 1].cx + stations[cIdx].cx);
                GaugeComponents.appendOrientedBar(
                    buf, sepX, 306.0, sepX, 358.0, 1.0,
                    scaleAlpha([0.20, 0.24, 0.30, 0.70], masterVis), 0.4, 0.0);
            }

            const titleCol = done ? [0.95, 0.98, 1.0, 1.0] : (colProg > 0.0 ? [1.0, 0.86, 0.78, 0.96] : slateMuted);
            GaugeComponents.appendText(
                buf, typeface, stations[cIdx].title, colLeft, 316.0, 12.6,
                scaleAlpha(titleCol, masterVis), "left", 1.0, 0.008, 0.0, [0, 0, 0, 0], 0.88);
            GaugeComponents.appendText(
                buf, typeface, stations[cIdx].metric, colLeft, 336.0, 10.6,
                scaleAlpha(slateMuted, masterVis), "left", 0.7, 0.0, 0.0, [0, 0, 0, 0], 0.86);

            if (done)
            {
                this.appendCheckSymbol(buf, colRight - 28.0, 316.0, 9.5, scaleAlpha(nominalGreen, masterVis));
                GaugeComponents.appendText(
                    buf, typeface, "OK", colRight, 316.0, 12.2,
                    scaleAlpha(nominalGreen, masterVis), "right", 0.8, 0.01, 0.0, [0, 0, 0, 0], 0.88);
            }
            else if (colProg > 0.0)
            {
                GaugeComponents.appendText(
                    buf, typeface, "SCAN", colRight, 316.0, 11.6,
                    scaleAlpha(sportCoral, masterVis), "right", 0.8, 0.01, 0.0, [0, 0, 0, 0], 0.88);
            }
            else
            {
                GaugeComponents.appendText(
                    buf, typeface, "--", colRight, 316.0, 11.6,
                    scaleAlpha(slateMuted, 0.55 * masterVis), "right", 0.8, 0.0, 0.0, [0, 0, 0, 0], 0.86);
            }

            GaugeComponents.appendOrientedBar(
                buf, colLeft, 352.0, colRight, 352.0, 2.0,
                scaleAlpha([0.16, 0.19, 0.24, 0.85], masterVis), 1.0, 0.0);
            if (colProg > 0.01)
            {
                GaugeComponents.appendOrientedBar(
                    buf, colLeft, 352.0, colLeft + (colRight - colLeft) * colProg, 352.0, 2.4,
                    scaleAlpha(done ? nominalGreen : sportCoral, masterVis), 1.0, 3.5);
            }
        }

        const bootProg01 = smoothStep01(0.16, 1.82, t);
        const footerMsg  = bootProg01 >= 0.99
            ? "DIAGNOSTICS COMPLETE  //  INITIALIZING CHRONO CLUSTER"
            : "EXECUTING POWERTRAIN SELF-CHECK...";
        GaugeComponents.appendText(
            buf, typeface, footerMsg, crestCx, 404.0, 11.5,
            scaleAlpha(bootProg01 >= 0.99 ? sportCoral : titaniumSilver, masterVis), "center", 1.8, 0.0, 0.0, [0, 0, 0, 0], 0.88);

        GaugeComponents.appendOrientedBar(
            buf, 220.0, 426.0, widthF - 220.0, 426.0, 2.0,
            scaleAlpha([0.15, 0.18, 0.22, 0.90], masterVis), 1.0, 0.0);
        if (bootProg01 > 0.005)
        {
            GaugeComponents.appendOrientedBar(
                buf, 220.0, 426.0, 220.0 + (widthF - 440.0) * bootProg01, 426.0, 2.2,
                scaleAlpha(sportCoral, masterVis), 1.0, 4.5);
        }
    },

    // Bespoke Pure-Black OS Startup 02: Motorsport F1 Shift-Light & Race-ECU Boot Log
    appendTrackRibbonStartupScreen(buf, typeface, elapsedBootSeconds)
    {
        const smoothStep01 = (e0, e1, x) => {
            const t = Math.max(0.0, Math.min(1.0, (x - e0) / Math.max(e1 - e0, 1e-5)));
            return t * t * (3.0 - 2.0 * t);
        };
        const scaleAlpha = (rgba, aMul) => [rgba[0], rgba[1], rgba[2], Math.max(0.0, Math.min(1.0, rgba[3] * aMul))];

        const widthF  = buf.widthPx || 1280.0;
        const heightF = buf.heightPx || 480.0;
        const t       = elapsedBootSeconds;

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 0.5 * widthF, centerY: 0.5 * heightF, widthPx: widthF, heightPx: heightF,
            cornerRadiusPx: 14.0,
            primaryColor: [0.0, 0.0, 0.0, 1.0], secondaryColor: [0.0, 0.0, 0.0, 1.0],
        });

        const masterVis = smoothStep01(0.03, 0.24, t) * (1.0 - smoothStep01(2.08, 2.34, t));
        if (masterVis <= 0.005) return;

        const trackAmber   = [1.00, 0.52, 0.14, 1.00];
        const trackCrimson = [0.98, 0.18, 0.24, 1.00];
        const trackEmerald = [0.16, 0.94, 0.54, 1.00];
        const dimGray      = [0.42, 0.46, 0.52, 0.88];

        const ledProgress = smoothStep01(0.08, 1.45, t);
        const allGreen    = t >= 1.72;
        for (let led = 0; led < 15; led++)
        {
            const lx     = 325.0 + led * 45.0;
            const thresh = led / 14.0;
            const lit    = ledProgress >= thresh;

            let ledCol = [0.12, 0.13, 0.16, 0.85];
            if (lit)
            {
                if (allGreen)     ledCol = trackEmerald;
                else if (led < 5) ledCol = trackEmerald;
                else if (led < 10) ledCol = trackAmber;
                else              ledCol = trackCrimson;
            }
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: lx, centerY: 48.0, widthPx: 32.0, heightPx: 8.0,
                cornerRadiusPx: 4.0, haloRadiusPx: lit ? 5.5 : 0.0,
                primaryColor: scaleAlpha(ledCol, masterVis),
                secondaryColor: scaleAlpha(ledCol, masterVis),
            });
        }

        GaugeComponents.appendText(
            buf, typeface, "RACE-ECU  //  TRACK TELEMETRY LOADER v4.2",
            118.0, 96.0, 16.5, scaleAlpha([0.96, 0.97, 0.99, 1.0], masterVis), "left", 1.8, 0.012, 0.0, [0, 0, 0, 0], 0.90);

        const doneCount = Math.max(0, Math.min(6, Math.floor((t - 0.18) / 0.25)));
        const countLabel = `CHANNELS 0${doneCount} / 06`;
        GaugeComponents.appendText(
            buf, typeface, countLabel, widthF - 118.0, 96.0, 15.0,
            scaleAlpha(doneCount >= 6 ? trackEmerald : trackAmber, masterVis), "right", 1.4, 0.01, 0.0, [0, 0, 0, 0], 0.90);

        GaugeComponents.appendOrientedBar(
            buf, 118.0, 114.0, widthF - 118.0, 114.0, 1.4,
            scaleAlpha([0.24, 0.26, 0.30, 0.85], masterVis), 0.5, 0.0);

        const logLines = [
            { cmd: "> 01  CAN-FD POWERTRAIN BUS",    spec: "8.0 MBPS"  },
            { cmd: "> 02  DRY-SUMP OIL & THERMAL",   spec: "4.4 BAR"   },
            { cmd: "> 03  SEQUENTIAL TRANSAXLE",     spec: "8-SPD"     },
            { cmd: "> 04  TRACTION & LAUNCH CTRL",   spec: "TRACK 02"  },
            { cmd: "> 05  DOT-MATRIX TACH RIBBON",   spec: "9000 RPM"  },
            { cmd: "> 06  WHEEL SLIP & ABS ARRAY",   spec: "ARMED"     },
        ];
        for (let rIdx = 0; rIdx < 6; rIdx++)
        {
            const rowT0   = 0.18 + rIdx * 0.24;
            const rowProg = Math.max(0.0, Math.min(1.0, (t - rowT0) / 0.22));
            if (t < rowT0 - 0.08) continue;

            const ry   = 152.0 + rIdx * 36.0;
            const done = rowProg >= 1.0;

            const lineCol = done ? [0.92, 0.95, 0.98, 0.98] : trackAmber;
            GaugeComponents.appendText(
                buf, typeface, logLines[rIdx].cmd, 118.0, ry, 13.6,
                scaleAlpha(lineCol, masterVis), "left", 1.0, 0.005, 0.0, [0, 0, 0, 0], 0.88);
            GaugeComponents.appendText(
                buf, typeface, logLines[rIdx].spec, 622.0, ry, 12.6,
                scaleAlpha(dimGray, masterVis), "right", 0.8, 0.0, 0.0, [0, 0, 0, 0], 0.86);
            GaugeComponents.appendText(
                buf, typeface, done ? "OK" : "TEST", 718.0, ry, 13.4,
                scaleAlpha(done ? trackEmerald : trackAmber, masterVis), "right", 1.0, 0.012, 0.0, [0, 0, 0, 0], 0.88);
        }

        const gearCx   = 982.0;
        const gearCy   = 222.0;
        const testGear = t < 1.68 ? (Math.floor(t / 0.24) % 7) : 0;
        const octCol   = allGreen ? trackEmerald : trackAmber;

        const octR = 62.0;
        for (let eIdx = 0; eIdx < 8; eIdx++)
        {
            const a0 = (22.5 + eIdx * 45.0) * kDegToRad;
            const a1 = (22.5 + (eIdx + 1) * 45.0) * kDegToRad;
            GaugeComponents.appendOrientedBar(
                buf,
                gearCx + Math.cos(a0) * octR, gearCy + Math.sin(a0) * octR,
                gearCx + Math.cos(a1) * octR, gearCy + Math.sin(a1) * octR,
                2.2, scaleAlpha(octCol, 0.88 * masterVis), 1.0, 3.0);
        }
        this.appendOctagonalGearGraphic(
            buf, testGear, gearCx, gearCy, 27.0, 38.0, 5.2,
            scaleAlpha([0.98, 0.99, 1.0, 1.0], masterVis));

        GaugeComponents.appendText(
            buf, typeface, allGreen ? "TRANSAXLE READY" : "ACTUATOR SYNC",
            gearCx, gearCy + 84.0, 11.5,
            scaleAlpha(allGreen ? trackEmerald : dimGray, masterVis), "center", 1.6, 0.0, 0.0, [0, 0, 0, 0], 0.86);

        const lampCodes = [3, 5, 6, 0, 11];
        for (let lIdx = 0; lIdx < 5; lIdx++)
        {
            const lx   = gearCx - 104.0 + lIdx * 52.0;
            const pass = t >= (0.45 + lIdx * 0.24);
            const lCol = pass ? scaleAlpha(trackEmerald, 0.48 * masterVis) : scaleAlpha(trackCrimson, 0.92 * masterVis);
            GaugeComponents.appendComplicationGlyph(
                buf, 28, lx, 344.0, 24.0, 24.0, lCol, lCol, 0.0,
                pass ? 0.2 : 0.7, lampCodes[lIdx], lIdx === 4 ? 1.0 : 0.0);
        }

        const rampProg = smoothStep01(0.10, 1.78, t);
        GaugeComponents.appendText(
            buf, typeface,
            allGreen ? "TRACK TELEMETRY VERIFIED  //  ENGAGING RIBBON" : "CALIBRATING DOT-MATRIX TELEMETRY...",
            118.0, 408.0, 11.5, scaleAlpha(allGreen ? trackEmerald : trackAmber, masterVis), "left", 1.5, 0.0, 0.0, [0, 0, 0, 0], 0.88);

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 0.5 * widthF, centerY: 430.0, widthPx: widthF - 236.0, heightPx: 10.0,
            cornerRadiusPx: 3.0, dotMatrixPitchPx: 4.5,
            primaryColor: scaleAlpha([0.14, 0.15, 0.18, 0.85], masterVis),
            secondaryColor: scaleAlpha([0.14, 0.15, 0.18, 0.85], masterVis),
        });
        if (rampProg > 0.01)
        {
            const fullW = widthF - 236.0;
            const fillW = fullW * rampProg;
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: 118.0 + 0.5 * fillW, centerY: 430.0, widthPx: fillW, heightPx: 10.0,
                cornerRadiusPx: 3.0, dotMatrixPitchPx: 4.5, gradientMode: 2.0,
                primaryColor: scaleAlpha(trackAmber, masterVis),
                secondaryColor: scaleAlpha(allGreen ? trackEmerald : trackCrimson, masterVis),
            });
        }
    },

    // Bespoke Pure-Black OS Startup 03: Atelier Horlogerie Chronometre Calibre XII
    appendHorologicalStartupScreen(buf, typeface, elapsedBootSeconds)
    {
        const smoothStep01 = (e0, e1, x) => {
            const t = Math.max(0.0, Math.min(1.0, (x - e0) / Math.max(e1 - e0, 1e-5)));
            return t * t * (3.0 - 2.0 * t);
        };
        const scaleAlpha = (rgba, aMul) => [rgba[0], rgba[1], rgba[2], Math.max(0.0, Math.min(1.0, rgba[3] * aMul))];

        const widthF  = buf.widthPx || 1280.0;
        const heightF = buf.heightPx || 480.0;
        const t       = elapsedBootSeconds;

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 0.5 * widthF, centerY: 0.5 * heightF, widthPx: widthF, heightPx: heightF,
            cornerRadiusPx: 18.0,
            primaryColor: [0.0, 0.0, 0.0, 1.0], secondaryColor: [0.0, 0.0, 0.0, 1.0],
        });

        const masterVis = smoothStep01(0.05, 0.34, t) * (1.0 - smoothStep01(2.06, 2.34, t));
        if (masterVis <= 0.005) return;

        const champagneGold = [0.92, 0.77, 0.46, 1.00];
        const warmIvory     = [0.97, 0.93, 0.85, 0.98];
        const sapphireDeep  = [0.34, 0.68, 0.94, 0.92];
        const bronzeMuted   = [0.56, 0.47, 0.34, 0.88];

        const escCx      = 0.5 * widthF;
        const escCy      = 156.0;
        const wheelSweep = smoothStep01(0.08, 1.50, t);

        const ruleSpan = 340.0 * smoothStep01(0.10, 0.95, t);
        if (ruleSpan > 4.0)
        {
            GaugeComponents.appendOrientedBar(
                buf, escCx - 92.0 - ruleSpan, escCy, escCx - 92.0, escCy, 1.1,
                scaleAlpha(champagneGold, 0.55 * masterVis), 0.5, 0.0);
            GaugeComponents.appendOrientedBar(
                buf, escCx + 92.0, escCy, escCx + 92.0 + ruleSpan, escCy, 1.1,
                scaleAlpha(champagneGold, 0.55 * masterVis), 0.5, 0.0);
        }

        GaugeComponents.appendPolarTickRing(buf, {
            centerX: escCx, centerY: escCy, majorInnerRadiusPx: 56.0, outerRadiusPx: 66.0,
            startAngleRad: t * 0.55, sweepAngleRad: 2.0 * kPi,
            totalTickCount: 60, majorTickStride: 5, tickHalfWidthPx: 0.9,
            normalTickColor: scaleAlpha(champagneGold, 0.68 * masterVis),
            redlineTickColor: scaleAlpha(champagneGold, 0.68 * masterVis),
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: escCx, centerY: escCy, innerRadiusPx: 69.5, outerRadiusPx: 72.0,
            startAngleRad: -0.5 * kPi, sweepAngleRad: 2.0 * kPi * wheelSweep,
            haloRadiusPx: 5.5, roundCaps: true,
            startColor: scaleAlpha(bronzeMuted, 0.35 * masterVis),
            endColor: scaleAlpha(champagneGold, masterVis),
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: escCx, centerY: escCy, innerRadiusPx: 44.0, outerRadiusPx: 46.2,
            startAngleRad: 0.5 * kPi - t * 2.1, sweepAngleRad: -1.55 * kPi * wheelSweep,
            haloRadiusPx: 4.5, roundCaps: true,
            startColor: scaleAlpha(sapphireDeep, 0.25 * masterVis),
            endColor: scaleAlpha(champagneGold, 0.92 * masterVis),
        });

        const oscAng = -0.5 * kPi + Math.sin(t * 5.2) * 1.15;
        GaugeComponents.appendOrientedBar(
            buf,
            escCx - Math.cos(oscAng) * 16.0, escCy - Math.sin(oscAng) * 16.0,
            escCx + Math.cos(oscAng) * 54.0, escCy + Math.sin(oscAng) * 54.0,
            1.8, scaleAlpha(warmIvory, masterVis), 0.7, 4.0);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: escCx, centerY: escCy, widthPx: 7.0, heightPx: 7.0,
            cornerRadiusPx: 3.5, haloRadiusPx: 3.0,
            primaryColor: scaleAlpha(champagneGold, masterVis),
            secondaryColor: scaleAlpha(champagneGold, masterVis),
        });

        GaugeComponents.appendText(
            buf, typeface, "ATELIER  CHRONOMETRE  //  CALIBRE  XII",
            escCx, 266.0, 17.5, scaleAlpha(warmIvory, masterVis), "center", 3.6, 0.01, 0.0, [0, 0, 0, 0], 0.88);
        GaugeComponents.appendText(
            buf, typeface, "CERTIFIED  HOROLOGICAL  POWERTRAIN  INSTRUMENTATION",
            escCx, 290.0, 10.5, scaleAlpha(bronzeMuted, masterVis), "center", 2.4, 0.0, 0.0, [0, 0, 0, 0], 0.84);

        const stations = [
            { title: "ESCAPEMENT",  subtitle: "28,800 VPH", cx: 340.0 },
            { title: "POWERTRAIN",  subtitle: "V12 SILK",   cx: 640.0 },
            { title: "CHRONOGRAPH", subtitle: "ZERO INDEX", cx: 940.0 },
        ];
        for (let sIdx = 0; sIdx < 3; sIdx++)
        {
            const stStart = 0.36 + sIdx * 0.36;
            const stProg  = Math.max(0.0, Math.min(1.0, (t - stStart) / 0.48));
            const done    = stProg >= 1.0;
            const scx     = stations[sIdx].cx;
            const scy     = 364.0;

            GaugeComponents.appendCircularArc(buf, {
                centerX: scx, centerY: scy, innerRadiusPx: 22.0, outerRadiusPx: 23.6,
                startAngleRad: 140.0 * kDegToRad, sweepAngleRad: 260.0 * kDegToRad,
                startColor: scaleAlpha(bronzeMuted, 0.32 * masterVis),
                endColor: scaleAlpha(bronzeMuted, 0.32 * masterVis),
            });
            if (stProg > 0.01)
            {
                GaugeComponents.appendCircularArc(buf, {
                    centerX: scx, centerY: scy, innerRadiusPx: 21.6, outerRadiusPx: 24.2,
                    startAngleRad: 140.0 * kDegToRad, sweepAngleRad: 260.0 * kDegToRad * stProg,
                    haloRadiusPx: 4.0, roundCaps: true,
                    startColor: scaleAlpha(sapphireDeep, 0.55 * masterVis),
                    endColor: scaleAlpha(champagneGold, masterVis),
                });
            }

            if (done)
            {
                this.appendCheckSymbol(buf, scx, scy, 10.5, scaleAlpha(champagneGold, masterVis));
            }
            else
            {
                GaugeComponents.appendText(
                    buf, typeface, String(Math.round(stProg * 100)), scx, scy, 11.0,
                    scaleAlpha(warmIvory, 0.85 * masterVis), "center", 0.4, 0.0, 0.0, [0, 0, 0, 0], 0.86);
            }

            GaugeComponents.appendText(
                buf, typeface, stations[sIdx].title, scx, 406.0, 12.0,
                scaleAlpha(done ? warmIvory : bronzeMuted, masterVis), "center", 1.8, 0.0, 0.0, [0, 0, 0, 0], 0.86);
            GaugeComponents.appendText(
                buf, typeface, stations[sIdx].subtitle, scx, 424.0, 10.0,
                scaleAlpha(bronzeMuted, 0.82 * masterVis), "center", 1.2, 0.0, 0.0, [0, 0, 0, 0], 0.84);
        }
    },

    // Bespoke Pure-Black OS Startup 04: Cobalt Hyper-OS Dual-Radar & Optical Bus Sync
    appendCobaltDualStartupScreen(buf, typeface, elapsedBootSeconds)
    {
        const smoothStep01 = (e0, e1, x) => {
            const t = Math.max(0.0, Math.min(1.0, (x - e0) / Math.max(e1 - e0, 1e-5)));
            return t * t * (3.0 - 2.0 * t);
        };
        const scaleAlpha = (rgba, aMul) => [rgba[0], rgba[1], rgba[2], Math.max(0.0, Math.min(1.0, rgba[3] * aMul))];

        const widthF  = buf.widthPx || 1280.0;
        const heightF = buf.heightPx || 480.0;
        const t       = elapsedBootSeconds;

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 0.5 * widthF, centerY: 0.5 * heightF, widthPx: widthF, heightPx: heightF,
            cornerRadiusPx: 16.0,
            primaryColor: [0.0, 0.0, 0.0, 1.0], secondaryColor: [0.0, 0.0, 0.0, 1.0],
        });

        const masterVis = smoothStep01(0.03, 0.25, t) * (1.0 - smoothStep01(2.08, 2.34, t));
        if (masterVis <= 0.005) return;

        const cyanElectric = [0.16, 0.88, 1.00, 1.00];
        const cobaltDeep   = [0.10, 0.48, 0.98, 1.00];
        const crimsonNeon  = [0.92, 0.18, 0.34, 1.00];
        const mintNominal  = [0.18, 0.94, 0.62, 1.00];

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 0.5 * widthF, centerY: 0.5 * heightF, widthPx: 1252.0, heightPx: 454.0,
            cornerRadiusPx: 54.0, borderThicknessPx: 1.5, chamferCorners: true,
            primaryColor: [0.0, 0.0, 0.0, 0.0],
            secondaryColor: scaleAlpha([0.14, 0.36, 0.64, 0.65], masterVis),
        });

        const radarProg     = smoothStep01(0.12, 1.72, t);
        const radarCentersX = [284.0, 996.0];
        const radarTitles   = ["VELOCITY RADAR", "TORQUE INVERTER"];
        const radarSub      = ["OPTICAL 180 KM/H", "9000 RPM REDLINE"];

        for (let rIdx = 0; rIdx < 2; rIdx++)
        {
            const ncx = radarCentersX[rIdx];
            const ncy = 212.0;
            const dir = rIdx === 0 ? 1.0 : -1.0;

            GaugeComponents.appendPolarTickRing(buf, {
                centerX: ncx, centerY: ncy, majorInnerRadiusPx: 74.0, outerRadiusPx: 84.0,
                startAngleRad: dir * t * 0.8, sweepAngleRad: 2.0 * kPi,
                totalTickCount: 36, majorTickStride: 3, tickHalfWidthPx: 1.2,
                normalTickColor: scaleAlpha(cobaltDeep, 0.72 * masterVis),
                redlineTickColor: scaleAlpha(cobaltDeep, 0.72 * masterVis),
            });
            GaugeComponents.appendCircularArc(buf, {
                centerX: ncx, centerY: ncy, innerRadiusPx: 89.0, outerRadiusPx: 93.0,
                startAngleRad: -0.5 * kPi, sweepAngleRad: dir * 2.0 * kPi * radarProg,
                haloRadiusPx: 6.0, roundCaps: true,
                startColor: scaleAlpha(cobaltDeep, 0.45 * masterVis),
                endColor: scaleAlpha((rIdx === 1 && radarProg > 0.78) ? crimsonNeon : cyanElectric, masterVis),
            });

            const pctStr = `${String(Math.round(radarProg * 100)).padStart(2, "0")}%`;
            GaugeComponents.appendText(
                buf, typeface, pctStr, ncx, ncy - 6.0, 25.0,
                scaleAlpha([0.96, 0.99, 1.0, 1.0], masterVis), "center", 1.0, 0.02, 0.0, [0, 0, 0, 0], 0.90);
            GaugeComponents.appendText(
                buf, typeface, radarProg >= 0.99 ? "LOCKED" : "SYNCING", ncx, ncy + 20.0, 10.5,
                scaleAlpha(radarProg >= 0.99 ? mintNominal : cyanElectric, masterVis), "center", 1.4, 0.0, 0.0, [0, 0, 0, 0], 0.88);
            GaugeComponents.appendText(
                buf, typeface, radarTitles[rIdx], ncx, 330.0, 13.0,
                scaleAlpha(cyanElectric, masterVis), "center", 1.4, 0.0, 0.0, [0, 0, 0, 0], 0.88);
            GaugeComponents.appendText(
                buf, typeface, radarSub[rIdx], ncx, 348.0, 10.2,
                scaleAlpha([0.48, 0.62, 0.78, 0.88], masterVis), "center", 1.0, 0.0, 0.0, [0, 0, 0, 0], 0.86);
        }

        GaugeComponents.appendText(
            buf, typeface, "COBALT  //  HYPER-OS  v4.2",
            640.0, 84.0, 18.5, scaleAlpha([0.96, 0.99, 1.0, 1.0], masterVis), "center", 2.6, 0.015, 0.0, [0, 0, 0, 0], 0.90);
        GaugeComponents.appendText(
            buf, typeface, "DUAL-RADAR OPTICAL BUS & TELLTALE VERIFICATION",
            640.0, 108.0, 10.5, scaleAlpha([0.46, 0.64, 0.82, 0.90], masterVis), "center", 1.5, 0.0, 0.0, [0, 0, 0, 0], 0.86);

        const busChecks = [
            "HV BATTERY THERMAL",
            "DUAL-RADAR OPTICS",
            "TORQUE VECTORING",
            "ISO LAMP MATRIX",
        ];
        for (let bIdx = 0; bIdx < 4; bIdx++)
        {
            const bProg = Math.max(0.0, Math.min(1.0, (t - (0.28 + bIdx * 0.30)) / 0.32));
            const done  = bProg >= 1.0;
            const by    = 156.0 + bIdx * 32.0;

            GaugeComponents.appendText(
                buf, typeface, busChecks[bIdx], 446.0, by, 12.6,
                scaleAlpha(done ? [0.92, 0.98, 1.0, 1.0] : [0.42, 0.56, 0.72, 0.86], masterVis), "left", 1.0, 0.0, 0.0, [0, 0, 0, 0], 0.88);
            if (done)
            {
                this.appendCheckSymbol(buf, 804.0, by, 9.0, scaleAlpha(mintNominal, masterVis));
                GaugeComponents.appendText(
                    buf, typeface, "OK", 836.0, by, 12.0,
                    scaleAlpha(mintNominal, masterVis), "right", 0.8, 0.01, 0.0, [0, 0, 0, 0], 0.88);
            }
            else
            {
                GaugeComponents.appendText(
                    buf, typeface, bProg > 0.0 ? "SYNC" : "WAIT", 836.0, by, 11.5,
                    scaleAlpha(bProg > 0.0 ? cyanElectric : [0.34, 0.46, 0.60, 0.80], masterVis), "right", 0.8, 0.0, 0.0, [0, 0, 0, 0], 0.86);
            }
        }

        const halfSpan = 210.0 * radarProg;
        GaugeComponents.appendOrientedBar(
            buf, 430.0, 294.0, 850.0, 294.0, 2.0,
            scaleAlpha([0.10, 0.22, 0.36, 0.90], masterVis), 1.0, 0.0);
        if (halfSpan > 2.0)
        {
            GaugeComponents.appendOrientedBar(
                buf, 640.0 - halfSpan, 294.0, 640.0 + halfSpan, 294.0, 2.4,
                scaleAlpha(cyanElectric, masterVis), 1.0, 5.5);
        }

        const waveLamps = [
            { code:  0, sub: 2.0, col: crimsonNeon },
            { code:  3, sub: 0.0, col: crimsonNeon },
            { code:  5, sub: 0.0, col: [1.00, 0.66, 0.14, 1.0] },
            { code:  6, sub: 0.0, col: crimsonNeon },
            { code:  0, sub: 0.0, col: [1.00, 0.66, 0.14, 1.0] },
            { code: 11, sub: 1.0, col: [1.00, 0.66, 0.14, 1.0] },
            { code: 22, sub: 0.0, col: mintNominal },
            { code: 14, sub: 0.0, col: cyanElectric },
        ];
        for (let wIdx = 0; wIdx < 8; wIdx++)
        {
            const wx     = 416.0 + wIdx * 64.0;
            const active = t >= (0.22 + wIdx * 0.14);
            const col    = active
                ? scaleAlpha(waveLamps[wIdx].col, masterVis)
                : scaleAlpha([0.14, 0.22, 0.32, 0.65], masterVis);
            GaugeComponents.appendComplicationGlyph(
                buf, 28, wx, 412.0, 28.0, 28.0, col, col, 0.0,
                active ? 0.75 : 0.0, waveLamps[wIdx].code, waveLamps[wIdx].sub);
        }
    },

    // Bespoke Pure-Black OS Startup 05: GT-Chrono 10K Atmospheric Titanium Bezel & Quad Fluid Check
    appendGrandTourerStartupScreen(buf, typeface, elapsedBootSeconds)
    {
        const smoothStep01 = (e0, e1, x) => {
            const t = Math.max(0.0, Math.min(1.0, (x - e0) / Math.max(e1 - e0, 1e-5)));
            return t * t * (3.0 - 2.0 * t);
        };
        const easeInOutQuint = (x) => {
            const t = Math.max(0.0, Math.min(1.0, x));
            return t < 0.5 ? (16.0 * t * t * t * t * t) : (1.0 - Math.pow(-2.0 * t + 2.0, 5.0) * 0.5);
        };
        const scaleAlpha = (rgba, aMul) => [rgba[0], rgba[1], rgba[2], Math.max(0.0, Math.min(1.0, rgba[3] * aMul))];

        const widthF  = buf.widthPx || 1280.0;
        const heightF = buf.heightPx || 480.0;
        const t       = elapsedBootSeconds;

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 0.5 * widthF, centerY: 0.5 * heightF, widthPx: widthF, heightPx: heightF,
            cornerRadiusPx: 18.0,
            primaryColor: [0.0, 0.0, 0.0, 1.0], secondaryColor: [0.0, 0.0, 0.0, 1.0],
        });

        const masterVis = smoothStep01(0.04, 0.26, t) * (1.0 - smoothStep01(2.08, 2.34, t));
        if (masterVis <= 0.005) return;

        const iceBlue      = [0.24, 0.58, 1.00, 1.00];
        const titaniumTint = [0.76, 0.80, 0.86, 0.96];
        const slateDim     = [0.44, 0.48, 0.54, 0.88];
        const crimsonRed   = [1.00, 0.16, 0.20, 1.00];
        const mintNominal  = [0.20, 0.92, 0.58, 1.00];

        const dialCx     = 0.5 * widthF;
        const dialCy     = 156.0;
        const pipSweep01 = easeInOutQuint(Math.max(0.0, Math.min(1.0, (t - 0.06) / 1.32)));

        GaugeComponents.appendCircularArc(buf, {
            centerX: dialCx, centerY: dialCy, innerRadiusPx: 68.0, outerRadiusPx: 70.0,
            startAngleRad: 90.0 * kDegToRad, sweepAngleRad: 300.0 * kDegToRad,
            startColor: scaleAlpha([0.24, 0.26, 0.30, 0.85], masterVis),
            endColor: scaleAlpha([0.24, 0.26, 0.30, 0.85], masterVis),
        });

        if (pipSweep01 > 0.005)
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: dialCx, centerY: dialCy, innerRadiusPx: 61.5, outerRadiusPx: 64.0,
                startAngleRad: 90.0 * kDegToRad, sweepAngleRad: 300.0 * kDegToRad * pipSweep01,
                haloRadiusPx: 5.5, roundCaps: true,
                startColor: scaleAlpha(iceBlue, 0.35 * masterVis),
                endColor: scaleAlpha(pipSweep01 > 0.90 ? crimsonRed : iceBlue, masterVis),
            });
        }

        for (let pipIdx = 0; pipIdx <= 10; pipIdx++)
        {
            const lit  = pipSweep01 >= (pipIdx / 10.0);
            const ang  = (90.0 + pipIdx * 30.0) * kDegToRad;
            const pCol = lit
                ? scaleAlpha(pipIdx === 10 ? crimsonRed : [0.98, 0.99, 1.0, 1.0], masterVis)
                : scaleAlpha([0.20, 0.22, 0.26, 0.70], masterVis);
            GaugeComponents.appendOrientedBar(
                buf,
                dialCx + Math.cos(ang) * 73.0, dialCy + Math.sin(ang) * 73.0,
                dialCx + Math.cos(ang) * 81.0, dialCy + Math.sin(ang) * 81.0,
                2.6, pCol, 0.9, lit ? 4.5 : 0.0);
        }

        const needleAng = (90.0 + 300.0 * pipSweep01) * kDegToRad;
        GaugeComponents.appendOrientedBar(
            buf,
            dialCx + Math.cos(needleAng) * 14.0, dialCy + Math.sin(needleAng) * 14.0,
            dialCx + Math.cos(needleAng) * 60.0, dialCy + Math.sin(needleAng) * 60.0,
            3.6, scaleAlpha(iceBlue, 0.85 * masterVis), 1.6, 6.5);
        GaugeComponents.appendOrientedBar(
            buf,
            dialCx + Math.cos(needleAng) * 14.0, dialCy + Math.sin(needleAng) * 14.0,
            dialCx + Math.cos(needleAng) * 61.0, dialCy + Math.sin(needleAng) * 61.0,
            1.8, scaleAlpha([0.98, 0.99, 1.0, 1.0], masterVis), 0.8, 1.5);

        GaugeComponents.appendText(
            buf, typeface, String(Math.round(pipSweep01 * 10.0)), dialCx, dialCy - 4.0, 22.0,
            scaleAlpha([0.98, 0.99, 1.0, 1.0], masterVis), "center", 0.0, 0.02, 0.0, [0, 0, 0, 0], 0.90);
        GaugeComponents.appendText(
            buf, typeface, "x1000", dialCx, dialCy + 18.0, 9.2,
            scaleAlpha(slateDim, masterVis), "center", 0.8, 0.0, 0.0, [0, 0, 0, 0], 0.86);

        const wingStations = [
            { title: "COOLANT CIRCUIT", spec: "100-265^F",   posX:  168.0, posY: 118.0, leftAligned: true  },
            { title: "FUEL CELL LEVEL", spec: "RESERVE 1/1", posX:  168.0, posY: 200.0, leftAligned: true  },
            { title: "DRY-SUMP TEMP",   spec: "100-320^F",   posX: 1112.0, posY: 118.0, leftAligned: false },
            { title: "OIL RAIL PRESS",  spec: "0-800 kPa",   posX: 1112.0, posY: 200.0, leftAligned: false },
        ];
        for (let wIdx = 0; wIdx < 4; wIdx++)
        {
            const wProg = Math.max(0.0, Math.min(1.0, (t - (0.24 + wIdx * 0.28)) / 0.34));
            const done  = wProg >= 1.0;
            const ws    = wingStations[wIdx];
            const align = ws.leftAligned ? "left" : "right";

            GaugeComponents.appendText(
                buf, typeface, ws.title, ws.posX, ws.posY, 12.8,
                scaleAlpha(done ? [0.96, 0.98, 1.0, 1.0] : titaniumTint, masterVis), align, 1.1, 0.008, 0.0, [0, 0, 0, 0], 0.88);
            GaugeComponents.appendText(
                buf, typeface, done ? "NOMINAL  //  OK" : ws.spec, ws.posX, ws.posY + 20.0, 10.6,
                scaleAlpha(done ? mintNominal : iceBlue, masterVis), align, 0.9, 0.0, 0.0, [0, 0, 0, 0], 0.86);

            const barX0 = ws.leftAligned ? ws.posX : (ws.posX - 210.0);
            const barX1 = ws.leftAligned ? (ws.posX + 210.0) : ws.posX;
            GaugeComponents.appendOrientedBar(
                buf, barX0, ws.posY + 36.0, barX1, ws.posY + 36.0, 2.0,
                scaleAlpha([0.16, 0.18, 0.22, 0.90], masterVis), 1.0, 0.0);
            if (wProg > 0.01)
            {
                const fillEnd = ws.leftAligned ? (barX0 + 210.0 * wProg) : (barX1 - 210.0 * wProg);
                GaugeComponents.appendOrientedBar(
                    buf, ws.leftAligned ? barX0 : fillEnd, ws.posY + 36.0,
                    ws.leftAligned ? fillEnd : barX1, ws.posY + 36.0,
                    2.4, scaleAlpha(done ? titaniumTint : iceBlue, masterVis), 1.0, 3.5);
            }
        }

        GaugeComponents.appendText(
            buf, typeface, "GT-CHRONO  //  10K ATMOSPHERIC OS  v4.2",
            dialCx, 286.0, 18.0, scaleAlpha([0.97, 0.98, 1.0, 1.0], masterVis), "center", 2.8, 0.014, 0.0, [0, 0, 0, 0], 0.90);
        GaugeComponents.appendText(
            buf, typeface, "BRUSHED TITANIUM CENTRAL TACHOMETER  &  QUAD FLUID TELEMETRY",
            dialCx, 311.0, 10.8, scaleAlpha(slateDim, masterVis), "center", 1.8, 0.0, 0.0, [0, 0, 0, 0], 0.86);

        const bootProg01 = smoothStep01(0.14, 1.82, t);
        GaugeComponents.appendText(
            buf, typeface,
            bootProg01 >= 0.99
                ? "QUAD-WING SENSORS VERIFIED  //  LOADING 10K TACHOMETER"
                : "CALIBRATING 10,000 RPM STEPPER & FLUID TRANSDUCERS...",
            dialCx, 396.0, 11.4, scaleAlpha(bootProg01 >= 0.99 ? mintNominal : iceBlue, masterVis), "center", 1.6, 0.0, 0.0, [0, 0, 0, 0], 0.88);

        GaugeComponents.appendOrientedBar(
            buf, 210.0, 420.0, widthF - 210.0, 420.0, 2.0,
            scaleAlpha([0.15, 0.17, 0.21, 0.90], masterVis), 1.0, 0.0);
        if (bootProg01 > 0.005)
        {
            GaugeComponents.appendOrientedBar(
                buf, 210.0, 420.0, 210.0 + (widthF - 420.0) * bootProg01, 420.0, 2.4,
                scaleAlpha(iceBlue, masterVis), 1.0, 5.0);
        }
    },

    appendThemeStartupScreen(buf, typeface, themeId, elapsedBootSeconds)
    {
        switch (themeId)
        {
            case 0:
                this.appendSportChronoStartupScreen(buf, typeface, elapsedBootSeconds);
                break;
            case 1:
                this.appendTrackRibbonStartupScreen(buf, typeface, elapsedBootSeconds);
                break;
            case 2:
                this.appendHorologicalStartupScreen(buf, typeface, elapsedBootSeconds);
                break;
            case 3:
                this.appendCobaltDualStartupScreen(buf, typeface, elapsedBootSeconds);
                break;
            case 4:
            default:
                this.appendGrandTourerStartupScreen(buf, typeface, elapsedBootSeconds);
                break;
        }
    },

    appendClusterEmergenceVeil(buf, themeId, clusterReveal01)
    {
        if (clusterReveal01 >= 0.998) return;

        const widthF    = buf.widthPx || 1280.0;
        const heightF   = buf.heightPx || 480.0;
        const veilAlpha = Math.max(0.0, Math.min(1.0, 1.0 - clusterReveal01));

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 0.5 * widthF,
            centerY: 0.5 * heightF,
            widthPx: widthF,
            heightPx: heightF,
            cornerRadiusPx: themeId === 1 ? 14.0 : 18.0,
            primaryColor: [0.0, 0.0, 0.0, veilAlpha],
            secondaryColor: [0.0, 0.0, 0.0, veilAlpha],
        });
    },
};
