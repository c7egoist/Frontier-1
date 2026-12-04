/*============================================================================================================================================
                                                CLUSTERLAYERANALYZER.JS
============================================================================================================================================*/
// 🧩 Semantic layer classifier, spatial bounds analyzer, 2D primitive hit-tester & live override filter for the 4 Slang RPM Cluster Pages

import { InstrumentPrimitiveBuffer, PrimitiveCategory } from "../Runtime/ProceduralTypefaceBuilder.js";

export const ClusterPageCatalogue = Object.freeze([
    {
        themeId: 0,
        slug: "sport-chrono-gforce",
        code: "01",
        title: "Sport Chrono & G-Meter",
        shortName: "Sport Chrono G-Meter",
        subtitle: "Left Concentric Sport Dial · Flanking Arcs · G-Meter",
        description: "Matte obsidian single sport dial with floating coral perimeter needle, curved coolant/fuel flank bars, R-N-1 gear row, and dedicated 3-ring G-Meter.",
        defaultRpm: 0,
        defaultSpeedKph: 0,
        defaultGear: 0,
        defaultProfile: 1,
    },
    {
        themeId: 1,
        slug: "apex-hockey-ribbon",
        code: "02",
        title: "Apex Hockey-Stick Ribbon",
        shortName: "Apex Hockey Ribbon",
        subtitle: "Curved-to-Linear Dot-Matrix Ramp · Octagonal Gear",
        description: "Track-focused curved hockey-stick RPM ramp with blazing frontier cursor bar, crimson digital RPM box, elliptical drive-mode drum, and giant octagonal gear.",
        defaultRpm: 0,
        defaultSpeedKph: 0,
        defaultGear: 0,
        defaultProfile: 2,
    },
    {
        themeId: 2,
        slug: "luxury-filigree-medallion",
        code: "03",
        title: "Luxury Filigree Medallion",
        shortName: "Luxury Filigree",
        subtitle: "18k Champagne-Gold & Midnight Mandala Guilloché",
        description: "Horological watch-case medallion featuring procedural sapphire-to-champagne-gold guilloché filigree, diamond-white needle, and hairline ivory numerals.",
        defaultRpm: 0,
        defaultSpeedKph: 0,
        defaultGear: 0,
        defaultProfile: 0,
    },
    {
        themeId: 3,
        slug: "cobalt-dual-dial",
        code: "04",
        title: "Cobalt Dual-Dial Showcase",
        shortName: "Cobalt Dual-Dial",
        subtitle: "Electric-Blue Radar Fans · Dual Digital Dials & ISO Telltales",
        description: "Chamfered midnight-cobalt binnacle with dual 0–180 km/h and 0–9000 RPM radar-fan dials, outer fuel/coolant arcs, and 8 ISO telltales.",
        defaultRpm: 0,
        defaultSpeedKph: 0,
        defaultGear: 0,
        defaultProfile: 1,
    },
    {
        themeId: 4,
        slug: "grand-tourer-quad-wing",
        code: "05",
        title: "Grand Tourer 10K Quad-Wing",
        shortName: "GT 10K Quad-Wing",
        subtitle: "Brushed-Titanium 0–10K Tach · 4 Concentric Fluid & Fuel Wings",
        description: "Machined gunmetal-titanium 0–10,000 RPM central tachometer with glowing bezel pips, ice-blue sword needle, MPH + R-N-1 + Trip A center stack, and 4 concentric coolant/fuel/oil-temp/oil-pressure wings.",
        defaultRpm: 0,
        defaultSpeedKph: 0,
        defaultGear: 0,
        defaultProfile: 1,
    },
]);

