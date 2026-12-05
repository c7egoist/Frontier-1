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

    appendAuroraSilkWallpaper(buf, originX, originY, widthPx, heightPx, _accentTint = [0.95, 0.35, 0.16, 1.0])
    {
        // Pure matte obsidian canvas (#090A0B -> #0B0C0E) matching flagship monochrome automotive UI
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: originX + 0.5 * widthPx, centerY: originY + 0.5 * heightPx,
            widthPx, heightPx, cornerRadiusPx: 18.0, gradientMode: 1.0,
            primaryColor: [0.043, 0.045, 0.049, 1.0], secondaryColor: [0.029, 0.031, 0.034, 1.0],
        });

        // Subtle studio radial vignette glow behind center stage
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: originX + widthPx * 0.50, centerY: originY + heightPx * 0.44,
            widthPx: widthPx * 0.72, heightPx: heightPx * 0.72, cornerRadiusPx: heightPx * 0.36, gradientMode: 3.0,
            primaryColor: [0.110, 0.114, 0.122, 0.24], secondaryColor: [0.030, 0.032, 0.035, 0.0],
        });

        // Delicate matte topographic contour ribbons (inspired by dark terrain telemetry)
        const topoColA = [0.90, 0.92, 0.95, 0.026];
        const topoColB = [0.90, 0.92, 0.95, 0.012];
        for (let i = 0; i < 4; i++)
        {
            const yOff = i * 38.0;
            GaugeComponents.appendQuadraticBezier(
                buf,
                originX + 10.0, originY + heightPx * 0.68 + yOff,
                originX + widthPx * 0.42, originY + heightPx * 0.44 + yOff * 0.65,
                originX + widthPx - 10.0, originY + heightPx * 0.62 + yOff * 0.85,
                1.0, topoColA, topoColB);
        }
    },

    appendSurfaceContainer(buf, desc)
    {
        // Neutral charcoal-graphite bento container (#141517) with razor-thin 1px hairline border
        const cornerR = Math.min(desc.cornerRadiusPx ?? 20.0, 24.0);
        if (desc.elevatedShadow === true)
        {
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: desc.centerX, centerY: desc.centerY + 4.0,
                widthPx: desc.widthPx + 2.0, heightPx: desc.heightPx + 2.0,
                cornerRadiusPx: cornerR + 1.0,
                primaryColor: [0.0, 0.0, 0.0, 0.32], secondaryColor: [0.0, 0.0, 0.0, 0.32],
            });
        }
        const hasOutline = (desc.outlineThicknessPx ?? 0.0) > 0.01;
        // Neutralize any legacy bluish primaryTint into clean charcoal-graphite unless explicitly semantic
        const rawPri = desc.primaryTint;
        const pri = rawPri
            ? (rawPri[2] > rawPri[0] + 0.025 && rawPri[0] < 0.16 && rawPri[1] < 0.18
                ? [0.078, 0.082, 0.088, rawPri[3] ?? 0.98]
                : rawPri)
            : [0.078, 0.082, 0.088, 0.98];
        const sec = hasOutline ? (desc.secondaryTint ?? [1.0, 1.0, 1.0, 0.11]) : [1.0, 1.0, 1.0, 0.055];
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: desc.centerX, centerY: desc.centerY,
            widthPx: desc.widthPx, heightPx: desc.heightPx,
            cornerRadiusPx: cornerR,
            borderThicknessPx: hasOutline ? desc.outlineThicknessPx : 1.0,
            gradientMode: 0.0,
            primaryColor: pri,
            secondaryColor: sec,
        });
    },

    appendCommandCapsule(buf, hitRegions, typeface, command, desc)
    {
        this.registerInteractiveZone(hitRegions, command, desc.centerX, desc.centerY, desc.widthPx, desc.heightPx);
        const hoverLift = desc.hoveredFocus ? 0.035 : 0.0;
        let fillTop, fillBot, textCol, borderPx = 1.0;

        if (desc.filledPrimary)
        {
            // Clean monochrome active pill (#24262A) with bright crisp text — matches reference top pill nav
            fillTop  = [0.155 + hoverLift, 0.162 + hoverLift, 0.175 + hoverLift, 1.0];
            fillBot  = [1.0, 1.0, 1.0, desc.hoveredFocus ? 0.22 : 0.12];
            textCol  = [0.96, 0.97, 0.98, 1.0];
        }
        else if (desc.selectedActive)
        {
            fillTop  = [0.135 + hoverLift, 0.140 + hoverLift, 0.152 + hoverLift, 0.98];
            fillBot  = [1.0, 1.0, 1.0, 0.16];
            textCol  = [0.95, 0.96, 0.98, 1.0];
        }
        else
        {
            fillTop  = [0.095 + hoverLift, 0.099 + hoverLift, 0.108 + hoverLift, 0.96];
            fillBot  = [1.0, 1.0, 1.0, desc.hoveredFocus ? 0.14 : 0.055];
            textCol  = [0.76, 0.78, 0.82, 0.95];
        }

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: desc.centerX, centerY: desc.centerY,
            widthPx: desc.widthPx, heightPx: desc.heightPx,
            cornerRadiusPx: 0.5 * desc.heightPx,
            borderThicknessPx: borderPx,
            gradientMode: 0.0, primaryColor: fillTop, secondaryColor: fillBot,
        });

        if (desc.labelText)
        {
            const rawScale = desc.textScalePx ?? 10.4;
            const cleanScale = Math.min(rawScale, 11.2);
            GaugeComponents.appendText(
                buf, typeface, desc.labelText, desc.centerX, desc.centerY,
                cleanScale, textCol, "center", 0.04);
        }
    },

    appendFilterChip(buf, hitRegions, typeface, command, cx, cy, widthPx, heightPx, labelText, selectedActive, hoveredFocus, _accentTint = [0.95, 0.96, 0.98, 1.0])
    {
        this.registerInteractiveZone(hitRegions, command, cx, cy, widthPx, heightPx);
        const hoverAdd = hoveredFocus ? 0.035 : 0.0;
        const chipH    = Math.min(heightPx, 32.0);
        // Full-pill filter chip (24 Bus / 100 Taxi style): active = #202226 + hairline, inactive = #131416
        const pri = selectedActive
            ? [0.138 + hoverAdd, 0.144 + hoverAdd, 0.156 + hoverAdd, 0.98]
            : [0.082 + hoverAdd, 0.086 + hoverAdd, 0.094 + hoverAdd, 0.94];
        const sec = selectedActive ? [1.0, 1.0, 1.0, 0.15] : [1.0, 1.0, 1.0, 0.055];

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy, widthPx, heightPx: chipH,
            cornerRadiusPx: 0.5 * chipH, borderThicknessPx: 1.0,
            primaryColor: pri, secondaryColor: sec,
        });

        const textTint = selectedActive
            ? [0.96, 0.97, 0.98, 1.0]
            : [0.64, 0.66, 0.70, 0.94];

        GaugeComponents.appendText(buf, typeface, labelText, cx, cy, 10.2, textTint, "center", 0.04);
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
        const h = Math.min(heightPx, 36.0);
        this.registerInteractiveZone(hitRegions, command, cx, cy, widthPx, h);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy, widthPx, heightPx: h,
            cornerRadiusPx: 0.5 * h, borderThicknessPx: 1.0,
            primaryColor: hoveredFocus ? [0.145, 0.160, 0.195, 0.98] : [0.105, 0.116, 0.142, 0.96],
            secondaryColor: hoveredFocus ? [0.42, 0.64, 0.96, 0.55] : [1.0, 1.0, 1.0, 0.085],
        });

        const iconCx = cx - 0.5 * widthPx + 19.0;
        const iconCy = cy - 0.5;
        GaugeComponents.appendCircularArc(buf, {
            centerX: iconCx, centerY: iconCy, innerRadiusPx: 4.2, outerRadiusPx: 5.6,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
            startColor: [0.68, 0.72, 0.80, 0.92], endColor: [0.68, 0.72, 0.80, 0.92],
        });
        GaugeComponents.appendOrientedBar(buf, iconCx + 3.8, iconCy + 3.8, iconCx + 7.4, iconCy + 7.4, 1.4, [0.68, 0.72, 0.80, 0.92], 0.6);
        GaugeComponents.appendText(buf, typeface, placeholderText, cx - 0.5 * widthPx + 35.0, cy, 10.6, [0.64, 0.68, 0.76, 0.90], "left", 0.1);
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
        const barH     = 32.0;
        const midY     = (desc.originY ?? 0.0) + 0.5 * barH;
        const widthPx  = desc.widthPx ?? 1280.0;
        const originX  = desc.originX ?? 0.0;
        const iconTint = [0.88, 0.91, 0.96, 0.94];

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: originX + 0.5 * widthPx, centerY: midY,
            widthPx, heightPx: barH, cornerRadiusPx: 0.0,
            primaryColor: [0.034, 0.036, 0.040, 0.92], secondaryColor: [0.034, 0.036, 0.040, 0.92],
        });

        GaugeComponents.appendText(buf, typeface, desc.clockText ?? "10:24", originX + 22.0, midY, 10.4, iconTint, "left", 0.06);
        GaugeComponents.appendText(buf, typeface, desc.dateText ?? "Mon, Nov 30", originX + 72.0, midY, 9.6, [0.56, 0.58, 0.64, 0.88], "left", 0.06);

        if (desc.centerStatusText)
        {
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: originX + 0.5 * widthPx, centerY: midY,
                widthPx: 176.0, heightPx: 20.0, cornerRadiusPx: 10.0, borderThicknessPx: 1.0,
                primaryColor: [0.086, 0.090, 0.098, 0.92], secondaryColor: [1.0, 1.0, 1.0, 0.06],
            });
            GaugeComponents.appendText(
                buf, typeface, desc.centerStatusText,
                originX + 0.5 * widthPx, midY, 9.2, [0.78, 0.80, 0.85, 0.92], "center", 0.06);
        }

        const rightEdge = originX + widthPx - 22.0;
        const batPct    = Math.min(100, Math.max(0, Math.round(desc.batteryPercent ?? 84)));
        GaugeComponents.appendText(buf, typeface, `${batPct}%`, rightEdge - 32.0, midY, 9.8, iconTint, "right", 0.1);

        const batCx = rightEdge - 14.0;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: batCx, centerY: midY, widthPx: 21.0, heightPx: 11.0, cornerRadiusPx: 2.8, borderThicknessPx: 1.2,
            primaryColor: [0.10, 0.12, 0.16, 0.9], secondaryColor: iconTint,
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: batCx + 11.6, centerY: midY, widthPx: 2.0, heightPx: 4.8, cornerRadiusPx: 1.0,
            primaryColor: iconTint, secondaryColor: iconTint,
        });
        const fillW = 16.0 * Math.max(0.08, batPct / 100.0);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: batCx - 8.0 + 0.5 * fillW, centerY: midY, widthPx: fillW, heightPx: 6.8, cornerRadiusPx: 1.5,
            primaryColor: [0.36, 0.88, 0.62, 1.0], secondaryColor: [0.36, 0.88, 0.62, 1.0],
        });

        if (desc.wirelessConnected !== false)
        {
            const wifiCx = rightEdge - 80.0;
            const wifiCy = midY + 4.5;
            appendFilledDisc(buf, wifiCx, wifiCy, 1.5, iconTint);
            for (let r = 1; r <= 2; r++)
            {
                GaugeComponents.appendCircularArc(buf, {
                    centerX: wifiCx, centerY: wifiCy,
                    innerRadiusPx: r * 3.8, outerRadiusPx: r * 3.8 + 1.4,
                    startAngleRad: -132.0 * kDegToRad, sweepAngleRad: 84.0 * kDegToRad,
                    startColor: iconTint, endColor: iconTint,
                });
            }
        }

        const cellBaseX = rightEdge - 114.0;
        const bars = desc.cellularBars ?? 4;
        for (let b = 0; b < 4; b++)
        {
            const bh = 3.5 + b * 2.2;
            const bx = cellBaseX + b * 4.0;
            GaugeComponents.appendOrientedBar(
                buf, bx, midY + 4.8, bx, midY + 4.8 - bh,
                1.3, b < bars ? iconTint : [0.36, 0.42, 0.52, 0.75], 0.7);
        }
        GaugeComponents.appendText(buf, typeface, "5G", cellBaseX - 8.0, midY, 9.4, [0.72, 0.80, 0.92, 0.90], "right", 0.08);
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
            centerX: originX + 0.5 * widthPx, centerY: midY, widthPx, heightPx, cornerRadiusPx: 0.0, gradientMode: 0.0,
            primaryColor: [0.036, 0.038, 0.042, 0.96], secondaryColor: [0.036, 0.038, 0.042, 0.96],
        });
        GaugeComponents.appendOrientedBar(buf, originX, originY + 0.5, originX + widthPx, originY + 0.5, 0.8, [1.0, 1.0, 1.0, 0.06], 0.0);

        // Left Driver Climate Capsule
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: originX + 124.0, centerY: midY, widthPx: 172.0, heightPx: 34.0, cornerRadiusPx: 17.0,
            borderThicknessPx: 1.0,
            primaryColor: [0.10, 0.112, 0.138, 0.96], secondaryColor: [1.0, 1.0, 1.0, 0.07],
        });
        this.registerInteractiveZone(hitRegions, cmds.DriverTempDown, originX + 60.0, midY, 44.0, 36.0);
        this.registerInteractiveZone(hitRegions, cmds.DriverTempUp, originX + 188.0, midY, 44.0, 36.0);
        if (desc.driverDownHovered) appendFilledDisc(buf, originX + 60.0, midY, 13.0, [0.20, 0.28, 0.42, 0.80]);
        if (desc.driverUpHovered) appendFilledDisc(buf, originX + 188.0, midY, 13.0, [0.20, 0.28, 0.42, 0.80]);
        GaugeComponents.appendText(buf, typeface, "-", originX + 60.0, midY, 13.5, [0.56, 0.80, 1.00, 0.96], "center");
        this.appendDegreeTemperatureText(buf, typeface, desc.driverTempCelsius ?? 20.5, originX + 124.0, midY, 12.2, [0.94, 0.96, 0.99, 1.0]);
        GaugeComponents.appendText(buf, typeface, "+", originX + 188.0, midY, 13.5, [1.00, 0.58, 0.46, 0.96], "center");

        // Center Android 3-Button System Navigation (Back ◁, Home ○, Recents ▢)
        const cx       = originX + 0.5 * widthPx;
        const backX    = cx - 102.0;
        const homeX    = cx;
        const recentsX = cx + 102.0;

        this.registerInteractiveZone(hitRegions, cmds.AndroidNavigateBack, backX, midY, 80.0, 42.0);
        this.registerInteractiveZone(hitRegions, cmds.OpenAppLauncherGrid, homeX, midY, 80.0, 42.0);
        this.registerInteractiveZone(hitRegions, cmds.OpenRecentAppsOverview, recentsX, midY, 80.0, 42.0);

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
            centerX: originX + widthPx - 266.0, centerY: midY, widthPx: 74.0, heightPx: 32.0,
            labelText: `Fan ${desc.cabinFanLevel ?? 3}`, hoveredFocus: desc.fanHovered, accentTint: accent, textScalePx: 10.2,
        });

        const rightClimCx = originX + widthPx - 124.0;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: rightClimCx, centerY: midY, widthPx: 172.0, heightPx: 34.0, cornerRadiusPx: 17.0,
            borderThicknessPx: 1.0,
            primaryColor: [0.10, 0.112, 0.138, 0.96], secondaryColor: [1.0, 1.0, 1.0, 0.07],
        });
        this.registerInteractiveZone(hitRegions, cmds.PassengerTempDown, rightClimCx - 64.0, midY, 44.0, 36.0);
        this.registerInteractiveZone(hitRegions, cmds.PassengerTempUp, rightClimCx + 64.0, midY, 44.0, 36.0);
        if (desc.passengerDownHovered) appendFilledDisc(buf, rightClimCx - 64.0, midY, 13.0, [0.20, 0.28, 0.42, 0.80]);
        if (desc.passengerUpHovered) appendFilledDisc(buf, rightClimCx + 64.0, midY, 13.0, [0.20, 0.28, 0.42, 0.80]);
        GaugeComponents.appendText(buf, typeface, "-", rightClimCx - 64.0, midY, 13.5, [0.56, 0.80, 1.00, 0.96], "center");
        this.appendDegreeTemperatureText(buf, typeface, desc.passengerTempCelsius ?? 21.5, rightClimCx, midY, 12.2, [0.94, 0.96, 0.99, 1.0]);
        GaugeComponents.appendText(buf, typeface, "+", rightClimCx + 64.0, midY, 13.5, [1.00, 0.58, 0.46, 0.96], "center");
    },

    appendApplicationTopBar(buf, hitRegions, typeface, originX, originY, widthPx, titleText, subtitleText, backHovered, backCmd, accentTint)
    {
        const midY   = originY + 20.0;
        const backCx = originX + 18.0;
        this.registerInteractiveZone(hitRegions, backCmd, backCx, midY, 38.0, 36.0);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: backCx, centerY: midY, widthPx: 30.0, heightPx: 30.0, cornerRadiusPx: 15.0,
            borderThicknessPx: 1.0,
            primaryColor: backHovered ? [0.16, 0.17, 0.19, 1.0] : [0.095, 0.098, 0.108, 1.0],
            secondaryColor: [1.0, 1.0, 1.0, backHovered ? 0.16 : 0.06],
        });
        GaugeComponents.appendChevronSignal(buf, backCx + 1.5, midY, 4.8, 1.6, 3.4, kPi, 0.0, [0.92, 0.94, 0.97, 0.96]);
        GaugeComponents.appendText(buf, typeface, titleText, originX + 44.0, midY, 14.0, [0.95, 0.96, 0.98, 0.98], "left", 0.04);

        if (subtitleText)
        {
            GaugeComponents.appendText(
                buf, typeface, subtitleText, originX + widthPx - 6.0, midY, 9.8,
                [0.54, 0.56, 0.62, 0.90], "right", 0.04);
        }
        GaugeComponents.appendOrientedBar(buf, originX, originY + 42.0, originX + widthPx, originY + 42.0, 0.8, [1.0, 1.0, 1.0, 0.055], 0.0);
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
                buf, typeface, caption, cx, cy + 0.5 * dimPx + 15.0,
                10.2, [0.88, 0.91, 0.96, 0.94], "center", 0.1);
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

    //====================================================================================================================
    // FLAGSHIP AUTOMOTIVE TELEMETRY & SCHEMATIC WIDGETS (Ref 0bab2767 + Refs 1-5)
    //====================================================================================================================

    // Clean top-level pill tab bar matching 0bab2767 (active pill #222428, inactive bare muted text)
    appendPillNavigationTabs(buf, hitRegions, typeface, originX, centerY, tabs, activeIndex, hoveredCommand)
    {
        let x = originX;
        for (let i = 0; i < tabs.length; i++)
        {
            const tab    = tabs[i];
            const w      = tab.widthPx ?? (Math.max(76.0, tab.label.length * 7.2 + 28.0));
            const cx     = x + 0.5 * w;
            const active = (i === activeIndex);
            const hover  = (hoveredCommand === tab.command);

            this.registerInteractiveZone(hitRegions, tab.command, cx, centerY, w, 34.0);
            if (active || hover)
            {
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: cx, centerY, widthPx: w, heightPx: 30.0, cornerRadiusPx: 15.0,
                    borderThicknessPx: active ? 1.0 : 0.0,
                    primaryColor: active ? [0.145, 0.152, 0.164, 1.0] : [0.105, 0.110, 0.120, 0.85],
                    secondaryColor: [1.0, 1.0, 1.0, 0.09],
                });
            }
            GaugeComponents.appendText(
                buf, typeface, tab.label, cx, centerY, 10.6,
                active ? [0.96, 0.97, 0.99, 1.0] : (hover ? [0.84, 0.86, 0.90, 0.96] : [0.56, 0.58, 0.62, 0.92]),
                "center", 0.04);
            x += w + 6.0;
        }
    },

    // Precision KPI bento card (0bab2767: semantic status dot/triangle, muted caption, split-tone thin numeric readout)
    appendPrecisionKpiCard(buf, typeface, desc)
    {
        const cx = desc.centerX, cy = desc.centerY, w = desc.widthPx, h = desc.heightPx;
        this.appendSurfaceContainer(buf, {
            centerX: cx, centerY: cy, widthPx: w, heightPx: h, cornerRadiusPx: 20.0,
            primaryTint: [0.075, 0.078, 0.085, 0.98],
        });

        const leftX = cx - 0.5 * w + 18.0;
        const rightX = cx + 0.5 * w - 18.0;
        const topY = cy - 0.5 * h + 20.0;

        // Semantic status badge (ok = green check circle, warn = red triangle, amber = amber dot)
        if (desc.statusKind === "ok")
        {
            appendFilledDisc(buf, leftX + 6.0, topY, 6.8, [0.30, 0.82, 0.44, 1.0]);
            appendCheckmarkSymbol(buf, leftX + 6.0, topY, 0.52, [0.04, 0.10, 0.06, 1.0]);
        }
        else if (desc.statusKind === "warn")
        {
            GaugeComponents.appendOrientedBar(buf, leftX + 6.0, topY - 6.0, leftX, topY + 5.0, 2.2, [0.92, 0.22, 0.22, 1.0], 0.8);
            GaugeComponents.appendOrientedBar(buf, leftX + 6.0, topY - 6.0, leftX + 12.0, topY + 5.0, 2.2, [0.92, 0.22, 0.22, 1.0], 0.8);
            GaugeComponents.appendOrientedBar(buf, leftX, topY + 5.0, leftX + 12.0, topY + 5.0, 2.2, [0.92, 0.22, 0.22, 1.0], 0.8);
        }
        else if (desc.statusKind === "amber")
        {
            appendFilledDisc(buf, leftX + 6.0, topY, 5.5, [0.96, 0.62, 0.14, 1.0]);
        }
        else
        {
            appendFilledDisc(buf, leftX + 6.0, topY, 4.5, [0.34, 0.82, 0.74, 0.95]);
        }

        // Subtle top-right diagonal arrow cue (↗)
        if (desc.showExpandArrow)
        {
            const ax = rightX - 4.0, ay = topY;
            const col = [0.56, 0.58, 0.63, 0.85];
            GaugeComponents.appendOrientedBar(buf, ax - 5.0, ay + 5.0, ax + 3.0, ay - 3.0, 1.1, col, 0.3);
            GaugeComponents.appendOrientedBar(buf, ax - 2.0, ay - 3.0, ax + 3.0, ay - 3.0, 1.1, col, 0.3);
            GaugeComponents.appendOrientedBar(buf, ax + 3.0, ay - 3.0, ax + 3.0, ay + 2.0, 1.1, col, 0.3);
        }

        GaugeComponents.appendText(
            buf, typeface, desc.labelText ?? "",
            leftX, cy + 12.0, 10.2, [0.60, 0.62, 0.67, 0.92], "left", 0.04);

        const valScale = desc.valueScalePx ?? 24.0;
        const unitText = desc.unitText ?? "";
        const unitPad  = unitText ? (unitText.length * 6.8 + 8.0) : 0.0;
        GaugeComponents.appendText(
            buf, typeface, desc.valueText ?? "0",
            rightX - unitPad, cy + 4.0, valScale, [0.95, 0.96, 0.98, 1.0], "right", 0.02);
        if (unitText)
        {
            GaugeComponents.appendText(
                buf, typeface, unitText,
                rightX, cy + 8.0, 11.0, [0.46, 0.48, 0.53, 0.90], "right", 0.04);
        }
    },

    // Operational Efficiency precision telemetry line chart (0bab2767: split-tone 78.3%, dashed Target line, peak spans)
    appendOperationalEfficiencyChart(buf, typeface, desc)
    {
        const cx = desc.centerX, cy = desc.centerY, w = desc.widthPx, h = desc.heightPx;
        this.appendSurfaceContainer(buf, {
            centerX: cx, centerY: cy, widthPx: w, heightPx: h, cornerRadiusPx: 22.0,
            primaryTint: [0.075, 0.078, 0.085, 0.98],
        });

        const leftX  = cx - 0.5 * w + 20.0;
        const rightX = cx + 0.5 * w - 20.0;
        const topY   = cy - 0.5 * h + 22.0;
        const botY   = cy + 0.5 * h - 16.0;

        GaugeComponents.appendText(buf, typeface, desc.titleText ?? "Operational Efficiency", leftX, topY, 11.4, [0.84, 0.86, 0.90, 0.96], "left", 0.04);

        // Diagonal arrow top-right
        const arX = rightX - 4.0, arY = topY;
        GaugeComponents.appendOrientedBar(buf, arX - 5.0, arY + 5.0, arX + 3.0, arY - 3.0, 1.1, [0.62, 0.64, 0.69, 0.85], 0.3);
        GaugeComponents.appendOrientedBar(buf, arX - 2.0, arY - 3.0, arX + 3.0, arY - 3.0, 1.1, [0.62, 0.64, 0.69, 0.85], 0.3);
        GaugeComponents.appendOrientedBar(buf, arX + 3.0, arY - 3.0, arX + 3.0, arY + 2.0, 1.1, [0.62, 0.64, 0.69, 0.85], 0.3);

        // Split-tone large value: "78" bright white + ".3 %" dimmed graphite
        const majorStr = desc.majorValueText ?? "78";
        const minorStr = desc.minorValueText ?? ".3";
        const unitStr  = desc.unitText ?? "%";
        GaugeComponents.appendText(buf, typeface, majorStr, leftX, topY + 34.0, 29.0, [0.95, 0.96, 0.98, 1.0], "left", 0.02);
        const minorX = leftX + majorStr.length * 20.5 + 3.0;
        GaugeComponents.appendText(buf, typeface, minorStr, minorX, topY + 34.0, 29.0, [0.42, 0.44, 0.48, 0.92], "left", 0.02);
        GaugeComponents.appendText(buf, typeface, unitStr, minorX + minorStr.length * 18.5 + 4.0, topY + 40.0, 10.5, [0.56, 0.58, 0.63, 0.90], "left", 0.04);

        // Chart plot rectangle
        const plotL = leftX;
        const plotR = rightX - 36.0;
        const plotT = topY + 66.0;
        const plotB = botY - 18.0;
        const plotW = plotR - plotL;
        const plotH = plotB - plotT;

        GaugeComponents.appendText(buf, typeface, desc.targetLabel ?? "Target:", plotL, plotT - 10.0, 8.8, [0.48, 0.50, 0.55, 0.88], "left", 0.04);
        GaugeComponents.appendText(buf, typeface, desc.targetValue ?? ">80%", plotR + 34.0, plotT - 10.0, 8.8, [0.60, 0.62, 0.67, 0.90], "right", 0.04);

        // Dashed horizontal target threshold line (at ~78% height)
        const targetY = plotB - plotH * 0.72;
        for (let dx = 0; dx < plotW; dx += 14.0)
        {
            GaugeComponents.appendOrientedBar(
                buf, plotL + dx, targetY, Math.min(plotR, plotL + dx + 6.5), targetY,
                0.8, [0.52, 0.54, 0.60, 0.38], 0.0);
        }

        // Y-axis ticks (100%, 75%, 50%, 25%)
        const yLabels = ["100%", "75%", "50%", "25%"];
        for (let yi = 0; yi < 4; yi++)
        {
            const yPos = plotT + (yi / 3.0) * plotH;
            GaugeComponents.appendText(buf, typeface, yLabels[yi], rightX, yPos, 8.2, [0.46, 0.48, 0.52, 0.85], "right", 0.04);
        }

        // Animated precision efficiency waveform with highlighted peak columns
        const phase = (desc.phaseSec ?? 0.0) * 0.45;
        const samples = 44;
        const pts = [];
        for (let i = 0; i < samples; i++)
        {
            const t = i / (samples - 1);
            const base = 0.42
                + 0.16 * Math.sin(t * 11.5 + phase)
                + 0.10 * Math.cos(t * 24.0 - phase * 1.3)
                + 0.06 * Math.sin(t * 47.0);
            // Two crisp highlighted peaks (around t=0.42 and t=0.82) + amber dip around t=0.14
            const peak1 = 0.34 * Math.exp(-Math.pow((t - 0.44) / 0.055, 2.0));
            const peak2 = 0.28 * Math.exp(-Math.pow((t - 0.82) / 0.050, 2.0));
            const dip   = -0.22 * Math.exp(-Math.pow((t - 0.14) / 0.040, 2.0));
            const v = Math.max(0.12, Math.min(0.95, base + peak1 + peak2 + dip));
            pts.push({ x: plotL + t * plotW, y: plotB - v * plotH, t, v });
        }

        // Subtle translucent vertical column fill beneath the two peaks
        for (const pCenter of [0.44, 0.82])
        {
            const colX = plotL + pCenter * plotW;
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: colX, centerY: 0.5 * (targetY + plotB),
                widthPx: plotW * 0.085, heightPx: plotB - targetY, cornerRadiusPx: 3.0, gradientMode: 1.0,
                primaryColor: [1.0, 1.0, 1.0, 0.075], secondaryColor: [1.0, 1.0, 1.0, 0.01],
            });
        }

        // Draw segmented precision curve
        for (let i = 0; i < samples - 1; i++)
        {
            const a = pts[i], b = pts[i + 1];
            const isPeak = (a.y < targetY || b.y < targetY);
            const isDip  = (a.t > 0.10 && a.t < 0.19);
            const col = isPeak
                ? [0.96, 0.97, 0.99, 0.96]
                : (isDip ? [0.96, 0.60, 0.18, 0.92] : [0.46, 0.48, 0.54, 0.72]);
            GaugeComponents.appendOrientedBar(buf, a.x, a.y, b.x, b.y, isPeak ? 1.55 : 1.05, col, 0.3);
        }

        // Crisp circular highlight nodes at peak/dip edges
        for (const idx of [5, 8, 17, 21, 34, 38])
        {
            const p = pts[idx];
            if (!p) continue;
            const isAmber = idx <= 8;
            appendFilledDisc(buf, p.x, p.y, 2.6, isAmber ? [0.98, 0.62, 0.18, 1.0] : [0.97, 0.98, 1.0, 1.0]);
        }

        // X-axis time ticks
        const xLabels = desc.xLabels ?? ["06:00", "09:00", "12:00", "15:00", "18:00", "21:00"];
        for (let xi = 0; xi < xLabels.length; xi++)
        {
            const xPos = plotL + (xi / Math.max(1, xLabels.length - 1)) * plotW;
            GaugeComponents.appendText(buf, typeface, xLabels[xi], xPos, botY, 8.0, [0.44, 0.46, 0.50, 0.82], "center", 0.04);
        }
    },

    // Ref 1 (3821dd9a) + Ref 3 (9fd09253): Concentric circular HUD reticle + symmetrical metallic curved gauges + amber pointers + corner brackets
    appendCircularHudReticleStage(buf, typeface, desc)
    {
        const cx = desc.centerX, cy = desc.centerY;
        const r  = desc.radiusPx ?? 198.0;
        const w  = desc.frameWidthPx ?? (r * 2.55);
        const h  = desc.frameHeightPx ?? (r * 2.22);

        // Ultra-thin outer circular ring & secondary inner ring
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: r - 0.8, outerRadiusPx: r,
            startAngleRad: 0.0, sweepAngleRad: Math.PI * 2.0, roundCaps: false,
            startColor: [0.85, 0.87, 0.90, 0.14], endColor: [0.85, 0.87, 0.90, 0.14],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: r * 0.63 - 0.7, outerRadiusPx: r * 0.63,
            startAngleRad: 0.0, sweepAngleRad: Math.PI * 2.0, roundCaps: false,
            startColor: [0.92, 0.58, 0.22, 0.20], endColor: [0.85, 0.87, 0.90, 0.12],
        });

        // Symmetrical left & right brushed-metallic curved telemetry arc housings (Ref 1)
        const leftFrac  = Math.max(0.05, Math.min(1.0, desc.leftArcFrac01 ?? 0.62));
        const rightFrac = Math.max(0.05, Math.min(1.0, desc.rightArcFrac01 ?? 0.74));
        const arcInner  = r * 0.77;
        const arcOuter  = r * 0.84;

        // Left housing track + active fill
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: arcInner, outerRadiusPx: arcOuter,
            startAngleRad: Math.PI * 0.72, sweepAngleRad: Math.PI * 0.56, roundCaps: false,
            startColor: [0.22, 0.23, 0.25, 0.82], endColor: [0.15, 0.16, 0.18, 0.82],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: arcInner + 1.5, outerRadiusPx: arcOuter - 1.5,
            startAngleRad: Math.PI * 1.28 - Math.PI * 0.56 * leftFrac,
            sweepAngleRad: Math.PI * 0.56 * leftFrac, roundCaps: false,
            startColor: [0.68, 0.72, 0.76, 0.55], endColor: [0.94, 0.95, 0.98, 0.85],
        });

        // Right housing track + active fill
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: arcInner, outerRadiusPx: arcOuter,
            startAngleRad: -Math.PI * 0.28, sweepAngleRad: Math.PI * 0.56, roundCaps: false,
            startColor: [0.15, 0.16, 0.18, 0.82], endColor: [0.22, 0.23, 0.25, 0.82],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: arcInner + 1.5, outerRadiusPx: arcOuter - 1.5,
            startAngleRad: Math.PI * 0.28 - Math.PI * 0.56 * rightFrac,
            sweepAngleRad: Math.PI * 0.56 * rightFrac, roundCaps: false,
            startColor: [0.95, 0.58, 0.20, 0.88], endColor: [0.96, 0.97, 0.99, 0.78],
        });

        // Delicate secondary tick arcs inside left/right housings
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: r * 0.70, outerRadiusPx: r * 0.708,
            startAngleRad: Math.PI * 0.78, sweepAngleRad: Math.PI * 0.44, roundCaps: false,
            startColor: [0.85, 0.88, 0.92, 0.22], endColor: [0.85, 0.88, 0.92, 0.22],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: r * 0.70, outerRadiusPx: r * 0.708,
            startAngleRad: -Math.PI * 0.22, sweepAngleRad: Math.PI * 0.44, roundCaps: false,
            startColor: [0.85, 0.88, 0.92, 0.22], endColor: [0.85, 0.88, 0.92, 0.22],
        });

        // 4 subtle amber directional chevron pointers (Top, Bottom, Left, Right — Ref 1)
        const amber = [0.95, 0.56, 0.14, 0.92];
        GaugeComponents.appendChevronSignal(buf, cx, cy - r * 0.78, 5.2, 2.0, 3.6,  Math.PI * 0.5, 0.0, amber);
        GaugeComponents.appendChevronSignal(buf, cx, cy + r * 0.78, 5.2, 2.0, 3.6, -Math.PI * 0.5, 0.0, amber);
        GaugeComponents.appendChevronSignal(buf, cx - r * 0.56, cy, 5.2, 2.0, 3.6,  0.0,           0.0, amber);
        GaugeComponents.appendChevronSignal(buf, cx + r * 0.56, cy, 5.2, 2.0, 3.6,  Math.PI,       0.0, amber);

        // Horizontal hairline calibration rails extending left & right
        const railCol = [0.75, 0.78, 0.82, 0.22];
        GaugeComponents.appendOrientedBar(buf, cx - 0.5 * w + 10.0, cy, cx - r - 8.0, cy, 0.8, railCol, 0.0);
        GaugeComponents.appendOrientedBar(buf, cx + r + 8.0, cy, cx + 0.5 * w - 10.0, cy, 0.8, railCol, 0.0);

        // Ref 3 crisp technical corner brackets [ ]
        const bx0 = cx - 0.5 * w, bx1 = cx + 0.5 * w;
        const by0 = cy - 0.5 * h, by1 = cy + 0.5 * h;
        const bLen = 12.0;
        const brCol = [0.82, 0.85, 0.90, 0.34];
        GaugeComponents.appendOrientedBar(buf, bx0, by0, bx0 + bLen, by0, 1.1, brCol, 0.0);
        GaugeComponents.appendOrientedBar(buf, bx0, by0, bx0, by0 + bLen, 1.1, brCol, 0.0);
        GaugeComponents.appendOrientedBar(buf, bx1, by0, bx1 - bLen, by0, 1.1, brCol, 0.0);
        GaugeComponents.appendOrientedBar(buf, bx1, by0, bx1, by0 + bLen, 1.1, brCol, 0.0);
        GaugeComponents.appendOrientedBar(buf, bx0, by1, bx0 + bLen, by1, 1.1, brCol, 0.0);
        GaugeComponents.appendOrientedBar(buf, bx0, by1, bx0, by1 - bLen, 1.1, brCol, 0.0);
        GaugeComponents.appendOrientedBar(buf, bx1, by1, bx1 - bLen, by1, 1.1, brCol, 0.0);
        GaugeComponents.appendOrientedBar(buf, bx1, by1, bx1, by1 - bLen, 1.1, brCol, 0.0);

        // Clean left/right arc captions positioned inside the circular reticle frame (zero border clip)
        if (desc.leftLabel)
        {
            GaugeComponents.appendText(buf, typeface, desc.leftLabel, cx - r * 0.86, cy - r * 0.72, 8.6, [0.58, 0.60, 0.65, 0.90], "center", 0.08);
        }
        if (desc.rightLabel)
        {
            GaugeComponents.appendText(buf, typeface, desc.rightLabel, cx + r * 0.86, cy - r * 0.72, 8.6, [0.58, 0.60, 0.65, 0.90], "center", 0.08);
        }
    },

    // Ref 2 (1a277bc0) + Ref 4 (91eb6771): Top-Down X-Ray Drivetrain & Thermal TPMS Blueprint
    appendTopDownTpmsBlueprint(buf, typeface, desc)
    {
        const cx = desc.centerX, cy = desc.centerY;
        const s  = desc.scale ?? 1.0;
        const showDrivetrain = desc.showDrivetrain !== false;
        const scanPhase = desc.scanPhase ?? -1.0;

        const bodyW = 68.0 * s;
        const bodyH = 152.0 * s;

        // Wireframe body shell contour (crisp blueprint outline + greenhouse canopy)
        const wireCol = showDrivetrain ? [0.24, 0.72, 0.82, 0.42] : [0.68, 0.72, 0.78, 0.36];
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy, widthPx: bodyW, heightPx: bodyH, cornerRadiusPx: 26.0 * s,
            borderThicknessPx: 1.1, primaryColor: [0.055, 0.065, 0.072, 0.85], secondaryColor: wireCol,
        });
        // Cabin greenhouse inner wireframe ellipse
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy + 6.0 * s, widthPx: bodyW * 0.70, heightPx: bodyH * 0.56, cornerRadiusPx: 18.0 * s,
            borderThicknessPx: 0.9, primaryColor: [0.04, 0.05, 0.06, 0.0], secondaryColor: [wireCol[0], wireCol[1], wireCol[2], 0.28],
        });

        // Glowing emerald-cyan internal drivetrain schematic (Ref 2: front axle, propshaft, rear engine/transaxle)
        if (showDrivetrain)
        {
            const emGlow = [0.20, 0.92, 0.64, 0.86];
            const emSoft = [0.16, 0.76, 0.58, 0.38];
            const frontY = cy - 46.0 * s;
            const rearY  = cy + 44.0 * s;

            // Front steering rack & double-wishbone arms
            GaugeComponents.appendOrientedBar(buf, cx - 28.0 * s, frontY, cx + 28.0 * s, frontY, 2.2 * s, emGlow, 1.0);
            GaugeComponents.appendOrientedBar(buf, cx - 22.0 * s, frontY - 6.0 * s, cx - 8.0 * s, frontY, 1.2 * s, emSoft, 0.4);
            GaugeComponents.appendOrientedBar(buf, cx + 22.0 * s, frontY - 6.0 * s, cx + 8.0 * s, frontY, 1.2 * s, emSoft, 0.4);

            // Central torque tube / driveshaft
            GaugeComponents.appendOrientedBar(buf, cx, frontY, cx, rearY - 12.0 * s, 2.6 * s, emGlow, 1.0);

            // Mid/rear engine & transaxle glowing assembly
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cx, centerY: rearY - 6.0 * s, widthPx: 26.0 * s, heightPx: 36.0 * s, cornerRadiusPx: 5.0 * s,
                borderThicknessPx: 1.2, primaryColor: [0.14, 0.58, 0.42, 0.45], secondaryColor: emGlow,
                haloRadiusPx: 4.0 * s,
            });
            // Cylinder bank detail ribs
            for (let ri = -1; ri <= 1; ri++)
            {
                const ry = rearY - 6.0 * s + ri * 8.0 * s;
                GaugeComponents.appendOrientedBar(buf, cx - 10.0 * s, ry, cx + 10.0 * s, ry, 1.1 * s, emGlow, 0.4);
            }
            // Rear axle half-shafts
            GaugeComponents.appendOrientedBar(buf, cx - 28.0 * s, rearY + 4.0 * s, cx + 28.0 * s, rearY + 4.0 * s, 2.2 * s, emGlow, 1.0);
        }

        // 4 color-coded thermal/load tyres (cool cyan <-> warm amber-orange matching Refs 2 & 4)
        const wheels = desc.wheels ?? [
            { pressureBar: 2.54, treadTempC: 36.0 },
            { pressureBar: 2.54, treadTempC: 48.0 },
            { pressureBar: 2.52, treadTempC: 42.0 },
            { pressureBar: 2.54, treadTempC: 68.0 },
        ];
        const offsets = [
            { dx: -33.0 * s, dy: -46.0 * s, align: "right", tx: -46.0 * s }, // FL
            { dx:  33.0 * s, dy: -46.0 * s, align: "left",  tx:  46.0 * s }, // FR
            { dx: -33.0 * s, dy:  44.0 * s, align: "right", tx: -46.0 * s }, // RL
            { dx:  33.0 * s, dy:  44.0 * s, align: "left",  tx:  46.0 * s }, // RR
        ];
        for (let i = 0; i < 4; i++)
        {
            const wData = wheels[i] ?? { pressureBar: 2.54, treadTempC: 32.0 };
            const tempC = wData.treadTempC ?? wData.treadTemperatureCelsius ?? 32.0;
            const kpa   = Math.round((wData.pressureBar ?? 2.54) * 100.0);
            const hot01 = Math.max(0.0, Math.min(1.0, (tempC - 30.0) / 55.0));
            // Cool cyan (#38BDF8) -> Warm Amber/Orange (#F97316)
            const tireCol = desc.amberTyres
                ? [0.94, 0.54, 0.16, 0.92]
                : [0.18 + 0.78 * hot01, 0.74 - 0.24 * hot01, 0.92 - 0.76 * hot01, 0.95];

            const wx = cx + offsets[i].dx;
            const wy = cy + offsets[i].dy;
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: wx, centerY: wy, widthPx: 12.5 * s, heightPx: 30.0 * s, cornerRadiusPx: 4.0 * s,
                borderThicknessPx: 1.1, haloRadiusPx: 3.0 * s,
                primaryColor: [tireCol[0] * 0.35, tireCol[1] * 0.35, tireCol[2] * 0.35, 0.92],
                secondaryColor: tireCol,
            });

            if (desc.showCallouts !== false)
            {
                const tx = cx + offsets[i].tx;
                GaugeComponents.appendText(
                    buf, typeface, `${kpa} kPa`, tx, wy - 6.0, 9.2, [0.92, 0.94, 0.97, 0.96], offsets[i].align, 0.04);
                GaugeComponents.appendText(
                    buf, typeface, `${Math.round(tempC)} C`, tx, wy + 7.5, 8.6, [0.58, 0.61, 0.66, 0.90], offsets[i].align, 0.04);
            }
        }

        // Optional animated cyan laser-scan sweep bar (Ref 3)
        if (scanPhase >= 0.0)
        {
            const sweep01 = 0.5 + 0.5 * Math.sin(scanPhase * 1.6);
            const scanY   = (cy - 0.5 * bodyH) + sweep01 * bodyH;
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cx, centerY: scanY, widthPx: bodyW + 30.0 * s, heightPx: 6.0 * s, cornerRadiusPx: 3.0,
                haloRadiusPx: 8.0 * s,
                primaryColor: [0.22, 0.80, 1.00, 0.72], secondaryColor: [0.22, 0.80, 1.00, 0.0],
            });
            GaugeComponents.appendOrientedBar(buf, cx - 0.5 * bodyW - 14.0 * s, scanY, cx + 0.5 * bodyW + 14.0 * s, scanY, 1.5, [0.80, 0.96, 1.0, 0.96], 0.5);
        }
    },

    // Pure 360° Ultrasonic Sensor Range & Steering Arc HUD Overlay around the REAL 3D Top-Down Wireframe Vehicle (no fake 2D car!)
    appendUltrasonicSensorRadar(buf, typeface, desc)
    {
        const cx = desc.centerX, cy = desc.centerY;
        const r  = desc.radiusPx ?? 206.0;
        const steerDeg = Math.max(-35.0, Math.min(35.0, desc.steerDeg ?? desc.steerDegrees ?? 14.0));
        const obsDist  = desc.obstacleDistCm ?? 40.0;
        const obsProx  = Math.max(0.18, Math.min(0.95, 1.0 - (obsDist - 15.0) / 95.0));

        // 4 full 360° concentric ultrasonic range rings (25cm, 50cm, 75cm, 100cm) orbiting the real 3D vehicle!
        const ringRadii = [0.46, 0.64, 0.82, 1.00];
        const ringText  = ["25cm", "50cm", "75cm", "100cm"];
        for (let i = 0; i < 4; i++)
        {
            const rr = r * ringRadii[i];
            GaugeComponents.appendCircularArc(buf, {
                centerX: cx, centerY: cy, innerRadiusPx: rr - 0.9, outerRadiusPx: rr,
                startAngleRad: 0.0, sweepAngleRad: Math.PI * 2.0, roundCaps: false,
                startColor: [0.64, 0.74, 0.82, 0.14 + i * 0.03], endColor: [0.64, 0.74, 0.82, 0.14 + i * 0.03],
            });
            const lblAng = 0.62;
            GaugeComponents.appendText(
                buf, typeface, ringText[i],
                cx + Math.cos(lblAng) * rr + 8.0,
                cy + Math.sin(lblAng) * rr,
                8.4, [0.58, 0.64, 0.72, 0.90], "left", 0.04);
        }

        // Subtle cardinal bearing ticks around outer 100cm ring
        for (let ai = 0; ai < 12; ai++)
        {
            const a = ai * (Math.PI / 6.0);
            const r0 = r * 0.96, r1 = r * 1.01;
            GaugeComponents.appendOrientedBar(
                buf, cx + Math.cos(a) * r0, cy + Math.sin(a) * r0,
                cx + Math.cos(a) * r1, cy + Math.sin(a) * r1,
                0.8, [0.58, 0.64, 0.72, 0.32], 0.0);
        }

        // Top graduated steering angle arc + crimson active steering sweep & radial pointer ray
        const steerR = r * 1.08;
        const tickCount = 29;
        for (let ti = 0; ti < tickCount; ti++)
        {
            const frac = (ti / (tickCount - 1)) * 2.0 - 1.0;
            const ang  = -Math.PI * 0.5 + frac * 0.58;
            const major = (ti % 4 === 0);
            const r0 = steerR - (major ? 7.5 : 4.2);
            const r1 = steerR + 2.0;
            GaugeComponents.appendOrientedBar(
                buf,
                cx + Math.cos(ang) * r0, cy + Math.sin(ang) * r0,
                cx + Math.cos(ang) * r1, cy + Math.sin(ang) * r1,
                major ? 1.1 : 0.7, [0.66, 0.70, 0.76, major ? 0.54 : 0.28], 0.0);
        }

        const steerSweep = (steerDeg / 35.0) * 0.54;
        const crimson = [0.92, 0.16, 0.26, 0.96];
        if (Math.abs(steerSweep) > 0.01)
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: cx, centerY: cy, innerRadiusPx: steerR - 8.5, outerRadiusPx: steerR + 1.0,
                startAngleRad: steerSweep > 0 ? -Math.PI * 0.5 : -Math.PI * 0.5 + steerSweep,
                sweepAngleRad: Math.abs(steerSweep), roundCaps: false,
                startColor: crimson, endColor: [0.98, 0.24, 0.34, 0.96],
            });
        }
        GaugeComponents.appendOrientedBar(buf, cx, cy - steerR - 8.0, cx, cy - steerR + 6.0, 1.4, crimson, 0.0);
        const needleAng = -Math.PI * 0.5 + steerSweep;
        GaugeComponents.appendOrientedBar(
            buf,
            cx + Math.cos(needleAng) * (r * 0.54), cy + Math.sin(needleAng) * (r * 0.54),
            cx + Math.cos(needleAng) * (steerR + 2.0), cy + Math.sin(needleAng) * (steerR + 2.0),
            1.3, crimson, 0.0);

        // Top Steer XX° readout
        GaugeComponents.appendText(buf, typeface, "Steer", cx - 10.0, cy - steerR - 18.0, 9.6, [0.60, 0.62, 0.68, 0.92], "right", 0.04);
        GaugeComponents.appendText(buf, typeface, `${Math.round(Math.abs(steerDeg))}°`, cx + 8.0, cy - steerR - 18.0, 14.0, [0.96, 0.97, 0.99, 1.0], "left", 0.04);

        // Forward emerald LiDAR & clear-zone arc
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: r * 0.56, outerRadiusPx: r * 0.94,
            startAngleRad: -Math.PI * 0.66, sweepAngleRad: Math.PI * 0.32, roundCaps: false,
            startColor: [0.16, 0.86, 0.60, 0.14], endColor: [0.16, 0.86, 0.60, 0.06],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: r * 0.93, outerRadiusPx: r * 0.955,
            startAngleRad: -Math.PI * 0.66, sweepAngleRad: Math.PI * 0.32, roundCaps: false,
            startColor: [0.18, 0.90, 0.64, 0.72], endColor: [0.18, 0.90, 0.64, 0.72],
        });

        // Active crimson ultrasonic obstacle detection wedge on front-left sector
        const obsR0 = r * 0.54;
        const obsR1 = r * (0.60 + 0.32 * obsProx);
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: obsR0, outerRadiusPx: obsR1,
            startAngleRad: -Math.PI * 0.86, sweepAngleRad: 0.42, roundCaps: false,
            startColor: [0.88, 0.14, 0.22, 0.22], endColor: [0.96, 0.20, 0.30, 0.38],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: obsR1 - 2.0, outerRadiusPx: obsR1,
            startAngleRad: -Math.PI * 0.86, sweepAngleRad: 0.42, roundCaps: false,
            startColor: crimson, endColor: crimson,
        });

        // Rear amber proximity sensor arc
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: r * 0.54, outerRadiusPx: r * 0.76,
            startAngleRad: Math.PI * 0.35, sweepAngleRad: Math.PI * 0.30, roundCaps: false,
            startColor: [0.96, 0.58, 0.16, 0.24], endColor: [0.96, 0.58, 0.16, 0.12],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: r * 0.75, outerRadiusPx: r * 0.77,
            startAngleRad: Math.PI * 0.35, sweepAngleRad: Math.PI * 0.30, roundCaps: false,
            startColor: [0.96, 0.60, 0.16, 0.86], endColor: [0.96, 0.60, 0.16, 0.86],
        });

        // Bottom linear compass heading (117° SE) positioned cleanly below outer ring (zero overlap with 3D vehicle!)
        const heading = Math.round(desc.headingDeg ?? 117);
        const compY = cy + r + 24.0;
        GaugeComponents.appendText(buf, typeface, `${heading}° SE`, cx, compY - 14.0, 11.0, [0.95, 0.96, 0.98, 1.0], "center", 0.06);
        for (let ci = -12; ci <= 12; ci++)
        {
            const tx = cx + ci * 10.5;
            const maj = (ci % 4 === 0);
            GaugeComponents.appendOrientedBar(buf, tx, compY - (maj ? 5.5 : 2.8), tx, compY + 3.0, maj ? 1.1 : 0.7, [0.58, 0.60, 0.66, maj ? 0.55 : 0.28], 0.0);
        }
        appendFilledDisc(buf, cx, compY + 1.0, 3.0, crimson);
    },

    // Precision Vehicle-Free Artificial-Horizon Pitch / Roll Inclinometer (clean graduated scale, tilting horizon, sweep arc)
    appendVehicleAttitudeInclinometer(buf, typeface, desc)
    {
        const cx = desc.centerX, cy = desc.centerY;
        const r  = desc.radiusPx ?? 58.0;
        const angleRad = desc.angleRad ?? 0.0;
        const isPitch  = desc.mode === "pitch";
        const crimson  = [0.92, 0.18, 0.28, 0.96];
        const accent   = isPitch ? [0.96, 0.62, 0.14, 0.96] : crimson;

        // Matte obsidian instrument housing with hairline ring
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy, widthPx: r * 2.0, heightPx: r * 2.0, cornerRadiusPx: r,
            borderThicknessPx: 1.0,
            primaryColor: [0.065, 0.068, 0.074, 0.98], secondaryColor: [1.0, 1.0, 1.0, 0.075],
        });

        // Subtle inner precision reticle ring
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: r - 14.5, outerRadiusPx: r - 13.5,
            startAngleRad: 0.0, sweepAngleRad: Math.PI * 2.0, roundCaps: false,
            startColor: [1.0, 1.0, 1.0, 0.06], endColor: [1.0, 1.0, 1.0, 0.06],
        });

        // Graduated left & right degree tick scales (-30 deg .. +30 deg, major at 0 / +-15 / +-30)
        for (let side = -1; side <= 1; side += 2)
        {
            for (let ti = -6; ti <= 6; ti++)
            {
                const a = (side < 0 ? Math.PI : 0.0) + ti * (5.0 * Math.PI / 180.0);
                const maj = (ti % 3 === 0);
                const r0 = r - (ti === 0 ? 13.0 : (maj ? 10.0 : 6.5));
                const r1 = r - 2.0;
                GaugeComponents.appendOrientedBar(
                    buf,
                    cx + Math.cos(a) * r0, cy + Math.sin(a) * r0,
                    cx + Math.cos(a) * r1, cy + Math.sin(a) * r1,
                    ti === 0 ? 1.4 : (maj ? 1.0 : 0.7),
                    ti === 0 ? accent : [0.58, 0.60, 0.66, maj ? 0.52 : 0.26], 0.0);
            }
        }

        // Active tilt sweep arc from 0 deg datum to live angleRad on both edges
        if (Math.abs(angleRad) > 0.008)
        {
            const a0 = Math.min(0.0, angleRad);
            const sw = Math.abs(angleRad);
            GaugeComponents.appendCircularArc(buf, {
                centerX: cx, centerY: cy, innerRadiusPx: r - 13.5, outerRadiusPx: r - 9.0,
                startAngleRad: a0, sweepAngleRad: sw, roundCaps: true,
                startColor: accent, endColor: accent,
            });
            GaugeComponents.appendCircularArc(buf, {
                centerX: cx, centerY: cy, innerRadiusPx: r - 13.5, outerRadiusPx: r - 9.0,
                startAngleRad: Math.PI + a0, sweepAngleRad: sw, roundCaps: true,
                startColor: accent, endColor: accent,
            });
        }

        // Fixed center datum crosshair & zero-reference ticks
        GaugeComponents.appendOrientedBar(buf, cx - 8.0, cy, cx + 8.0, cy, 0.8, [1.0, 1.0, 1.0, 0.24], 0.0);
        GaugeComponents.appendOrientedBar(buf, cx, cy - 8.0, cx, cy + 8.0, 0.8, [1.0, 1.0, 1.0, 0.24], 0.0);

        // Dynamic tilting artificial horizon bar with luminous end pointers (no vehicle silhouette!)
        const c = Math.cos(angleRad), s = Math.sin(angleRad);
        const hInner = 16.0;
        const hOuter = r - 13.0;
        GaugeComponents.appendOrientedBar(
            buf, cx - c * hOuter, cy - s * hOuter, cx - c * hInner, cy - s * hInner,
            1.7, accent, 0.4);
        GaugeComponents.appendOrientedBar(
            buf, cx + c * hInner, cy + s * hInner, cx + c * hOuter, cy + s * hOuter,
            1.7, accent, 0.4);
        appendFilledDisc(buf, cx - c * hOuter, cy - s * hOuter, 2.3, accent);
        appendFilledDisc(buf, cx + c * hOuter, cy + s * hOuter, 2.3, accent);

        // Crisp center numeric degree readout & mode label
        const degVal = Math.round(angleRad * 180.0 / Math.PI);
        GaugeComponents.appendText(
            buf, typeface, isPitch ? "PITCH" : "ROLL",
            cx, cy - r * 0.46, 8.2, [0.54, 0.56, 0.62, 0.90], "center", 0.14);
        GaugeComponents.appendText(
            buf, typeface, `${degVal >= 0 ? "+" : ""}${degVal}°`,
            cx, cy + 5.0, 18.0, [0.96, 0.97, 0.99, 1.0], "center", 0.02);
        GaugeComponents.appendText(
            buf, typeface, "0° LEVEL",
            cx, cy + r * 0.54, 7.6, [0.44, 0.46, 0.52, 0.82], "center", 0.08);
    },

    // Clean Obsidian 2x2 Per-Wheel Tyre Thermal & TPMS Telemetry Grid (replaces 2D car silhouette diagrams!)
    appendWheelThermalGrid(buf, typeface, desc)
    {
        const cx = desc.centerX, cy = desc.centerY, w = desc.widthPx, h = desc.heightPx;
        this.appendSurfaceContainer(buf, {
            centerX: cx, centerY: cy, widthPx: w, heightPx: h, cornerRadiusPx: 20.0,
            primaryTint: [0.075, 0.078, 0.085, 0.98],
        });

        const left = cx - 0.5 * w;
        const top  = cy - 0.5 * h;
        const title = desc.title ?? "Tyre Thermal & TPMS";
        const badge = desc.badge ?? "AWD 42:58";
        GaugeComponents.appendText(buf, typeface, title, left + 18.0, top + 24.0, 12.6, [0.94, 0.95, 0.97, 1.0], "left", 0.02);
        GaugeComponents.appendText(buf, typeface, badge, left + w - 18.0, top + 24.0, 9.6, [0.22, 0.86, 0.66, 0.95], "right", 0.06);

        const wheels = desc.wheels ?? [
            { tag: "FL", kpa: 238, tempC: 84, load01: 0.72 },
            { tag: "FR", kpa: 238, tempC: 86, load01: 0.76 },
            { tag: "RL", kpa: 235, tempC: 82, load01: 0.68 },
            { tag: "RR", kpa: 236, tempC: 83, load01: 0.70 },
        ];

        const gap = 10.0;
        const padX = 16.0;
        const headerH = 38.0;
        const cellW = (w - padX * 2.0 - gap) * 0.5;
        const cellH = (h - headerH - 16.0 - gap) * 0.5;

        for (let i = 0; i < 4; i++)
        {
            const col = i % 2;
            const row = Math.floor(i / 2);
            const cellCx = left + padX + cellW * 0.5 + col * (cellW + gap);
            const cellCy = top + headerH + cellH * 0.5 + row * (cellH + gap);
            const item = wheels[i];
            const t01 = Math.max(0.0, Math.min(1.0, ((item.tempC ?? 78) - 45.0) / 55.0));
            const thermalCol = t01 > 0.65
                ? [0.96, 0.54, 0.16, 0.96]
                : (t01 > 0.35 ? [0.22, 0.86, 0.66, 0.96] : [0.16, 0.74, 0.96, 0.96]);

            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cellCx, centerY: cellCy, widthPx: cellW, heightPx: cellH, cornerRadiusPx: 14.0,
                borderThicknessPx: 1.0,
                primaryColor: [0.105, 0.110, 0.120, 0.96], secondaryColor: [1.0, 1.0, 1.0, 0.055],
            });

            const cLeft  = cellCx - cellW * 0.5 + 11.0;
            const cRight = cellCx + cellW * 0.5 - 11.0;
            const compact = (cellH < 78.0);
            const tagY   = cellCy - cellH * 0.5 + (compact ? 14.0 : 18.0);
            const valY   = compact ? (cellCy + 4.0) : (cellCy + 6.0);
            const valSz  = compact ? 11.8 : 15.0;
            GaugeComponents.appendText(buf, typeface, item.tag, cLeft, tagY, compact ? 8.4 : 9.6, [0.58, 0.60, 0.66, 0.92], "left", 0.08);
            GaugeComponents.appendText(buf, typeface, `${Math.round(item.tempC ?? 82)}°C`, cRight, tagY, compact ? 8.8 : 10.2, thermalCol, "right", 0.03);
            GaugeComponents.appendText(buf, typeface, `${Math.round(item.kpa ?? 238)} kPa`, cLeft, valY, valSz, [0.95, 0.96, 0.98, 1.0], "left", 0.02);

            // Clean thermal load indicator bar
            const barW = cellW - 22.0;
            const barY = cellCy + cellH * 0.5 - (compact ? 8.0 : 12.0);
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cellCx, centerY: barY, widthPx: barW, heightPx: 4.0, cornerRadiusPx: 2.0,
                borderThicknessPx: 0.0, primaryColor: [0.18, 0.19, 0.21, 0.92], secondaryColor: [0, 0, 0, 0],
            });
            const fillW = Math.max(8.0, barW * Math.max(0.18, Math.min(1.0, item.load01 ?? t01)));
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cLeft + fillW * 0.5, centerY: barY, widthPx: fillW, heightPx: 4.0, cornerRadiusPx: 2.0,
                borderThicknessPx: 0.0, primaryColor: thermalCol, secondaryColor: [0, 0, 0, 0],
            });
        }
    },

    // Smooth Multi-Zone Cabin Thermal Heatmap Overlay (16°C Arctic Cyan -> 21°C Neutral Emerald -> 28°C Warm Amber/Crimson)
    appendCabinThermalHeatmap(buf, typeface, desc)
    {
        const cx = desc.centerX, cy = desc.centerY, w = desc.widthPx, h = desc.heightPx;
        const left = cx - 0.5 * w;
        const top  = cy - 0.5 * h;

        const driverC    = desc.driverTempC ?? 20.5;
        const passengerC = desc.passengerTempC ?? 21.5;
        const rearC      = desc.rearTempC ?? (0.5 * (driverC + passengerC));
        const drvHeat    = desc.driverSeatHeat ?? 0;
        const pasHeat    = desc.passengerSeatHeat ?? 0;
        const fan01      = Math.max(0.15, Math.min(1.0, (desc.fanLevel ?? 3) / 7.0));

        // Continuous physical thermal color ramp: 16°C (deep cyan) -> 20°C (aqua) -> 22°C (emerald) -> 25°C (amber) -> 28°C (coral-red)
        const tempToRgb = (tC) => {
            const u = Math.max(0.0, Math.min(1.0, (tC - 16.0) / 12.0));
            if (u < 0.35)
            {
                const k = u / 0.35;
                return [0.06 + 0.08 * k, 0.62 + 0.22 * k, 0.96 - 0.04 * k];
            }
            if (u < 0.62)
            {
                const k = (u - 0.35) / 0.27;
                return [0.14 + 0.42 * k, 0.84 + 0.02 * k, 0.92 - 0.50 * k];
            }
            const k = (u - 0.62) / 0.38;
            return [0.56 + 0.40 * k, 0.86 - 0.58 * k, 0.42 - 0.26 * k];
        };

        const appendThermalPlume = (px, py, radiusPx, tC, intensity) => {
            const rgb = tempToRgb(tC);
            const rings = [
                { r: radiusPx * 1.00, a: 0.07 * intensity },
                { r: radiusPx * 0.78, a: 0.12 * intensity },
                { r: radiusPx * 0.56, a: 0.18 * intensity },
                { r: radiusPx * 0.36, a: 0.24 * intensity },
                { r: radiusPx * 0.19, a: 0.28 * intensity },
            ];
            for (const rg of rings)
            {
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: px, centerY: py, widthPx: rg.r * 2.0, heightPx: rg.r * 1.75, cornerRadiusPx: rg.r * 0.88,
                    borderThicknessPx: 0.0,
                    primaryColor: [rgb[0], rgb[1], rgb[2], rg.a],
                    secondaryColor: [0, 0, 0, 0],
                });
            }
        };

        // 4 Cabin Thermal Zones overlaid directly onto the top-down 3D X-Ray cabin cutaway
        const zFrontY = cy - h * 0.12;
        const zRearY  = cy + h * 0.20;
        const zLeftX  = cx - w * 0.18;
        const zRightX = cx + w * 0.18;
        const baseR   = Math.min(w, h) * 0.30;

        // Driver Front Zone
        appendThermalPlume(zLeftX, zFrontY, baseR * (0.95 + 0.20 * fan01), driverC, 1.0);
        // Passenger Front Zone
        appendThermalPlume(zRightX, zFrontY, baseR * (0.95 + 0.20 * fan01), passengerC, 1.0);
        // Rear Left & Rear Right Blended Cabin Zones
        appendThermalPlume(zLeftX, zRearY, baseR * 0.84, 0.65 * driverC + 0.35 * rearC, 0.80);
        appendThermalPlume(zRightX, zRearY, baseR * 0.84, 0.65 * passengerC + 0.35 * rearC, 0.80);

        // Radiant Seat Heater Core Plumes when active
        if (drvHeat > 0)
            appendThermalPlume(zLeftX, zFrontY + 14.0, baseR * 0.44, 24.5 + drvHeat * 1.2, 0.85 + drvHeat * 0.15);
        if (pasHeat > 0)
            appendThermalPlume(zRightX, zFrontY + 14.0, baseR * 0.44, 24.5 + pasHeat * 1.2, 0.85 + pasHeat * 0.15);

        // Clean Zone Thermal Callout Pills
        const drawZonePill = (px, py, label, tempVal, heatLvl) => {
            const rgb = tempToRgb(tempVal);
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: px, centerY: py, widthPx: 98.0, heightPx: 44.0, cornerRadiusPx: 14.0,
                borderThicknessPx: 1.0,
                primaryColor: [0.06, 0.065, 0.072, 0.82],
                secondaryColor: [rgb[0], rgb[1], rgb[2], 0.55],
            });
            GaugeComponents.appendText(buf, typeface, label, px, py - 7.0, 8.2, [0.64, 0.66, 0.72, 0.95], "center", 0.08);
            const heatTxt = heatLvl > 0 ? ` · H${heatLvl}` : "";
            GaugeComponents.appendText(buf, typeface, `${tempVal.toFixed(1)}°C${heatTxt}`, px, py + 11.0, 12.2, [rgb[0], rgb[1], rgb[2], 1.0], "center", 0.02);
        };

        drawZonePill(zLeftX, zFrontY, "DRIVER", driverC, drvHeat);
        drawZonePill(zRightX, zFrontY, "PASSENGER", passengerC, pasHeat);
        drawZonePill(zLeftX, zRearY + 6.0, "REAR L", 0.65 * driverC + 0.35 * rearC, 0);
        drawZonePill(zRightX, zRearY + 6.0, "REAR R", 0.65 * passengerC + 0.35 * rearC, 0);

        // Bottom Thermal Spectrum Legend Bar (16°C -> 22°C -> 28°C)
        const legW = Math.min(w - 56.0, 340.0);
        const legY = top + h - 22.0;
        const segCount = 12;
        const segW = legW / segCount;
        for (let si = 0; si < segCount; si++)
        {
            const tSample = 16.0 + (si + 0.5) * (12.0 / segCount);
            const rgb = tempToRgb(tSample);
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cx - legW * 0.5 + (si + 0.5) * segW, centerY: legY,
                widthPx: segW + 1.0, heightPx: 6.0, cornerRadiusPx: 3.0,
                borderThicknessPx: 0.0,
                primaryColor: [rgb[0], rgb[1], rgb[2], 0.92],
                secondaryColor: [0, 0, 0, 0],
            });
        }
        GaugeComponents.appendText(buf, typeface, "16°C COOL", cx - legW * 0.5, legY - 11.0, 8.2, [0.16, 0.78, 0.98, 0.92], "left", 0.06);
        GaugeComponents.appendText(buf, typeface, "22°C BALANCED", cx, legY - 11.0, 8.2, [0.34, 0.88, 0.68, 0.92], "center", 0.06);
        GaugeComponents.appendText(buf, typeface, "28°C WARM", cx + legW * 0.5, legY - 11.0, 8.2, [0.96, 0.42, 0.24, 0.92], "right", 0.06);
    },

    // Ref 4 (91eb6771): Topographic Wireframe Elevation Ridge + Barometric / Altitude Telemetry Card
    appendTopographicElevationCard(buf, typeface, desc)
    {
        const cx = desc.centerX, cy = desc.centerY, w = desc.widthPx, h = desc.heightPx;
        this.appendSurfaceContainer(buf, {
            centerX: cx, centerY: cy, widthPx: w, heightPx: h, cornerRadiusPx: 20.0,
            primaryTint: [0.075, 0.078, 0.085, 0.98],
        });

        const leftX = cx - 0.5 * w + 18.0;
        const topY  = cy - 0.5 * h + 18.0;

        // Glowing amber wireframe topographic mountain ridges (Ref 4)
        const baseY = topY + 50.0;
        const ridgeW = w - 36.0;
        for (let layer = 0; layer < 4; layer++)
        {
            const ly   = baseY - layer * 7.0;
            const peak = 28.0 - layer * 5.0;
            const colA = layer === 0 ? [0.95, 0.62, 0.22, 0.88] : [0.76, 0.56, 0.30, 0.42 - layer * 0.07];
            const colB = [0.40, 0.42, 0.48, 0.22];
            GaugeComponents.appendQuadraticBezier(
                buf, leftX, ly, leftX + ridgeW * 0.36, ly - peak, leftX + ridgeW * 0.64, ly - peak * 0.35, 1.1, colA, colB);
            GaugeComponents.appendQuadraticBezier(
                buf, leftX + ridgeW * 0.42, ly - peak * 0.30, leftX + ridgeW * 0.68, ly - peak * 0.85, leftX + ridgeW, ly, 1.0, colA, colB);
        }

        // Crisp split-tone barometric pressure & elevation readouts (Ref 4)
        const pressure = desc.pressureKpa ?? "97.5";
        const altitude = desc.altitudeM ?? "36.4";
        GaugeComponents.appendText(buf, typeface, pressure, leftX, baseY + 26.0, 17.5, [0.95, 0.96, 0.98, 1.0], "left", 0.02);
        GaugeComponents.appendText(buf, typeface, "kPa", leftX + 46.0, baseY + 28.0, 10.2, [0.54, 0.56, 0.62, 0.90], "left", 0.04);
        GaugeComponents.appendText(buf, typeface, "Barometric Pressure", leftX, baseY + 42.0, 8.6, [0.46, 0.48, 0.54, 0.88], "left", 0.04);

        GaugeComponents.appendText(buf, typeface, altitude, leftX, baseY + 68.0, 17.5, [0.95, 0.96, 0.98, 1.0], "left", 0.02);
        GaugeComponents.appendText(buf, typeface, "M", leftX + 46.0, baseY + 70.0, 10.2, [0.54, 0.56, 0.62, 0.90], "left", 0.04);
        GaugeComponents.appendText(buf, typeface, "Altitude", leftX, baseY + 84.0, 8.6, [0.46, 0.48, 0.54, 0.88], "left", 0.04);
    },
};
