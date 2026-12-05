/*============================================================================================================================================
                                               WINDSHIELDOPTICALHUDENCODER.JS
============================================================================================================================================*/
// 🧩 Modular GPU primitive encoder for Surface 1: Panoramic Interactive AR Windshield HUD (1:1 mirror of WindshieldOpticalHudEncoder.cpp)

import { GaugeComponents, SpringDamperSolver } from "../Runtime/ModularGaugeComponents.js";

export const HudTouchCommand = Object.freeze({
    None:                   0,
    ToggleFuelStationRoute: 1,
    RefuelVehicleReserve:   2,
    AcknowledgeHazardAlert: 3,
});

function appendCornerBrackets(buf, cx, cy, halfW, halfH, armLen, thick, col, haloPx)
{
    for (const sx of [-1, 1])
    {
        for (const sy of [-1, 1])
        {
            const cornerX = cx + sx * halfW;
            const cornerY = cy + sy * halfH;
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cornerX - sx * 0.5 * armLen, centerY: cornerY,
                widthPx: armLen, heightPx: thick, cornerRadiusPx: 0.5 * thick,
                haloRadiusPx: haloPx, primaryColor: col, secondaryColor: col,
            });
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cornerX, centerY: cornerY - sy * 0.5 * armLen,
                widthPx: thick, heightPx: armLen, cornerRadiusPx: 0.5 * thick,
                haloRadiusPx: haloPx, primaryColor: col, secondaryColor: col,
            });
        }
    }
}

function appendVectorStagEmblem(buf, cx, cy, scale, stridePhase, goldCol, alertCol)
{
    const triR = 26.0 * scale;
    GaugeComponents.appendQuadraticBezier(buf, cx, cy - triR, cx - triR * 0.5, cy, cx - triR * 0.95, cy + triR * 0.82, 2.2 * scale, alertCol, goldCol);
    GaugeComponents.appendQuadraticBezier(buf, cx, cy - triR, cx + triR * 0.5, cy, cx + triR * 0.95, cy + triR * 0.82, 2.2 * scale, alertCol, goldCol);
    GaugeComponents.appendQuadraticBezier(buf, cx - triR * 0.95, cy + triR * 0.82, cx, cy + triR * 0.82, cx + triR * 0.95, cy + triR * 0.82, 2.2 * scale, goldCol, goldCol);

    const kick = Math.sin(stridePhase) * 3.5 * scale;
    const s    = scale;
    GaugeComponents.appendQuadraticBezier(buf, cx - 9.0 * s, cy + 5.0 * s, cx, cy + 1.0 * s, cx + 8.0 * s, cy + 3.0 * s, 2.3 * s, goldCol, goldCol);
    GaugeComponents.appendQuadraticBezier(buf, cx + 6.5 * s, cy + 3.0 * s, cx + 9.5 * s, cy - 4.0 * s, cx + 12.5 * s, cy - 5.5 * s, 1.9 * s, goldCol, goldCol);
    GaugeComponents.appendQuadraticBezier(buf, cx + 9.5 * s, cy - 5.5 * s, cx + 6.5 * s, cy - 12.5 * s, cx + 11.5 * s, cy - 15.0 * s, 1.3 * s, alertCol, goldCol);
    GaugeComponents.appendQuadraticBezier(buf, cx + 8.0 * s, cy - 9.5 * s, cx + 4.5 * s, cy - 11.5 * s, cx + 3.5 * s, cy - 14.0 * s, 1.2 * s, goldCol, goldCol);
    GaugeComponents.appendQuadraticBezier(buf, cx + 7.0 * s, cy + 4.0 * s, cx + 11.0 * s, cy + 9.0 * s, cx + (14.0 + kick * 0.4) * s, cy + (13.0 - kick * 0.3) * s, 1.5 * s, goldCol, goldCol);
    GaugeComponents.appendQuadraticBezier(buf, cx - 8.5 * s, cy + 5.0 * s, cx - 12.0 * s, cy + 10.0 * s, cx - (14.5 + kick * 0.4) * s, cy + (14.5 + kick * 0.3) * s, 1.5 * s, goldCol, goldCol);
}

