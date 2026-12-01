/*============================================================================================================================================
                                                CENTERCONSOLEHMIENCODER.JS
============================================================================================================================================*/
// 🧩 Modular GPU primitive encoder & touch hit-tester for Surface 3: 5-Page Center-Console HMI Tablet OS (1280x720)

import { GaugeComponents, resolveProfileAccent } from "../Runtime/ModularGaugeComponents.js";

export const HmiCommand = Object.freeze({
    None:                 0,
    SelectPageNavigation: 1,
    SelectPageDynamics:   2,
    SelectPageClimate:    3,
    SelectPageCamera:     4,
    SelectPageMedia:      5,
    SelectProfileComfort: 6,
    SelectProfileSport:   7,
    SelectProfileTrack:   8,
    SelectProfileDrift:   9,
    CycleClusterTheme:    10,
    ToggleStabilityEsc:   11,
    ToggleTractionTcs:    12,
    ToggleAeroWing:       13,
    ToggleWindshieldHud:  14,
    DriverTempUp:         15,
    DriverTempDown:       16,
    PassengerTempUp:      17,
    PassengerTempDown:    18,
    FanSpeedCycle:        19,
    SeatHeatLeftCycle:    20,
    SeatHeatRightCycle:   21,
    MediaPlayPause:       22,
    MediaNextTrack:       23,
    MapZoomIn:            24,
    MapZoomOut:           25,
    SoundstagePadTouch:   26,
});

function tempHeatColor(c)
{
    if (c < 70.0) return [0.24, 0.76, 0.98, 0.95];
    if (c < 98.0) return [0.24, 0.88, 0.54, 0.95];
    if (c < 112.0) return [0.98, 0.72, 0.20, 0.96];
    return [0.98, 0.30, 0.28, 0.98];
}

export class CenterConsoleHmiEncoder
{
    static WidthPx          = 1280;
    static HeightPx         = 720;
    static WaveformSamples  = 64;
    static WaveformChannels = 4;

    constructor()
    {
        this.waveformRgba8 = new Uint8Array(64 * 4 * 4);
        for (let i = 0; i < 64 * 4; i++)
        {
            this.waveformRgba8[i * 4]     = 40;
            this.waveformRgba8[i * 4 + 1] = 40;
            this.waveformRgba8[i * 4 + 2] = 40;
            this.waveformRgba8[i * 4 + 3] = 255;
        }
        this.sampleAccumSec = 0.0;
        this.hitRegions     = [];
    }

    advanceWaveformSamples(reading)
    {
        this.sampleAccumSec += reading.deltaSeconds;
        if (this.sampleAccumSec < 0.030) return false;
        this.sampleAccumSec = 0.0;

        for (let row = 0; row < 4; row++)
        {
            for (let x = 0; x < 63; x++)
            {
                const dst = (row * 64 + x) * 4;
                const src = (row * 64 + x + 1) * 4;
                this.waveformRgba8[dst]     = this.waveformRgba8[src];
                this.waveformRgba8[dst + 1] = this.waveformRgba8[src + 1];
                this.waveformRgba8[dst + 2] = this.waveformRgba8[src + 2];
                this.waveformRgba8[dst + 3] = 255;
            }
        }

        const samples = [
            Math.max(0, Math.min(1, reading.speedKph / 300.0)),
            Math.max(0, Math.min(1, reading.engineRpm / Math.max(1000.0, reading.maximumRpm))),
            Math.max(0, Math.min(1, 0.5 + 0.35 * reading.lateralG)),
            Math.max(0, Math.min(1, reading.throttle01 * 0.75 + reading.brake01 * 0.25)),
        ];
        for (let row = 0; row < 4; row++)
        {
            const q   = Math.round(samples[row] * 255.0);
            const dst = (row * 64 + 63) * 4;
            this.waveformRgba8[dst]     = q;
            this.waveformRgba8[dst + 1] = q;
            this.waveformRgba8[dst + 2] = q;
            this.waveformRgba8[dst + 3] = 255;
        }
        return true;
    }

    registerButton(buf, typeface, cx, cy, w, h, label, sublabel, active, cmd, config, accent)
    {
        this.hitRegions.push({
            minX: cx - 0.5 * w, minY: cy - 0.5 * h,
            maxX: cx + 0.5 * w, maxY: cy + 0.5 * h,
            command: cmd,
        });
        GaugeComponents.appendInteractiveButton(buf, typeface, cx, cy, w, h, label, sublabel, active, config.hoveredCommand === cmd, accent);
    }

    resolveTouch(normU, normV)
    {
        const px = Math.max(0, Math.min(1, normU)) * 1280.0;
        const py = Math.max(0, Math.min(1, normV)) * 720.0;
        for (let i = this.hitRegions.length - 1; i >= 0; i--)
        {
            const r = this.hitRegions[i];
            if (px >= r.minX && px <= r.maxX && py >= r.minY && py <= r.maxY)
            {
                return { command: r.command, region: r, px, py };
            }
        }
        return { command: HmiCommand.None, region: null, px, py };
    }