export const ClusterLayerDefinitions = Object.freeze([
    {
        id: "layer-backdrop",
        name: "Binnacle & Dial Backdrop",
        shortLabel: "Backdrop",
        filterGroup: "Backdrop",
        icon: "layers",
        description: "Base OLED / leather binnacle canvas, radial vignettes, and recessed dial housings.",
    },
    {
        id: "layer-header-status",
        name: "Header, Mode & Telltales",
        shortLabel: "Status & Lamps",
        filterGroup: "Telemetry",
        icon: "telltale",
        description: "Top status bar, drive profile indicator, turn chevrons, PRNDM selector, and ISO telltale pictograms.",
    },
    {
        id: "layer-rpm-scale",
        name: "RPM Scale, Arcs & Ticks",
        shortLabel: "RPM Scale",
        filterGroup: "Scales",
        icon: "ticks",
        description: "Unlit tachometer track rings, polar tick marks, redline warning sectors, and RPM scale numerals.",
    },
    {
        id: "layer-rpm-sweep",
        name: "Active RPM Sweep & Needle",
        shortLabel: "RPM Needle & Sweep",
        filterGroup: "Scales",
        icon: "needle",
        description: "Dynamic illuminated RPM sweep arc/ribbon, peak-hold marker, and tapered/frontier tachometer needle.",
    },
    {
        id: "layer-speed-gear",
        name: "Speedometer & Gear Readout",
        shortLabel: "Speed & Gear",
        filterGroup: "Readouts",
        icon: "speed",
        description: "Primary digital speed readout, speed halo/dial, KM/H or MPH unit typography, and active gear display.",
    },
    {
        id: "layer-aux-telemetry",
        name: "Boost, Thermal, Fuel & G-Load",
        shortLabel: "Aux Telemetry",
        filterGroup: "Telemetry",
        icon: "telemetry",
        description: "Turbo boost, throttle/brake bars, coolant & oil temperatures, fuel reserve meter, chassis silhouette, and G-Meter.",
    },
]);

export const PrimitiveCategoryNames = Object.freeze({
    [PrimitiveCategory.RoundedBox]:            "RoundedBox (SDF 0)",
    [PrimitiveCategory.SweptCircularArc]:      "SweptCircularArc (SDF 1)",
    [PrimitiveCategory.PolarTickRing]:         "PolarTickRing (SDF 2)",
    [PrimitiveCategory.TaperedNeedle]:         "TaperedNeedle (SDF 3)",
    [PrimitiveCategory.ChevronSignal]:         "ChevronSignal (SDF 4)",
    [PrimitiveCategory.QuadraticBezierCurve]:  "QuadraticBezier (SDF 5)",
    [PrimitiveCategory.MsdfCharacter]:         "MsdfCharacter (SDF 6)",
    [PrimitiveCategory.SegmentedMeter]:        "SegmentedMeter (SDF 7)",
    [PrimitiveCategory.CollimatedReticle]:     "CollimatedReticle (SDF 8)",
    [PrimitiveCategory.OscilloscopeStrip]:     "OscilloscopeStrip (SDF 9)",
    [PrimitiveCategory.AuxiliaryCameraRegion]: "AuxCameraRegion (SDF 10)",
    [PrimitiveCategory.ChassisThermalZone]:    "ChassisSilhouette (SDF 11)",
    [PrimitiveCategory.ComplicationGlyph]:     "ComplicationGlyph (SDF 12)",
});

export function createDefaultLayerOverride()
{
    return {
        offsetX: 0.0,
        offsetY: 0.0,
        scalePct: 100.0,
        opacityPct: 100.0,
        haloDeltaPx: 0.0,
        tintEnabled: false,
        tintHex: "#ffb454",
    };
}

function parseHexToRgb01(hex)
{
    const clean = String(hex || "#ffb454").replace("#", "");
    if (clean.length !== 6) return [1.0, 0.706, 0.329];
    const n = parseInt(clean, 16);
    if (!Number.isFinite(n)) return [1.0, 0.706, 0.329];
    return [((n >> 16) & 255) / 255.0, ((n >> 8) & 255) / 255.0, (n & 255) / 255.0];
}

