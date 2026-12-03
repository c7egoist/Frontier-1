/*============================================================================================================================================
                                                INSTRUMENTCLUSTERENCODER.JS
============================================================================================================================================*/
// 🧩 Modular GPU primitive encoder for Surface 2: Digital Instrument Cluster (1280×480) with 4 switchable themes using ReusableClusterWidgets

import { GaugeComponents, PeakHoldTracker, SpringDamperSolver } from "../Runtime/ModularGaugeComponents.js";
import { ReusableClusterWidgets } from "../Runtime/ReusableClusterWidgets.js";

const kDegToRad = Math.PI / 180.0;

export class InstrumentClusterEncoder
{
    static WidthPx             = 1280;
    static HeightPx            = 480;
    static BootDurationSeconds = 4.00;

    constructor()
    {
        this.rpmSpring          = new SpringDamperSolver(25.0, 0.76, 0.0);
        this.speedSpring        = new SpringDamperSolver(18.0, 0.86, 0.0);
        this.boostSpring        = new SpringDamperSolver(19.0, 0.80, 0.0);
        this.gLatSpring         = new SpringDamperSolver(16.0, 0.78, 0.0);
        this.gLonSpring         = new SpringDamperSolver(16.0, 0.78, 0.0);
        this.rpmPeak            = new PeakHoldTracker(1.30, 0.0);
        this.gPeak              = new PeakHoldTracker(2.40, 0.0);
        this.bootSequenceActive = false;
        this.bootElapsedSeconds = 0.0;
        this.activeBootPhase    = 0;
    }

    beginBootSequence()
    {
        this.bootSequenceActive = true;
        this.bootElapsedSeconds = 0.0;
        this.activeBootPhase    = 1;
    }

    skipBootSequence()
    {
        this.bootSequenceActive = false;
        this.bootElapsedSeconds = InstrumentClusterEncoder.BootDurationSeconds;
        this.activeBootPhase    = 0;
    }

    isBootActive()
    {
        return this.bootSequenceActive;
    }

    getBootProgress01()
    {
        if (!this.bootSequenceActive) return 1.0;
        return Math.max(0.0, Math.min(1.0, this.bootElapsedSeconds / InstrumentClusterEncoder.BootDurationSeconds));
    }

    getActiveBootPhase()
    {
        return this.activeBootPhase;
    }

