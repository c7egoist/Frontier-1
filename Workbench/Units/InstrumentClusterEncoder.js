/*============================================================================================================================================
                                                INSTRUMENTCLUSTERENCODER.JS
============================================================================================================================================*/
// 🧩 Modular GPU primitive encoder for Surface 2: Animated Digital Instrument Cluster (1280x480) with 3 switchable themes

import { GaugeComponents, PeakHoldTracker, SpringDamperSolver, resolveProfileAccent } from "../Runtime/ModularGaugeComponents.js";

function evaluateThermalColor(tempC)
{
    if (tempC < 65.0) return [0.26, 0.74, 0.98, 0.95];
    if (tempC < 95.0) return [0.24, 0.86, 0.54, 0.95];
    if (tempC < 110.0) return [0.98, 0.72, 0.20, 0.96];
    return [0.98, 0.28, 0.28, 0.98];
}

export class InstrumentClusterEncoder
{
    static WidthPx  = 1280;
    static HeightPx = 480;

    constructor()
    {
        this.rpmSpring   = new SpringDamperSolver(25.0, 0.76, 850.0);
        this.speedSpring = new SpringDamperSolver(18.0, 0.86, 0.0);
        this.boostSpring = new SpringDamperSolver(19.0, 0.80, 0.0);
        this.gLatSpring  = new SpringDamperSolver(16.0, 0.78, 0.0);
        this.gLonSpring  = new SpringDamperSolver(16.0, 0.78, 0.0);
        this.rpmPeak     = new PeakHoldTracker(1.30, 1100.0);
    }

