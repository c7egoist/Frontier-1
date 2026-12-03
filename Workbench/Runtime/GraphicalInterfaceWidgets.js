/*============================================================================================================================================
                                                GRAPHICALINTERFACEWIDGETS.JS
============================================================================================================================================*/
// 🧩 Domain-agnostic WebGL2 Material-style graphical interface widgets mirroring GraphicalInterfaceWidgets.{h,cpp}

import { GaugeComponents } from "./ModularGaugeComponents.js";

const kPi       = Math.PI;
const kDegToRad = Math.PI / 180.0;

export const ApplicationIconMotif = Object.freeze({
    RoutePin:           0,
    VehicleSliders:     1,
    PrismMarket:        2,
    EditorialLayers:    3,
    ArcadeGamepad:      4,
    HeadphoneAudio:     5,
    RadioDial:          6,
    ClimateBreeze:      7,
    FolderDirectory:    8,
    AppearanceSwatches: 9,
    CameraAperture:     10,
    ChronoGauge:        11,
    WeatherSunCloud:    12,
    VideoCinema:        13,
    ChargingBolt:       14,
    RadarShield:        15,
    AppDrawerDots:      16,
    MessengerBubble:    17,
    PaintPalette:       18,
    TyreDiagnostic:     19,
    SettingsGear:       20,
});

const kApplicationIconGradients = [
    [[0.12, 0.72, 0.56, 1.0], [0.08, 0.42, 0.68, 1.0]], // 0: RoutePin
    [[0.22, 0.34, 0.56, 1.0], [0.10, 0.16, 0.28, 1.0]], // 1: VehicleSliders
    [[0.98, 0.99, 1.00, 1.0], [0.88, 0.92, 0.97, 1.0]], // 2: PrismMarket
    [[0.98, 0.36, 0.44, 1.0], [0.76, 0.16, 0.34, 1.0]], // 3: EditorialLayers
    [[0.54, 0.28, 0.98, 1.0], [0.26, 0.14, 0.68, 1.0]], // 4: ArcadeGamepad
    [[0.24, 0.56, 1.00, 1.0], [0.14, 0.28, 0.84, 1.0]], // 5: HeadphoneAudio
    [[1.00, 0.52, 0.20, 1.0], [0.84, 0.24, 0.14, 1.0]], // 6: RadioDial
    [[0.16, 0.78, 0.96, 1.0], [0.08, 0.46, 0.78, 1.0]], // 7: ClimateBreeze
    [[1.00, 0.76, 0.22, 1.0], [0.88, 0.50, 0.10, 1.0]], // 8: FolderDirectory
    [[0.86, 0.30, 0.88, 1.0], [0.44, 0.18, 0.78, 1.0]], // 9: AppearanceSwatches
    [[0.24, 0.28, 0.36, 1.0], [0.10, 0.12, 0.18, 1.0]], // 10: CameraAperture
    [[0.96, 0.28, 0.26, 1.0], [0.64, 0.10, 0.18, 1.0]], // 11: ChronoGauge
    [[0.26, 0.68, 0.98, 1.0], [0.12, 0.40, 0.82, 1.0]], // 12: WeatherSunCloud
    [[0.88, 0.18, 0.42, 1.0], [0.42, 0.08, 0.28, 1.0]], // 13: VideoCinema
    [[0.16, 0.86, 0.54, 1.0], [0.06, 0.52, 0.34, 1.0]], // 14: ChargingBolt
    [[0.18, 0.64, 0.92, 1.0], [0.08, 0.30, 0.62, 1.0]], // 15: RadarShield
    [[0.20, 0.25, 0.36, 0.96], [0.12, 0.15, 0.24, 0.98]], // 16: AppDrawerDots
    [[0.04, 0.64, 1.00, 1.0], [0.00, 0.42, 0.98, 1.0]], // 17: MessengerBubble
    [[0.96, 0.40, 0.20, 1.0], [0.76, 0.14, 0.42, 1.0]], // 18: PaintPalette
    [[0.20, 0.74, 0.54, 1.0], [0.08, 0.34, 0.32, 1.0]], // 19: TyreDiagnostic
    [[0.30, 0.36, 0.46, 1.0], [0.14, 0.17, 0.24, 1.0]], // 20: SettingsGear
];

function appendFilledDisc(buf, cx, cy, radiusPx, tint)
{
    GaugeComponents.appendRoundedPanel(buf, {
        centerX: cx, centerY: cy,
        widthPx: radiusPx * 2.0, heightPx: radiusPx * 2.0,
        cornerRadiusPx: radiusPx,
        primaryColor: tint, secondaryColor: tint,
    });
}

function appendTaperedRay(buf, x0, y0, x1, y1, rootHalfWidthPx, tipHalfWidthPx, tint)
{
    const dx  = x1 - x0;
    const dy  = y1 - y0;
    const len = Math.hypot(dx, dy);
    if (len < 0.5) return;
    GaugeComponents.appendTaperedNeedle(buf, {
        centerX: x0, centerY: y0,
        angleRad: Math.atan2(dy, dx),
        innerStartRadiusPx: 0.0,
        tipRadiusPx: len,
        rootHalfWidthPx,
        tipHalfWidthPx,
        bossRadiusPx: 0.0,
        trailSweepRad: 0.0,
        needleColor: tint,
        trailColor: tint,
    });
}

function appendCheckmarkSymbol(buf, cx, cy, scalePx, tint)
{
    GaugeComponents.appendOrientedBar(
        buf, cx - 4.2 * scalePx, cy + 0.3 * scalePx, cx - 1.2 * scalePx, cy + 3.4 * scalePx,
        1.9 * scalePx, tint, 0.8);
    GaugeComponents.appendOrientedBar(
        buf, cx - 1.2 * scalePx, cy + 3.4 * scalePx, cx + 4.8 * scalePx, cy - 3.2 * scalePx,
        1.9 * scalePx, tint, 0.8);
}