function classifyClusterPrimitive(themeId, rawIndex, d, base, bootOverlayStartIndex = -1)
{
    if (bootOverlayStartIndex >= 0 && rawIndex >= bootOverlayStartIndex)
        return "layer-header-status";

    const cx  = d[base + 0];
    const cy  = d[base + 1];
    const hx  = d[base + 2];
    const hy  = d[base + 3];
    const w   = hx * 2.0;
    const h   = hy * 2.0;
    const cat = Math.round(d[base + 12]);
    const p0z = d[base + 14];
    const p0w = d[base + 15];
    const p1y = d[base + 17];
    const p1z = d[base + 18];
    const p1w = d[base + 19];

    // Theme 0: Sport Chrono & G-Meter
    if (themeId === 0)
    {
        if (cat === PrimitiveCategory.RoundedBox && (w >= 1100 || (w >= 350 && h >= 350)))
            return "layer-backdrop";
        if (cx > 1200 || (cx > 290 && cx < 462 && cy < 138))
            return "layer-header-status";
        if ((cat === PrimitiveCategory.SweptCircularArc && p0w >= 270.0) ||
            cx >= 760.0 || cx < 135.0 || (cx > 615.0 && cx < 760.0))
            return "layer-aux-telemetry";
        if (cat === PrimitiveCategory.TaperedNeedle)
            return "layer-rpm-sweep";
        if (cat === PrimitiveCategory.SweptCircularArc && p1z >= 4.0)
            return "layer-rpm-sweep";
        const distDial = Math.hypot(cx - 376.0, cy - 248.0);
        if (cat === PrimitiveCategory.SweptCircularArc || distDial > 154.0)
            return "layer-rpm-scale";
        return "layer-speed-gear";
    }

    // Theme 1: Apex Hockey-Stick Ribbon
    if (themeId === 1)
    {
        if (cat === PrimitiveCategory.RoundedBox && (w >= 1100 || (cy > 420 && w >= 500) || (cx > 1040 && cy < 165 && w >= 160)))
            return "layer-backdrop";
        if ((cx >= 300 && cx <= 390 && cy >= 220 && cy <= 405) || (cx < 290 && cy > 410))
            return "layer-header-status";
        if (cx < 275 && cy < 190)
            return "layer-aux-telemetry";
        if (cy < 265 || (cx < 380 && cy < 415))
        {
            const dotPitch = p1w;
            const halo     = p1y;
            if (dotPitch > 2.0 || halo > 0.5 || (cx > 1040 && cy < 160 && cat === PrimitiveCategory.MsdfCharacter))
                return "layer-rpm-sweep";
            return "layer-rpm-scale";
        }
        return "layer-speed-gear";
    }

    // Theme 2: Luxury Filigree Medallion
    if (themeId === 2)
    {
        if (cat === PrimitiveCategory.RoundedBox && p1y < 3.0)
            return "layer-backdrop";
        if (cat === PrimitiveCategory.SweptCircularArc)
        {
            if (p1w >= 1.5 || p1z > 3.0) return "layer-rpm-sweep";
            if (p0z > 216.0 && p1w < 0.5) return "layer-backdrop";
            return "layer-rpm-scale";
        }
        if (cat === PrimitiveCategory.RoundedBox && p1y >= 3.0)
            return "layer-rpm-sweep";
        return "layer-speed-gear";
    }

    // Theme 4: Grand Tourer 10K Quad-Wing
    if (themeId === 4)
    {
        if (cat === PrimitiveCategory.RoundedBox && (w >= 1100 || (w >= 360 && h >= 360)))
            return "layer-backdrop";
        if (Math.abs(cy - 240.0) < 22.0 && (cx < 380.0 || cx > 900.0))
            return "layer-header-status";
        const distCenter = Math.hypot(cx - 640.0, cy - 240.0);
        if ((cat === PrimitiveCategory.SweptCircularArc && p0z >= 300.0) || distCenter > 224.0)
            return "layer-aux-telemetry";
        if (cat === PrimitiveCategory.RoundedBox && w >= 140.0 && h <= 8.0)
            return "layer-rpm-sweep";
        if (cat === PrimitiveCategory.PolarTickRing || cat === PrimitiveCategory.SweptCircularArc || distCenter >= 122.0)
            return "layer-rpm-scale";
        return "layer-speed-gear";
    }

    // Theme 3: Cobalt Dual-Dial Showcase
    if (cat === PrimitiveCategory.RoundedBox && (w >= 1100 || (w >= 140 && h >= 140 && (cx < 450 || cx > 830))))
        return "layer-backdrop";
    if (cy <= 48.0 || (cy >= 420.0 && cx >= 380.0 && cx <= 900.0))
        return "layer-header-status";
    if ((cat === PrimitiveCategory.SweptCircularArc && p0w >= 188.0) ||
        (cy >= 420.0 && (cx < 320.0 || cx > 960.0) && cat !== PrimitiveCategory.MsdfCharacter))
        return "layer-aux-telemetry";
    if (cx > 820.0)
    {
        const relX = cx - 1022.0;
        const relY = cy - 246.0;
        if (relY > 75.0 && Math.abs(relX) < 150.0 && (cat === PrimitiveCategory.MsdfCharacter || (cat === PrimitiveCategory.SweptCircularArc && p0z >= 146.0 && p0w <= 158.0)))
            return "layer-header-status";
        if ((cat === PrimitiveCategory.SweptCircularArc && (p0z < 100.0 || p0z > 170.0)) ||
            (cat === PrimitiveCategory.RoundedBox && p1y >= 4.0) ||
            (cat === PrimitiveCategory.MsdfCharacter && Math.hypot(relX, relY) < 70.0))
            return "layer-rpm-sweep";
        return "layer-rpm-scale";
    }
    return "layer-speed-gear";
}