    encodeSurface(buf, typeface, reading, config)
    {
        buf.resetCycle();
        const dt       = Math.max(1.0 / 240.0, Math.min(0.05, reading.deltaSeconds || (1.0 / 60.0)));
        const sRpm     = Math.max(0.0, this.rpmSpring.advance(reading.engineRpm, dt));
        const sSpd     = Math.max(0.0, this.speedSpring.advance(reading.speedKph, dt));
        this.boostSpring.advance(reading.turboBoostBar, dt);
        const sGLat    = this.gLatSpring.advance(reading.lateralG, dt);
        const sGLon    = this.gLonSpring.advance(reading.longitudinalG, dt);
        this.rpmPeak.advance(sRpm, dt);
        const pGComb   = this.gPeak.advance(Math.hypot(sGLat, sGLon), dt);

        let dispRpm        = sRpm;
        let dispSpd        = sSpd;
        let dispGLat       = sGLat;
        let dispGLon       = sGLon;
        let dispPeakG      = pGComb;
        let effReading     = reading;
        let effConfig      = config;
        let bootCal        = null;

        if (this.bootSequenceActive)
        {
            bootCal = ReusableClusterWidgets.computeBootCalibrationReading(
                this.bootElapsedSeconds,
                InstrumentClusterEncoder.BootDurationSeconds,
                config.clusterTheme ?? 0,
                reading,
                config,
                sRpm,
                sSpd,
                sGLat,
                sGLon,
                pGComb
            );

            if (bootCal.bootSequenceActive)
            {
                this.activeBootPhase = bootCal.activePhase;

                // Stage 1 (0.00..2.35 s): Pure black-screen bespoke OS startup — cluster is NOT loaded yet
                if (!bootCal.renderClusterSurface)
                {
                    buf.bootOverlayStartIndex = 1;
                    ReusableClusterWidgets.appendThemeStartupScreen(
                        buf,
                        typeface,
                        config.clusterTheme ?? 0,
                        bootCal.elapsedBootSeconds
                    );

                    this.bootElapsedSeconds += dt;
                    if (this.bootElapsedSeconds >= InstrumentClusterEncoder.BootDurationSeconds)
                    {
                        this.bootSequenceActive = false;
                        this.activeBootPhase    = 0;
                    }
                    return;
                }

                // Stage 2 (2.35..4.00 s): OS startup completed — load actual cluster & calibrate gauges cleanly
                dispRpm   = bootCal.calibratedRpm;
                dispSpd   = bootCal.calibratedSpeedKph;
                dispGLat  = bootCal.calibratedLateralG;
                dispGLon  = bootCal.calibratedLongitudinalG;
                dispPeakG = bootCal.calibratedPeakG;
                effReading = {
                    ...reading,
                    activeGear: bootCal.calibratedGear,
                    coolantCelsius: bootCal.calibratedCoolantCelsius,
                    coolantTempCelsius: bootCal.calibratedCoolantCelsius,
                    fuelLevel01: bootCal.calibratedFuel01,
                    fuelFraction01: bootCal.calibratedFuel01,
                };
                effConfig = {
                    ...config,
                    driveProfile: bootCal.calibratedDriveProfile,
                };
            }
            else
            {
                this.bootSequenceActive = false;
                this.activeBootPhase    = 0;
            }
        }

        const shiftCue = Boolean(bootCal?.calibrationRedlineAlert) || (dispRpm >= reading.redlineRpm * 0.95);

        switch (config.clusterTheme)
        {
            case 0:
                this.encodeSportChronoGForce(buf, typeface, effReading, effConfig, dispRpm, dispSpd, dispGLat, dispGLon, dispPeakG);
                break;
            case 1:
                this.encodeApexHockeyRibbon(buf, typeface, effReading, effConfig, dispRpm, dispSpd, shiftCue);
                break;
            case 2:
                this.encodeLuxuryFiligreeMedallion(buf, typeface, effReading, dispRpm, dispSpd);
                break;
            case 3:
                this.encodeCobaltDualDialShowcase(buf, typeface, effReading, dispRpm, dispSpd);
                break;
            case 4:
                this.encodeGrandTourerQuadWing(buf, typeface, effReading, dispRpm, dispSpd);
                break;
            default:
                this.encodeSportChronoGForce(buf, typeface, effReading, effConfig, dispRpm, dispSpd, dispGLat, dispGLon, dispPeakG);
                break;
        }

        if (this.bootSequenceActive && bootCal && bootCal.bootSequenceActive)
        {
            buf.bootOverlayStartIndex = buf.count;
            ReusableClusterWidgets.appendClusterEmergenceVeil(
                buf,
                config.clusterTheme ?? 0,
                bootCal.clusterReveal01
            );

            this.bootElapsedSeconds += dt;
            if (this.bootElapsedSeconds >= InstrumentClusterEncoder.BootDurationSeconds)
            {
                this.bootSequenceActive = false;
                this.activeBootPhase    = 0;
            }
        }
    }