export const GraphicalInterfaceWidgets = {

    queryAmbientAccentTint(swatchIndex = 0)
    {
        const swatches = [
            [0.95, 0.35, 0.16, 1.0], // 0: Obsidian Ember (Warm Vermilion Studio Accent)
            [0.40, 0.80, 1.00, 1.0], // 1: Ice Cyan
            [0.98, 0.80, 0.40, 1.0], // 2: Champagne Gold
            [0.30, 0.90, 0.68, 1.0], // 3: Emerald Mint
            [0.74, 0.52, 1.00, 1.0], // 4: Ultraviolet
        ];
        return swatches[(swatchIndex >>> 0) % swatches.length];
    },

    registerInteractiveZone(hitRegions, command, cx, cy, widthPx, heightPx)
    {
        if (!hitRegions || !command) return;
        hitRegions.push({
            minX: cx - 0.5 * widthPx,
            minY: cy - 0.5 * heightPx,
            maxX: cx + 0.5 * widthPx,
            maxY: cy + 0.5 * heightPx,
            command,
        });
    },

    appendAuroraSilkWallpaper(buf, originX, originY, widthPx, heightPx, accentTint = [0.95, 0.35, 0.16, 1.0], wallpaperIndex = 0)
    {
        const palettes = [
            { bg0: [0.088, 0.092, 0.106, 1.0], bg1: [0.044, 0.046, 0.056, 1.0], glow0: [0.145, 0.152, 0.172, 0.52], glow1: [accentTint[0] * 0.32, accentTint[1] * 0.20, accentTint[2] * 0.22, 0.36] },
            { bg0: [0.055, 0.085, 0.145, 1.0], bg1: [0.025, 0.040, 0.075, 1.0], glow0: [0.10, 0.24, 0.46, 0.50], glow1: [0.18, 0.56, 0.88, 0.32] },
            { bg0: [0.135, 0.065, 0.085, 1.0], bg1: [0.052, 0.032, 0.052, 1.0], glow0: [0.34, 0.12, 0.16, 0.48], glow1: [0.92, 0.38, 0.18, 0.32] },
            { bg0: [0.048, 0.105, 0.095, 1.0], bg1: [0.024, 0.046, 0.048, 1.0], glow0: [0.09, 0.26, 0.22, 0.50], glow1: [0.22, 0.78, 0.58, 0.28] },
        ];
        const pal = palettes[(wallpaperIndex >>> 0) % palettes.length];
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: originX + 0.5 * widthPx, centerY: originY + 0.5 * heightPx,
            widthPx, heightPx, cornerRadiusPx: 20.0, gradientMode: 1.0,
            primaryColor: pal.bg0, secondaryColor: pal.bg1,
        });

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: originX + widthPx * 0.48, centerY: originY + heightPx * 0.44,
            widthPx: widthPx * 0.88, heightPx: heightPx * 0.88, cornerRadiusPx: heightPx * 0.44, gradientMode: 3.0,
            primaryColor: pal.glow0, secondaryColor: [0.035, 0.037, 0.045, 0.0],
        });

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: originX + widthPx * 0.72, centerY: originY + heightPx * 0.62,
            widthPx: widthPx * 0.66, heightPx: heightPx * 0.70, cornerRadiusPx: heightPx * 0.38, gradientMode: 3.0,
            primaryColor: pal.glow1, secondaryColor: [0.035, 0.037, 0.045, 0.0],
        });

        GaugeComponents.appendQuadraticBezier(
            buf,
            originX + 20.0, originY + heightPx * 0.74,
            originX + widthPx * 0.44, originY + heightPx * 0.22,
            originX + widthPx - 20.0, originY + heightPx * 0.48,
            18.0, [0.24, 0.26, 0.32, 0.14], [accentTint[0], accentTint[1], accentTint[2], 0.09]);
        GaugeComponents.appendQuadraticBezier(
            buf,
            originX + 60.0, originY + heightPx * 0.88,
            originX + widthPx * 0.56, originY + heightPx * 0.46,
            originX + widthPx - 30.0, originY + heightPx * 0.20,
            10.0, [accentTint[0], accentTint[1], accentTint[2], 0.14], [accentTint[0], accentTint[1], accentTint[2], 0.04]);
    },

    appendSurfaceContainer(buf, desc)
    {
        const cornerR = desc.cornerRadiusPx ?? 24.0;
        if (desc.elevatedShadow !== false)
        {
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: desc.centerX, centerY: desc.centerY + 4.0,
                widthPx: desc.widthPx + 4.0, heightPx: desc.heightPx + 4.0,
                cornerRadiusPx: cornerR + 2.0,
                primaryColor: [0.0, 0.0, 0.0, 0.28], secondaryColor: [0.0, 0.0, 0.0, 0.28],
            });
        }
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: desc.centerX, centerY: desc.centerY,
            widthPx: desc.widthPx, heightPx: desc.heightPx,
            cornerRadiusPx: cornerR,
            borderThicknessPx: desc.outlineThicknessPx ?? 0.0,
            gradientMode: 1.0,
            primaryColor: desc.primaryTint ?? [0.098, 0.118, 0.160, 0.96],
            secondaryColor: desc.secondaryTint ?? [0.078, 0.094, 0.132, 0.98],
        });
    },

    appendCommandCapsule(buf, hitRegions, typeface, command, desc)
    {
        this.registerInteractiveZone(hitRegions, command, desc.centerX, desc.centerY, desc.widthPx, desc.heightPx);
        const accent    = desc.accentTint ?? [0.42, 0.68, 0.98, 1.0];
        const hoverLift = desc.hoveredFocus ? 0.06 : 0.0;
        let fillTop, fillBot, textCol;

        if (desc.filledPrimary)
        {
            fillTop = [Math.min(1, accent[0] + hoverLift), Math.min(1, accent[1] + hoverLift), Math.min(1, accent[2] + hoverLift), 1.0];
            fillBot = [accent[0] * 0.86, accent[1] * 0.86, accent[2] * 0.86, 1.0];
            const luma = 0.299 * fillTop[0] + 0.587 * fillTop[1] + 0.114 * fillTop[2];
            textCol = luma > 0.56 ? [0.04, 0.09, 0.18, 1.0] : [0.98, 0.99, 1.00, 1.0];
        }
        else if (desc.selectedActive)
        {
            fillTop = [0.12 + accent[0] * 0.24 + hoverLift, 0.15 + accent[1] * 0.24 + hoverLift, 0.22 + accent[2] * 0.26 + hoverLift, 0.98];
            fillBot = fillTop;
            textCol = [Math.min(1, 0.55 + accent[0] * 0.45), Math.min(1, 0.62 + accent[1] * 0.38), Math.min(1, 0.72 + accent[2] * 0.32), 1.0];
        }
        else
        {
            fillTop = [0.145 + hoverLift, 0.172 + hoverLift, 0.232 + hoverLift, 0.96];
            fillBot = [0.125 + hoverLift, 0.150 + hoverLift, 0.205 + hoverLift, 0.96];
            textCol = [0.86, 0.90, 0.96, 0.96];
        }

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: desc.centerX, centerY: desc.centerY,
            widthPx: desc.widthPx, heightPx: desc.heightPx,
            cornerRadiusPx: 0.5 * desc.heightPx,
            borderThicknessPx: desc.hoveredFocus ? 1.2 : 0.0,
            gradientMode: 1.0, primaryColor: fillTop, secondaryColor: fillBot,
        });

        if (desc.labelText)
        {
            GaugeComponents.appendText(
                buf, typeface, desc.labelText, desc.centerX, desc.centerY,
                desc.textScalePx ?? 13.5, textCol, "center", 0.3);
        }
    },

    appendFilterChip(buf, hitRegions, typeface, command, cx, cy, widthPx, heightPx, labelText, selectedActive, hoveredFocus, accentTint = [0.42, 0.76, 1.0, 1.0])
    {
        this.registerInteractiveZone(hitRegions, command, cx, cy, widthPx, heightPx);
        const hoverAdd = hoveredFocus ? 0.05 : 0.0;
        const pri = selectedActive
            ? [0.14 + accentTint[0] * 0.24 + hoverAdd, 0.18 + accentTint[1] * 0.24 + hoverAdd, 0.26 + accentTint[2] * 0.26 + hoverAdd, 0.98]
            : [0.12 + hoverAdd, 0.14 + hoverAdd, 0.19 + hoverAdd, 0.92];
        const sec = selectedActive ? pri : [0.28, 0.33, 0.42, 0.70];

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy, widthPx, heightPx,
            cornerRadiusPx: 0.5 * heightPx, borderThicknessPx: selectedActive ? 0.0 : 1.1,
            primaryColor: pri, secondaryColor: sec,
        });

        const textTint = selectedActive
            ? [Math.min(1, 0.84 + accentTint[0] * 0.16), Math.min(1, 0.90 + accentTint[1] * 0.10), 1.0, 1.0]
            : [0.76, 0.81, 0.90, 0.94];

        if (selectedActive)
        {
            appendCheckmarkSymbol(buf, cx - 0.5 * widthPx + 17.0, cy, 0.86, textTint);
            GaugeComponents.appendText(buf, typeface, labelText, cx + 7.0, cy, 13.0, textTint, "center", 0.2);
        }
        else
        {
            GaugeComponents.appendText(buf, typeface, labelText, cx, cy, 13.0, textTint, "center", 0.2);
        }
    },

    appendToggleSwitch(buf, hitRegions, command, desc)
    {
        this.registerInteractiveZone(hitRegions, command, desc.centerX, desc.centerY, 60.0, 36.0);
        const activeTint = desc.activeTrackTint ?? [0.52, 0.75, 1.00, 1.0];
        const on = Boolean(desc.engagedActive);

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: desc.centerX, centerY: desc.centerY,
            widthPx: 52.0, heightPx: 28.0, cornerRadiusPx: 14.0,
            borderThicknessPx: on ? 0.0 : 1.8,
            primaryColor: on ? activeTint : [0.17, 0.20, 0.26, 1.0],
            secondaryColor: on ? activeTint : [0.48, 0.54, 0.65, 0.95],
        });

        const thumbOff = on ? 12.0 : -12.0;
        const thumbR   = on ? 10.5 : 8.0;
        if (desc.hoveredFocus)
        {
            appendFilledDisc(buf, desc.centerX + thumbOff, desc.centerY, 16.0, [activeTint[0], activeTint[1], activeTint[2], 0.18]);
        }
        appendFilledDisc(buf, desc.centerX + thumbOff, desc.centerY, thumbR, on ? [0.04, 0.12, 0.24, 1.0] : [0.64, 0.70, 0.80, 1.0]);
        if (on)
        {
            appendCheckmarkSymbol(buf, desc.centerX + thumbOff, desc.centerY, 0.72, activeTint);
        }
    },

    appendContinuousSlider(buf, desc)
    {
        const frac   = Math.max(0.0, Math.min(1.0, desc.normalizedFraction01 ?? 0.5));
        const leftX  = desc.centerX - 0.5 * desc.trackWidthPx;
        const rightX = desc.centerX + 0.5 * desc.trackWidthPx;
        const knobX  = leftX + desc.trackWidthPx * frac;
        const active = desc.activeTrackTint ?? [0.52, 0.75, 1.00, 1.0];

        GaugeComponents.appendOrientedBar(buf, leftX, desc.centerY, rightX, desc.centerY, 3.2, [0.20, 0.24, 0.32, 1.0], 3.2);
        if (frac > 0.01)
        {
            GaugeComponents.appendOrientedBar(buf, leftX, desc.centerY, knobX, desc.centerY, 4.2, active, 4.2);
        }
        if (desc.hoveredFocus)
        {
            appendFilledDisc(buf, knobX, desc.centerY, 15.0, [active[0], active[1], active[2], 0.22]);
        }
        appendFilledDisc(buf, knobX, desc.centerY, 9.5, active);
        appendFilledDisc(buf, knobX, desc.centerY, 4.0, [0.98, 0.99, 1.0, 1.0]);
    },

    appendSearchFieldCapsule(buf, hitRegions, typeface, command, cx, cy, widthPx, heightPx, placeholderText, hoveredFocus)
    {
        this.registerInteractiveZone(hitRegions, command, cx, cy, widthPx, heightPx);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy, widthPx, heightPx,
            cornerRadiusPx: 0.5 * heightPx, borderThicknessPx: hoveredFocus ? 1.2 : 0.0,
            primaryColor: hoveredFocus ? [0.18, 0.22, 0.30, 0.98] : [0.14, 0.17, 0.24, 0.96],
            secondaryColor: [0.42, 0.64, 0.96, 0.85],
        });

        const iconCx = cx - 0.5 * widthPx + 22.0;
        const iconCy = cy - 1.0;
        GaugeComponents.appendCircularArc(buf, {
            centerX: iconCx, centerY: iconCy, innerRadiusPx: 5.2, outerRadiusPx: 7.0,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
            startColor: [0.72, 0.78, 0.88, 0.95], endColor: [0.72, 0.78, 0.88, 0.95],
        });
        GaugeComponents.appendOrientedBar(buf, iconCx + 4.8, iconCy + 4.8, iconCx + 9.2, iconCy + 9.2, 1.7, [0.72, 0.78, 0.88, 0.95], 0.8);
        GaugeComponents.appendText(buf, typeface, placeholderText, cx - 0.5 * widthPx + 42.0, cy, 13.5, [0.66, 0.72, 0.82, 0.92], "left", 0.2);
    },

    appendDegreeTemperatureText(buf, typeface, tempCelsius, cx, cy, fontSizePx, textTint)
    {
        const txt = Number(tempCelsius).toFixed(1);
        const rightAnchorX = cx + fontSizePx * 0.95;
        GaugeComponents.appendText(buf, typeface, txt, rightAnchorX, cy, fontSizePx, textTint, "right", 0.2);
        GaugeComponents.appendCircularArc(buf, {
            centerX: rightAnchorX + fontSizePx * 0.28,
            centerY: cy - fontSizePx * 0.26,
            innerRadiusPx: Math.max(1.2, fontSizePx * 0.09),
            outerRadiusPx: Math.max(2.3, fontSizePx * 0.165),
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
            startColor: textTint, endColor: textTint,
        });
    },

    appendRatingStarGraphic(buf, cx, cy, outerRadiusPx, starTint)
    {
        appendFilledDisc(buf, cx, cy, outerRadiusPx * 0.42, starTint);
        for (let sp = 0; sp < 5; sp++)
        {
            const ang = (-90.0 + sp * 72.0) * kDegToRad;
            appendTaperedRay(
                buf, cx, cy, cx + Math.cos(ang) * outerRadiusPx, cy + Math.sin(ang) * outerRadiusPx,
                outerRadiusPx * 0.36, 0.4, starTint);
        }
    },

    appendTopStatusHeaderBar(buf, typeface, desc)
    {
        const barH     = 34.0;
        const midY     = (desc.originY ?? 0.0) + 0.5 * barH;
        const widthPx  = desc.widthPx ?? 1280.0;
        const originX  = desc.originX ?? 0.0;
        const iconTint = [0.88, 0.92, 0.98, 0.95];

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: originX + 0.5 * widthPx, centerY: midY,
            widthPx, heightPx: barH, cornerRadiusPx: 0.0,
            primaryColor: [0.035, 0.045, 0.070, 0.72], secondaryColor: [0.035, 0.045, 0.070, 0.72],
        });

        GaugeComponents.appendText(buf, typeface, desc.clockText ?? "10:24", originX + 24.0, midY, 14.0, iconTint, "left", 0.3);
        GaugeComponents.appendText(buf, typeface, desc.dateText ?? "Mon, Nov 30", originX + 88.0, midY, 12.5, [0.66, 0.73, 0.84, 0.90], "left", 0.2);

        if (desc.centerStatusText)
        {
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: originX + 0.5 * widthPx, centerY: midY,
                widthPx: 196.0, heightPx: 22.0, cornerRadiusPx: 11.0,
                primaryColor: [0.11, 0.14, 0.20, 0.82], secondaryColor: [0.11, 0.14, 0.20, 0.82],
            });
            GaugeComponents.appendText(
                buf, typeface, desc.centerStatusText,
                originX + 0.5 * widthPx, midY, 11.5, [0.78, 0.86, 0.98, 0.94], "center", 0.2);
        }

        const rightEdge = originX + widthPx - 22.0;
        const batPct    = Math.min(100, Math.max(0, Math.round(desc.batteryPercent ?? 84)));
        GaugeComponents.appendText(buf, typeface, `${batPct}%`, rightEdge - 34.0, midY, 12.5, iconTint, "right", 0.2);

        const batCx = rightEdge - 14.0;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: batCx, centerY: midY, widthPx: 23.0, heightPx: 12.0, cornerRadiusPx: 3.2, borderThicknessPx: 1.3,
            primaryColor: [0.10, 0.14, 0.20, 0.9], secondaryColor: iconTint,
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: batCx + 12.8, centerY: midY, widthPx: 2.4, heightPx: 5.5, cornerRadiusPx: 1.0,
            primaryColor: iconTint, secondaryColor: iconTint,
        });
        const fillW = 18.0 * Math.max(0.08, batPct / 100.0);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: batCx - 9.0 + 0.5 * fillW, centerY: midY, widthPx: fillW, heightPx: 7.6, cornerRadiusPx: 1.8,
            primaryColor: [0.42, 0.92, 0.66, 1.0], secondaryColor: [0.42, 0.92, 0.66, 1.0],
        });

        if (desc.wirelessConnected !== false)
        {
            const wifiCx = rightEdge - 86.0;
            const wifiCy = midY + 5.0;
            appendFilledDisc(buf, wifiCx, wifiCy, 1.8, iconTint);
            for (let r = 1; r <= 2; r++)
            {
                GaugeComponents.appendCircularArc(buf, {
                    centerX: wifiCx, centerY: wifiCy,
                    innerRadiusPx: r * 4.2, outerRadiusPx: r * 4.2 + 1.6,
                    startAngleRad: -132.0 * kDegToRad, sweepAngleRad: 84.0 * kDegToRad,
                    startColor: iconTint, endColor: iconTint,
                });
            }
        }

        const cellBaseX = rightEdge - 122.0;
        const bars = desc.cellularBars ?? 4;
        for (let b = 0; b < 4; b++)
        {
            const bh = 4.0 + b * 2.6;
            const bx = cellBaseX + b * 4.5;
            GaugeComponents.appendOrientedBar(
                buf, bx, midY + 5.5, bx, midY + 5.5 - bh,
                1.4, b < bars ? iconTint : [0.36, 0.42, 0.52, 0.75], 0.8);
        }
        GaugeComponents.appendText(buf, typeface, "5G", cellBaseX - 8.0, midY, 11.5, [0.72, 0.82, 0.96, 0.92], "right", 0.1);
    },

    appendBottomNavigationDockBar(buf, hitRegions, typeface, desc, cmds)
    {
        const originX = desc.originX ?? 0.0;
        const originY = desc.originY ?? 664.0;
        const widthPx = desc.widthPx ?? 1280.0;
        const heightPx = desc.heightPx ?? 56.0;
        const midY = originY + 0.5 * heightPx;
        const accent = desc.accentTint ?? [0.52, 0.75, 1.00, 1.0];

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: originX + 0.5 * widthPx, centerY: midY, widthPx, heightPx, cornerRadiusPx: 0.0, gradientMode: 1.0,
            primaryColor: [0.048, 0.060, 0.088, 0.94], secondaryColor: [0.036, 0.044, 0.066, 0.98],
        });
        GaugeComponents.appendOrientedBar(buf, originX, originY + 0.5, originX + widthPx, originY + 0.5, 0.7, [0.30, 0.38, 0.52, 0.25], 0.0);

        // Left Driver Climate Capsule
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: originX + 136.0, centerY: midY, widthPx: 196.0, heightPx: 38.0, cornerRadiusPx: 19.0,
            primaryColor: [0.10, 0.13, 0.19, 0.95], secondaryColor: [0.10, 0.13, 0.19, 0.95],
        });
        this.registerInteractiveZone(hitRegions, cmds.DriverTempDown, originX + 64.0, midY, 46.0, 38.0);
        this.registerInteractiveZone(hitRegions, cmds.DriverTempUp, originX + 208.0, midY, 46.0, 38.0);
        if (desc.driverDownHovered) appendFilledDisc(buf, originX + 64.0, midY, 15.0, [0.22, 0.32, 0.48, 0.85]);
        if (desc.driverUpHovered) appendFilledDisc(buf, originX + 208.0, midY, 15.0, [0.22, 0.32, 0.48, 0.85]);
        GaugeComponents.appendText(buf, typeface, "-", originX + 64.0, midY, 18.0, [0.56, 0.80, 1.00, 0.96], "center");
        this.appendDegreeTemperatureText(buf, typeface, desc.driverTempCelsius ?? 20.5, originX + 136.0, midY, 15.5, [0.95, 0.97, 1.0, 1.0]);
        GaugeComponents.appendText(buf, typeface, "+", originX + 208.0, midY, 17.0, [1.00, 0.58, 0.46, 0.96], "center");

        // Center Android 3-Button System Navigation (Back ◁, Home ○, Recents ▢)
        const cx       = originX + 0.5 * widthPx;
        const backX    = cx - 108.0;
        const homeX    = cx;
        const recentsX = cx + 108.0;

        this.registerInteractiveZone(hitRegions, cmds.AndroidNavigateBack, backX, midY, 84.0, 44.0);
        this.registerInteractiveZone(hitRegions, cmds.OpenAppLauncherGrid, homeX, midY, 84.0, 44.0);
        this.registerInteractiveZone(hitRegions, cmds.OpenRecentAppsOverview, recentsX, midY, 84.0, 44.0);

        const navHighlight = (bx, active, hovered) => {
            if (!active && !hovered) return;
            const col = active
                ? [accent[0] * 0.24 + 0.10, accent[1] * 0.24 + 0.13, accent[2] * 0.28 + 0.20, 0.95]
                : [0.16, 0.20, 0.28, 0.85];
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: bx, centerY: midY, widthPx: 68.0, heightPx: 36.0, cornerRadiusPx: 18.0,
                primaryColor: col, secondaryColor: col,
            });
        };
        navHighlight(backX, false, desc.backHovered);
        navHighlight(homeX, desc.homeActive, desc.homeHovered);
        navHighlight(recentsX, desc.recentsActive, desc.recentsHovered);

        const navIconCol = [0.90, 0.94, 1.00, 0.96];
        GaugeComponents.appendOrientedBar(buf, backX - 6.5, midY, backX + 5.5, midY - 7.5, 1.7, navIconCol, 0.9);
        GaugeComponents.appendOrientedBar(buf, backX - 6.5, midY, backX + 5.5, midY + 7.5, 1.7, navIconCol, 0.9);
        GaugeComponents.appendOrientedBar(buf, backX + 5.5, midY - 7.5, backX + 5.5, midY + 7.5, 1.7, navIconCol, 0.9);

        const homeCol = desc.homeActive ? accent : navIconCol;
        GaugeComponents.appendCircularArc(buf, {
            centerX: homeX, centerY: midY, innerRadiusPx: 7.8, outerRadiusPx: 9.8,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
            startColor: homeCol, endColor: homeCol,
        });
        appendFilledDisc(buf, homeX, midY, 4.6, homeCol);

        const recCol = desc.recentsActive ? accent : navIconCol;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: recentsX, centerY: midY, widthPx: 16.5, heightPx: 16.5, cornerRadiusPx: 4.2, borderThicknessPx: 2.0,
            primaryColor: [0.06, 0.08, 0.12, 0.0], secondaryColor: recCol,
        });

        // Right Fan + Passenger Climate Capsule
        this.appendCommandCapsule(buf, hitRegions, typeface, cmds.FanSpeedStep, {
            centerX: originX + widthPx - 294.0, centerY: midY, widthPx: 84.0, heightPx: 36.0,
            labelText: `Fan ${desc.cabinFanLevel ?? 3}`, hoveredFocus: desc.fanHovered, accentTint: accent, textScalePx: 12.5,
        });

        const rightClimCx = originX + widthPx - 136.0;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: rightClimCx, centerY: midY, widthPx: 196.0, heightPx: 38.0, cornerRadiusPx: 19.0,
            primaryColor: [0.10, 0.13, 0.19, 0.95], secondaryColor: [0.10, 0.13, 0.19, 0.95],
        });
        this.registerInteractiveZone(hitRegions, cmds.PassengerTempDown, rightClimCx - 72.0, midY, 46.0, 38.0);
        this.registerInteractiveZone(hitRegions, cmds.PassengerTempUp, rightClimCx + 72.0, midY, 46.0, 38.0);
        if (desc.passengerDownHovered) appendFilledDisc(buf, rightClimCx - 72.0, midY, 15.0, [0.22, 0.32, 0.48, 0.85]);
        if (desc.passengerUpHovered) appendFilledDisc(buf, rightClimCx + 72.0, midY, 15.0, [0.22, 0.32, 0.48, 0.85]);
        GaugeComponents.appendText(buf, typeface, "-", rightClimCx - 72.0, midY, 18.0, [0.56, 0.80, 1.00, 0.96], "center");
        this.appendDegreeTemperatureText(buf, typeface, desc.passengerTempCelsius ?? 21.5, rightClimCx, midY, 15.5, [0.95, 0.97, 1.0, 1.0]);
        GaugeComponents.appendText(buf, typeface, "+", rightClimCx + 72.0, midY, 17.0, [1.00, 0.58, 0.46, 0.96], "center");
    },

    appendApplicationTopBar(buf, hitRegions, typeface, originX, originY, widthPx, titleText, subtitleText, backHovered, backCmd, accentTint)
    {
        const midY   = originY + 24.0;
        const backCx = originX + 26.0;
        this.registerInteractiveZone(hitRegions, backCmd, backCx, midY, 44.0, 40.0);
        appendFilledDisc(buf, backCx, midY, 19.0, backHovered ? [0.20, 0.26, 0.38, 0.98] : [0.13, 0.16, 0.22, 0.94]);
        GaugeComponents.appendChevronSignal(buf, backCx + 2.0, midY, 6.5, 2.2, 4.5, kPi, 0.0, [0.92, 0.95, 1.0, 1.0]);
        GaugeComponents.appendText(buf, typeface, titleText, originX + 58.0, midY, 20.5, [0.96, 0.98, 1.0, 1.0], "left", 0.2);

        if (subtitleText)
        {
            const ac = accentTint ?? [0.52, 0.75, 1.0, 1.0];
            GaugeComponents.appendText(
                buf, typeface, subtitleText, originX + widthPx - 8.0, midY, 12.5,
                [ac[0] * 0.65 + 0.35, ac[1] * 0.65 + 0.35, ac[2] * 0.65 + 0.35, 0.92], "right", 0.2);
        }
    },

    appendSquircleApplicationIcon(buf, hitRegions, typeface, command, desc)
    {
        const dimPx   = desc.dimensionPx ?? 76.0;
        const caption = desc.captionText ?? "";
        const hitH    = caption ? dimPx + 38.0 : dimPx + 8.0;
        const hitCy   = caption ? desc.centerY + 12.0 : desc.centerY;
        this.registerInteractiveZone(hitRegions, command, desc.centerX, hitCy, dimPx + 24.0, hitH);

        const dim = desc.hoveredFocus ? dimPx * 1.05 : dimPx;
        const s   = dim / 76.0;
        const cx  = desc.centerX;
        const cy  = desc.centerY;

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy + 4.5 * s, widthPx: dim + 2.0, heightPx: dim + 2.0, cornerRadiusPx: dim * 0.285,
            primaryColor: [0, 0, 0, 0.34], secondaryColor: [0, 0, 0, 0.34],
        });

        const grad = kApplicationIconGradients[(desc.motif ?? 0) % kApplicationIconGradients.length];
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy, widthPx: dim, heightPx: dim, cornerRadiusPx: dim * 0.285,
            borderThicknessPx: desc.hoveredFocus ? 1.8 : 0.0, gradientMode: 1.0,
            primaryColor: grad[0], secondaryColor: grad[1],
        });

        const pureWhite = [0.98, 0.99, 1.00, 1.0];
        const softWhite = [0.92, 0.95, 1.00, 0.82];

        switch (desc.motif)
        {
            case ApplicationIconMotif.RoutePin:
                GaugeComponents.appendOrientedBar(buf, cx - 18.0 * s, cy + 14.0 * s, cx + 16.0 * s, cy - 14.0 * s, 4.2 * s, [0.98, 0.84, 0.24, 0.95], 1.2);
                appendFilledDisc(buf, cx + 2.0 * s, cy - 6.0 * s, 13.0 * s, [0.96, 0.26, 0.24, 1.0]);
                appendTaperedRay(buf, cx + 2.0 * s, cy - 2.0 * s, cx + 2.0 * s, cy + 18.0 * s, 11.0 * s, 1.2 * s, [0.96, 0.26, 0.24, 1.0]);
                appendFilledDisc(buf, cx + 2.0 * s, cy - 6.0 * s, 5.2 * s, pureWhite);
                break;

            case ApplicationIconMotif.VehicleSliders:
                for (let row = -1; row <= 1; row++)
                {
                    const ry = cy + row * 12.0 * s;
                    const kx = cx + (row === 0 ? 9.0 : -8.0) * s;
                    GaugeComponents.appendOrientedBar(buf, cx - 18.0 * s, ry, cx + 18.0 * s, ry, 2.2 * s, softWhite, 1.0);
                    appendFilledDisc(buf, kx, ry, 4.8 * s, [0.46, 0.84, 1.00, 1.0]);
                }
                break;

            case ApplicationIconMotif.PrismMarket:
                GaugeComponents.appendOrientedBar(buf, cx - 12.0 * s, cy - 17.0 * s, cx - 12.0 * s, cy + 17.0 * s, 4.5 * s, [0.16, 0.56, 0.98, 1.0], 1.5);
                GaugeComponents.appendOrientedBar(buf, cx - 12.0 * s, cy - 17.0 * s, cx + 17.0 * s, cy, 4.5 * s, [0.14, 0.78, 0.46, 1.0], 1.5);
                GaugeComponents.appendOrientedBar(buf, cx - 12.0 * s, cy + 17.0 * s, cx + 17.0 * s, cy, 4.5 * s, [0.98, 0.28, 0.30, 1.0], 1.5);
                appendFilledDisc(buf, cx + 11.0 * s, cy, 5.2 * s, [1.00, 0.78, 0.16, 1.0]);
                break;

            case ApplicationIconMotif.EditorialLayers:
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: cx, centerY: cy, widthPx: 38.0 * s, heightPx: 40.0 * s, cornerRadiusPx: 8.0 * s,
                    primaryColor: pureWhite, secondaryColor: pureWhite,
                });
                GaugeComponents.appendOrientedBar(buf, cx - 11.0 * s, cy - 10.0 * s, cx + 11.0 * s, cy - 10.0 * s, 3.0 * s, [0.92, 0.24, 0.36, 1.0], 1.0);
                GaugeComponents.appendOrientedBar(buf, cx - 11.0 * s, cy, cx + 11.0 * s, cy, 2.0 * s, [0.30, 0.36, 0.48, 0.9], 1.0);
                GaugeComponents.appendOrientedBar(buf, cx - 11.0 * s, cy + 9.0 * s, cx + 5.0 * s, cy + 9.0 * s, 2.0 * s, [0.30, 0.36, 0.48, 0.9], 1.0);
                break;

            case ApplicationIconMotif.ArcadeGamepad:
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: cx, centerY: cy + 2.0 * s, widthPx: 44.0 * s, heightPx: 26.0 * s, cornerRadiusPx: 12.0 * s,
                    primaryColor: pureWhite, secondaryColor: pureWhite,
                });
                GaugeComponents.appendOrientedBar(buf, cx - 15.0 * s, cy + 2.0 * s, cx - 7.0 * s, cy + 2.0 * s, 2.0 * s, [0.36, 0.18, 0.78, 1.0], 0.5);
                GaugeComponents.appendOrientedBar(buf, cx - 11.0 * s, cy - 2.0 * s, cx - 11.0 * s, cy + 6.0 * s, 2.0 * s, [0.36, 0.18, 0.78, 1.0], 0.5);
                appendFilledDisc(buf, cx + 9.0 * s, cy - 1.0 * s, 2.6 * s, [0.96, 0.28, 0.42, 1.0]);
                appendFilledDisc(buf, cx + 14.0 * s, cy + 4.0 * s, 2.6 * s, [0.18, 0.68, 0.98, 1.0]);
                break;

            case ApplicationIconMotif.HeadphoneAudio:
                GaugeComponents.appendCircularArc(buf, {
                    centerX: cx, centerY: cy + 2.0 * s, innerRadiusPx: 14.5 * s, outerRadiusPx: 18.5 * s,
                    startAngleRad: -180.0 * kDegToRad, sweepAngleRad: 180.0 * kDegToRad,
                    startColor: pureWhite, endColor: pureWhite,
                });
                for (const side of [-16.0, 16.0])
                {
                    GaugeComponents.appendRoundedPanel(buf, {
                        centerX: cx + side * s, centerY: cy + 8.0 * s, widthPx: 9.0 * s, heightPx: 16.0 * s, cornerRadiusPx: 4.5 * s,
                        primaryColor: pureWhite, secondaryColor: pureWhite,
                    });
                }
                break;

            case ApplicationIconMotif.RadioDial:
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: cx, centerY: cy + 5.0 * s, widthPx: 42.0 * s, heightPx: 28.0 * s, cornerRadiusPx: 7.0 * s,
                    primaryColor: pureWhite, secondaryColor: pureWhite,
                });
                GaugeComponents.appendOrientedBar(buf, cx - 12.0 * s, cy - 9.0 * s, cx + 12.0 * s, cy - 18.0 * s, 2.0 * s, pureWhite, 0.8);
                appendFilledDisc(buf, cx + 10.0 * s, cy + 5.0 * s, 6.5 * s, [0.90, 0.34, 0.16, 1.0]);
                GaugeComponents.appendOrientedBar(buf, cx - 14.0 * s, cy + 2.0 * s, cx - 2.0 * s, cy + 2.0 * s, 1.8 * s, [0.90, 0.34, 0.16, 1.0], 0.5);
                GaugeComponents.appendOrientedBar(buf, cx - 14.0 * s, cy + 8.0 * s, cx - 2.0 * s, cy + 8.0 * s, 1.8 * s, [0.90, 0.34, 0.16, 1.0], 0.5);
                break;

            case ApplicationIconMotif.ClimateBreeze:
                appendFilledDisc(buf, cx, cy, 5.5 * s, pureWhite);
                for (let b = 0; b < 4; b++)
                {
                    const ang = b * 90.0 * kDegToRad + 0.35;
                    appendTaperedRay(
                        buf, cx, cy, cx + Math.cos(ang) * 19.0 * s, cy + Math.sin(ang) * 19.0 * s,
                        5.5 * s, 2.0 * s, pureWhite);
                }
                break;

            case ApplicationIconMotif.FolderDirectory:
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: cx - 9.0 * s, centerY: cy - 11.0 * s, widthPx: 20.0 * s, heightPx: 10.0 * s, cornerRadiusPx: 4.0 * s,
                    primaryColor: softWhite, secondaryColor: softWhite,
                });
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: cx, centerY: cy + 3.0 * s, widthPx: 42.0 * s, heightPx: 28.0 * s, cornerRadiusPx: 6.5 * s,
                    primaryColor: pureWhite, secondaryColor: pureWhite,
                });
                break;

            case ApplicationIconMotif.AppearanceSwatches:
                appendFilledDisc(buf, cx - 8.0 * s, cy - 6.0 * s, 10.5 * s, [0.36, 0.86, 1.00, 0.95]);
                appendFilledDisc(buf, cx + 9.0 * s, cy - 4.0 * s, 10.5 * s, [1.00, 0.82, 0.28, 0.95]);
                appendFilledDisc(buf, cx, cy + 9.0 * s, 10.5 * s, pureWhite);
                break;

            case ApplicationIconMotif.CameraAperture:
                GaugeComponents.appendCircularArc(buf, {
                    centerX: cx, centerY: cy, innerRadiusPx: 14.0 * s, outerRadiusPx: 19.5 * s,
                    startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
                    startColor: softWhite, endColor: softWhite,
                });
                appendFilledDisc(buf, cx, cy, 9.5 * s, [0.26, 0.68, 1.00, 1.0]);
                appendFilledDisc(buf, cx - 3.5 * s, cy - 3.5 * s, 2.8 * s, pureWhite);
                break;

            case ApplicationIconMotif.ChronoGauge:
                GaugeComponents.appendCircularArc(buf, {
                    centerX: cx, centerY: cy + 3.0 * s, innerRadiusPx: 15.0 * s, outerRadiusPx: 19.5 * s,
                    startAngleRad: 140.0 * kDegToRad, sweepAngleRad: 260.0 * kDegToRad,
                    startColor: pureWhite, endColor: pureWhite,
                });
                appendTaperedRay(buf, cx, cy + 3.0 * s, cx + 12.0 * s, cy - 9.0 * s, 3.2 * s, 1.0 * s, [1.00, 0.86, 0.30, 1.0]);
                break;

            case ApplicationIconMotif.WeatherSunCloud:
                appendFilledDisc(buf, cx + 7.0 * s, cy - 7.0 * s, 9.5 * s, [1.00, 0.82, 0.22, 1.0]);
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: cx - 2.0 * s, centerY: cy + 6.0 * s, widthPx: 34.0 * s, heightPx: 16.0 * s, cornerRadiusPx: 8.0 * s,
                    primaryColor: pureWhite, secondaryColor: pureWhite,
                });
                appendFilledDisc(buf, cx - 6.0 * s, cy - 1.0 * s, 9.0 * s, pureWhite);
                break;

            case ApplicationIconMotif.VideoCinema:
                GaugeComponents.appendOrientedBar(buf, cx - 8.0 * s, cy - 12.0 * s, cx - 8.0 * s, cy + 12.0 * s, 3.2 * s, pureWhite, 1.0);
                GaugeComponents.appendOrientedBar(buf, cx - 8.0 * s, cy - 12.0 * s, cx + 12.0 * s, cy, 3.2 * s, pureWhite, 1.0);
                GaugeComponents.appendOrientedBar(buf, cx - 8.0 * s, cy + 12.0 * s, cx + 12.0 * s, cy, 3.2 * s, pureWhite, 1.0);
                break;

            case ApplicationIconMotif.ChargingBolt:
                GaugeComponents.appendOrientedBar(buf, cx + 4.0 * s, cy - 16.0 * s, cx - 7.0 * s, cy + 1.0 * s, 3.2 * s, pureWhite, 1.0);
                GaugeComponents.appendOrientedBar(buf, cx - 7.0 * s, cy + 1.0 * s, cx + 6.0 * s, cy + 1.0 * s, 2.8 * s, pureWhite, 1.0);
                GaugeComponents.appendOrientedBar(buf, cx + 6.0 * s, cy + 1.0 * s, cx - 4.0 * s, cy + 16.0 * s, 3.2 * s, pureWhite, 1.0);
                break;

            case ApplicationIconMotif.AppDrawerDots:
                for (let row = -1; row <= 1; row++)
                {
                    for (let col = -1; col <= 1; col++)
                    {
                        appendFilledDisc(buf, cx + col * 11.5 * s, cy + row * 11.5 * s, 3.4 * s, pureWhite);
                    }
                }
                break;

            case ApplicationIconMotif.MessengerBubble:
            {
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: cx, centerY: cy - 1.5 * s, widthPx: 38.0 * s, heightPx: 33.0 * s, cornerRadiusPx: 16.5 * s,
                    primaryColor: pureWhite, secondaryColor: pureWhite,
                });
                appendTaperedRay(buf, cx - 8.5 * s, cy + 10.0 * s, cx - 13.5 * s, cy + 19.5 * s, 5.5 * s, 1.0 * s, pureWhite);
                const bolt = [0.00, 0.48, 0.98, 1.0];
                GaugeComponents.appendOrientedBar(buf, cx - 10.5 * s, cy + 2.5 * s, cx - 1.5 * s, cy - 4.5 * s, 2.8 * s, bolt, 0.8);
                GaugeComponents.appendOrientedBar(buf, cx - 1.5 * s, cy - 4.5 * s, cx + 2.2 * s, cy + 1.5 * s, 2.6 * s, bolt, 0.8);
                GaugeComponents.appendOrientedBar(buf, cx + 2.2 * s, cy + 1.5 * s, cx + 10.8 * s, cy - 4.8 * s, 2.8 * s, bolt, 0.8);
                break;
            }

            case ApplicationIconMotif.RadarShield:
                for (let r = 1; r <= 3; r++)
                {
                    GaugeComponents.appendCircularArc(buf, {
                        centerX: cx, centerY: cy + 4.0 * s, innerRadiusPx: (r * 6.2 - 1.4) * s, outerRadiusPx: (r * 6.2 + 0.6) * s,
                        startAngleRad: -145.0 * kDegToRad, sweepAngleRad: 110.0 * kDegToRad,
                        startColor: pureWhite, endColor: pureWhite,
                    });
                }
                appendFilledDisc(buf, cx, cy + 10.0 * s, 5.0 * s, [0.40, 0.92, 1.00, 1.0]);
                break;

            case ApplicationIconMotif.PaintPalette:
                appendFilledDisc(buf, cx, cy, 19.0 * s, pureWhite);
                appendFilledDisc(buf, cx - 7.5 * s, cy - 6.0 * s, 4.2 * s, [0.95, 0.30, 0.16, 1.0]);
                appendFilledDisc(buf, cx + 5.5 * s, cy - 8.5 * s, 4.0 * s, [0.16, 0.62, 0.98, 1.0]);
                appendFilledDisc(buf, cx + 9.0 * s, cy + 2.5 * s, 4.0 * s, [0.18, 0.80, 0.46, 1.0]);
                appendFilledDisc(buf, cx - 3.0 * s, cy + 9.0 * s, 4.4 * s, [0.96, 0.78, 0.18, 1.0]);
                appendFilledDisc(buf, cx - 8.5 * s, cy + 2.5 * s, 3.0 * s, [0.16, 0.16, 0.22, 1.0]);
                break;

            case ApplicationIconMotif.TyreDiagnostic:
                GaugeComponents.appendCircularArc(buf, {
                    centerX: cx, centerY: cy, innerRadiusPx: 12.5 * s, outerRadiusPx: 19.0 * s,
                    startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
                    startColor: [0.12, 0.14, 0.18, 1.0], endColor: [0.12, 0.14, 0.18, 1.0],
                });
                GaugeComponents.appendCircularArc(buf, {
                    centerX: cx, centerY: cy, innerRadiusPx: 14.2 * s, outerRadiusPx: 17.5 * s,
                    startAngleRad: -45.0 * kDegToRad, sweepAngleRad: 220.0 * kDegToRad, roundCaps: true,
                    startColor: [0.34, 0.96, 0.68, 1.0], endColor: [1.00, 0.72, 0.22, 1.0],
                });
                for (let sp = 0; sp < 5; sp++)
                {
                    const ang = sp * 72.0 * kDegToRad;
                    GaugeComponents.appendOrientedBar(buf, cx, cy, cx + Math.cos(ang) * 11.5 * s, cy + Math.sin(ang) * 11.5 * s, 2.0 * s, pureWhite, 0.4);
                }
                appendFilledDisc(buf, cx, cy, 4.2 * s, pureWhite);
                break;

            case ApplicationIconMotif.SettingsGear:
                for (let t = 0; t < 8; t++)
                {
                    const ang = t * 45.0 * kDegToRad;
                    GaugeComponents.appendOrientedBar(
                        buf, cx + Math.cos(ang) * 10.0 * s, cy + Math.sin(ang) * 10.0 * s,
                        cx + Math.cos(ang) * 18.0 * s, cy + Math.sin(ang) * 18.0 * s,
                        4.2 * s, pureWhite, 0.6);
                }
                GaugeComponents.appendCircularArc(buf, {
                    centerX: cx, centerY: cy, innerRadiusPx: 7.5 * s, outerRadiusPx: 13.5 * s,
                    startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
                    startColor: pureWhite, endColor: pureWhite,
                });
                appendFilledDisc(buf, cx, cy, 5.2 * s, [0.22, 0.26, 0.34, 1.0]);
                break;

            default:
                GaugeComponents.appendCircularArc(buf, {
                    centerX: cx, centerY: cy, innerRadiusPx: 13.0 * s, outerRadiusPx: 17.5 * s,
                    startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
                    startColor: softWhite, endColor: softWhite,
                });
                appendCheckmarkSymbol(buf, cx, cy, 1.15 * s, pureWhite);
                break;
        }

        if (desc.notificationDot)
        {
            appendFilledDisc(buf, cx + 0.38 * dimPx, cy - 0.38 * dimPx, 6.0 * s, [0.98, 0.32, 0.36, 1.0]);
        }

        if (caption)
        {
            GaugeComponents.appendText(
                buf, typeface, caption, cx, cy + 0.5 * dimPx + 18.0,
                13.0, [0.92, 0.95, 1.00, 0.96], "center", 0.2);
        }
    },

    appendTopDownSportsCoupe(buf, cx, cy, w, l, bodyTint, headlampsLit, taillightsLit)
    {
        const sec = [bodyTint[0] * 0.52, bodyTint[1] * 0.52, bodyTint[2] * 0.58, 1.0];
        this.appendTopDownSportsCarGraphic(buf, cx, cy, w, l, bodyTint, sec, headlampsLit, taillightsLit);
    },

    appendTopDownSportsCarGraphic(buf, cx, cy, w, l, bodyPrimary, bodySecondary, headlampsLit, taillightsLit)
    {
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy + 4.0, widthPx: w * 1.12, heightPx: l * 1.04, cornerRadiusPx: w * 0.44,
            primaryColor: [0, 0, 0, 0.42], secondaryColor: [0, 0, 0, 0.42],
        });
        for (const side of [-0.49, 0.49])
        {
            for (const axle of [-0.29, 0.30])
            {
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: cx + side * w, centerY: cy + axle * l, widthPx: w * 0.16, heightPx: l * 0.20, cornerRadiusPx: w * 0.05,
                    primaryColor: [0.08, 0.09, 0.12, 1.0], secondaryColor: [0.08, 0.09, 0.12, 1.0],
                });
            }
        }
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy - l * 0.47, widthPx: w * 0.84, heightPx: l * 0.12, cornerRadiusPx: w * 0.24,
            primaryColor: [0.12, 0.14, 0.18, 1.0], secondaryColor: [0.12, 0.14, 0.18, 1.0],
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy + l * 0.14, widthPx: w * 0.98, heightPx: l * 0.68, cornerRadiusPx: w * 0.36, gradientMode: 1.0,
            primaryColor: bodyPrimary, secondaryColor: bodySecondary,
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy - l * 0.16, widthPx: w * 0.90, heightPx: l * 0.66, cornerRadiusPx: w * 0.38, gradientMode: 1.0,
            primaryColor: bodyPrimary, secondaryColor: bodySecondary,
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy + l * 0.03, widthPx: w * 0.66, heightPx: l * 0.48, cornerRadiusPx: w * 0.26, gradientMode: 1.0,
            primaryColor: [0.06, 0.08, 0.13, 0.96], secondaryColor: [0.12, 0.16, 0.24, 0.94],
        });
        GaugeComponents.appendOrientedBar(buf, cx - w * 0.22, cy - l * 0.40, cx - w * 0.16, cy - l * 0.20, 1.1, [1, 1, 1, 0.22], 0.0);
        GaugeComponents.appendOrientedBar(buf, cx + w * 0.22, cy - l * 0.40, cx + w * 0.16, cy - l * 0.20, 1.1, [1, 1, 1, 0.22], 0.0);

        if (headlampsLit)
        {
            for (const side of [-0.29, 0.29])
            {
                GaugeComponents.appendOrientedBar(buf, cx + side * w, cy - l * 0.44, cx + side * 0.78 * w, cy - l * 0.38, 2.2, [0.92, 0.97, 1.0, 1.0], 5.0);
            }
        }
        if (taillightsLit)
        {
            GaugeComponents.appendOrientedBar(buf, cx - w * 0.36, cy + l * 0.45, cx + w * 0.36, cy + l * 0.45, 2.4, [1.00, 0.18, 0.24, 1.0], 6.5);
        }
    },

    appendVehicleLightingIllustration(buf, typeface, cx, cy, widthPx, heightPx, headlampMode, amberDrl, welcomeCarpet, cabinAmbient)
    {
        this.appendSurfaceContainer(buf, {
            centerX: cx, centerY: cy, widthPx, heightPx, cornerRadiusPx: 26.0,
            primaryTint: [0.075, 0.092, 0.132, 0.98], secondaryTint: [0.045, 0.056, 0.082, 1.0],
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx + 40.0, centerY: cy + 6.0, widthPx: 460.0, heightPx: 210.0, cornerRadiusPx: 105.0, gradientMode: 3.0,
            primaryColor: [cabinAmbient[0] * 0.25, cabinAmbient[1] * 0.25, cabinAmbient[2] * 0.28, 0.34],
            secondaryColor: [0.04, 0.05, 0.08, 0.0],
        });

        const carCx = cx + 84.0;
        const carCy = cy + 4.0;

        if (headlampMode > 0)
        {
            const reachPx = headlampMode === 1 ? 155.0 : (headlampMode === 2 ? 245.0 : 320.0);
            const beamCol = headlampMode === 3 ? [0.56, 0.86, 1.00, 0.42] : [0.84, 0.93, 1.00, 0.34];
            for (const lampOffY of [-30.0, 30.0])
            {
                appendTaperedRay(
                    buf, carCx - 126.0, carCy + lampOffY, carCx - 126.0 - reachPx, carCy + lampOffY * 2.15,
                    9.0, 36.0, beamCol);
                if (headlampMode === 3)
                {
                    appendTaperedRay(
                        buf, carCx - 126.0, carCy + lampOffY, carCx - 126.0 - reachPx * 0.94, carCy + lampOffY * 1.25,
                        3.0, 9.0, [0.72, 0.94, 1.0, 0.72]);
                }
            }
        }

        if (welcomeCarpet)
        {
            for (const side of [-1.0, 1.0])
            {
                for (let wing = 0; wing < 3; wing++)
                {
                    const wx = carCx - 24.0 + wing * 28.0;
                    GaugeComponents.appendOrientedBar(
                        buf, wx, carCy + side * 58.0, wx + 18.0, carCy + side * 98.0,
                        3.2, [cabinAmbient[0], cabinAmbient[1], cabinAmbient[2], 0.62 - 0.14 * wing], 6.0);
                }
            }
        }

        for (const ax of [-78.0, 78.0])
        {
            for (const sy of [-54.0, 54.0])
            {
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: carCx + ax, centerY: carCy + sy, widthPx: 44.0, heightPx: 16.0, cornerRadiusPx: 5.0,
                    primaryColor: [0.08, 0.10, 0.14, 1.0], secondaryColor: [0.08, 0.10, 0.14, 1.0],
                });
            }
        }

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: carCx, centerY: carCy, widthPx: 264.0, heightPx: 108.0, cornerRadiusPx: 44.0, gradientMode: 1.0,
            primaryColor: [0.22, 0.26, 0.34, 1.0], secondaryColor: [0.13, 0.16, 0.22, 1.0],
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: carCx + 10.0, centerY: carCy, widthPx: 138.0, heightPx: 74.0, cornerRadiusPx: 28.0,
            primaryColor: [0.06, 0.08, 0.12, 0.98], secondaryColor: [0.06, 0.08, 0.12, 0.98],
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: carCx + 10.0, centerY: carCy, widthPx: 112.0, heightPx: 54.0, cornerRadiusPx: 20.0, borderThicknessPx: 2.6,
            primaryColor: [cabinAmbient[0] * 0.20, cabinAmbient[1] * 0.20, cabinAmbient[2] * 0.20, 0.35],
            secondaryColor: cabinAmbient,
        });

        const drlCol = amberDrl ? [1.00, 0.68, 0.16, 1.0] : [0.88, 0.96, 1.00, 1.0];
        for (const sy of [-32.0, 32.0])
        {
            GaugeComponents.appendOrientedBar(buf, carCx - 124.0, carCy + sy, carCx - 102.0, carCy + sy * 1.18, 2.6, drlCol, 5.5);
        }
        GaugeComponents.appendOrientedBar(buf, carCx + 128.0, carCy - 36.0, carCx + 128.0, carCy + 36.0, 2.8, [1.00, 0.18, 0.26, 1.0], 6.5);

        const labels = ["Headlamps Off", "Low beam  |  Dipped LED", "Matrix auto  |  Adaptive anti-glare", "Laser high beam  |  600 m range"];
        GaugeComponents.appendText(buf, typeface, labels[headlampMode] ?? labels[2], cx - 0.5 * widthPx + 26.0, cy - 0.5 * heightPx + 28.0, 14.0, [0.90, 0.94, 1.0, 0.96], "left", 0.2);
    },

    appendVehicleSuspensionIllustration(buf, typeface, cx, cy, widthPx, heightPx, heightPreset, stiffness01, antiRollFirm, elapsedSec)
    {
        this.appendSurfaceContainer(buf, {
            centerX: cx, centerY: cy, widthPx, heightPx, cornerRadiusPx: 26.0,
            primaryTint: [0.075, 0.092, 0.132, 0.98], secondaryTint: [0.045, 0.056, 0.082, 1.0],
        });

        const groundY = cy + 76.0;
        GaugeComponents.appendOrientedBar(buf, cx - 340.0, groundY, cx + 340.0, groundY, 1.5, [0.30, 0.42, 0.60, 0.65], 0.0);

        let rideOffsetPx = 0.0;
        let clearanceMm  = 132;
        let modeName     = "Comfort road  |  132 mm clearance";
        if (heightPreset === 0) { rideOffsetPx = 11.0; clearanceMm = 112; modeName = "Track aero lowered (-20 mm)  |  112 mm clearance"; }
        else if (heightPreset === 2) { rideOffsetPx = -15.0; clearanceMm = 162; modeName = "Front & chassis lift (+30 mm)  |  162 mm clearance"; }

        const subtleBreath = Math.sin((elapsedSec ?? 0.0) * 2.2) * 0.8;
        const bodyBaseY    = groundY - 52.0 + rideOffsetPx + subtleBreath;
        const frontWheelX  = cx - 138.0;
        const rearWheelX   = cx + 138.0;
        const wheelCy      = groundY - 34.0;
        const strutTint    = antiRollFirm ? [0.36, 0.84, 1.00, 0.95] : [0.42, 0.92, 0.66, 0.95];

        for (const wx of [frontWheelX, rearWheelX])
        {
            GaugeComponents.appendOrientedBar(buf, wx, bodyBaseY - 32.0, wx, wheelCy - 6.0, 4.5, strutTint, 4.0);
        }

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: bodyBaseY, widthPx: 430.0, heightPx: 46.0, cornerRadiusPx: 20.0, gradientMode: 1.0,
            primaryColor: [0.25, 0.30, 0.40, 1.0], secondaryColor: [0.14, 0.17, 0.24, 1.0],
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx + 18.0, centerY: bodyBaseY - 28.0, widthPx: 244.0, heightPx: 38.0, cornerRadiusPx: 19.0,
            primaryColor: [0.20, 0.25, 0.34, 1.0], secondaryColor: [0.10, 0.13, 0.20, 1.0],
        });
        GaugeComponents.appendQuadraticBezier(
            buf, cx - 118.0, bodyBaseY - 18.0, cx + 6.0, bodyBaseY - 68.0, cx + 186.0, bodyBaseY - 16.0,
            2.6, [0.72, 0.84, 1.00, 0.85], [0.56, 0.72, 0.96, 0.65]);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx + 22.0, centerY: bodyBaseY - 26.0, widthPx: 186.0, heightPx: 22.0, cornerRadiusPx: 11.0,
            primaryColor: [0.06, 0.08, 0.13, 0.96], secondaryColor: [0.06, 0.08, 0.13, 0.96],
        });

        for (const wx of [frontWheelX, rearWheelX])
        {
            appendFilledDisc(buf, wx, wheelCy, 34.0, [0.07, 0.08, 0.11, 1.0]);
            GaugeComponents.appendCircularArc(buf, {
                centerX: wx, centerY: wheelCy, innerRadiusPx: 19.0, outerRadiusPx: 24.0,
                startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
                startColor: [0.76, 0.82, 0.90, 1.0], endColor: [0.76, 0.82, 0.90, 1.0],
            });
            for (let sp = 0; sp < 5; sp++)
            {
                const ang = sp * 72.0 * kDegToRad;
                GaugeComponents.appendOrientedBar(buf, wx, wheelCy, wx + Math.cos(ang) * 21.0, wheelCy + Math.sin(ang) * 21.0, 1.8, [0.72, 0.78, 0.88, 0.95], 0.0);
            }
            appendFilledDisc(buf, wx + 12.0, wheelCy - 4.0, 5.5, [0.94, 0.22, 0.24, 1.0]);
            appendFilledDisc(buf, wx, wheelCy, 5.0, [0.16, 0.20, 0.28, 1.0]);
        }

        GaugeComponents.appendText(buf, typeface, modeName, cx - 0.5 * widthPx + 26.0, cy - 0.5 * heightPx + 28.0, 14.0, [0.90, 0.94, 1.0, 0.96], "left", 0.2);
        GaugeComponents.appendText(buf, typeface, `${clearanceMm} mm  |  Damper ${Math.round((stiffness01 ?? 0.68) * 100)}%`, cx + 0.5 * widthPx - 26.0, cy - 0.5 * heightPx + 28.0, 13.5, strutTint, "right", 0.2);
    },

    appendCabinSeatingIllustration(buf, typeface, cx, cy, widthPx, heightPx, preset, reclineDeg, slide01, massageMode, elapsedSec)
    {
        this.appendSurfaceContainer(buf, {
            centerX: cx, centerY: cy, widthPx, heightPx, cornerRadiusPx: 26.0,
            primaryTint: [0.075, 0.092, 0.132, 0.98], secondaryTint: [0.045, 0.056, 0.082, 1.0],
        });

        const floorY = cy + 76.0;
        GaugeComponents.appendQuadraticBezier(
            buf, cx - 250.0, floorY - 46.0, cx - 10.0, cy - 96.0, cx + 258.0, floorY - 42.0,
            2.2, [0.24, 0.34, 0.50, 0.50], [0.20, 0.28, 0.44, 0.36]);

        GaugeComponents.appendOrientedBar(buf, cx - 280.0, floorY, cx + 280.0, floorY, 2.5, [0.28, 0.36, 0.52, 0.88], 1.0);
        GaugeComponents.appendOrientedBar(buf, cx - 156.0, floorY - 6.0, cx + 10.0, floorY - 6.0, 4.0, [0.42, 0.54, 0.72, 0.65], 2.0);
        GaugeComponents.appendOrientedBar(buf, cx - 216.0, floorY - 56.0, cx - 182.0, floorY - 68.0, 5.0, [0.22, 0.28, 0.40, 0.85], 2.5);
        GaugeComponents.appendOrientedBar(buf, cx - 180.0, floorY - 82.0, cx - 172.0, floorY - 52.0, 5.5, [0.34, 0.44, 0.60, 0.92], 2.5);

        const slideShift = (Math.max(0, Math.min(1, slide01 ?? 0.5)) - 0.5) * 64.0;
        const frontHipX  = cx - 72.0 + slideShift;
        const frontHipY  = floorY - 24.0;

        GaugeComponents.appendOrientedBar(buf, frontHipX - 24.0, floorY - 7.0, frontHipX - 14.0, frontHipY, 9.0, [0.18, 0.22, 0.32, 1.0], 3.0);
        GaugeComponents.appendOrientedBar(buf, frontHipX - 66.0, frontHipY - 3.0, frontHipX + 10.0, frontHipY + 2.0, 16.0, [0.28, 0.34, 0.46, 1.0], 8.0);
        GaugeComponents.appendOrientedBar(buf, frontHipX - 64.0, frontHipY - 8.0, frontHipX - 42.0, frontHipY - 5.0, 10.0, [0.38, 0.46, 0.62, 1.0], 5.0);

        const recRad   = Math.max(12.0, Math.min(72.0, reclineDeg ?? 20.0)) * kDegToRad;
        const backTopX = frontHipX + Math.sin(recRad) * 96.0;
        const backTopY = frontHipY - Math.cos(recRad) * 96.0;
        GaugeComponents.appendOrientedBar(buf, frontHipX + 2.0, frontHipY, backTopX, backTopY, 16.0, [0.32, 0.40, 0.54, 1.0], 8.0);
        GaugeComponents.appendOrientedBar(
            buf, frontHipX - 2.0, frontHipY - 6.0,
            frontHipX + Math.sin(recRad) * 78.0 - 4.0, frontHipY - Math.cos(recRad) * 78.0,
            6.0, [0.46, 0.58, 0.78, 0.90], 3.0);

        const headX = backTopX + Math.sin(recRad) * 24.0;
        const headY = backTopY - Math.cos(recRad) * 24.0;
        GaugeComponents.appendOrientedBar(buf, backTopX + 2.0, backTopY - 2.0, headX - 3.0, headY, 11.5, [0.44, 0.54, 0.70, 1.0], 5.5);

        if ((massageMode ?? 0) > 0)
        {
            for (let n = 0; n < 3; n++)
            {
                const frac  = 0.26 + n * 0.24;
                const pulse = 0.55 + 0.45 * Math.sin((elapsedSec ?? 0.0) * 4.5 + n * 1.3);
                const nx    = frontHipX + Math.sin(recRad) * (96.0 * frac) - 5.0;
                const ny    = frontHipY - Math.cos(recRad) * (96.0 * frac);
                appendFilledDisc(buf, nx, ny, 4.8 + 2.4 * pulse, [0.40, 0.86, 1.00, 0.88]);
            }
        }

        const rearHipX   = cx + 132.0;
        const rearHipY   = floorY - 24.0;
        const foldedFlat = preset === 2 || preset === 3;
        GaugeComponents.appendOrientedBar(buf, rearHipX - 18.0, floorY - 7.0, rearHipX - 10.0, rearHipY, 8.5, [0.17, 0.21, 0.30, 1.0], 3.0);
        GaugeComponents.appendOrientedBar(buf, rearHipX - 54.0, rearHipY - 2.0, rearHipX + 12.0, rearHipY + 2.0, 14.5, [0.24, 0.30, 0.42, 1.0], 7.0);
        if (foldedFlat)
        {
            GaugeComponents.appendOrientedBar(buf, rearHipX + 10.0, rearHipY - 14.0, rearHipX - 82.0, rearHipY - 14.0, 12.0, [0.36, 0.72, 0.98, 0.96], 6.0);
        }
        else
        {
            GaugeComponents.appendOrientedBar(buf, rearHipX + 4.0, rearHipY, rearHipX + 34.0, rearHipY - 88.0, 14.5, [0.28, 0.35, 0.48, 1.0], 7.0);
            GaugeComponents.appendOrientedBar(buf, rearHipX + 35.0, rearHipY - 90.0, rearHipX + 41.0, rearHipY - 110.0, 10.0, [0.38, 0.46, 0.62, 1.0], 5.0);
        }

        GaugeComponents.appendText(
            buf, typeface,
            foldedFlat ? "Rear row folded flat  |  1,180 L cargo deck" : "Sculpted 18-way Nappa contour seats",
            cx - 0.5 * widthPx + 26.0, cy - 0.5 * heightPx + 28.0, 14.0, [0.90, 0.94, 1.0, 0.96], "left", 0.2);
        GaugeComponents.appendText(
            buf, typeface, `Backrest ${Math.round(reclineDeg ?? 20)} deg  |  Slide ${Math.round((slide01 ?? 0.5) * 100)}%`,
            cx + 0.5 * widthPx - 26.0, cy - 0.5 * heightPx + 28.0, 13.5, [0.52, 0.78, 1.0, 0.95], "right", 0.2);
    },

    appendEditorialCoverIllustration(buf, cx, cy, widthPx, heightPx, storyIndex, accentTint = [0.42, 0.76, 1.0, 1.0])
    {
        const sx = widthPx / 680.0;
        const sy = heightPx / 206.0;
        const sm = Math.min(sx, sy);
        const cornerR = Math.min(20.0, 0.24 * Math.min(widthPx, heightPx));
        const idx = (storyIndex >>> 0) % 4;

        buf.pushClipRegion(cx - 0.5 * widthPx, cy - 0.5 * heightPx, cx + 0.5 * widthPx, cy + 0.5 * heightPx);
        if (idx === 0)
        {
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cx, centerY: cy, widthPx, heightPx, cornerRadiusPx: cornerR, gradientMode: 1.0,
                primaryColor: [0.08, 0.22, 0.46, 1.0], secondaryColor: [0.05, 0.10, 0.22, 1.0],
            });
            for (let r = 0; r < 3; r++)
            {
                GaugeComponents.appendCircularArc(buf, {
                    centerX: cx + 120.0 * sx, centerY: cy,
                    innerRadiusPx: (28.0 + r * 22.0) * sm, outerRadiusPx: (33.0 + r * 22.0) * sm,
                    startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
                    startColor: [0.30, 0.80, 1.00, 0.72 - 0.18 * r], endColor: [0.30, 0.80, 1.00, 0.72 - 0.18 * r],
                });
            }
            GaugeComponents.appendQuadraticBezier(
                buf, cx - 240.0 * sx, cy + 42.0 * sy, cx - 40.0 * sx, cy - 56.0 * sy, cx + 180.0 * sx, cy - 12.0 * sy,
                Math.max(1.4, 3.2 * sm), [0.42, 0.92, 0.78, 0.92], [0.30, 0.78, 1.00, 0.85]);
        }
        else if (idx === 1)
        {
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cx, centerY: cy, widthPx, heightPx, cornerRadiusPx: cornerR, gradientMode: 1.0,
                primaryColor: [0.26, 0.11, 0.24, 1.0], secondaryColor: [0.08, 0.06, 0.14, 1.0],
            });
            for (let st = -2; st <= 2; st++)
            {
                const rowY = cy + st * 18.0 * sy;
                GaugeComponents.appendQuadraticBezier(
                    buf, cx - 250.0 * sx, rowY + 14.0 * sy, cx, rowY - 28.0 * sy, cx + 250.0 * sx, rowY + 6.0 * sy,
                    Math.max(1.2, 2.2 * sm), [1.0, 0.48, 0.42, 0.78], [1.0, 0.76, 0.38, 0.55]);
            }
        }
        else if (idx === 2)
        {
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cx, centerY: cy, widthPx, heightPx, cornerRadiusPx: cornerR, gradientMode: 1.0,
                primaryColor: [0.14, 0.18, 0.38, 1.0], secondaryColor: [0.06, 0.08, 0.18, 1.0],
            });
            for (let b = 0; b < 18; b++)
            {
                const bx = cx - 180.0 * sx + b * 21.0 * sx;
                const bh = (14.0 + 42.0 * Math.abs(Math.sin(b * 0.55))) * sy;
                GaugeComponents.appendOrientedBar(buf, bx, cy + bh, bx, cy - bh, Math.max(1.5, 3.2 * sm), [0.66, 0.52, 1.00, 0.86], 2.0);
            }
        }
        else
        {
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cx, centerY: cy, widthPx, heightPx, cornerRadiusPx: cornerR, gradientMode: 1.0,
                primaryColor: [0.08, 0.26, 0.24, 1.0], secondaryColor: [0.04, 0.10, 0.14, 1.0],
            });
            appendFilledDisc(buf, cx + 110.0 * sx, cy, 54.0 * sm, [accentTint[0], accentTint[1], accentTint[2], 0.22]);
            GaugeComponents.appendQuadraticBezier(
                buf, cx - 230.0 * sx, cy + 34.0 * sy, cx - 20.0 * sx, cy - 48.0 * sy, cx + 220.0 * sx, cy + 18.0 * sy,
                Math.max(1.4, 3.0 * sm), [0.30, 0.94, 0.72, 0.90], [0.36, 0.76, 1.00, 0.75]);
        }
        buf.popClipRegion();
    },

    appendObsidianVignetteCanvas(buf, originX, originY, widthPx, heightPx, accentTint = [0.95, 0.35, 0.16, 1.0])
    {
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: originX + 0.5 * widthPx, centerY: originY + 0.5 * heightPx,
            widthPx, heightPx, cornerRadiusPx: 20.0, gradientMode: 1.0,
            primaryColor: [0.094, 0.098, 0.110, 1.0], secondaryColor: [0.052, 0.054, 0.062, 1.0],
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: originX + 0.5 * widthPx, centerY: originY + 0.48 * heightPx,
            widthPx: widthPx * 0.86, heightPx: heightPx * 0.86, cornerRadiusPx: heightPx * 0.43, gradientMode: 3.0,
            primaryColor: [0.148, 0.152, 0.168, 0.54], secondaryColor: [0.040, 0.042, 0.048, 0.0],
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: originX + 0.5 * widthPx, centerY: originY + 0.48 * heightPx,
            widthPx: widthPx * 0.58, heightPx: heightPx * 0.58, cornerRadiusPx: heightPx * 0.43, gradientMode: 3.0,
            primaryColor: [accentTint[0] * 0.22, accentTint[1] * 0.12, accentTint[2] * 0.10, 0.22],
            secondaryColor: [0.040, 0.042, 0.048, 0.0],
        });
    },

    appendFeatherCrescentSpeedo(buf, typeface, cx, cy, radiusPx, speedKph, maxSpeedKph, reserveFraction01, accentTint)
    {
        const startDeg = 90.0;
        const sweepDeg = 270.0;
        const speed01  = Math.max(0.0, Math.min(1.0, speedKph / Math.max(maxSpeedKph, 1.0)));

        for (let step = 0; step <= 26; step++)
        {
            const frac   = step / 26.0;
            const angRad = (startDeg + frac * sweepDeg) * kDegToRad;
            const major  = (step % 2 === 0);
            const outerR = radiusPx;
            const innerR = radiusPx - (major ? 6.5 : 3.8);
            const ca     = Math.cos(angRad);
            const sa     = Math.sin(angRad);
            const lit    = (frac <= speed01 + 0.002) && (speedKph > 0.4);

            GaugeComponents.appendOrientedBar(
                buf, cx + ca * innerR, cy + sa * innerR, cx + ca * outerR, cy + sa * outerR,
                major ? 1.5 : 1.0, lit ? accentTint : [0.76, 0.78, 0.82, major ? 0.85 : 0.42], 0.0);

            if (major)
            {
                const val  = step * 10;
                const big  = (val === 0 || val === 60 || val === 100 || val === 140 || val === 180 || val === 220 || val === 260);
                if (radiusPx >= 74.0 || big)
                {
                    const lblR = radiusPx - (radiusPx >= 74.0 ? 17.5 : 14.5);
                    GaugeComponents.appendText(
                        buf, typeface, `${val}`, cx + ca * lblR, cy + sa * lblR,
                        big ? (radiusPx >= 74.0 ? 10.5 : 9.0) : 8.0, [0.86, 0.88, 0.92, big ? 0.90 : 0.62], "center", 0.1);
                }
            }
        }

        const crescentStart = 128.0 * kDegToRad;
        const crescentSweep = Math.max(88.0, speed01 * 235.0) * kDegToRad;
        for (let layer = 0; layer < 4; layer++)
        {
            const alpha = (layer === 0) ? 0.82 : (0.28 / (layer + 0.5));
            GaugeComponents.appendCircularArc(buf, {
                centerX: cx, centerY: cy,
                innerRadiusPx: radiusPx * 0.50 - layer * 4.5,
                outerRadiusPx: radiusPx * 0.62 + layer * 1.5,
                startAngleRad: crescentStart, sweepAngleRad: crescentSweep,
                roundCaps: true, haloRadiusPx: (layer === 0) ? 8.0 : 0.0,
                startColor: [accentTint[0] * 0.45, accentTint[1] * 0.24, accentTint[2] * 0.18, alpha * 0.35],
                endColor:   [accentTint[0], accentTint[1], accentTint[2], alpha],
            });
        }

        GaugeComponents.appendText(buf, typeface, `${Math.round(Math.max(0.0, speedKph))}`, cx, cy - 12.0, 27.0, [0.96, 0.97, 0.99, 1.0], "center", 0.15);
        GaugeComponents.appendOrientedBar(buf, cx - 22.0, cy + 6.0, cx + 22.0, cy + 6.0, 1.4, [0.88, 0.90, 0.94, 0.85], 0.0);
        GaugeComponents.appendText(buf, typeface, "km/h", cx, cy + 21.0, 12.5, [0.78, 0.80, 0.86, 0.90], "center", 0.15);

        const subCx = cx + radiusPx * 0.56;
        const subCy = cy + radiusPx * 0.46;
        const subR  = radiusPx * 0.24;
        appendFilledDisc(buf, subCx, subCy, subR + 2.0, [0.08, 0.085, 0.098, 0.96]);
        GaugeComponents.appendCircularArc(buf, {
            centerX: subCx, centerY: subCy, innerRadiusPx: subR - 2.4, outerRadiusPx: subR,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
            startColor: [0.20, 0.22, 0.26, 0.85], endColor: [0.20, 0.22, 0.26, 0.85],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: subCx, centerY: subCy, innerRadiusPx: subR - 2.4, outerRadiusPx: subR,
            startAngleRad: 135.0 * kDegToRad, sweepAngleRad: Math.max(0.02, Math.min(1.0, reserveFraction01)) * 2.0 * kPi,
            roundCaps: true, startColor: accentTint, endColor: accentTint,
        });
        GaugeComponents.appendText(buf, typeface, `${Math.round(Math.max(0, Math.min(1, reserveFraction01)) * 100)}%`, subCx, subCy, 11.5, [0.94, 0.96, 0.98, 0.96], "center", 0.15);
    },

    appendSeatClimateMedallion(
        buf, hitRegions, typeface, cx, cy, radiusPx,
        tempCelsius, seatHeatLevel, fanLevel,
        tempDownCmd, tempUpCmd, seatHeatCmd, downHovered, upHovered, accentTint)
    {
        const headerY = cy - radiusPx - 22.0;
        const fanCx   = cx - 45.0;
        appendFilledDisc(buf, fanCx, headerY, 2.5, [0.96, 0.97, 1.0, 1.0]);
        for (let b = 0; b < 4; b++)
        {
            const ang = b * 0.5 * kPi + 0.35;
            appendFilledDisc(buf, fanCx + Math.cos(ang) * 5.8, headerY + Math.sin(ang) * 5.8, 3.4, [0.92, 0.94, 0.98, 0.92]);
        }
        this.appendDegreeTemperatureText(buf, typeface, tempCelsius, cx + 14.0, headerY, 22.0, [0.95, 0.96, 0.98, 0.98]);

        appendFilledDisc(buf, cx, cy, radiusPx * 0.82, [0.075, 0.078, 0.090, 0.72]);
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: radiusPx - 2.6, outerRadiusPx: radiusPx,
            startAngleRad: -15.0 * kDegToRad, sweepAngleRad: 210.0 * kDegToRad, roundCaps: true,
            startColor: [0.22, 0.23, 0.26, 0.85], endColor: [0.22, 0.23, 0.26, 0.85],
        });

        const tempNorm = Math.max(0.12, Math.min(1.0, (tempCelsius - 16.0) / 14.0));
        const litSegs  = Math.max(2, Math.min(15, Math.round(tempNorm * 15.0)));
        for (let seg = 0; seg < 15; seg++)
        {
            const segDeg = 188.0 - seg * 13.4;
            const col    = (seg < litSegs) ? accentTint : [0.24, 0.25, 0.28, 0.75];
            GaugeComponents.appendCircularArc(buf, {
                centerX: cx, centerY: cy, innerRadiusPx: radiusPx - 3.2, outerRadiusPx: radiusPx + 0.6,
                startAngleRad: (segDeg - 8.2) * kDegToRad, sweepAngleRad: 8.2 * kDegToRad,
                roundCaps: true, startColor: col, endColor: col,
            });
        }

        const btnAngL = 218.0 * kDegToRad;
        const btnAngR = 322.0 * kDegToRad;
        const btnLx = cx + Math.cos(btnAngL) * radiusPx, btnLy = cy + Math.sin(btnAngL) * radiusPx;
        const btnRx = cx + Math.cos(btnAngR) * radiusPx, btnRy = cy + Math.sin(btnAngR) * radiusPx;
        this.registerInteractiveZone(hitRegions, tempDownCmd, btnLx, btnLy, 38.0, 38.0);
        this.registerInteractiveZone(hitRegions, tempUpCmd,   btnRx, btnRy, 38.0, 38.0);

        appendFilledDisc(buf, btnLx, btnLy, 12.5, downHovered ? accentTint : [0.24, 0.25, 0.29, 0.95]);
        GaugeComponents.appendText(buf, typeface, "-", btnLx, btnLy, 15.0, [0.96, 0.98, 1.0, 1.0], "center");

        const plusCol = upHovered ? accentTint : [0.86, 0.88, 0.92, 0.92];
        GaugeComponents.appendCircularArc(buf, {
            centerX: btnRx, centerY: btnRy, innerRadiusPx: 11.2, outerRadiusPx: 12.8,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false, startColor: plusCol, endColor: plusCol,
        });
        appendFilledDisc(buf, btnRx, btnRy, 11.0, [0.09, 0.095, 0.11, 0.95]);
        GaugeComponents.appendText(buf, typeface, "+", btnRx, btnRy, 14.0, [0.96, 0.98, 1.0, 1.0], "center");

        this.registerInteractiveZone(hitRegions, seatHeatCmd, cx, cy - 4.0, radiusPx * 1.1, radiusPx * 1.1);
        const s = radiusPx / 76.0;
        const seatStroke = [0.92, 0.94, 0.97, 0.96];
        const seatFill   = (seatHeatLevel > 0)
            ? [accentTint[0] * 0.55 + 0.22, accentTint[1] * 0.45 + 0.20, accentTint[2] * 0.35 + 0.20, 0.88]
            : [0.50, 0.52, 0.56, 0.82];
        GaugeComponents.appendOrientedBar(buf, cx + 2.0 * s, cy + 10.0 * s, cx + 20.0 * s, cy - 28.0 * s, 6.8 * s, seatStroke, 0.0);
        GaugeComponents.appendOrientedBar(buf, cx + 2.0 * s, cy + 10.0 * s, cx + 20.0 * s, cy - 28.0 * s, 5.0 * s, seatFill,   0.0);
        GaugeComponents.appendOrientedBar(buf, cx - 24.0 * s, cy + 10.0 * s, cx + 4.0 * s, cy + 12.0 * s, 6.8 * s, seatStroke, 0.0);
        GaugeComponents.appendOrientedBar(buf, cx - 24.0 * s, cy + 10.0 * s, cx + 4.0 * s, cy + 12.0 * s, 5.0 * s, seatFill,   0.0);

        for (let dot = 0; dot < 3; dot++)
        {
            const dx = cx - 13.0 * s + dot * 13.0 * s;
            const dy = cy + 32.0 * s;
            if (dot === 0 || dot < seatHeatLevel)
            {
                const rc = (seatHeatLevel > 0) ? accentTint : [0.78, 0.80, 0.84, 0.85];
                GaugeComponents.appendCircularArc(buf, {
                    centerX: dx, centerY: dy, innerRadiusPx: 3.2, outerRadiusPx: 4.8,
                    startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false, startColor: rc, endColor: rc,
                });
            }
            else
            {
                appendFilledDisc(buf, dx, dy, 3.2, [0.34, 0.36, 0.40, 0.85]);
            }
        }
    },

    appendUltrasonicParkRadar(buf, cx, cy, radiusPx, frontProximity01, rearProximity01, drawVehicleSilhouette, accentTint)
    {
        const s = radiusPx / 120.0;
        if (drawVehicleSilhouette)
        {
            GaugeComponents.appendChassisSilhouette(buf, cx, cy, 58.0 * s, 134.0 * s, [0.11, 0.115, 0.130, 0.96], [0.86, 0.88, 0.92, 0.92]);
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cx, centerY: cy + 6.0 * s, widthPx: 38.0 * s, heightPx: 72.0 * s, cornerRadiusPx: 14.0 * s,
                borderThicknessPx: 1.2, primaryColor: [0.08, 0.085, 0.098, 0.95], secondaryColor: [0.56, 0.58, 0.64, 0.75],
            });
        }

        const drawFan = (originY, centerDeg, prox01, warmInner) => {
            for (let tier = 0; tier < 4; tier++)
            {
                const innerR = (26.0 + tier * 11.0) * s;
                const outerR = innerR + 6.8 * s;
                const distNorm = tier / 3.0;
                for (let sec = -2; sec <= 2; sec++)
                {
                    const secCenterDeg = centerDeg + sec * 16.5;
                    const spanDeg      = 12.8;
                    let arcCol = [0.34, 0.36, 0.40, 0.52];
                    if (warmInner)
                    {
                        const intensity = Math.max(0.18, Math.min(1.0, 1.15 - distNorm * (1.15 - prox01 * 0.55) - Math.abs(sec) * 0.14));
                        arcCol = [
                            accentTint[0] * intensity + 0.14 * (1.0 - intensity),
                            accentTint[1] * intensity + 0.14 * (1.0 - intensity),
                            accentTint[2] * intensity + 0.16 * (1.0 - intensity),
                            0.38 + 0.58 * intensity,
                        ];
                    }
                    else
                    {
                        if (prox01 > 0.65 && tier < 2)      arcCol = accentTint;
                        else if (sec === 0)                 arcCol = [0.94, 0.96, 0.99, 0.92 - 0.10 * tier];
                        else                                arcCol = [0.68, 0.70, 0.75, Math.abs(sec) === 1 ? 0.52 : 0.32];
                    }
                    GaugeComponents.appendCircularArc(buf, {
                        centerX: cx, centerY: originY, innerRadiusPx: innerR, outerRadiusPx: outerR,
                        startAngleRad: (secCenterDeg - 0.5 * spanDeg) * kDegToRad,
                        sweepAngleRad: spanDeg * kDegToRad,
                        roundCaps: false, startColor: arcCol, endColor: arcCol,
                    });
                }
            }
        };

        drawFan(cy - 46.0 * s, -90.0, frontProximity01, false);
        drawFan(cy + 46.0 * s,  90.0, rearProximity01,  true);
    },

    appendSymmetricSoundwaveStrip(buf, cx, cy, widthPx, maxBarHeightPx, elapsedSeconds, playingActive, accentTint)
    {
        const barCount = 56;
        const pitch    = widthPx / barCount;
        const startX   = cx - 0.5 * widthPx + 0.5 * pitch;
        const phase    = playingActive ? (elapsedSeconds * 4.2) : 1.15;

        for (let i = 0; i < barCount; i++)
        {
            const u        = (i / (barCount - 1)) * 2.0 - 1.0;
            const edgeFade = 1.0 - Math.pow(Math.abs(u), 3.2);
            const packetA  = Math.exp(-Math.pow((u + 0.62) / 0.22, 2.0)) * 0.72;
            const packetB  = Math.exp(-Math.pow((u + 0.04) / 0.24, 2.0)) * 1.00;
            const packetC  = Math.exp(-Math.pow((u - 0.54) / 0.20, 2.0)) * 0.68;
            const carrier  = 0.58 + 0.42 * Math.abs(Math.sin(i * 0.62 - phase));
            const amp      = Math.max(0.05, Math.min(1.0, (0.08 + packetA + packetB + packetC) * carrier * edgeFade));
            const halfH    = Math.max(2.0, amp * maxBarHeightPx * 0.5);
            const bx       = startX + i * pitch;
            const emberMix = Math.max(0.18, Math.min(1.0, amp * 1.15));
            const barCol   = [
                0.26 + (accentTint[0] - 0.26) * emberMix,
                0.27 + (accentTint[1] - 0.27) * emberMix,
                0.30 + (accentTint[2] - 0.30) * emberMix,
                0.40 + 0.58 * emberMix,
            ];
            GaugeComponents.appendOrientedBar(buf, bx, cy - halfH, bx, cy + halfH, 1.35, barCol, 0.0);
        }
    },

    appendMinimalistTurnCorridor(buf, typeface, cx, cy, widthPx, heightPx, streetLabel, turnTimeLabel, totalTimeLabel, elapsedSeconds, accentTint)
    {
        const stemX     = cx - widthPx * 0.20;
        const cornerY   = cy - heightPx * 0.14;
        const beaconY   = cy + heightPx * 0.26;
        const armRightX = cx + widthPx * 0.36;
        const topY      = cy - heightPx * 0.36;
        const badgeX    = stemX + 10.0;

        GaugeComponents.appendCircularArc(buf, {
            centerX: badgeX, centerY: topY, innerRadiusPx: 15.5, outerRadiusPx: 17.5,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
            startColor: [0.94, 0.96, 0.99, 0.95], endColor: [0.94, 0.96, 0.99, 0.95],
        });
        GaugeComponents.appendText(buf, typeface, "1", badgeX, topY, 13.5, [0.96, 0.98, 1.0, 1.0], "center");

        const previewX = cx + widthPx * 0.16;
        GaugeComponents.appendOrientedBar(buf, previewX - 36.0, topY - 12.0, previewX + 36.0, topY - 12.0, 2.2, [0.36, 0.38, 0.42, 0.85], 0.0);
        GaugeComponents.appendOrientedBar(buf, previewX + 4.0, topY + 18.0, previewX + 4.0, topY - 12.0, 2.2, accentTint, 0.0);
        GaugeComponents.appendOrientedBar(buf, previewX + 4.0, topY - 12.0, previewX + 36.0, topY - 12.0, 2.2, accentTint, 0.0);
        GaugeComponents.appendChevronSignal(buf, previewX + 34.0, topY - 12.0, 7.0, 2.0, 4.5, 0.0, 0.0, accentTint);
        GaugeComponents.appendText(buf, typeface, turnTimeLabel, previewX + 20.0, topY + 12.0, 13.0, [0.96, 0.98, 1.0, 0.98], "left");

        for (let glow = 2; glow >= 0; glow--)
        {
            const halfW = (glow === 0) ? 3.2 : (glow === 1 ? 7.5 : 13.0);
            const alpha = (glow === 0) ? 0.92 : (glow === 1 ? 0.24 : 0.09);
            const col   = [accentTint[0], accentTint[1], accentTint[2], alpha];
            GaugeComponents.appendOrientedBar(buf, stemX, beaconY - 18.0, stemX, cornerY, halfW, col, 0.0);
            GaugeComponents.appendQuadraticBezier(
                buf, stemX, cornerY, 0.5 * (stemX + armRightX), cornerY, armRightX, cornerY,
                halfW, col, [accentTint[0], accentTint[1], accentTint[2], 0.0]);
        }

        GaugeComponents.appendText(buf, typeface, streetLabel, stemX + 24.0, cornerY + 22.0, 14.5, [0.92, 0.94, 0.97, 0.95], "left");
        GaugeComponents.appendText(buf, typeface, "Street address", stemX + 24.0, cornerY + 40.0, 10.5, [0.58, 0.62, 0.68, 0.85], "left");

        const pulse = 0.5 + 0.5 * Math.sin((elapsedSeconds ?? 0.0) * 3.4);
        for (const startDeg of [-35.0, 145.0])
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: stemX, centerY: beaconY, innerRadiusPx: 14.5 + pulse * 2.0, outerRadiusPx: 16.2 + pulse * 2.0,
                startAngleRad: startDeg * kDegToRad, sweepAngleRad: 70.0 * kDegToRad, roundCaps: false,
                startColor: accentTint, endColor: accentTint,
            });
        }
        appendFilledDisc(buf, stemX, beaconY, 8.2, accentTint);
        GaugeComponents.appendChevronSignal(buf, stemX, beaconY - 22.0, 6.5, 1.6, 4.0, -0.5 * kPi, 0.0, accentTint);

        const botY = cy + heightPx * 0.42;
        GaugeComponents.appendCircularArc(buf, {
            centerX: stemX, centerY: botY, innerRadiusPx: 12.5, outerRadiusPx: 14.2,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
            startColor: [0.84, 0.86, 0.90, 0.90], endColor: [0.84, 0.86, 0.90, 0.90],
        });
        GaugeComponents.appendOrientedBar(buf, stemX, botY, stemX + 6.5, botY - 6.5, 1.3, [0.90, 0.92, 0.96, 0.95], 0.0);
        GaugeComponents.appendText(buf, typeface, totalTimeLabel, stemX + 26.0, botY - 5.0, 18.0, [0.94, 0.96, 0.98, 0.96], "left");
        GaugeComponents.appendText(buf, typeface, totalTimeLabel ? "Total time" : "", stemX + 26.0, botY + 15.0, 11.0, [0.72, 0.75, 0.80, 0.88], "left");
    },

    appendMessengerBrandSymbol(buf, cx, cy, radiusPx, brandTint = [0.00, 0.518, 1.00, 1.0])
    {
        const s = radiusPx / 13.0;
        appendFilledDisc(buf, cx, cy, radiusPx, brandTint);
        appendTaperedRay(buf, cx - 5.2 * s, cy + 7.5 * s, cx - 9.2 * s, cy + 13.2 * s, 4.2 * s, 0.8 * s, brandTint);
        const bolt = [0.99, 0.99, 1.00, 1.0];
        GaugeComponents.appendOrientedBar(buf, cx - 6.8 * s, cy + 2.6 * s, cx - 1.0 * s, cy - 2.8 * s, 2.1 * s, bolt, 0.6);
        GaugeComponents.appendOrientedBar(buf, cx - 1.0 * s, cy - 2.8 * s, cx + 1.6 * s, cy + 1.6 * s, 2.0 * s, bolt, 0.6);
        GaugeComponents.appendOrientedBar(buf, cx + 1.6 * s, cy + 1.6 * s, cx + 7.0 * s, cy - 2.8 * s, 2.1 * s, bolt, 0.6);
    },

    appendPortraitAvatarDisc(buf, cx, cy, radiusPx, variantIndex, onlineIndicator, cutoutTint = [0.141, 0.145, 0.153, 1.0])
    {
        const portraits = [
            { bg: [0.08, 0.72, 0.48, 1.0], skin: [0.84, 0.56, 0.42, 1.0], hair: [0.12, 0.10, 0.11, 1.0], shirt: [0.94, 0.28, 0.26, 1.0] },
            { bg: [0.96, 0.72, 0.72, 1.0], skin: [0.62, 0.38, 0.28, 1.0], hair: [0.14, 0.10, 0.10, 1.0], shirt: [0.18, 0.20, 0.26, 1.0] },
            { bg: [0.97, 0.73, 0.18, 1.0], skin: [0.88, 0.66, 0.52, 1.0], hair: [0.24, 0.15, 0.10, 1.0], shirt: [0.96, 0.97, 0.99, 1.0] },
            { bg: [0.88, 0.90, 0.94, 1.0], skin: [0.78, 0.56, 0.44, 1.0], hair: [0.16, 0.14, 0.14, 1.0], shirt: [0.22, 0.26, 0.34, 1.0] },
            { bg: [0.94, 0.46, 0.36, 1.0], skin: [0.54, 0.34, 0.25, 1.0], hair: [0.10, 0.09, 0.10, 1.0], shirt: [0.96, 0.84, 0.36, 1.0] },
            { bg: [0.24, 0.66, 0.98, 1.0], skin: [0.90, 0.70, 0.58, 1.0], hair: [0.30, 0.18, 0.12, 1.0], shirt: [0.16, 0.22, 0.34, 1.0] },
            { bg: [0.66, 0.52, 0.98, 1.0], skin: [0.84, 0.62, 0.50, 1.0], hair: [0.15, 0.12, 0.16, 1.0], shirt: [0.98, 0.96, 0.99, 1.0] },
            { bg: [0.98, 0.58, 0.22, 1.0], skin: [0.70, 0.46, 0.34, 1.0], hair: [0.12, 0.10, 0.10, 1.0], shirt: [0.14, 0.48, 0.44, 1.0] },
        ];
        const p = portraits[(variantIndex >>> 0) % portraits.length];

        appendFilledDisc(buf, cx, cy, radiusPx + 1.8, cutoutTint);
        appendFilledDisc(buf, cx, cy, radiusPx, p.bg);

        buf.pushClipRegion(cx - radiusPx, cy - radiusPx, cx + radiusPx, cy + radiusPx);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy + radiusPx * 0.78,
            widthPx: radiusPx * 1.32, heightPx: radiusPx * 0.92, cornerRadiusPx: radiusPx * 0.45,
            primaryColor: p.shirt, secondaryColor: p.shirt,
        });
        appendFilledDisc(buf, cx, cy - radiusPx * 0.14, radiusPx * 0.42, p.hair);
        appendFilledDisc(buf, cx, cy - radiusPx * 0.04, radiusPx * 0.33, p.skin);
        buf.popClipRegion();

        if (onlineIndicator)
        {
            const dotR = Math.max(3.2, radiusPx * 0.25);
            const off  = radiusPx * 0.70;
            appendFilledDisc(buf, cx + off, cy + off, dotR + 1.6, cutoutTint);
            appendFilledDisc(buf, cx + off, cy + off, dotR, [0.19, 0.76, 0.36, 1.0]);
        }
    },

    appendSharedGalleryTile(buf, cx, cy, widthPx, heightPx, tileIndex)
    {
        const tiles = [
            { bg0: [0.99, 0.62, 0.08, 1.0], bg1: [0.96, 0.46, 0.04, 1.0], fg0: [1.00, 0.86, 0.18, 1.0], fg1: [0.82, 0.34, 0.04, 1.0] },
            { bg0: [0.95, 0.96, 0.94, 1.0], bg1: [0.86, 0.90, 0.86, 1.0], fg0: [0.18, 0.56, 0.28, 1.0], fg1: [0.34, 0.74, 0.38, 1.0] },
            { bg0: [0.04, 0.12, 0.48, 1.0], bg1: [0.02, 0.08, 0.32, 1.0], fg0: [0.96, 0.88, 0.14, 1.0], fg1: [0.96, 0.16, 0.54, 1.0] },
            { bg0: [0.88, 0.16, 0.22, 1.0], bg1: [0.32, 0.14, 0.38, 1.0], fg0: [0.98, 0.96, 0.96, 1.0], fg1: [0.98, 0.64, 0.68, 1.0] },
            { bg0: [0.96, 0.94, 0.94, 1.0], bg1: [0.90, 0.86, 0.86, 1.0], fg0: [0.96, 0.58, 0.56, 1.0], fg1: [0.82, 0.42, 0.44, 1.0] },
            { bg0: [0.84, 0.36, 0.22, 1.0], bg1: [0.62, 0.22, 0.14, 1.0], fg0: [0.97, 0.97, 0.98, 1.0], fg1: [0.84, 0.84, 0.88, 1.0] },
            { bg0: [0.99, 0.88, 0.82, 1.0], bg1: [0.97, 0.76, 0.68, 1.0], fg0: [0.98, 0.58, 0.48, 1.0], fg1: [1.00, 0.72, 0.62, 1.0] },
            { bg0: [0.96, 0.91, 0.88, 1.0], bg1: [0.88, 0.76, 0.72, 1.0], fg0: [0.98, 0.98, 0.99, 1.0], fg1: [0.78, 0.56, 0.52, 1.0] },
            { bg0: [0.84, 0.58, 0.98, 1.0], bg1: [0.58, 0.28, 0.88, 1.0], fg0: [0.98, 0.84, 1.00, 1.0], fg1: [0.42, 0.16, 0.68, 1.0] },
            { bg0: [0.16, 0.68, 0.94, 1.0], bg1: [0.10, 0.42, 0.78, 1.0], fg0: [0.94, 0.22, 0.28, 1.0], fg1: [0.16, 0.14, 0.22, 1.0] },
            { bg0: [0.98, 0.98, 0.99, 1.0], bg1: [0.93, 0.94, 0.96, 1.0], fg0: [0.96, 0.58, 0.36, 1.0], fg1: [0.32, 0.64, 0.42, 1.0] },
            { bg0: [0.88, 0.78, 0.66, 1.0], bg1: [0.66, 0.52, 0.38, 1.0], fg0: [0.97, 0.95, 0.92, 1.0], fg1: [0.48, 0.36, 0.24, 1.0] },
        ];
        const kind = (tileIndex >>> 0) % 12;
        const st   = tiles[kind];

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy, widthPx, heightPx, cornerRadiusPx: 5.5, gradientMode: 1.0,
            primaryColor: st.bg0, secondaryColor: st.bg1,
        });
        buf.pushClipRegion(cx - 0.5 * widthPx, cy - 0.5 * heightPx, cx + 0.5 * widthPx, cy + 0.5 * heightPx);
        if (kind === 0 || kind === 6 || kind === 7)
        {
            GaugeComponents.appendOrientedBar(buf, cx - 5.0, cy + 12.0, cx + 5.0, cy - 11.0, 6.2, st.fg0, 2.5);
        }
        else if (kind === 1 || kind === 10)
        {
            for (let lf = -1; lf <= 1; lf++)
            {
                GaugeComponents.appendOrientedBar(buf, cx + lf * 8.0, cy + 14.0, cx + lf * 11.0, cy - 10.0, 2.4, st.fg0, 1.0);
                appendFilledDisc(buf, cx + lf * 10.0, cy - 8.0, 4.2, st.fg1);
            }
        }
        else if (kind === 2)
        {
            GaugeComponents.appendOrientedBar(buf, cx - 10.0, cy + 14.0, cx - 10.0, cy - 8.0, 4.2, st.fg0, 1.5);
            GaugeComponents.appendOrientedBar(buf, cx,        cy + 14.0, cx,        cy - 4.0, 4.2, [0.16, 0.88, 0.78, 1.0], 1.5);
            GaugeComponents.appendOrientedBar(buf, cx + 10.0, cy + 14.0, cx + 10.0, cy - 11.0, 4.2, st.fg1, 1.5);
        }
        else if (kind === 3 || kind === 5 || kind === 9)
        {
            appendFilledDisc(buf, cx, cy - 4.0, 7.5, st.fg0);
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cx, centerY: cy + 11.0, widthPx: 18.0, heightPx: 14.0, cornerRadiusPx: 4.0,
                primaryColor: st.fg0, secondaryColor: st.fg1,
            });
        }
        else
        {
            appendFilledDisc(buf, cx - 6.0, cy + 4.0, 11.0, st.fg0);
            appendFilledDisc(buf, cx + 8.0, cy - 4.0, 8.5, st.fg1);
        }
        buf.popClipRegion();
    },
};