function appendVectorFuelIcon(buf, cx, cy, scale, col)
{
    GaugeComponents.appendRoundedPanel(buf, {
        centerX: cx - 2.0 * scale, centerY: cy + 2.0 * scale,
        widthPx: 14.0 * scale, heightPx: 20.0 * scale,
        cornerRadiusPx: 3.0 * scale, borderThicknessPx: 2.0 * scale, haloRadiusPx: 5.0 * scale,
        primaryColor: [col[0] * 0.22, col[1] * 0.24, col[2] * 0.26, 0.85], secondaryColor: col,
    });
    GaugeComponents.appendRoundedPanel(buf, {
        centerX: cx - 2.0 * scale, centerY: cy - 3.0 * scale,
        widthPx: 8.0 * scale, heightPx: 5.5 * scale, cornerRadiusPx: 1.5 * scale,
        primaryColor: col, secondaryColor: col,
    });
    GaugeComponents.appendQuadraticBezier(buf, cx + 5.0 * scale, cy + 4.0 * scale, cx + 12.0 * scale, cy + 9.0 * scale, cx + 10.0 * scale, cy - 5.0 * scale, 1.6 * scale, col, col);
}

export class WindshieldOpticalHudEncoder
{
    static WidthPx  = 1024;
    static HeightPx = 512;

    constructor()
    {
        this.rpmSpring   = new SpringDamperSolver(28.0, 0.86, 900.0);
        this.speedSpring = new SpringDamperSolver(22.0, 0.92, 0.0);
        this.gLatSpring  = new SpringDamperSolver(18.0, 0.88, 0.0);
        this.gLonSpring  = new SpringDamperSolver(18.0, 0.88, 0.0);
        this.hitRegions  = [];
        this.focalDistM  = 2.40;
        this.virtScale   = 2.45;
    }

    projectVehicleLocalToHud(forwardX, lateralLeftY, upZ)
    {
        // Exact collimated virtual-plane geometry matching CockpitSurfaceRegister.cpp & VehicleDynamicsSimulator.js
        const eyeX    = -0.18, eyeY = 0.34, eyeZ = 1.40;
        const sightX  =  0.999236;
        const sightZ  = -0.039100;
        const focalM  = this.focalDistM;
        const virtW   = 0.54 * this.virtScale;
        const virtH   = 0.25 * this.virtScale;

        const dx = forwardX - eyeX;
        const dy = lateralLeftY - eyeY;
        const dz = upZ - eyeZ;
        const denom = dx * sightX + dz * sightZ;
        if (denom <= 0.8) return { px: 512, py: 256, scale: 1.0, visible: false };

        const hitT  = focalM / denom;
        const relQx = dx * hitT - focalM * sightX;
        const relQy = dy * hitT;
        const relQz = dz * hitT - focalM * sightZ;

        const dotRight = -relQy;
        const dotUp    = relQx * (-sightZ) + relQz * sightX;
        const normU    = dotRight / virtW + 0.5;
        const normV    = 0.5 - dotUp / virtH;

        return {
            px: normU * 1024.0,
            py: normV * 512.0,
            scale: Math.max(0.015, Math.min(0.45, focalM / denom)),
            visible: normU >= -0.08 && normU <= 1.08 && normV >= -0.08 && normV <= 1.08,
        };
    }

    resolveTouch(normU, normV)
    {
        const px = Math.max(0, Math.min(1, normU)) * 1024.0;
        const py = Math.max(0, Math.min(1, normV)) * 512.0;
        for (let i = this.hitRegions.length - 1; i >= 0; i--)
        {
            const r = this.hitRegions[i];
            if (px >= r.minX && px <= r.maxX && py >= r.minY && py <= r.maxY)
                return r.command;
        }
        return HudTouchCommand.None;
    }