    encodeSurface(buf, typeface, reading, config)
    {
        buf.resetCycle();
        const dt       = reading.deltaSeconds;
        const sRpm     = Math.max(0.0, this.rpmSpring.advance(reading.engineRpm, dt));
        const sSpd     = Math.max(0.0, this.speedSpring.advance(reading.speedKph, dt));
        const sBoost   = this.boostSpring.advance(reading.turboBoostBar, dt);
        const sGLat    = this.gLatSpring.advance(reading.lateralG, dt);
        const sGLon    = this.gLonSpring.advance(reading.longitudinalG, dt);
        const pRpm     = this.rpmPeak.advance(sRpm, dt);
        const shiftCue = sRpm >= reading.redlineRpm * 0.95;

        // Deep OLED Glass Backdrop
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 240.0, widthPx: 1276.0, heightPx: 476.0,
            cornerRadiusPx: 26.0, borderThicknessPx: 2.0, gradientMode: 1.0,
            primaryColor: [0.035, 0.040, 0.050, 0.99], secondaryColor: [0.065, 0.072, 0.088, 0.99],
        });

        const accent = resolveProfileAccent(config.driveProfile);

        // Top Header Bar
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 26.0, widthPx: 1200.0, heightPx: 34.0,
            cornerRadiusPx: 14.0, borderThicknessPx: 1.0,
            primaryColor: [0.07, 0.08, 0.10, 0.92], secondaryColor: [0.18, 0.21, 0.26, 0.85],
        });
        const modeLabels = ["COMFORT", "SPORT", "TRACK", "DRIFT"];
        GaugeComponents.appendText(buf, typeface, modeLabels[config.driveProfile] || "SPORT", 84.0, 26.0, 15.0, accent, "left", 1.2, 0.03);
        GaugeComponents.appendText(buf, typeface, config.stabilityControlEnabled ? "ESC ON" : "ESC OFF", 240.0, 26.0, 13.0,
            config.stabilityControlEnabled ? [0.68, 0.74, 0.82, 0.90] : [0.98, 0.68, 0.20, 0.98], "left", 1.0);
        GaugeComponents.appendText(buf, typeface, config.tractionControlEnabled ? "TCS SPORT" : "TCS OFF", 356.0, 26.0, 13.0,
            config.tractionControlEnabled ? [0.68, 0.74, 0.82, 0.90] : [0.98, 0.40, 0.30, 0.98], "left", 1.0);

        if (reading.leftSignalActive || (shiftCue && Math.sin(reading.elapsedSeconds * 28.0) > 0.0))
            GaugeComponents.appendChevronSignal(buf, 548.0, 26.0, 9.0, 2.5, 5.5, Math.PI, 6.0, [0.24, 0.94, 0.56, 1.0]);
        if (reading.rightSignalActive || (shiftCue && Math.sin(reading.elapsedSeconds * 28.0) > 0.0))
            GaugeComponents.appendChevronSignal(buf, 732.0, 26.0, 9.0, 2.5, 5.5, 0.0, 6.0, [0.24, 0.94, 0.56, 1.0]);

        GaugeComponents.appendText(
            buf, typeface, `RANGE ${Math.round(reading.estimatedRangeKm)} KM   |   ODO ${reading.odometerKm.toFixed(1)} KM`,
            1198.0, 26.0, 13.0, [0.76, 0.80, 0.86, 0.92], "right", 0.9);

        // Theme Content
        if (config.clusterTheme === 0)
            this.encodeChronoDualDial(buf, typeface, reading, config, sRpm, pRpm, sSpd, sBoost, sGLat, sGLon, shiftCue);
        else if (config.clusterTheme === 1)
            this.encodeHorizontalRibbonTach(buf, typeface, reading, config, sRpm, pRpm, sSpd, sBoost, shiftCue);
        else
            this.encodeMinimalistHalo(buf, typeface, reading, config, sRpm, sSpd, sBoost, shiftCue);

        // Footer
        GaugeComponents.appendText(
            buf, typeface, `WATER ${Math.round(reading.coolantCelsius)}C   OIL ${Math.round(reading.oilCelsius)}C`,
            84.0, 454.0, 13.0, [0.70, 0.75, 0.82, 0.92], "left", 0.8);
        GaugeComponents.appendText(buf, typeface, "FUEL", 1028.0, 454.0, 12.5, [0.70, 0.75, 0.82, 0.92], "right", 0.8);
        GaugeComponents.appendSegmentedMeter(buf, 1122.0, 454.0, 156.0, 10.0, 12, reading.fuelLevel01, 3.0, 2.5, false, [0.22, 0.82, 0.94, 0.95], accent);
    }

    encodeChronoDualDial(buf, typeface, reading, config, sRpm, pRpm, sSpd, sBoost, sGLat, sGLon, shiftCue)
    {
        const accent   = resolveProfileAccent(config.driveProfile);
        const tachX    = 640.0, tachY = 258.0;
        const startAng = 135.0 * (Math.PI / 180.0);
        const fullSwp  = 270.0 * (Math.PI / 180.0);
        const maxRpm   = Math.max(1000.0, reading.maximumRpm);
        const rpmFrac  = Math.max(0.0, Math.min(1.0, sRpm / maxRpm));
        const peakFrac = Math.max(0.0, Math.min(1.0, pRpm / maxRpm));
        const redFrac  = Math.max(0.0, Math.min(0.98, reading.redlineRpm / maxRpm));

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: tachX, centerY: tachY, widthPx: 384.0, heightPx: 384.0,
            cornerRadiusPx: 192.0, borderThicknessPx: 2.0, gradientMode: 3.0,
            primaryColor: [0.055, 0.062, 0.078, 0.96], secondaryColor: [0.025, 0.028, 0.035, 0.98],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: tachX, centerY: tachY, innerRadiusPx: 168.0, outerRadiusPx: 184.0,
            startAngleRad: startAng, sweepAngleRad: fullSwp,
            startColor: [0.12, 0.15, 0.20, 0.88], endColor: [0.16, 0.18, 0.24, 0.88],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: tachX, centerY: tachY, innerRadiusPx: 168.0, outerRadiusPx: 184.0,
            startAngleRad: startAng + fullSwp * redFrac, sweepAngleRad: fullSwp * (1.0 - redFrac),
            haloRadiusPx: 5.0, startColor: [0.86, 0.20, 0.22, 0.72], endColor: [1.0, 0.24, 0.24, 0.96],
        });
        if (rpmFrac > 0.005)
        {
            const hi = rpmFrac >= redFrac ? [1.0, 0.26, 0.24, 1.0] : accent;
            GaugeComponents.appendCircularArc(buf, {
                centerX: tachX, centerY: tachY, innerRadiusPx: 167.0, outerRadiusPx: 185.0,
                startAngleRad: startAng, sweepAngleRad: fullSwp * rpmFrac,
                haloRadiusPx: 10.0, startColor: [0.18, 0.76, 0.98, 0.98], endColor: hi,
            });
        }
        if (peakFrac > 0.02)
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: tachX, centerY: tachY, innerRadiusPx: 164.0, outerRadiusPx: 188.0,
                startAngleRad: startAng + fullSwp * peakFrac - 0.012, sweepAngleRad: 0.024,
                haloRadiusPx: 6.0, startColor: [1.0, 0.84, 0.28, 1.0], endColor: [1.0, 0.84, 0.28, 1.0],
            });
        }

        GaugeComponents.appendPolarTickRing(buf, {
            centerX: tachX, centerY: tachY, majorInnerRadiusPx: 148.0, outerRadiusPx: 165.0,
            tickHalfWidthPx: 1.4, startAngleRad: startAng, sweepAngleRad: fullSwp,
            totalTickCount: 46, majorTickStride: 5, redlineStartFrac: redFrac,
        });

        for (let k = 0; k <= 8; k++)
        {
            const f   = k / 8.5;
            const ang = startAng + fullSwp * f;
            const col = k >= 8 ? [1.0, 0.34, 0.32, 1.0] : [0.88, 0.92, 0.96, 0.96];
            GaugeComponents.appendText(buf, typeface, String(k), tachX + Math.cos(ang) * 129.0, tachY + Math.sin(ang) * 129.0, 18.0, col, "center", 0.0, 0.03);
        }

        const needleAng = startAng + fullSwp * rpmFrac;
        const trailRad  = Math.max(-0.42, Math.min(0.42, this.rpmSpring.vel / maxRpm * 0.22));
        GaugeComponents.appendTaperedNeedle(buf, {
            centerX: tachX, centerY: tachY, innerStartRadiusPx: 44.0, tipRadiusPx: 176.0,
            rootHalfWidthPx: 4.5, tipHalfWidthPx: 1.1, angleRad: needleAng, trailSweepRad: trailRad,
            bossRadiusPx: 0.0, needleColor: [1.0, 0.34, 0.26, 1.0], trailColor: [accent[0], accent[1], accent[2], 0.32],
        });

        const gearText = reading.activeGear < 0 ? "R" : (reading.activeGear === 0 ? "N" : String(Math.min(99, reading.activeGear)));
        GaugeComponents.appendText(buf, typeface, gearText, tachX, tachY - 26.0, 56.0, shiftCue ? [1.0, 0.32, 0.28, 1.0] : accent, "center", 0.0, 0.06, 0.55, accent);
        GaugeComponents.appendRollingSpeed(buf, typeface, sSpd, tachX, tachY + 46.0, 44.0, [0.96, 0.98, 1.0, 1.0], 0.25, accent);
        GaugeComponents.appendText(buf, typeface, "KM/H  x1000 RPM", tachX, tachY + 84.0, 12.0, [0.64, 0.70, 0.78, 0.92], "center", 1.1);

        // Left Pod: Turbo Boost & Output
        const leftX = 236.0;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: leftX, centerY: tachY, widthPx: 310.0, heightPx: 304.0,
            cornerRadiusPx: 22.0, borderThicknessPx: 1.5,
            primaryColor: [0.06, 0.07, 0.09, 0.90], secondaryColor: [0.16, 0.19, 0.24, 0.85],
        });
        GaugeComponents.appendText(buf, typeface, "TURBO BOOST & OUTPUT", leftX, tachY - 122.0, 13.0, [0.68, 0.74, 0.82, 0.92], "center", 1.1);

        const boostNorm = Math.max(0.0, Math.min(1.0, (sBoost + 0.5) / 2.3));
        GaugeComponents.appendCircularArc(buf, {
            centerX: leftX, centerY: tachY - 10.0, innerRadiusPx: 82.0, outerRadiusPx: 96.0,
            startAngleRad: 140.0 * Math.PI / 180.0, sweepAngleRad: 260.0 * Math.PI / 180.0,
            startColor: [0.13, 0.16, 0.21, 0.90], endColor: [0.13, 0.16, 0.21, 0.90],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: leftX, centerY: tachY - 10.0, innerRadiusPx: 82.0, outerRadiusPx: 96.0,
            startAngleRad: 140.0 * Math.PI / 180.0, sweepAngleRad: (260.0 * Math.PI / 180.0) * boostNorm,
            haloRadiusPx: 7.0, startColor: [0.22, 0.78, 0.98, 1.0], endColor: accent,
        });
        const bSign = sBoost >= 0 ? "+" : "";
        GaugeComponents.appendText(buf, typeface, `${bSign}${sBoost.toFixed(2)}`, leftX, tachY - 18.0, 30.0, [0.95, 0.98, 1.0, 1.0], "center", 0.5, 0.03);
        GaugeComponents.appendText(buf, typeface, "BAR", leftX, tachY + 14.0, 13.0, accent, "center", 1.2);
        GaugeComponents.appendText(buf, typeface, `${Math.round(reading.enginePowerKw)} KW   ${Math.round(reading.engineTorqueNm)} NM`, leftX, tachY + 68.0, 15.0, [0.86, 0.90, 0.95, 0.95], "center", 0.9);

        GaugeComponents.appendText(buf, typeface, "THR", leftX - 122.0, tachY + 106.0, 11.5, [0.62, 0.68, 0.75, 0.90], "left");
        GaugeComponents.appendSegmentedMeter(buf, leftX + 18.0, tachY + 106.0, 196.0, 9.0, 16, reading.throttle01, 2.5, 2.0, false, [0.20, 0.84, 0.56, 0.96], [0.24, 0.96, 0.76, 1.0]);
        GaugeComponents.appendText(buf, typeface, "BRK", leftX - 122.0, tachY + 128.0, 11.5, [0.62, 0.68, 0.75, 0.90], "left");
        GaugeComponents.appendSegmentedMeter(buf, leftX + 18.0, tachY + 128.0, 196.0, 9.0, 16, reading.brake01, 2.5, 2.0, false, [0.95, 0.34, 0.28, 0.96], [1.0, 0.20, 0.20, 1.0]);

        // Right Pod: Tyre Thermal & G-Load
        const rightX = 1044.0;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: rightX, centerY: tachY, widthPx: 310.0, heightPx: 304.0,
            cornerRadiusPx: 22.0, borderThicknessPx: 1.5,
            primaryColor: [0.06, 0.07, 0.09, 0.90], secondaryColor: [0.16, 0.19, 0.24, 0.85],
        });
        GaugeComponents.appendText(buf, typeface, "TYRE THERMAL & G-LOAD", rightX, tachY - 122.0, 13.0, [0.68, 0.74, 0.82, 0.92], "center", 1.1);

        const carX = rightX - 62.0, carY = tachY + 8.0;
        GaugeComponents.appendChassisSilhouette(buf, carX, carY, 86.0, 168.0, [0.11, 0.14, 0.18, 0.88], [0.34, 0.44, 0.56, 0.92]);
        const cOff = [[-42, -52], [42, -52], [-42, 52], [42, 52]];
        for (let i = 0; i < 4; i++)
        {
            const tc  = reading.corners[i].tyreSurfaceCelsius;
            const col = evaluateThermalColor(tc);
            const px  = carX + cOff[i][0], py = carY + cOff[i][1];
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: px, centerY: py, widthPx: 20.0, heightPx: 36.0,
                cornerRadiusPx: 5.0, haloRadiusPx: 5.0, primaryColor: col, secondaryColor: col,
            });
            GaugeComponents.appendText(buf, typeface, `${Math.round(tc)}C`, px + ((i & 1) ? 26.0 : -26.0), py, 12.0, [0.86, 0.90, 0.95, 0.95], (i & 1) ? "left" : "right", 0.6);
        }

        const gX = rightX + 82.0, gY = tachY + 4.0;
        GaugeComponents.appendCollimatedReticle(
            buf, gX, gY, 48.0, 1.3,
            Math.max(-40.0, Math.min(40.0, sGLat * 28.0)),
            Math.max(-40.0, Math.min(40.0, -sGLon * 28.0)),
            5.8, [0.30, 0.38, 0.48, 0.78], accent);
        GaugeComponents.appendText(buf, typeface, `${Math.hypot(sGLat, sGLon).toFixed(2)} G`, gX, gY + 68.0, 15.0, accent, "center", 0.8);
    }

    encodeHorizontalRibbonTach(buf, typeface, reading, config, sRpm, pRpm, sSpd, sBoost, shiftCue)
    {
        const accent   = resolveProfileAccent(config.driveProfile);
        const maxRpm   = Math.max(1000.0, reading.maximumRpm);
        const rpmFrac  = Math.max(0.0, Math.min(1.0, sRpm / maxRpm));
        const peakFrac = Math.max(0.0, Math.min(1.0, pRpm / maxRpm));

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 112.0, widthPx: 1096.0, heightPx: 62.0,
            cornerRadiusPx: 14.0, borderThicknessPx: 1.5,
            primaryColor: [0.06, 0.07, 0.09, 0.95], secondaryColor: [0.20, 0.24, 0.30, 0.90],
        });
        GaugeComponents.appendSegmentedMeter(
            buf, 640.0, 112.0, 1056.0, 36.0, 44, rpmFrac, 4.0, 3.0, false,
            [0.18, 0.84, 0.98, 1.0], rpmFrac > 0.84 ? [1.0, 0.24, 0.24, 1.0] : accent);

        if (peakFrac > 0.02)
        {
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: 112.0 + 1056.0 * peakFrac, centerY: 112.0, widthPx: 5.0, heightPx: 42.0,
                cornerRadiusPx: 2.0, haloRadiusPx: 6.0,
                primaryColor: [1.0, 0.86, 0.28, 1.0], secondaryColor: [1.0, 0.86, 0.28, 1.0],
            });
        }
        for (let k = 0; k <= 8; k++)
        {
            const tx = 112.0 + 1056.0 * (k / 8.5);
            GaugeComponents.appendText(buf, typeface, String(k), tx, 158.0, 14.0, k >= 7 ? [1.0, 0.36, 0.32, 0.98] : [0.72, 0.78, 0.85, 0.92], "center");
        }

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 298.0, widthPx: 176.0, heightPx: 188.0,
            cornerRadiusPx: 24.0, borderThicknessPx: 2.5, haloRadiusPx: shiftCue ? 16.0 : 8.0,
            primaryColor: [0.07, 0.09, 0.12, 0.96], secondaryColor: shiftCue ? [1.0, 0.28, 0.26, 1.0] : accent,
        });
        const gearText = reading.activeGear < 0 ? "R" : (reading.activeGear === 0 ? "N" : String(Math.min(99, reading.activeGear)));
        GaugeComponents.appendText(buf, typeface, gearText, 640.0, 282.0, 96.0, [0.98, 1.0, 1.0, 1.0], "center", 0.0, 0.06, 0.45, accent);
        GaugeComponents.appendText(buf, typeface, "GEAR", 640.0, 362.0, 14.0, accent, "center", 2.0);

        GaugeComponents.appendRollingSpeed(buf, typeface, sSpd, 310.0, 276.0, 74.0, [0.96, 0.98, 1.0, 1.0], 0.35, accent);
        GaugeComponents.appendText(buf, typeface, "KM/H GROUND SPEED", 310.0, 336.0, 14.0, accent, "center", 1.4);
        GaugeComponents.appendText(buf, typeface, `${Math.round(sRpm)} RPM`, 310.0, 372.0, 22.0, [0.84, 0.90, 0.96, 0.96], "center", 1.0);

        const bSign = sBoost >= 0 ? "+" : "";
        GaugeComponents.appendText(buf, typeface, `BOOST  ${bSign}${sBoost.toFixed(2)} BAR`, 968.0, 238.0, 18.0, accent, "center", 1.0);
        GaugeComponents.appendText(buf, typeface, `AERO   ${Math.round(reading.aeroDownforceNewtons)} N`, 968.0, 272.0, 16.0, [0.84, 0.90, 0.96, 0.95], "center", 1.0);
        const lSign = reading.lateralG >= 0 ? "+" : "";
        GaugeComponents.appendText(buf, typeface, `LAT G  ${lSign}${reading.lateralG.toFixed(2)} G`, 968.0, 306.0, 16.0, [0.84, 0.90, 0.96, 0.95], "center", 1.0);

        GaugeComponents.appendSegmentedMeter(buf, 968.0, 348.0, 310.0, 12.0, 20, reading.throttle01, 3.0, 2.5, false, [0.22, 0.88, 0.56, 1.0], accent);
        GaugeComponents.appendSegmentedMeter(buf, 968.0, 372.0, 310.0, 12.0, 20, reading.brake01, 3.0, 2.5, false, [0.98, 0.32, 0.28, 1.0], [1.0, 0.18, 0.18, 1.0]);
    }

    encodeMinimalistHalo(buf, typeface, reading, config, sRpm, sSpd, sBoost, shiftCue)
    {
        const accent  = resolveProfileAccent(config.driveProfile);
        const startA  = 130.0 * (Math.PI / 180.0);
        const sweepA  = 280.0 * (Math.PI / 180.0);
        const spdFrac = Math.max(0.0, Math.min(1.0, sSpd / 320.0));
        const rpmFrac = Math.max(0.0, Math.min(1.0, sRpm / Math.max(1000.0, reading.maximumRpm)));

        // Left Speed Halo
        GaugeComponents.appendCircularArc(buf, {
            centerX: 380.0, centerY: 256.0, innerRadiusPx: 150.0, outerRadiusPx: 162.0,
            startAngleRad: startA, sweepAngleRad: sweepA,
            startColor: [0.12, 0.15, 0.20, 0.85], endColor: [0.12, 0.15, 0.20, 0.85],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: 380.0, centerY: 256.0, innerRadiusPx: 148.0, outerRadiusPx: 164.0,
            startAngleRad: startA, sweepAngleRad: sweepA * spdFrac,
            haloRadiusPx: 12.0, startColor: [0.20, 0.82, 0.98, 1.0], endColor: accent,
        });
        GaugeComponents.appendRollingSpeed(buf, typeface, sSpd, 380.0, 248.0, 58.0, [0.96, 0.99, 1.0, 1.0], 0.35, accent);
        GaugeComponents.appendText(buf, typeface, "KM/H", 380.0, 304.0, 15.0, accent, "center", 1.6);

        // Right RPM Halo
        GaugeComponents.appendCircularArc(buf, {
            centerX: 900.0, centerY: 256.0, innerRadiusPx: 150.0, outerRadiusPx: 162.0,
            startAngleRad: startA, sweepAngleRad: sweepA,
            startColor: [0.12, 0.15, 0.20, 0.85], endColor: [0.12, 0.15, 0.20, 0.85],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: 900.0, centerY: 256.0, innerRadiusPx: 148.0, outerRadiusPx: 164.0,
            startAngleRad: startA, sweepAngleRad: sweepA * rpmFrac,
            haloRadiusPx: 12.0, startColor: accent, endColor: shiftCue ? [1.0, 0.26, 0.24, 1.0] : [0.98, 0.70, 0.22, 1.0],
        });
        GaugeComponents.appendText(buf, typeface, `${Math.round(sRpm)}`, 900.0, 248.0, 50.0, [0.96, 0.99, 1.0, 1.0], "center", 0.5, 0.04);
        GaugeComponents.appendText(buf, typeface, "RPM", 900.0, 304.0, 15.0, accent, "center", 1.6);

        // Center Gear Summary
        const gearText = reading.activeGear < 0 ? "R" : (reading.activeGear === 0 ? "N" : String(Math.min(99, reading.activeGear)));
        GaugeComponents.appendText(buf, typeface, gearText, 640.0, 224.0, 64.0, shiftCue ? [1.0, 0.30, 0.28, 1.0] : accent, "center", 0.0, 0.06, 0.45, accent);
        GaugeComponents.appendText(buf, typeface, "ACTIVE GEAR", 640.0, 276.0, 12.5, [0.64, 0.70, 0.78, 0.92], "center", 1.4);
        const bSign = sBoost >= 0 ? "+" : "";
        GaugeComponents.appendText(buf, typeface, `${bSign}${sBoost.toFixed(2)} BAR  |  ${Math.round(reading.enginePowerKw)} KW`, 640.0, 316.0, 14.0, [0.84, 0.89, 0.95, 0.94], "center", 0.8);
    }
}