export class LayeredClusterBuffer extends InstrumentPrimitiveBuffer
{
    constructor(maxInstances = 2048)
    {
        super(maxInstances);
        this.filteredFloatData = new Float32Array(maxInstances * 24);
        this.filteredCount     = 0;
        this.rawLayerIds       = new Array(maxInstances);
        this.layerSummaries    = new Map();
        this.visibleToRawIndex = new Int32Array(maxInstances);
    }

    analyzeAndFilter(themeId, hiddenLayersMap = {}, soloLayerId = null, overridesByLayer = {})
    {
        this.layerSummaries.clear();
        for (const def of ClusterLayerDefinitions)
        {
            this.layerSummaries.set(def.id, {
                id: def.id,
                count: 0,
                minX: Infinity,
                minY: Infinity,
                maxX: -Infinity,
                maxY: -Infinity,
                categories: new Set(),
            });
        }

        const rawD = this.floatData;
        const nRaw = this.count;

        // Pass 1: Classify every primitive & accumulate layer spatial bounding boxes
        for (let i = 0; i < nRaw; i++)
        {
            const base    = i * 24;
            const layerId = classifyClusterPrimitive(themeId, i, rawD, base, this.bootOverlayStartIndex);
            this.rawLayerIds[i] = layerId;

            const summary = this.layerSummaries.get(layerId);
            if (summary)
            {
                const cx  = rawD[base + 0];
                const cy  = rawD[base + 1];
                const hx  = rawD[base + 2];
                const hy  = rawD[base + 3];
                const cat = Math.round(rawD[base + 12]);
                summary.count++;
                summary.minX = Math.min(summary.minX, Math.max(0.0, cx - hx));
                summary.minY = Math.min(summary.minY, Math.max(0.0, cy - hy));
                summary.maxX = Math.max(summary.maxX, Math.min(this.widthPx, cx + hx));
                summary.maxY = Math.max(summary.maxY, Math.min(this.heightPx, cy + hy));
                summary.categories.add(cat);
            }
        }

        for (const summary of this.layerSummaries.values())
        {
            if (summary.count === 0)
            {
                summary.minX = 0; summary.minY = 0; summary.maxX = 0; summary.maxY = 0;
                summary.width = 0; summary.height = 0; summary.centerX = 640; summary.centerY = 240;
            }
            else
            {
                summary.width   = Math.max(0, summary.maxX - summary.minX);
                summary.height  = Math.max(0, summary.maxY - summary.minY);
                summary.centerX = 0.5 * (summary.minX + summary.maxX);
                summary.centerY = 0.5 * (summary.minY + summary.maxY);
            }
        }

        // Pass 2: Filter visible layers and apply non-destructive Inspector alignment/style overrides
        let outIdx = 0;
        const outD = this.filteredFloatData;

        for (let i = 0; i < nRaw; i++)
        {
            const layerId = this.rawLayerIds[i];
            const visible = soloLayerId ? (layerId === soloLayerId) : !hiddenLayersMap[layerId];
            if (!visible) continue;

            const srcBase = i * 24;
            const dstBase = outIdx * 24;
            for (let k = 0; k < 24; k++) outD[dstBase + k] = rawD[srcBase + k];

            const ov = overridesByLayer[layerId];
            if (ov)
            {
                const summary  = this.layerSummaries.get(layerId);
                const pivotX   = summary ? summary.centerX : 640.0;
                const pivotY   = summary ? summary.centerY : 240.0;
                const scale    = Math.max(0.25, Math.min(2.5, (ov.scalePct ?? 100.0) / 100.0));
                const offX     = Number(ov.offsetX) || 0.0;
                const offY     = Number(ov.offsetY) || 0.0;
                const alphaMul = Math.max(0.0, Math.min(1.0, (ov.opacityPct ?? 100.0) / 100.0));
                const haloAdd  = Number(ov.haloDeltaPx) || 0.0;
                const cat      = Math.round(outD[dstBase + 12]);

                if (scale !== 1.0 || offX !== 0.0 || offY !== 0.0)
                {
                    outD[dstBase + 0] = pivotX + (outD[dstBase + 0] - pivotX) * scale + offX;
                    outD[dstBase + 1] = pivotY + (outD[dstBase + 1] - pivotY) * scale + offY;
                    outD[dstBase + 2] *= scale;
                    outD[dstBase + 3] *= scale;

                    // Expand clip scissor if shifted/scaled so clipped rolling digits stay intact
                    outD[dstBase + 20] = pivotX + (outD[dstBase + 20] - pivotX) * scale + offX;
                    outD[dstBase + 21] = pivotY + (outD[dstBase + 21] - pivotY) * scale + offY;
                    outD[dstBase + 22] = pivotX + (outD[dstBase + 22] - pivotX) * scale + offX;
                    outD[dstBase + 23] = pivotY + (outD[dstBase + 23] - pivotY) * scale + offY;

                    if (cat === PrimitiveCategory.SweptCircularArc || cat === PrimitiveCategory.PolarTickRing || cat === PrimitiveCategory.TaperedNeedle)
                    {
                        outD[dstBase + 14] *= scale;
                        outD[dstBase + 15] *= scale;
                    }
                }

                if (alphaMul !== 1.0)
                {
                    outD[dstBase + 7]  *= alphaMul;
                    outD[dstBase + 11] *= alphaMul;
                }

                if (haloAdd !== 0.0)
                {
                    if (cat === PrimitiveCategory.RoundedBox)
                        outD[dstBase + 17] = Math.max(0.0, outD[dstBase + 17] + haloAdd);
                    else if (cat === PrimitiveCategory.SweptCircularArc)
                        outD[dstBase + 18] = Math.max(0.0, outD[dstBase + 18] + haloAdd);
                }

                if (ov.tintEnabled)
                {
                    const [tr, tg, tb] = parseHexToRgb01(ov.tintHex);
                    outD[dstBase + 4]  = outD[dstBase + 4]  * 0.25 + tr * 0.75;
                    outD[dstBase + 5]  = outD[dstBase + 5]  * 0.25 + tg * 0.75;
                    outD[dstBase + 6]  = outD[dstBase + 6]  * 0.25 + tb * 0.75;
                    outD[dstBase + 8]  = outD[dstBase + 8]  * 0.25 + tr * 0.75;
                    outD[dstBase + 9]  = outD[dstBase + 9]  * 0.25 + tg * 0.75;
                    outD[dstBase + 10] = outD[dstBase + 10] * 0.25 + tb * 0.75;
                }
            }

            this.visibleToRawIndex[outIdx] = i;
            outIdx++;
        }

        this.filteredCount = outIdx;
    }