    static applyTouchResult(hit, config)
    {
        switch (hit.command)
        {
            case HmiCommand.SelectPageNavigation: config.activePage = 0; break;
            case HmiCommand.SelectPageDynamics:   config.activePage = 1; break;
            case HmiCommand.SelectPageClimate:    config.activePage = 2; break;
            case HmiCommand.SelectPageCamera:     config.activePage = 3; break;
            case HmiCommand.SelectPageMedia:      config.activePage = 4; break;
            case HmiCommand.SelectProfileComfort: config.driveProfile = 0; break;
            case HmiCommand.SelectProfileSport:   config.driveProfile = 1; break;
            case HmiCommand.SelectProfileTrack:   config.driveProfile = 2; break;
            case HmiCommand.SelectProfileDrift:   config.driveProfile = 3; break;
            case HmiCommand.CycleClusterTheme:    config.clusterTheme = (config.clusterTheme + 1) % 3; break;
            case HmiCommand.ToggleStabilityEsc:   config.stabilityControlEnabled = !config.stabilityControlEnabled; break;
            case HmiCommand.ToggleTractionTcs:    config.tractionControlEnabled = !config.tractionControlEnabled; break;
            case HmiCommand.ToggleAeroWing:       config.activeAeroEnabled = !config.activeAeroEnabled; break;
            case HmiCommand.ToggleWindshieldHud:  config.windshieldHudEnabled = !config.windshieldHudEnabled; break;
            case HmiCommand.DriverTempUp:         config.driverCabinCelsius = Math.min(28.0, config.driverCabinCelsius + 0.5); break;
            case HmiCommand.DriverTempDown:       config.driverCabinCelsius = Math.max(16.0, config.driverCabinCelsius - 0.5); break;
            case HmiCommand.PassengerTempUp:      config.passengerCabinCelsius = Math.min(28.0, config.passengerCabinCelsius + 0.5); break;
            case HmiCommand.PassengerTempDown:    config.passengerCabinCelsius = Math.max(16.0, config.passengerCabinCelsius - 0.5); break;
            case HmiCommand.FanSpeedCycle:        config.blowerFanLevel = (config.blowerFanLevel % 7) + 1; break;
            case HmiCommand.SeatHeatLeftCycle:    config.driverSeatHeatLevel = (config.driverSeatHeatLevel + 1) % 4; break;
            case HmiCommand.SeatHeatRightCycle:   config.passengerSeatHeatLevel = (config.passengerSeatHeatLevel + 1) % 4; break;
            case HmiCommand.MediaPlayPause:       config.mediaPlaying = !config.mediaPlaying; break;
            case HmiCommand.MediaNextTrack:       config.mediaTrackIndex = (config.mediaTrackIndex + 1) % 4; break;
            case HmiCommand.MapZoomIn:            config.navigationZoom = Math.min(1.85, config.navigationZoom + 0.20); break;
            case HmiCommand.MapZoomOut:           config.navigationZoom = Math.max(0.65, config.navigationZoom - 0.20); break;
            case HmiCommand.SoundstagePadTouch:
                if (hit.region)
                {
                    const u = (hit.px - hit.region.minX) / Math.max(1.0, hit.region.maxX - hit.region.minX);
                    const v = (hit.py - hit.region.minY) / Math.max(1.0, hit.region.maxY - hit.region.minY);
                    config.cabinBalanceX = Math.max(-0.85, Math.min(0.85, (u - 0.5) * 2.0));
                    config.cabinFadeY    = Math.max(-0.85, Math.min(0.85, (v - 0.5) * 2.0));
                }
                break;
            default: break;
        }
    }