    encodeSportChronoGForce(buf, typeface, reading, config, sRpm, sSpd, sGLat, sGLon, peakCombinedG)
    {
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 240.0, widthPx: 1280.0, heightPx: 480.0,
            cornerRadiusPx: 18.0, gradientMode: 1.0,
            primaryColor: [0.068, 0.078, 0.096, 1.0], secondaryColor: [0.044, 0.050, 0.064, 1.0],
        });

        const dialCx     = 376.0;
        const dialCy     = 248.0;
        const sportCoral = [0.95, 0.31, 0.21, 1.0];

        ReusableClusterWidgets.appendConcentricSportDial(buf, typeface, {
            centerX: dialCx,
            centerY: dialCy,
            smoothedRpm: sRpm,
            maximumRpm: reading.maximumRpm,
            smoothedSpeedKph: sSpd,
            activeGear: reading.activeGear,
            driveProfile: config.driveProfile,
            accentTint: sportCoral,
        });

        const flankTrack = [0.35, 0.41, 0.48, 0.88];
        const flankFill  = [0.97, 0.98, 1.00, 0.98];
        const flankLbl   = [0.42, 0.49, 0.56, 0.92];
        const flankIcon  = [0.44, 0.52, 0.60, 0.95];
        const flankArcR  = 286.0;

        // Mirrored Left Coolant Temperature Flank Gauge (concave '(' wrapping left side of Sport Dial)
        const coolantC      = reading.coolantCelsius ?? 90.0;
        const coolantTopRad = (180.0 + 21.5) * kDegToRad;
        const coolantBotRad = (180.0 - 21.5) * kDegToRad;
        const clampedTemp   = Math.max(0.0, Math.min(1.0, (coolantC - 40.0) / 80.0));

        ReusableClusterWidgets.appendCurvedFlankGauge(buf, {
            arcCenterX: dialCx,
            arcCenterY: dialCy,
            arcRadiusPx: flankArcR,
            topAngleRad: coolantTopRad,
            bottomAngleRad: coolantBotRad,
            tickLeftOffsetPx: -8.0,
            tickRightOffsetPx: 2.0,
            fillHalfWidthPx: 2.8,
            fillGlareRadiusPx: 3.5,
            normalizedFill01: clampedTemp,
            suppressNearZero: true,
            trackTint: flankTrack,
            activeFillTint: coolantC >= 108.0 ? sportCoral : flankFill,
        });

        GaugeComponents.appendText(buf, typeface, "H", dialCx + Math.cos(coolantTopRad) * flankArcR - 18.0, dialCy + Math.sin(coolantTopRad) * flankArcR + 2.0, 16.5, flankLbl, "right", 0.0, 0.0, 0.0, [0, 0, 0, 0], 0.76);
        GaugeComponents.appendText(buf, typeface, "C", dialCx + Math.cos(coolantBotRad) * flankArcR - 18.0, dialCy + Math.sin(coolantBotRad) * flankArcR - 2.0, 16.5, flankLbl, "right", 0.0, 0.0, 0.0, [0, 0, 0, 0], 0.76);
        ReusableClusterWidgets.appendCoolantThermometerIcon(buf, dialCx - flankArcR - 46.0, dialCy - 14.0, 1.24, flankIcon);
        GaugeComponents.appendText(buf, typeface, `${Math.round(coolantC)}^C`, dialCx - flankArcR - 46.0, dialCy + 18.0, 14.5, flankLbl, "center", 0.4, 0.0, 0.0, [0, 0, 0, 0], 0.80);

        // Mirrored Right Fuel Reserve Flank Gauge (concave ')' wrapping right side of Sport Dial)
        const fuelTopRad  = -21.5 * kDegToRad;
        const fuelBotRad  =  21.5 * kDegToRad;
        const clampedFuel = Math.max(0.0, Math.min(1.0, reading.fuelLevel01));

        ReusableClusterWidgets.appendCurvedFlankGauge(buf, {
            arcCenterX: dialCx,
            arcCenterY: dialCy,
            arcRadiusPx: flankArcR,
            topAngleRad: fuelTopRad,
            bottomAngleRad: fuelBotRad,
            tickLeftOffsetPx: -2.0,
            tickRightOffsetPx: 8.0,
            fillHalfWidthPx: 2.8,
            fillGlareRadiusPx: 3.5,
            normalizedFill01: clampedFuel,
            suppressNearZero: true,
            trackTint: flankTrack,
            activeFillTint: clampedFuel <= 0.15 ? sportCoral : flankFill,
        });

        GaugeComponents.appendText(buf, typeface, "F", dialCx + Math.cos(fuelTopRad) * flankArcR + 18.0, dialCy + Math.sin(fuelTopRad) * flankArcR + 2.0, 16.5, flankLbl, "left", 0.0, 0.0, 0.0, [0, 0, 0, 0], 0.76);
        GaugeComponents.appendText(buf, typeface, "E", dialCx + Math.cos(fuelBotRad) * flankArcR + 18.0, dialCy + Math.sin(fuelBotRad) * flankArcR - 2.0, 16.5, flankLbl, "left", 0.0, 0.0, 0.0, [0, 0, 0, 0], 0.76);
        ReusableClusterWidgets.appendFuelDispenserIcon(buf, dialCx + flankArcR + 46.0, dialCy - 14.0, 1.32, flankIcon, [0.06, 0.07, 0.09, 1.0], false);
        GaugeComponents.appendText(buf, typeface, `${Math.round(clampedFuel * 100)}%`, dialCx + flankArcR + 46.0, dialCy + 18.0, 14.5, flankLbl, "center", 0.4, 0.0, 0.0, [0, 0, 0, 0], 0.80);

        ReusableClusterWidgets.appendLateralLoadTarget(buf, typeface, {
            centerX: 1004.0,
            centerY: 248.0,
            outerRadiusPx: 104.0,
            titleAnchorX: 816.0,
            titleCenterY: 114.0,
            peakReadoutCenterY: 434.0,
            smoothedLateralG: sGLat,
            smoothedLongitudinalG: sGLon,
            peakCombinedG,
            accentTint: sportCoral,
        });

        ReusableClusterWidgets.appendVerticalIndicatorColumn(buf, {
            centerX: 1234.0,
            centerY: 248.0,
            verticalStepPx: 26.0,
            totalCount: 3,
            activeIndex: 1,
        });
    }

    encodeApexHockeyRibbon(buf, typeface, reading, config, sRpm, sSpd, redlineFlash)
    {
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 240.0, widthPx: 1280.0, heightPx: 480.0,
            cornerRadiusPx: 14.0,
            primaryColor: [0.014, 0.014, 0.018, 1.0], secondaryColor: [0.014, 0.014, 0.018, 1.0],
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 638.0, centerY: 456.0, widthPx: 680.0, heightPx: 112.0,
            cornerRadiusPx: 56.0, dotMatrixPitchPx: 4.8, gradientMode: 3.0,
            primaryColor: [0.26, 0.11, 0.03, 0.42], secondaryColor: [0.02, 0.01, 0.01, 0.0],
        });

        const iconSilver   = [0.72, 0.76, 0.81, 0.96];
        const readoutWhite = [0.95, 0.97, 0.99, 1.00];

        ReusableClusterWidgets.appendFuelDispenserIcon(buf, 80.0, 68.0, 1.04, iconSilver, [0.02, 0.02, 0.03, 1.0], true);
        const rangeMiles = Math.max(0, Math.round(reading.estimatedRangeKm * 0.621371));
        GaugeComponents.appendText(
            buf, typeface, ReusableClusterWidgets.convertDigitsToChiseledCodes(String(rangeMiles)),
            222.0, 68.0, 29.0, readoutWhite, "right", 2.6, -0.010, 0.0, [0, 0, 0, 0], 1.04);
        GaugeComponents.appendText(
            buf, typeface, "mi", 226.0, 72.0, 20.0, iconSilver, "left", 0.8, -0.010, 0.0, [0, 0, 0, 0], 0.96);

        ReusableClusterWidgets.appendSegmentedLevelBar(buf, {
            originX: 82.0,
            centerY: 95.0,
            segmentPitchPx: 48.0,
            segmentWidthPx: 43.0,
            segmentHeightPx: 5.5,
            segmentCount: 4,
            normalizedFill01: reading.fuelLevel01,
            enableLeftUnderline: true,
            leftUnderlineStartX: 60.5,
            leftUnderlineEndX: 82.5,
            leftUnderlineTint: [0.80, 0.16, 0.16, 0.96],
        });

        ReusableClusterWidgets.appendCoolantThermometerIcon(buf, 78.0, 128.0, 1.04, iconSilver);
        const coolantF = Math.round(reading.coolantCelsius * 1.8 + 32.0);
        GaugeComponents.appendText(
            buf, typeface, ReusableClusterWidgets.convertDigitsToChiseledCodes(`${coolantF}^`),
            248.0, 128.0, 29.0, readoutWhite, "right", 2.6, -0.010, 0.0, [0, 0, 0, 0], 1.04);

        ReusableClusterWidgets.appendSegmentedLevelBar(buf, {
            originX: 82.0,
            centerY: 155.0,
            segmentPitchPx: 48.0,
            segmentWidthPx: 43.0,
            segmentHeightPx: 5.5,
            segmentCount: 4,
            normalizedFill01: (reading.coolantCelsius - 40.0) / 80.0,
            enableLeftUnderline: true,
            leftUnderlineStartX: 60.5,
            leftUnderlineEndX: 82.5,
            leftUnderlineTint: [0.12, 0.56, 0.96, 0.96],
            enableRightUnderline: true,
            rightUnderlineStartX: 226.5,
            rightUnderlineEndX: 248.5,
            rightUnderlineTint: [0.82, 0.16, 0.16, 0.96],
        });

        const flashOn = redlineFlash && (Math.sin(reading.elapsedSeconds * 30.0) > -0.1);
        ReusableClusterWidgets.appendCurvedRibbonTachometer(buf, typeface, {
            smoothedRpm: sRpm,
            redlineAlertActive: flashOn,
        });

        ReusableClusterWidgets.appendEllipticalProfileSelector(buf, typeface, {
            centerX: 348.0,
            centerY: 318.0,
            radiusX: 20.0,
            radiusY: 76.0,
            driveProfile: config.driveProfile,
        });

        ReusableClusterWidgets.appendOctagonalGearReadout(buf, typeface, {
            centerX: 638.0,
            centerY: 314.0,
            guideLineY: 318.0,
            captionY: 444.0,
            activeGear: reading.activeGear,
        });

        ReusableClusterWidgets.appendLinearGearRow(buf, typeface, reading.activeGear, 64.0, 444.0, 48.0);

        const speedMph = Math.max(0, Math.round(sSpd * 0.621371));
        GaugeComponents.appendText(
            buf, typeface, ReusableClusterWidgets.convertDigitsToChiseledCodes(String(speedMph)),
            1224.0, 308.0, 92.0, [0.85, 0.87, 0.91, 0.98], "right", 6.0, -0.008, 0.0, [0, 0, 0, 0], 1.04);
        GaugeComponents.appendText(
            buf, typeface, "MPH", 1224.0, 390.0, 25.0, [0.34, 0.36, 0.40, 0.92], "right", 6.5, -0.025, 0.0, [0, 0, 0, 0], 1.16);

        const odoMiStr = ReusableClusterWidgets.convertDigitsToChiseledCodes((reading.odometerKm * 0.621371).toFixed(1));
        const miW      = GaugeComponents.measureTextWidth(typeface, "mi", 21.0, 0.8, 0.96);
        GaugeComponents.appendText(
            buf, typeface, odoMiStr, 1224.0 - miW - 4.0, 444.0, 28.0,
            [0.80, 0.83, 0.87, 0.96], "right", 2.4, -0.008, 0.0, [0, 0, 0, 0], 1.04);
        GaugeComponents.appendText(
            buf, typeface, "mi", 1224.0, 447.0, 21.0,
            [0.74, 0.77, 0.82, 0.94], "right", 0.8, -0.008, 0.0, [0, 0, 0, 0], 1.04);
    }

    encodeLuxuryFiligreeMedallion(buf, typeface, reading, sRpm, sSpd)
    {
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 240.0, widthPx: 1280.0, heightPx: 480.0,
            cornerRadiusPx: 18.0, gradientMode: 1.0,
            primaryColor: [0.042, 0.038, 0.046, 1.0], secondaryColor: [0.014, 0.013, 0.016, 1.0],
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 460.0, centerY: 48.0, widthPx: 580.0, heightPx: 380.0,
            cornerRadiusPx: 190.0, gradientMode: 3.0,
            primaryColor: [0.18, 0.14, 0.09, 0.38], secondaryColor: [0.02, 0.02, 0.02, 0.0],
        });

        ReusableClusterWidgets.appendHorologicalMedallion(buf, typeface, {
            centerX: 640.0,
            centerY: 264.0,
            innerRadiusPx: 110.0,
            outerRadiusPx: 216.0,
            smoothedRpm: sRpm,
            smoothedSpeedKph: sSpd,
            activeGear: reading.activeGear ?? 0,
        });
    }

    encodeCobaltDualDialShowcase(buf, typeface, reading, sRpm, sSpd)
    {
        const leftCx       = 258.0;
        const rightCx      = 1022.0;
        const dialCy       = 246.0;
        const startRad     = 140.0 * kDegToRad;
        const fullSweep    = 260.0 * kDegToRad;
        const cyanElectric = [0.16, 0.88, 1.00, 1.0];
        const crimsonNeon  = [0.90, 0.15, 0.30, 1.0];

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 240.0, widthPx: 1280.0, heightPx: 480.0,
            cornerRadiusPx: 16.0, primaryColor: [0.024, 0.034, 0.050, 1.0], secondaryColor: [0.024, 0.034, 0.050, 1.0],
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 240.0, widthPx: 1256.0, heightPx: 460.0,
            cornerRadiusPx: 68.0, borderThicknessPx: 2.0, chamferCorners: true, gradientMode: 1.0,
            primaryColor: [0.042, 0.068, 0.102, 0.98], secondaryColor: [0.11, 0.17, 0.25, 0.90],
        });

        ReusableClusterWidgets.appendDirectionalHeaderStrip(buf, typeface, {
            centerX: 640.0,
            centerY: 28.0,
            leftTurnLit: (reading.leftSignalActive !== undefined) ? Boolean(reading.leftSignalActive || true) : true,
            rightTurnLit: Boolean(reading.rightSignalActive),
            statusHeadline: "2018.01.31    12:36       16^C",
        });

        const speedFrac = Math.max(0.0, Math.min(1.0, sSpd / 180.0));
        ReusableClusterWidgets.appendNeonRadarDial(buf, {
            centerX: leftCx,
            centerY: dialCy,
            normalizedSweep01: speedFrac,
            enableRedlineSector: false,
        });

        for (let idx = 0; idx <= 9; idx++)
        {
            const speedMark = idx * 20;
            const ang       = startRad + fullSweep * (idx / 9.0);
            const lit       = speedMark <= sSpd + 1.5;
            GaugeComponents.appendText(
                buf, typeface, String(speedMark),
                leftCx + Math.cos(ang) * 126.0, dialCy + Math.sin(ang) * 126.0, 15.5,
                lit ? [0.96, 0.99, 1.0, 1.0] : [0.27, 0.34, 0.43, 0.90],
                "center", 0.4, lit ? 0.02 : 0.0, 0.0, [0, 0, 0, 0], 0.88);
        }

        GaugeComponents.appendText(
            buf, typeface, String(Math.max(0, Math.round(sSpd))), leftCx, dialCy - 10.0, 38.0,
            [0.99, 1.0, 1.0, 1.0], "center", 1.0, 0.035, 0.0, [0, 0, 0, 0], 0.90);
        GaugeComponents.appendText(
            buf, typeface, "Km/h", leftCx, dialCy + 23.0, 14.5,
            [0.82, 0.90, 0.97, 0.94], "center", 0.8, 0.0, 0.0, [0, 0, 0, 0], 0.90);

        const odoKm = Math.max(0, Math.round(reading.odometerKm || 15874));
        GaugeComponents.appendText(
            buf, typeface, `${odoKm} Km`, leftCx, dialCy + 137.0, 13.5,
            cyanElectric, "center", 0.6, 0.01, 0.0, [0, 0, 0, 0], 0.88);
        GaugeComponents.appendOrientedBar(buf, leftCx - 48.0, dialCy + 153.0, leftCx + 48.0, dialCy + 153.0, 1.6, [0.12, 0.68, 0.96, 0.82], 0.6, 4.0);

        ReusableClusterWidgets.appendCurvedSegmentArc(buf, {
            centerX: leftCx,
            centerY: dialCy,
            innerRadiusPx: 189.0,
            outerRadiusPx: 196.0,
            originAngleDeg: 126.0,
            stepAngleDeg: 8.2,
            segmentSweepDeg: 6.4,
            segmentCount: 4,
            normalizedFill01: reading.fuelLevel01,
            activeTint: [0.24, 0.86, 0.74, 0.98],
        });
        ReusableClusterWidgets.appendFuelDispenserIcon(buf, 198.0, 438.0, 0.72, [0.22, 0.78, 0.92, 0.95], [0.04, 0.07, 0.10, 1.0], false);

        const rpmThousands = Math.max(0.0, Math.min(9.0, sRpm / 1000.0));
        ReusableClusterWidgets.appendNeonRadarDial(buf, {
            centerX: rightCx,
            centerY: dialCy,
            normalizedSweep01: rpmThousands / 9.0,
            enableRedlineSector: true,
        });

        for (let idx = 0; idx <= 9; idx++)
        {
            const ang = startRad + fullSweep * (idx / 9.0);
            const red = idx >= 7;
            const lit = idx <= rpmThousands + 0.08;
            const col = red ? crimsonNeon : (lit ? [0.96, 0.99, 1.0, 1.0] : [0.27, 0.34, 0.43, 0.90]);
            GaugeComponents.appendText(
                buf, typeface, String(idx),
                rightCx + Math.cos(ang) * 126.0, dialCy + Math.sin(ang) * 126.0, 16.0,
                col, "center", 0.0, (lit || red) ? 0.02 : 0.0, 0.0, [0, 0, 0, 0], 0.90);
        }

        GaugeComponents.appendText(
            buf, typeface, rpmThousands.toFixed(1), rightCx, dialCy - 10.0, 38.0,
            [0.99, 1.0, 1.0, 1.0], "center", 1.0, 0.035, 0.0, [0, 0, 0, 0], 0.90);
        GaugeComponents.appendText(
            buf, typeface, "x 1000rmp", rightCx, dialCy + 23.0, 13.5,
            [0.82, 0.90, 0.97, 0.94], "center", 0.6, 0.0, 0.0, [0, 0, 0, 0], 0.88);

        ReusableClusterWidgets.appendCurvedGearArc(buf, typeface, rightCx, dialCy, reading.activeGear);

        ReusableClusterWidgets.appendCurvedSegmentArc(buf, {
            centerX: rightCx,
            centerY: dialCy,
            innerRadiusPx: 189.0,
            outerRadiusPx: 196.0,
            originAngleDeg: 54.0 - 8.2,
            stepAngleDeg: -8.2,
            segmentSweepDeg: 6.4,
            segmentCount: 4,
            normalizedFill01: ((reading.coolantCelsius || 90.0) - 40.0) / 80.0,
            activeTint: [0.22, 0.82, 0.66, 0.98],
        });
        ReusableClusterWidgets.appendCoolantThermometerIcon(buf, 1082.0, 438.0, 0.72, [0.22, 0.78, 0.92, 0.95]);

        ReusableClusterWidgets.appendIsoTelltaleStrip(buf, typeface, 416.0, 444.0, 64.0);
    }

    encodeGrandTourerQuadWing(buf, typeface, reading, sRpm, sSpd)
    {
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 240.0, widthPx: 1280.0, heightPx: 480.0,
            cornerRadiusPx: 18.0,
            primaryColor: [0.0, 0.0, 0.0, 1.0],
            secondaryColor: [0.0, 0.0, 0.0, 1.0],
        });

        const iconWhite = [0.90, 0.92, 0.96, 0.94];
        const coolantC  = reading.coolantCelsius ?? reading.coolantTempCelsius ?? 90.0;
        const coolantF  = coolantC * 1.8 + 32.0;
        const fuel01    = Math.max(0.0, Math.min(1.0, reading.fuelLevel01 ?? reading.fuelFraction01 ?? 0.72));

        // 1. Top-Left Wing: Coolant Temperature (100 .. 160 .. 210 .. 265°F)
        ReusableClusterWidgets.appendConcentricWingGauge(buf, typeface, {
            centerX: 640.0, centerY: 240.0, innerRadiusPx: 342.0, outerRadiusPx: 351.5,
            bottomAngleDeg: 189.5, sweepAngleDeg: 27.5,
            fillFraction01: (coolantF - 100.0) / 165.0,
            leftSideWing: true, highWarningZoneEnabled: true,
            scaleMarks: [
                { fraction01: 0.00, labelText: "100"   },
                { fraction01: 0.36, labelText: "160"   },
                { fraction01: 0.67, labelText: "210"   },
                { fraction01: 1.00, labelText: "265^F" },
            ],
        });
        ReusableClusterWidgets.appendCoolantThermometerIcon(buf, 384.0, 134.0, 0.78, iconWhite);

        // 2. Bottom-Left Wing: Fuel Level (E .. 1/1)
        ReusableClusterWidgets.appendConcentricWingGauge(buf, typeface, {
            centerX: 640.0, centerY: 240.0, innerRadiusPx: 342.0, outerRadiusPx: 351.5,
            bottomAngleDeg: 143.0, sweepAngleDeg: 27.5,
            fillFraction01: fuel01,
            leftSideWing: true, lowWarningActive: fuel01 < 0.14,
            scaleMarks: [
                { fraction01: 0.00, labelText: "E"   },
                { fraction01: 1.00, labelText: "1/1" },
            ],
        });
        ReusableClusterWidgets.appendFuelDispenserIcon(buf, 388.0, 346.0, 0.88, iconWhite, [0.0, 0.0, 0.0, 1.0], true);

        // 3. Top-Right Wing: Engine Oil Temperature (100 .. 210 .. 320°F)
        const warmFactor = Math.max(0.0, Math.min(1.0, (coolantC - 40.0) / 50.0));
        const rpmNorm    = Math.max(0.0, Math.min(1.0, sRpm / 10000.0));
        const oilTempF   = 100.0 + warmFactor * 108.0 + rpmNorm * 34.0;

        ReusableClusterWidgets.appendConcentricWingGauge(buf, typeface, {
            centerX: 640.0, centerY: 240.0, innerRadiusPx: 342.0, outerRadiusPx: 351.5,
            bottomAngleDeg: 350.5, sweepAngleDeg: -27.5,
            fillFraction01: (oilTempF - 100.0) / 220.0,
            leftSideWing: false, highWarningZoneEnabled: true,
            scaleMarks: [
                { fraction01: 0.00, labelText: "100"   },
                { fraction01: 0.50, labelText: "210"   },
                { fraction01: 0.75, labelText: ""      },
                { fraction01: 1.00, labelText: "320^F" },
            ],
        });
        ReusableClusterWidgets.appendOilTemperatureIcon(buf, 892.0, 136.0, 40.0, iconWhite);

        // 4. Bottom-Right Wing: Engine Oil Pressure (x100kPa  0 .. 4 .. 8)
        const oilPressUnits = warmFactor * 4.15 + rpmNorm * 3.10 + Math.max(0.0, reading.turboBoostBar || 0.0) * 0.45;
        ReusableClusterWidgets.appendConcentricWingGauge(buf, typeface, {
            centerX: 640.0, centerY: 240.0, innerRadiusPx: 342.0, outerRadiusPx: 351.5,
            bottomAngleDeg: 37.0, sweepAngleDeg: -27.5,
            fillFraction01: oilPressUnits / 8.0,
            leftSideWing: false,
            scaleMarks: [
                { fraction01: 0.00, labelText: "x100kPa  0" },
                { fraction01: 0.25, labelText: ""           },
                { fraction01: 0.50, labelText: "4"          },
                { fraction01: 0.75, labelText: ""           },
                { fraction01: 1.00, labelText: "8"          },
            ],
        });
        GaugeComponents.appendComplicationGlyph(
            buf, 28, 892.0, 346.0, 42.0, 42.0, iconWhite, iconWhite, 0.0, 0.15, 5, 0.0);

        // 5. Symmetrical Mid-Line Ambient Temperature (70 °F) & Clock (10:10)
        GaugeComponents.appendText(
            buf, typeface, "70 ^F", 322.0, 240.0, 19.5,
            [0.94, 0.96, 0.99, 0.98], "center", 1.0, 0.01, 0.0, [0, 0, 0, 0], 0.90);
        GaugeComponents.appendText(
            buf, typeface, "10:10", 958.0, 240.0, 19.5,
            [0.94, 0.96, 0.99, 0.98], "center", 1.2, 0.01, 0.0, [0, 0, 0, 0], 0.90);

        // 6. Central Brushed-Titanium 0..10 x1000 RPM Tachometer
        ReusableClusterWidgets.appendBrushedCentralTachometer(buf, typeface, {
            centerX: 640.0,
            centerY: 240.0,
            smoothedRpm: sRpm,
            smoothedSpeedKph: sSpd,
            activeGear: reading.activeGear ?? 0,
            odometerKm: reading.odometerKm ?? 0.0,
        });
    }
}