    filteredSubarray()
    {
        return this.filteredFloatData.subarray(0, this.filteredCount * 24);
    }

    hitTestSurfacePoint(px, py)
    {
        if (px < 0.0 || px > this.widthPx || py < 0.0 || py > this.heightPx)
            return null;

        const d = this.filteredFloatData;
        let fallbackBackdropHit = null;

        for (let visIdx = this.filteredCount - 1; visIdx >= 0; visIdx--)
        {
            const base   = visIdx * 24;
            const rawIdx = this.visibleToRawIndex[visIdx];
            const layerId= this.rawLayerIds[rawIdx];
            const cx     = d[base + 0];
            const cy     = d[base + 1];
            const hx     = d[base + 2] + 3.0;
            const hy     = d[base + 3] + 3.0;

            if (px < d[base + 20] || px > d[base + 22] || py < d[base + 21] || py > d[base + 23])
                continue;

            const cat = Math.round(d[base + 12]);
            let localX = px - cx;
            let localY = py - cy;
            const rot = (cat !== 5 && cat !== 1 && cat !== 2 && cat !== 3) ? d[base + 13] : 0.0;
            if (Math.abs(rot) > 1e-4)
            {
                const c = Math.cos(-rot);
                const s = Math.sin(-rot);
                const rx = localX * c - localY * s;
                const ry = localX * s + localY * c;
                localX = rx;
                localY = ry;
            }

            if (Math.abs(localX) > hx || Math.abs(localY) > hy)
                continue;

            // Refine ring/arc hit so hollow center of circular arcs doesn't block interior text/needles
            if (cat === PrimitiveCategory.SweptCircularArc || cat === PrimitiveCategory.PolarTickRing)
            {
                const r      = Math.hypot(px - cx, py - cy);
                const innerR = d[base + 14] - 6.0;
                const outerR = d[base + 15] + 6.0;
                if (r < innerR || r > outerR) continue;
            }
            else if (cat === PrimitiveCategory.TaperedNeedle)
            {
                const ang = d[base + 13];
                const dirX = Math.cos(ang), dirY = Math.sin(ang);
                const along = (px - cx) * dirX + (py - cy) * dirY;
                const perp  = Math.abs(-(px - cx) * dirY + (py - cy) * dirX);
                if (along < d[base + 14] - 8.0 || along > d[base + 15] + 8.0 || perp > 12.0) continue;
            }

            const hitRecord = {
                rawIndex: rawIdx,
                visibleIndex: visIdx,
                layerId,
                category: cat,
                categoryName: PrimitiveCategoryNames[cat] || `SDF ${cat}`,
                cx: d[base + 0],
                cy: d[base + 1],
                hx: d[base + 2],
                hy: d[base + 3],
                primaryRgba: [d[base + 4], d[base + 5], d[base + 6], d[base + 7]],
                secondaryRgba: [d[base + 8], d[base + 9], d[base + 10], d[base + 11]],
                shapeParams0: [d[base + 12], d[base + 13], d[base + 14], d[base + 15]],
                shapeParams1: [d[base + 16], d[base + 17], d[base + 18], d[base + 19]],
            };

            if (layerId === "layer-backdrop" && d[base + 2] * 2.0 >= 900.0)
            {
                if (!fallbackBackdropHit) fallbackBackdropHit = hitRecord;
                continue;
            }
            return hitRecord;
        }

        return fallbackBackdropHit;
    }
}