    encodeSurface(buf, typeface, reading, config)
    {
        buf.resetCycle();
        this.hitRegions.length = 0;

        const accent = resolveProfileAccent(config.driveProfile);

        // 1. OS Frame
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 360.0, widthPx: 1276.0, heightPx: 716.0,
            cornerRadiusPx: 24.0, borderThicknessPx: 2.0, gradientMode: 1.0,
            primaryColor: [0.055, 0.062, 0.074, 0.99], secondaryColor: [0.082, 0.090, 0.108, 0.99],
        });

        // 2. Top Status Bar
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 28.0, widthPx: 1248.0, heightPx: 40.0,
            cornerRadiusPx: 12.0, borderThicknessPx: 1.0,
            primaryColor: [0.08, 0.09, 0.11, 0.95], secondaryColor: [0.18, 0.21, 0.26, 0.85],
        });
        GaugeComponents.appendText(buf, typeface, "FRONTIER VEHICLE OS  2.4", 34.0, 28.0, 15.0, accent, "left", 1.1, 0.03);
        GaugeComponents.appendText(
            buf, typeface, `${Math.round(reading.speedKph)} KM/H   |   ${Math.round(reading.engineRpm)} RPM   |   CABIN ${config.driverCabinCelsius.toFixed(1)}C   |   5G GPS`,
            1244.0, 28.0, 13.5, [0.80, 0.84, 0.90, 0.94], "right", 0.9);

        // 3. Left App Dock
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 100.0, centerY: 346.0, widthPx: 172.0, heightPx: 572.0,
            cornerRadiusPx: 18.0, borderThicknessPx: 1.2,
            primaryColor: [0.075, 0.082, 0.098, 0.95], secondaryColor: [0.18, 0.20, 0.25, 0.88],
        });
        const navSpecs = [
            [0, HmiCommand.SelectPageNavigation, "NAVIGATION", "VECTOR ROUTE"],
            [1, HmiCommand.SelectPageDynamics,   "DYNAMICS",   "CHASSIS & DYNO"],
            [2, HmiCommand.SelectPageClimate,    "CLIMATE",    "AIR & SEATS"],
            [3, HmiCommand.SelectPageCamera,     "CAMERAS",    "FEED & SCOPE"],
            [4, HmiCommand.SelectPageMedia,      "MEDIA",      "AUDIO STAGE"],
        ];
        for (let i = 0; i < 5; i++)
        {
            const s = navSpecs[i];
            this.registerButton(buf, typeface, 100.0, 112.0 + i * 82.0, 150.0, 68.0, s[2], s[3], config.activePage === s[0], s[1], config, accent);
        }

        const themeNames = ["CHRONO DIAL", "GT RIBBON", "HALO RING"];
        this.registerButton(buf, typeface, 100.0, 524.0, 150.0, 52.0, "CLUSTER UI", themeNames[config.clusterTheme], false, HmiCommand.CycleClusterTheme, config, accent);
        this.registerButton(buf, typeface, 100.0, 588.0, 150.0, 52.0, "GLASS HUD", config.windshieldHudEnabled ? "ACTIVE" : "HIDDEN", config.windshieldHudEnabled, HmiCommand.ToggleWindshieldHud, config, accent);

        // 4. Bottom Climate Dock
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 678.0, widthPx: 1248.0, heightPx: 60.0,
            cornerRadiusPx: 16.0, borderThicknessPx: 1.2,
            primaryColor: [0.075, 0.082, 0.098, 0.96], secondaryColor: [0.19, 0.22, 0.28, 0.90],
        });
        this.registerButton(buf, typeface, 62.0, 678.0, 54.0, 42.0, "-", "", false, HmiCommand.DriverTempDown, config, accent);
        GaugeComponents.appendText(buf, typeface, `DRV ${config.driverCabinCelsius.toFixed(1)}C`, 166.0, 678.0, 18.0, [0.94, 0.97, 1.0, 1.0], "center", 0.8, 0.03);
        this.registerButton(buf, typeface, 272.0, 678.0, 54.0, 42.0, "+", "", false, HmiCommand.DriverTempUp, config, accent);

        this.registerButton(buf, typeface, 460.0, 678.0, 154.0, 42.0, `FAN ${config.blowerFanLevel}/7`, "", config.blowerFanLevel >= 4, HmiCommand.FanSpeedCycle, config, accent);
        this.registerButton(buf, typeface, 644.0, 678.0, 150.0, 42.0, `SEAT L:${config.driverSeatHeatLevel}`, "", config.driverSeatHeatLevel > 0, HmiCommand.SeatHeatLeftCycle, config, [0.98, 0.54, 0.24, 1.0]);
        this.registerButton(buf, typeface, 816.0, 678.0, 150.0, 42.0, `SEAT R:${config.passengerSeatHeatLevel}`, "", config.passengerSeatHeatLevel > 0, HmiCommand.SeatHeatRightCycle, config, [0.98, 0.54, 0.24, 1.0]);

        this.registerButton(buf, typeface, 1008.0, 678.0, 54.0, 42.0, "-", "", false, HmiCommand.PassengerTempDown, config, accent);
        GaugeComponents.appendText(buf, typeface, `PAS ${config.passengerCabinCelsius.toFixed(1)}C`, 1112.0, 678.0, 18.0, [0.94, 0.97, 1.0, 1.0], "center", 0.8, 0.03);
        this.registerButton(buf, typeface, 1216.0, 678.0, 54.0, 42.0, "+", "", false, HmiCommand.PassengerTempUp, config, accent);

        // 5. Active Workspace (X = 198..1262, Y = 58..636)
        buf.pushClipRegion(198.0, 58.0, 1262.0, 636.0);
        switch (config.activePage)
        {
            case 0: this.encodeNavigationPage(buf, typeface, reading, config, accent); break;
            case 1: this.encodeDynamicsPage(buf, typeface, reading, config, accent); break;
            case 2: this.encodeClimatePage(buf, typeface, reading, config, accent); break;
            case 3: this.encodeCameraPage(buf, typeface, reading, config, accent); break;
            default:this.encodeMediaPage(buf, typeface, reading, config, accent); break;
        }
        buf.popClipRegion();
    }

    encodeNavigationPage(buf, typeface, reading, config, accent)
    {
        const ox = 198.0, oy = 58.0, w = 1064.0, h = 578.0;
        const zoom = config.navigationZoom;

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: ox + 0.5 * w, centerY: oy + 0.5 * h, widthPx: w, heightPx: h,
            cornerRadiusPx: 20.0, borderThicknessPx: 1.5, gradientMode: 1.0,
            primaryColor: [0.05, 0.07, 0.10, 0.98], secondaryColor: [0.07, 0.10, 0.14, 0.98],
        });

        const step = 76.0 * zoom;
        const scroll = (reading.elapsedSeconds * reading.speedKph * 0.35) % step;
        for (let x = ox + 40.0; x < ox + w - 20.0; x += step)
            GaugeComponents.appendRoundedPanel(buf, { centerX: x, centerY: oy + 0.5 * h, widthPx: 1.2, heightPx: h - 24.0, cornerRadiusPx: 0.5, primaryColor: [0.14, 0.20, 0.26, 0.45] });
        for (let y = oy + 24.0 + scroll; y < oy + h - 20.0; y += step)
            GaugeComponents.appendRoundedPanel(buf, { centerX: ox + 0.5 * w, centerY: y, widthPx: w - 24.0, heightPx: 1.2, cornerRadiusPx: 0.5, primaryColor: [0.14, 0.20, 0.26, 0.45] });

        const cx = ox + 580.0, cy = oy + 320.0;
        // Secondary network arterial roads
        GaugeComponents.appendQuadraticBezier(buf, cx - 340 * zoom, cy - 160, cx - 40, cy - 80, cx + 310 * zoom, cy + 160, 7.0, [0.12, 0.17, 0.24, 0.85], [0.12, 0.17, 0.24, 0.85]);
        // Main route roadbed + glowing navigation spline
        GaugeComponents.appendQuadraticBezier(buf, cx - 280 * zoom, cy + 210, cx - 110 * zoom, cy + 40, cx, cy, 12.0, [0.16, 0.22, 0.30, 0.95], [0.16, 0.22, 0.30, 0.95]);
        GaugeComponents.appendQuadraticBezier(buf, cx, cy, cx + 135 * zoom, cy - 55, cx + 290 * zoom, cy - 210, 12.0, [0.16, 0.22, 0.30, 0.95], [0.16, 0.22, 0.30, 0.95]);
        GaugeComponents.appendQuadraticBezier(buf, cx - 240 * zoom, cy + 185, cx - 95 * zoom, cy + 36, cx, cy, 5.0, [0.18, 0.78, 1.0, 0.55], accent);
        GaugeComponents.appendQuadraticBezier(buf, cx, cy, cx + 135 * zoom, cy - 55, cx + 280 * zoom, cy - 200, 5.5, accent, [0.26, 0.96, 1.0, 1.0]);

        GaugeComponents.appendCollimatedReticle(buf, cx, cy, 58.0, 1.2, 0.0, 0.0, 4.0, [0.24, 0.84, 0.98, 0.38], accent);
        GaugeComponents.appendChevronSignal(buf, cx, cy, 16.0, 4.0, 10.0, -0.52 + reading.steeringNormalized * 0.35, 9.0, [0.96, 1.0, 1.0, 1.0]);

        // Turn Maneuver Overlay
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: ox + 190.0, centerY: oy + 150.0, widthPx: 328.0, heightPx: 220.0,
            cornerRadiusPx: 18.0, borderThicknessPx: 1.5, haloRadiusPx: 8.0,
            primaryColor: [0.075, 0.090, 0.115, 0.94], secondaryColor: accent,
        });
        GaugeComponents.appendChevronSignal(buf, ox + 86.0, oy + 112.0, 20.0, 4.8, 11.0, 0.0, 8.0, accent);
        GaugeComponents.appendText(buf, typeface, `${Math.round(reading.navDistanceMeters)} M`, ox + 136.0, oy + 104.0, 34.0, [0.96, 0.99, 1.0, 1.0], "left", 0.8, 0.04);
        GaugeComponents.appendText(buf, typeface, "APEX HAIRPIN TURN 4", ox + 136.0, oy + 140.0, 14.0, accent, "left", 0.9);
        GaugeComponents.appendText(buf, typeface, `ETA 14:28   |   REM ${(reading.estimatedRangeKm * 0.12).toFixed(1)} KM`, ox + 190.0, oy + 206.0, 13.5, [0.76, 0.82, 0.89, 0.94], "center", 0.8);

        this.registerButton(buf, typeface, ox + w - 58.0, oy + 62.0, 68.0, 48.0, "ZOOM+", "", false, HmiCommand.MapZoomIn, config, accent);
        this.registerButton(buf, typeface, ox + w - 58.0, oy + 120.0, 68.0, 48.0, "ZOOM-", "", false, HmiCommand.MapZoomOut, config, accent);
    }

    encodeDynamicsPage(buf, typeface, reading, config, accent)
    {
        const ox = 198.0, oy = 58.0;
        const modes = [
            [0, HmiCommand.SelectProfileComfort, "COMFORT", "PLUSH DAMPER"],
            [1, HmiCommand.SelectProfileSport,   "SPORT",   "SHARP THROTTLE"],
            [2, HmiCommand.SelectProfileTrack,   "TRACK",   "MAX AERO + RACE"],
            [3, HmiCommand.SelectProfileDrift,   "DRIFT",   "REAR BIAS SLIP"],
        ];
        for (let i = 0; i < 4; i++)
        {
            const m = modes[i];
            this.registerButton(buf, typeface, ox + 140.0 + i * 262.0, oy + 42.0, 244.0, 66.0, m[2], m[3], config.driveProfile === m[0], m[1], config, accent);
        }

        // Left Chassis Pod
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: ox + 260.0, centerY: oy + 356.0, widthPx: 496.0, heightPx: 428.0,
            cornerRadiusPx: 18.0, borderThicknessPx: 1.4,
            primaryColor: [0.07, 0.08, 0.10, 0.95], secondaryColor: [0.18, 0.21, 0.27, 0.90],
        });
        GaugeComponents.appendText(buf, typeface, "PACEJKA MF6.1 TYRE & CHASSIS TELEMETRY", ox + 260.0, oy + 132.0, 14.0, accent, "center", 1.2);

        const carX = ox + 260.0, carY = oy + 318.0;
        GaugeComponents.appendChassisSilhouette(buf, carX, carY, 118.0, 240.0, [0.10, 0.13, 0.17, 0.92], accent);
        const offsets = [[-68, -76, "FL"], [68, -76, "FR"], [-68, 76, "RL"], [68, 76, "RR"]];
        for (let i = 0; i < 4; i++)
        {
            const c   = reading.corners[i];
            const col = tempHeatColor(c.tyreSurfaceCelsius);
            const wx  = carX + offsets[i][0], wy = carY + offsets[i][1];
            GaugeComponents.appendRoundedPanel(buf, { centerX: wx, centerY: wy, widthPx: 28.0, heightPx: 48.0, cornerRadiusPx: 6.0, haloRadiusPx: 6.0, primaryColor: col, secondaryColor: col });
            const tx = carX + ((i & 1) ? 104.0 : -104.0);
            const al = (i & 1) ? "left" : "right";
            GaugeComponents.appendText(buf, typeface, `${offsets[i][2]} ${Math.round(c.tyreSurfaceCelsius)}C  ${c.pressureBar.toFixed(2)}B`, tx, wy - 10.0, 13.0, [0.92, 0.96, 1.0, 0.98], al, 0.6);
            GaugeComponents.appendText(buf, typeface, `${Math.round(c.verticalLoadNewtons)}N SLIP ${Math.round(c.slipRatio01 * 100)}%`, tx, wy + 10.0, 11.5, [0.64, 0.72, 0.80, 0.92], al, 0.5);
        }

        this.registerButton(buf, typeface, ox + 110.0, oy + 528.0, 148.0, 56.0, "ESC", config.stabilityControlEnabled ? "ENGAGED" : "OFF", config.stabilityControlEnabled, HmiCommand.ToggleStabilityEsc, config, accent);
        this.registerButton(buf, typeface, ox + 264.0, oy + 528.0, 148.0, 56.0, "TCS", config.tractionControlEnabled ? "SPORT" : "OFF", config.tractionControlEnabled, HmiCommand.ToggleTractionTcs, config, accent);
        this.registerButton(buf, typeface, ox + 418.0, oy + 528.0, 148.0, 56.0, "ACTIVE AERO", config.activeAeroEnabled ? "DEPLOYED" : "STOWED", config.activeAeroEnabled, HmiCommand.ToggleAeroWing, config, accent);

        // Right Dyno Pod
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: ox + 794.0, centerY: oy + 356.0, widthPx: 536.0, heightPx: 428.0,
            cornerRadiusPx: 18.0, borderThicknessPx: 1.4,
            primaryColor: [0.07, 0.08, 0.10, 0.95], secondaryColor: [0.18, 0.21, 0.27, 0.90],
        });
        GaugeComponents.appendText(buf, typeface, "POWERTRAIN DYNO CURVE | LIVE OPERATING POINT", ox + 794.0, oy + 132.0, 14.0, accent, "center", 1.2);

        const pL = ox + 566.0, pR = ox + 1022.0, pB = oy + 420.0, pT = oy + 180.0;
        GaugeComponents.appendQuadraticBezier(buf, pL, pB - 70, pL + 140, pT + 18, pL + 260, pT + 28, 3.2, [0.22, 0.82, 1.0, 0.95], accent);
        GaugeComponents.appendQuadraticBezier(buf, pL + 260, pT + 28, pL + 370, pT + 38, pR, pB - 92, 3.2, accent, [1.0, 0.36, 0.28, 0.95]);
        GaugeComponents.appendQuadraticBezier(buf, pL, pB - 20, pL + 250, pB - 110, pR, pT + 16, 2.6, [0.98, 0.72, 0.20, 0.75], [1.0, 0.30, 0.30, 1.0]);

        const rpmNorm = Math.max(0.0, Math.min(1.0, reading.engineRpm / Math.max(1000.0, reading.maximumRpm)));
        const liveX   = pL + (pR - pL) * rpmNorm;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: liveX, centerY: 0.5 * (pT + pB), widthPx: 2.5, heightPx: pB - pT,
            cornerRadiusPx: 1.2, haloRadiusPx: 5.0, primaryColor: accent, secondaryColor: accent,
        });
        const om = 1.0 - rpmNorm;
        const livePowerY = om * om * (pB - 20) + 2.0 * om * rpmNorm * (pB - 110) + rpmNorm * rpmNorm * (pT + 16);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: liveX, centerY: livePowerY, widthPx: 13.0, heightPx: 13.0,
            cornerRadiusPx: 6.5, borderThicknessPx: 2.0, haloRadiusPx: 9.0,
            primaryColor: [1.0, 0.42, 0.28, 1.0], secondaryColor: [1.0, 1.0, 1.0, 1.0],
        });

        const bSign = reading.turboBoostBar >= 0 ? "+" : "";
        GaugeComponents.appendText(
            buf, typeface, `${Math.round(reading.engineRpm)} RPM   |   ${Math.round(reading.engineTorqueNm)} NM TORQUE   |   ${Math.round(reading.enginePowerKw)} KW POWER   |   ${bSign}${reading.turboBoostBar.toFixed(2)} BAR`,
            ox + 794.0, oy + 476.0, 14.5, [0.90, 0.94, 0.98, 0.96], "center", 0.8);
        GaugeComponents.appendText(buf, typeface, "DAMPER STIFFNESS", ox + 650.0, oy + 528.0, 13.0, [0.66, 0.72, 0.80, 0.92], "left", 0.9);
        const stiff = 0.30 + 0.22 * config.driveProfile;
        GaugeComponents.appendSegmentedMeter(buf, ox + 900.0, oy + 528.0, 236.0, 14.0, 14, stiff, 3.0, 3.0, false, [0.22, 0.78, 0.98, 0.96], accent);
    }

    encodeClimatePage(buf, typeface, reading, config, accent)
    {
        const ox = 198.0, oy = 58.0;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: ox + 532.0, centerY: oy + 289.0, widthPx: 1044.0, heightPx: 558.0,
            cornerRadiusPx: 20.0, borderThicknessPx: 1.4,
            primaryColor: [0.065, 0.075, 0.095, 0.96], secondaryColor: [0.18, 0.22, 0.28, 0.90],
        });
        GaugeComponents.appendText(buf, typeface, "DUAL-ZONE CABIN CLIMATE & LAMINAR AIR STREAMLINES", ox + 532.0, oy + 42.0, 16.0, accent, "center", 1.3);

        const cabX = ox + 532.0, cabY = oy + 296.0;
        GaugeComponents.appendChassisSilhouette(buf, cabX, cabY, 210.0, 360.0, [0.10, 0.13, 0.18, 0.94], [0.34, 0.46, 0.58, 0.92]);

        const fanPhase = Math.sin(reading.elapsedSeconds * (1.8 + config.blowerFanLevel * 0.7)) * 18.0;
        const drvCol = config.driverCabinCelsius > 22.0 ? [0.98, 0.56, 0.24, 0.88] : [0.24, 0.84, 0.98, 0.88];
        const pasCol = config.passengerCabinCelsius > 22.0 ? [0.98, 0.56, 0.24, 0.88] : [0.24, 0.84, 0.98, 0.88];

        for (let s = -1; s <= 1; s++)
        {
            const yOff = s * 42.0;
            GaugeComponents.appendQuadraticBezier(buf, cabX - 42, cabY - 118 + yOff * 0.25, cabX - 66 + fanPhase, cabY - 10 + yOff * 0.6, cabX - 46, cabY + 112 + yOff * 0.4, 3.0, drvCol, [drvCol[0], drvCol[1], drvCol[2], 0.15]);
            GaugeComponents.appendQuadraticBezier(buf, cabX + 42, cabY - 118 + yOff * 0.25, cabX + 66 - fanPhase, cabY - 10 + yOff * 0.6, cabX + 46, cabY + 112 + yOff * 0.4, 3.0, pasCol, [pasCol[0], pasCol[1], pasCol[2], 0.15]);
        }

        for (let z = 0; z < 2; z++)
        {
            const zx   = z === 0 ? ox + 190.0 : ox + 874.0;
            const temp = z === 0 ? config.driverCabinCelsius : config.passengerCabinCelsius;
            const zCol = z === 0 ? drvCol : pasCol;
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: zx, centerY: oy + 278.0, widthPx: 268.0, heightPx: 320.0,
                cornerRadiusPx: 20.0, borderThicknessPx: 1.8, haloRadiusPx: 8.0,
                primaryColor: [0.08, 0.10, 0.13, 0.95], secondaryColor: zCol,
            });
            GaugeComponents.appendText(buf, typeface, z === 0 ? "DRIVER ZONE" : "PASSENGER ZONE", zx, oy + 158.0, 14.0, zCol, "center", 1.2);
            GaugeComponents.appendText(buf, typeface, `${temp.toFixed(1)}C`, zx, oy + 268.0, 52.0, [0.97, 0.99, 1.0, 1.0], "center", 0.5, 0.05);
            GaugeComponents.appendText(buf, typeface, "AUTO HEPA IONIZER", zx, oy + 344.0, 12.0, [0.64, 0.72, 0.80, 0.92], "center", 0.9);
        }
    }

    encodeCameraPage(buf, typeface, reading, config, accent)
    {
        const ox = 198.0, oy = 58.0;
        // Left: Zero-Readback GPU Auxiliary Rear Camera Feed!
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: ox + 290.0, centerY: oy + 289.0, widthPx: 548.0, heightPx: 548.0,
            cornerRadiusPx: 18.0, borderThicknessPx: 1.5,
            primaryColor: [0.065, 0.075, 0.095, 0.96], secondaryColor: [0.18, 0.22, 0.28, 0.90],
        });
        GaugeComponents.appendText(buf, typeface, "SURROUND GPU CAMERA (ZERO PCIe READBACK)", ox + 290.0, oy + 42.0, 14.5, accent, "center", 1.1);
        GaugeComponents.appendAuxiliaryCameraRegion(buf, ox + 290.0, oy + 284.0, 508.0, 416.0, 14.0, true);
        GaugeComponents.appendText(
            buf, typeface, `STEER ${(reading.steeringNormalized * 450.0).toFixed(1)} DEG   |   TRAJECTORY OVERLAY ACTIVE`,
            ox + 290.0, oy + 522.0, 13.0, [0.80, 0.86, 0.92, 0.94], "center", 0.8);

        // Right: 4-Channel GPU Oscilloscope
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: ox + 816.0, centerY: oy + 289.0, widthPx: 472.0, heightPx: 548.0,
            cornerRadiusPx: 18.0, borderThicknessPx: 1.5,
            primaryColor: [0.065, 0.075, 0.095, 0.96], secondaryColor: [0.18, 0.22, 0.28, 0.90],
        });
        GaugeComponents.appendText(buf, typeface, "REAL-TIME GPU TELEMETRY OSCILLOSCOPE", ox + 816.0, oy + 42.0, 14.5, accent, "center", 1.1);

        const traces = [
            ["VEHICLE SPEED",  `${Math.round(reading.speedKph)} KPH`,  0.125, [0.20, 0.84, 0.98, 1.0], accent],
            ["ENGINE RPM",     `${Math.round(reading.engineRpm)} RPM`, 0.375, [0.24, 0.90, 0.58, 1.0], [1.0, 0.34, 0.28, 1.0]],
            ["LATERAL G",      `${reading.lateralG.toFixed(2)} G`,     0.625, [0.98, 0.72, 0.22, 1.0], [1.0, 0.42, 0.28, 1.0]],
            ["THROTTLE / BRK", `${Math.round(reading.throttle01 * 100)}%`, 0.875, [0.64, 0.56, 0.98, 1.0], accent],
        ];
        for (let i = 0; i < 4; i++)
        {
            const tr = traces[i];
            const sy = oy + 124.0 + i * 116.0;
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: ox + 816.0, centerY: sy, widthPx: 432.0, heightPx: 92.0,
                cornerRadiusPx: 10.0, borderThicknessPx: 1.0,
                primaryColor: [0.045, 0.052, 0.065, 0.95], secondaryColor: [0.14, 0.17, 0.22, 0.85],
            });
            GaugeComponents.appendOscilloscopeStrip(buf, ox + 816.0, sy + 8.0, 412.0, 62.0, tr[2], 1.6, 0.28, tr[3], tr[4]);
            GaugeComponents.appendText(buf, typeface, tr[0], ox + 612.0, sy - 28.0, 11.5, [0.70, 0.76, 0.84, 0.92], "left", 0.8);
            GaugeComponents.appendText(buf, typeface, tr[1], ox + 1020.0, sy - 28.0, 12.5, tr[3], "right", 0.8);
        }
    }

    encodeMediaPage(buf, typeface, reading, config, accent)
    {
        const ox = 198.0, oy = 58.0;
        const tracks = [
            ["FRONTIER SYNTHESIS", "MIDNIGHT PROVING GROUND  |  FLAC 96KHZ"],
            ["SOLAR TELEMETRY",    "APEX HORIZON DRIVE  |  DOLBY ATMOS"],
            ["KINETIC VECTORS",    "COLLIMATED LIGHTWAVES  |  24-BIT PCM"],
            ["SURFEL NOCTURNE",    "CLEAN RADIANCE SUITE  |  STUDIO MASTER"],
        ];
        const cur = tracks[config.mediaTrackIndex % 4];

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: ox + 300.0, centerY: oy + 289.0, widthPx: 568.0, heightPx: 548.0,
            cornerRadiusPx: 18.0, borderThicknessPx: 1.5,
            primaryColor: [0.065, 0.075, 0.095, 0.96], secondaryColor: [0.18, 0.22, 0.28, 0.90],
        });
        GaugeComponents.appendText(buf, typeface, "STUDIO ACOUSTICS & 24-BAND GPU SPECTRUM", ox + 300.0, oy + 42.0, 14.5, accent, "center", 1.1);
        GaugeComponents.appendText(buf, typeface, cur[0], ox + 300.0, oy + 102.0, 26.0, [0.96, 0.99, 1.0, 1.0], "center", 1.1, 0.04);
        GaugeComponents.appendText(buf, typeface, cur[1], ox + 300.0, oy + 138.0, 13.0, accent, "center", 0.9);

        for (let b = 0; b < 24; b++)
        {
            const bx = ox + 58.0 + b * 21.0;
            const ph = reading.elapsedSeconds * (3.2 + b * 0.27) + b * 0.65;
            const lv = config.mediaPlaying
                ? Math.max(0.08, Math.min(0.98, 0.42 + 0.34 * Math.sin(ph) + 0.18 * Math.cos(ph * 1.7)))
                : 0.08;
            GaugeComponents.appendSegmentedMeter(buf, bx, oy + 290.0, 13.0, 196.0, 16, lv, 2.5, 2.0, true, [0.20, 0.80, 0.98, 0.96], accent);
        }

        this.registerButton(buf, typeface, ox + 206.0, oy + 478.0, 168.0, 58.0, config.mediaPlaying ? "PAUSE" : "PLAY", "TRANSPORT", config.mediaPlaying, HmiCommand.MediaPlayPause, config, accent);
        this.registerButton(buf, typeface, ox + 394.0, oy + 478.0, 168.0, 58.0, "NEXT TRACK", "SKIP >>", false, HmiCommand.MediaNextTrack, config, accent);

        // Right: Interactive 2D Soundstage Balance Pad!
        const sx = ox + 826.0, sy = oy + 289.0;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: sx, centerY: sy, widthPx: 452.0, heightPx: 548.0,
            cornerRadiusPx: 18.0, borderThicknessPx: 1.5,
            primaryColor: [0.065, 0.075, 0.095, 0.96], secondaryColor: [0.18, 0.22, 0.28, 0.90],
        });
        GaugeComponents.appendText(buf, typeface, "CABIN 3D SOUNDSTAGE FOCUS (TOUCH TO AIM)", sx, oy + 42.0, 14.0, accent, "center", 1.0);

        const padY = oy + 300.0;
        this.hitRegions.push({ minX: sx - 150.0, minY: padY - 170.0, maxX: sx + 150.0, maxY: padY + 170.0, command: HmiCommand.SoundstagePadTouch });
        GaugeComponents.appendChassisSilhouette(buf, sx, padY, 196.0, 332.0, [0.10, 0.13, 0.18, 0.92], [0.32, 0.42, 0.54, 0.90]);
        GaugeComponents.appendCollimatedReticle(
            buf, sx, padY, 128.0, 1.4,
            config.cabinBalanceX * 92.0, config.cabinFadeY * 118.0, 9.5,
            [0.26, 0.68, 0.84, 0.55], accent);
        GaugeComponents.appendText(
            buf, typeface, `BAL ${(config.cabinBalanceX >= 0 ? "+" : "") + config.cabinBalanceX.toFixed(2)}   |   FADE ${(config.cabinFadeY >= 0 ? "+" : "") + config.cabinFadeY.toFixed(2)}`,
            sx, oy + 516.0, 14.0, [0.84, 0.90, 0.96, 0.95], "center", 0.9);
    }
}