    static applyTouchCommand(cmd, config, reading)
    {
        switch (cmd)
        {
            case HudTouchCommand.ToggleFuelStationRoute:
                config.fuelStationRouteActive = !config.fuelStationRouteActive;
                break;
            case HudTouchCommand.RefuelVehicleReserve:
                reading.fuelLevel01           = 0.96;
                reading.estimatedRangeKm      = 448.0;
                config.fuelStationRouteActive = false;
                config.forceOutOfFuel         = false;
                break;
            case HudTouchCommand.AcknowledgeHazardAlert:
                config.hazardAlertDismissed   = !config.hazardAlertDismissed;
                break;
            default: break;
        }
    }

    encodeSurface(buf, typeface, reading, config)
    {
        buf.resetCycle();
        this.hitRegions.length = 0;
        if (!config.windshieldHudEnabled) return;

        const dt         = Math.max(0.001, Math.min(0.05, reading.deltaSeconds || 1 / 60));
        const timeS      = reading.elapsedSeconds;
        const smoothRpm  = this.rpmSpring.advance(reading.engineRpm, dt);
        const smoothSpd  = this.speedSpring.advance(reading.speedKph, dt);
        const smoothGLat = this.gLatSpring.advance(reading.lateralG, dt);
        const smoothGLon = this.gLonSpring.advance(reading.longitudinalG, dt);

        const lum   = Math.max(0.35, Math.min(1.8, config.hudBrightness));
        const cyan  = [0.22 * lum, 0.94 * lum, 1.00 * lum, 0.96];
        const mint  = [0.26 * lum, 0.98 * lum, 0.66 * lum, 0.96];
        const amber = [1.00 * lum, 0.76 * lum, 0.20 * lum, 0.98];
        const red   = [1.00 * lum, 0.24 * lum, 0.26 * lum, 0.99];
        const white = [0.95 * lum, 0.99 * lum, 1.00 * lum, 0.98];
        const faint = [0.20 * lum, 0.78 * lum, 0.92 * lum, 0.30];

        const ar = reading.arHud;
        const lowFuelWarning    = reading.fuelLevel01 <= 0.16;
        const outOfFuelCritical = reading.fuelLevel01 <= 0.02;
        const showFuelCarpet    = config.fuelStationRouteActive || (ar.fuelStationNearby && lowFuelWarning);

        //================================================================================================================
        // LAYER 1: AR 3D ROAD-CARPET GUIDANCE & FUEL STATION EXIT BRANCH
        //================================================================================================================
        if (ar.roadCarpetEnabled)
        {
            const laneCenterY = (distX) => {
                const nd = Math.max(0, Math.min(1, (distX - 10.0) / 70.0));
                return ar.egoLaneOffsetY + ar.laneCurveOffsetMeters * nd * nd;
            };

            const L0 = this.projectVehicleLocalToHud(13.5, laneCenterY(13.5) + 1.55, 0.02);
            const L1 = this.projectVehicleLocalToHud(32.0, laneCenterY(32.0) + 1.55, 0.02);
            const L2 = this.projectVehicleLocalToHud(70.0, laneCenterY(70.0) + 1.55, 0.02);
            const R0 = this.projectVehicleLocalToHud(13.5, laneCenterY(13.5) - 1.55, 0.02);
            const R1 = this.projectVehicleLocalToHud(32.0, laneCenterY(32.0) - 1.55, 0.02);
            const R2 = this.projectVehicleLocalToHud(70.0, laneCenterY(70.0) - 1.55, 0.02);

            const railNear = ar.oncomingThreatActive ? [1.0, 0.28, 0.26, 0.75] : [0.20, 0.88, 0.98, 0.56];
            const railFar  = [0.24, 0.96, 0.68, 0.14];
            GaugeComponents.appendQuadraticBezier(buf, L0.px, L0.py, L1.px, L1.py, L2.px, L2.py, 2.6, railNear, railFar);
            GaugeComponents.appendQuadraticBezier(buf, R0.px, R0.py, R1.px, R1.py, R2.px, R2.py, 2.6, railNear, railFar);

            const scrollM = (timeS * Math.max(14.0, smoothSpd / 3.6)) % 11.0;
            for (let step = 0; step < 5; step++)
            {
                const distX = 15.0 + step * 11.0 - scrollM * 0.55;
                if (distX < 12.5 || distX > 68.0) continue;
                const c = this.projectVehicleLocalToHud(distX, laneCenterY(distX), 0.03);
                if (!c.visible) continue;
                const arm   = Math.max(8.0, Math.min(38.0, 340.0 * c.scale));
                const alpha = Math.max(0.18, Math.min(0.88, 1.18 - distX / 68.0));
                GaugeComponents.appendChevronSignal(buf, c.px, c.py, arm, Math.max(1.6, arm * 0.11), arm * 0.34, -Math.PI * 0.5, 6.0, [0.22, 0.95, 0.84, alpha]);
            }

            // Curved AR Fuel-Station Exit Carpet Branch + Floating Beacon!
            if (showFuelCarpet && ar.fuelStationForwardMeters > 10.0 && ar.fuelStationForwardMeters < 220.0)
            {
                const exitD  = Math.max(20.0, Math.min(88.0, ar.fuelStationForwardMeters));
                const startD = Math.max(13.0, exitD * 0.34);
                const midD   = (startD + exitD) * 0.54;

                const pS = this.projectVehicleLocalToHud(startD, laneCenterY(startD), 0.04);
                const pM = this.projectVehicleLocalToHud(midD,   laneCenterY(midD) + ar.fuelStationLateralMeters * 0.32, 0.04);
                const pE = this.projectVehicleLocalToHud(exitD,  ar.fuelStationLateralMeters, 0.08);

                const cStart = [0.22, 0.96, 0.72, 0.88];
                const cEnd   = [1.00, 0.80, 0.22, 0.96];
                GaugeComponents.appendQuadraticBezier(buf, pS.px, pS.py, pM.px, pM.py, pE.px, pE.py, 7.5, [0.18, 0.88, 0.64, 0.32], [1.0, 0.76, 0.20, 0.42]);
                GaugeComponents.appendQuadraticBezier(buf, pS.px, pS.py, pM.px, pM.py, pE.px, pE.py, 2.8, cStart, cEnd);

                const pt = (timeS * 0.85) % 1.0;
                const om = 1.0 - pt;
                const ox = om * om * pS.px + 2.0 * om * pt * pM.px + pt * pt * pE.px;
                const oy = om * om * pS.py + 2.0 * om * pt * pM.py + pt * pt * pE.py;
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: ox, centerY: oy, widthPx: 11.0, heightPx: 11.0,
                    cornerRadiusPx: 5.5, haloRadiusPx: 9.0, primaryColor: white, secondaryColor: cEnd,
                });

                const pinTop = this.projectVehicleLocalToHud(exitD, ar.fuelStationLateralMeters, 3.2);
                const pinX   = Math.max(580.0, Math.min(895.0, pinTop.px));
                const pinY   = Math.max(108.0, Math.min(250.0, pinTop.py));

                GaugeComponents.appendQuadraticBezier(buf, pinX, pinY + 26.0, 0.5 * (pinX + pE.px), 0.5 * (pinY + pE.py), pE.px, pE.py, 1.3, cEnd, cStart);
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: pinX, centerY: pinY, widthPx: 228.0, heightPx: 50.0,
                    cornerRadiusPx: 12.0, borderThicknessPx: 1.8, haloRadiusPx: 8.0,
                    primaryColor: [0.04, 0.14, 0.14, 0.78], secondaryColor: lowFuelWarning ? amber : mint,
                });
                appendVectorFuelIcon(buf, pinX - 88.0, pinY, 1.0, lowFuelWarning ? amber : mint);
                GaugeComponents.appendText(buf, typeface, `FUEL STATION ${Math.round(ar.fuelStationForwardMeters)}M`, pinX + 16.0, pinY - 8.0, 13.0, white, "center", 0.7, 0.02);
                GaugeComponents.appendText(buf, typeface, "EXIT RIGHT CARPET ->", pinX + 16.0, pinY + 11.0, 10.5, lowFuelWarning ? amber : mint, "center", 0.7);
            }
        }

        //================================================================================================================
        // LAYER 2: AR LEAD-VEHICLE RADAR TARGET LOCK ("75M AHEAD | VEHICLE")
        //================================================================================================================
        if (ar.leadVehicleDetected && ar.leadVehicleForwardMeters > 8.0 && ar.leadVehicleForwardMeters < 180.0)
        {
            const dist   = Math.max(16.0, Math.min(120.0, ar.leadVehicleForwardMeters));
            const leadCt = this.projectVehicleLocalToHud(dist, ar.leadVehicleLateralMeters, 0.88);
            const leadRd = this.projectVehicleLocalToHud(dist, ar.leadVehicleLateralMeters, 0.04);

            if (leadCt.visible)
            {
                const hw     = Math.max(20.0, Math.min(64.0, 580.0 * leadCt.scale));
                const hh     = Math.max(15.0, Math.min(44.0, 390.0 * leadCt.scale));
                const breath = 2.0 * Math.sin(timeS * 5.0);
                const lockCol = ar.leadVehicleForwardMeters < 32.0 ? red : (ar.leadVehicleForwardMeters < 55.0 ? amber : mint);

                appendCornerBrackets(buf, leadCt.px, leadCt.py, hw + breath, hh + breath, Math.max(8.0, hw * 0.38), 2.2, lockCol, 6.0);
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: leadRd.px, centerY: leadRd.py, widthPx: hw * 2.1, heightPx: 3.4,
                    cornerRadiusPx: 1.7, haloRadiusPx: 7.0, primaryColor: lockCol, secondaryColor: cyan,
                });

                const labelY = leadCt.py - hh - 22.0;
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: leadCt.px, centerY: labelY, widthPx: 196.0, heightPx: 28.0,
                    cornerRadiusPx: 8.0, borderThicknessPx: 1.4, haloRadiusPx: 5.0,
                    primaryColor: [0.03, 0.11, 0.15, 0.74], secondaryColor: lockCol,
                });
                GaugeComponents.appendText(buf, typeface, `${Math.round(ar.leadVehicleForwardMeters)}M AHEAD | VEHICLE`, leadCt.px, labelY, 12.5, white, "center", 0.8, 0.02);
            }
        }

        //================================================================================================================
        // LAYER 3: AR ONCOMING-LANE COLLISION SHIELD ("ONCOMING LANE! VEHICLE")
        //================================================================================================================
        if (ar.oncomingThreatActive)
        {
            const pulse   = 0.5 + 0.5 * Math.sin(timeS * 14.0);
            const oncDist = Math.max(16.0, Math.min(130.0, ar.oncomingForwardMeters));
            const oncPt   = this.projectVehicleLocalToHud(oncDist, ar.oncomingLateralMeters, 0.92);

            if (oncPt.visible)
            {
                const ringR = Math.max(24.0, Math.min(68.0, 680.0 * oncPt.scale));
                const wave  = (timeS * 1.8) % 1.0;
                const inR   = ringR * (0.55 + 0.85 * wave);
                const sCol  = [1.0, 0.22, 0.24, (1.0 - wave) * 0.95];
                GaugeComponents.appendCircularArc(buf, {
                    centerX: oncPt.px, centerY: oncPt.py, innerRadiusPx: inR, outerRadiusPx: inR + 2.8,
                    startAngleRad: 0.0, sweepAngleRad: 6.2830, haloRadiusPx: 8.0, startColor: sCol, endColor: sCol,
                });
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: oncPt.px, centerY: oncPt.py, widthPx: ringR * 1.15, heightPx: ringR * 1.15,
                    cornerRadiusPx: 5.0, borderThicknessPx: 2.6, rotationRad: Math.PI * 0.25, haloRadiusPx: 10.0,
                    primaryColor: [0.35, 0.04, 0.05, 0.34], secondaryColor: red,
                });
            }

            const sweepStep = Math.floor(timeS * 8.0) % 4;
            for (let i = 0; i < 4; i++)
            {
                const hi = (i === sweepStep);
                GaugeComponents.appendChevronSignal(buf, 400.0 + i * 52.0, 304.0, 18.0, 3.8, 10.0, 0.0, hi ? 10.0 : 3.0, hi ? red : amber);
            }

            GaugeComponents.appendRoundedPanel(buf, {
                centerX: 512.0, centerY: 86.0, widthPx: 478.0, heightPx: 50.0,
                cornerRadiusPx: 14.0, borderThicknessPx: 2.4, haloRadiusPx: 10.0 + 6.0 * pulse,
                primaryColor: [0.24, 0.03, 0.04, 0.86], secondaryColor: red,
            });
            GaugeComponents.appendText(buf, typeface, `ONCOMING LANE! VEHICLE ${Math.round(ar.oncomingForwardMeters)}M (${ar.oncomingTtcSeconds.toFixed(1)}S)`, 512.0, 78.0, 15.0, white, "center", 0.9, 0.04, 0.40, red);
            GaugeComponents.appendText(buf, typeface, "MERGE RIGHT IMMEDIATELY >>>", 512.0, 99.0, 11.5, amber, "center", 1.3);
        }

        //================================================================================================================
        // LAYER 4: AR BIO-LIDAR "ANIMAL CROSSING" THERMAL TRACKER & VECTOR STAG ANIMATION
        //================================================================================================================
        if (ar.animalCrossingActive && ar.animalForwardMeters > 8.0 && ar.animalForwardMeters < 140.0)
        {
            const aDist = Math.max(15.0, Math.min(95.0, ar.animalForwardMeters));
            const aBody = this.projectVehicleLocalToHud(aDist, ar.animalLateralMeters, 0.85);
            const aGrnd = this.projectVehicleLocalToHud(aDist, ar.animalLateralMeters, 0.02);

            if (aBody.visible)
            {
                const bw = Math.max(26.0, Math.min(68.0, 520.0 * aBody.scale));
                const bh = Math.max(24.0, Math.min(62.0, 480.0 * aBody.scale));
                const cx = aBody.px, cy = aBody.py;

                appendCornerBrackets(buf, cx, cy, bw, bh, bw * 0.42, 2.4, amber, 8.0);

                const scanY = cy + Math.sin(timeS * 6.5) * (bh * 0.86);
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: cx, centerY: scanY, widthPx: bw * 1.88, heightPx: 2.2,
                    cornerRadiusPx: 1.1, haloRadiusPx: 7.0, primaryColor: amber, secondaryColor: red,
                });

                const sonar = (timeS * 1.5) % 1.0;
                const sr    = 14.0 + 36.0 * sonar;
                const sCol  = [1.0, 0.78, 0.22, (1.0 - sonar) * 0.90];
                GaugeComponents.appendCircularArc(buf, {
                    centerX: aGrnd.px, centerY: aGrnd.py, innerRadiusPx: sr, outerRadiusPx: sr + 2.2,
                    startAngleRad: 0.0, sweepAngleRad: 6.2830, haloRadiusPx: 5.0, startColor: sCol, endColor: sCol,
                });

                const bx = Math.max(240.0, Math.min(840.0, cx + 24.0));
                const by = Math.max(142.0, cy - bh - 30.0);
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: bx, centerY: by, widthPx: 274.0, heightPx: 48.0,
                    cornerRadiusPx: 12.0, borderThicknessPx: 1.6, haloRadiusPx: 7.0,
                    primaryColor: [0.18, 0.10, 0.02, 0.84], secondaryColor: amber,
                });
                appendVectorStagEmblem(buf, bx - 102.0, by + 2.0, 0.76, ar.animalStridePhase + timeS * 9.0, amber, red);
                GaugeComponents.appendText(buf, typeface, `ANIMAL CROSSING | ${Math.round(ar.animalForwardMeters)}M`, bx + 20.0, by - 7.0, 12.5, white, "center", 0.7, 0.03);
                GaugeComponents.appendText(buf, typeface, "BIO-LIDAR AUTO-BRAKE ARMED", bx + 20.0, by + 11.0, 10.0, amber, "center", 0.7);

                const stopL = this.projectVehicleLocalToHud(aDist - 4.0,  1.8, 0.03);
                const stopR = this.projectVehicleLocalToHud(aDist - 4.0, -1.2, 0.03);
                GaugeComponents.appendQuadraticBezier(buf, stopL.px, stopL.py, 0.5 * (stopL.px + stopR.px), 0.5 * (stopL.py + stopR.py), stopR.px, stopR.py, 3.2, red, amber);
            }
        }

        //================================================================================================================
        // LAYER 5: INTERACTIVE LOW / OUT-OF-FUEL WINDSHIELD HUD CARD (CLICKABLE IN 3D!)
        //================================================================================================================
        if (lowFuelWarning || config.fuelStationRouteActive)
        {
            const cardX  = 188.0, cardY = 156.0;
            const pulse  = 0.5 + 0.5 * Math.sin(timeS * (outOfFuelCritical ? 12.0 : 5.5));
            const fCol   = outOfFuelCritical ? red : (lowFuelWarning ? amber : mint);

            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cardX, centerY: cardY, widthPx: 276.0, heightPx: 112.0,
                cornerRadiusPx: 16.0, borderThicknessPx: 2.0, haloRadiusPx: 6.0 + 5.0 * pulse,
                primaryColor: [0.05, 0.10, 0.13, 0.78], secondaryColor: fCol,
            });
            appendVectorFuelIcon(buf, cardX - 108.0, cardY - 22.0, 1.15, fCol);

            const title = outOfFuelCritical
                ? "OUT OF FUEL! 0 KM"
                : (lowFuelWarning ? `RESERVE FUEL ${Math.round(reading.fuelLevel01 * 100)}%` : "FUEL ROUTE GUIDANCE");
            GaugeComponents.appendText(buf, typeface, title, cardX + 14.0, cardY - 32.0, 14.5, white, "center", 0.8, 0.03);
            GaugeComponents.appendSegmentedMeter(buf, cardX + 14.0, cardY - 10.0, 196.0, 9.0, 12, Math.max(0.04, reading.fuelLevel01), 2.5, 2.0, false, red, fCol);

            const btnCmd  = (config.fuelStationRouteActive && lowFuelWarning)
                ? HudTouchCommand.RefuelVehicleReserve
                : HudTouchCommand.ToggleFuelStationRoute;
            const hovered = (config.hoveredHudCommand === btnCmd);
            const btnW = 246.0, btnH = 34.0, btnY = cardY + 28.0;

            this.hitRegions.push({ minX: cardX - 0.5 * btnW, minY: btnY - 0.5 * btnH, maxX: cardX + 0.5 * btnW, maxY: btnY + 0.5 * btnH, command: btnCmd });

            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cardX, centerY: btnY, widthPx: btnW, heightPx: btnH,
                cornerRadiusPx: 10.0, borderThicknessPx: hovered ? 2.2 : 1.4, haloRadiusPx: hovered ? 10.0 : 4.0,
                primaryColor: hovered ? [fCol[0] * 0.35, fCol[1] * 0.35, fCol[2] * 0.35, 0.92] : [0.08, 0.18, 0.22, 0.82],
                secondaryColor: hovered ? white : fCol,
            });
            const chipText = btnCmd === HudTouchCommand.RefuelVehicleReserve
                ? "TAP HUD: INSTANT PIT REFUEL"
                : (config.fuelStationRouteActive ? "TAP HUD: HIDE FUEL PATH" : "TAP HUD: SHOW FUEL PATH");
            GaugeComponents.appendText(buf, typeface, chipText, cardX, btnY, 11.5, white, "center", 0.8, 0.02);
        }

        //================================================================================================================
        // LAYER 6: TOP SHIFT CHEVRONS & LOWER COLLIMATED FLIGHT-DECK TELEMETRY DOCK
        //================================================================================================================
        const rpmFrac     = Math.max(0.0, Math.min(1.0, smoothRpm / Math.max(1000.0, reading.maximumRpm)));
        const redlineFrac = Math.max(0.5, Math.min(0.98, reading.redlineRpm / Math.max(1000.0, reading.maximumRpm)));
        const shiftStrobe = (smoothRpm >= reading.redlineRpm) && (Math.sin(timeS * 34.0) > -0.15);

        for (let p = 0; p < 6; p++)
        {
            const thresh = 0.38 + (p / 5.0) * (redlineFrac - 0.36);
            const active = rpmFrac >= thresh;
            let sCol = p < 2 ? mint : (p < 4 ? amber : red);
            if (shiftStrobe) sCol = red;
            else if (!active) sCol = [0.18, 0.54, 0.66, 0.18];

            const offX = 252.0 - p * 38.0;
            GaugeComponents.appendChevronSignal(buf, 512.0 - offX, 36.0, 11.5, 2.6, 7.0, 0.0, active ? 7.0 : 0.0, sCol);
            GaugeComponents.appendChevronSignal(buf, 512.0 + offX, 36.0, 11.5, 2.6, 7.0, Math.PI, active ? 7.0 : 0.0, sCol);
        }

        GaugeComponents.appendChevronSignal(buf, 44.0, 250.0, 78.0, 1.8, -16.0, 0.0, 4.0, faint);
        GaugeComponents.appendChevronSignal(buf, 980.0, 250.0, 78.0, 1.8, -16.0, Math.PI, 4.0, faint);

        const dockY = 438.0;
        GaugeComponents.appendCircularArc(buf, {
            centerX: 112.0, centerY: dockY, innerRadiusPx: 24.0, outerRadiusPx: 29.5,
            startAngleRad: 0.0, sweepAngleRad: 6.2830,
            haloRadiusPx: smoothSpd > reading.speedLimitKph + 3.0 ? 8.0 : 3.0,
            startColor: red, endColor: red,
        });
        GaugeComponents.appendText(buf, typeface, `${Math.round(reading.speedLimitKph)}`, 112.0, dockY, 18.0, white, "center", 0.5);
        GaugeComponents.appendText(buf, typeface, `TURN ${Math.round(reading.navDistanceMeters)}M`, 212.0, dockY - 10.0, 16.0, mint, "left", 0.9);
        GaugeComponents.appendText(buf, typeface, "APEX CIRCUIT SECTOR 2", 212.0, dockY + 13.0, 11.0, cyan, "left", 0.8);

        GaugeComponents.appendRollingSpeed(buf, typeface, smoothSpd, 478.0, dockY - 6.0, 62.0, cyan, 0.42, cyan);
        GaugeComponents.appendText(buf, typeface, "KM/H", 478.0, dockY + 38.0, 12.5, mint, "center", 1.8);

        const gearText = reading.activeGear < 0 ? "R" : (reading.activeGear === 0 ? "N" : String(Math.min(99, reading.activeGear)));
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 598.0, centerY: dockY - 2.0, widthPx: 58.0, heightPx: 68.0,
            cornerRadiusPx: 12.0, borderThicknessPx: 2.0, haloRadiusPx: shiftStrobe ? 10.0 : 5.0,
            primaryColor: [0.04, 0.16, 0.22, 0.42], secondaryColor: shiftStrobe ? red : cyan,
        });
        GaugeComponents.appendText(buf, typeface, gearText, 598.0, dockY - 5.0, 38.0, shiftStrobe ? red : white, "center", 0.0, 0.03);
        GaugeComponents.appendText(buf, typeface, "GEAR", 598.0, dockY + 22.0, 10.0, cyan, "center", 1.2);

        GaugeComponents.appendSegmentedMeter(buf, 524.0, dockY - 52.0, 248.0, 7.0, 22, rpmFrac, 2.5, 2.0, false, cyan, rpmFrac >= redlineFrac ? red : mint);

        const retX = 906.0;
        GaugeComponents.appendCollimatedReticle(
            buf, retX, dockY - 4.0, 36.0, 1.3,
            Math.max(-30.0, Math.min(30.0, smoothGLat * 22.0)),
            Math.max(-30.0, Math.min(30.0, -smoothGLon * 22.0)),
            5.0, faint, mint);
        GaugeComponents.appendText(buf, typeface, `${Math.hypot(smoothGLat, smoothGLon).toFixed(2)}G  ${Math.round(smoothRpm)}RPM`, retX - 54.0, dockY + 26.0, 11.5, cyan, "right", 0.8);
    }
}
