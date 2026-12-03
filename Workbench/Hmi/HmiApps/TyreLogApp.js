/*============================================================================================================================================*/
/*                                                      TYRELOGAPP.JS                                                                       */
/*============================================================================================================================================*/
// 🧩 TPMS Log (installable from the App Store): sixty-second pressure and temperature traces per corner, band
//    warnings (200–300 kPa), brake-rotor readouts and CSV export of the current log.

import { Hmi, telemetry } from "../HmiKernel.js";
import { el, icon } from "../HmiDom.js";

const Corners = ["FL", "FR", "RL", "RR"];
const SampleCount = 60;
const SafeMinimumKpa = 200;
const SafeMaximumKpa = 300;

function mount(host)
{
    const history = Corners.map(() => ({ pressure: new Array(SampleCount).fill(null), temperature: new Array(SampleCount).fill(null) }));
    let accumulator = 0;

    const layout = el("div", { class: "settings-layout" });
    const side = el("div", { class: "settings-nav" });
    const page = el("div", { class: "settings-page" });
    layout.append(side, page);
    host.appendChild(layout);

    const header = el("div", { class: "hmi-app-header" }, icon("fa-tire"), el("span", { class: "hmi-app-title", text: "TPMS Log" }), el("span", { class: "hmi-app-subtitle", text: "60 s rolling traces · sampled twice per second" }));
    const resetBtn = el("button", { class: "hmi-btn small ghost", type: "button", text: "Reset log", on: { click: () => { for (const h of history) { h.pressure.fill(null); h.temperature.fill(null); } render(); Hmi.toast("Log cleared", "fa-rotate-right"); } } });
    const exportBtn = el("button", { class: "hmi-btn small primary", type: "button", text: "Export CSV", on: { click: exportCsv } });
    header.appendChild(el("div", { class: "hmi-app-header-right" }, resetBtn, exportBtn));
    side.append(header);
    const summary = el("div", { class: "nav-search", style: { marginTop: "10px" } });
    side.appendChild(summary);
    const legend = el("div", { class: "nav-search", style: { marginTop: "10px" } },
        el("div", { class: "hmi-section-title", text: "Safe band" }),
        el("div", { class: "nav-search-row" }, icon("fa-circle-check"), el("span", { text: "200–300 kPa · warn outside" })),
        el("div", { class: "nav-search-row" }, icon("fa-temperature-half"), el("span", { text: "Tyre surface temperature" })),
        el("div", { class: "nav-search-row" }, icon("fa-gauge"), el("span", { text: "Brake rotor temperature" })),
    );
    side.appendChild(legend);

    const canvases = [];
    const readouts = [];

    function render()
    {
        page.innerHTML = "";
        const scroll = el("div", { class: "hmi-scroll" });
        page.appendChild(scroll);
        const group = el("div", { class: "settings-group" }, el("div", { class: "hmi-section-title", text: "Corner traces · last 60 s" }));
        scroll.appendChild(group);
        canvases.length = 0;
        readouts.length = 0;
        Corners.forEach((corner, index) =>
        {
            const canvas = el("canvas", { style: { width: "100%", height: "70px", display: "block" } });
            const readout = el("div", { class: "hmi-row-right", style: { fontFamily: "var(--numeric)", flexDirection: "column", alignItems: "flex-end", gap: "2px" } });
            const row = el("div", { class: "hmi-row" },
                el("div", { class: "hmi-row-icon", style: { background: "linear-gradient(145deg,#ff7a1a,#c2410c)" } }, icon(index < 2 ? "fa-arrow-up" : "fa-arrow-down")),
                el("div", { class: "hmi-row-main" }, el("div", { class: "hmi-row-title", text: `${corner} · ${index < 2 ? "front" : "rear"} ${index % 2 === 0 ? "left" : "right"}` }),
                    el("div", { style: { marginTop: "8px" } }, canvas)),
                readout,
            );
            group.appendChild(row);
            canvases.push(canvas);
            readouts.push(readout);
        });
        drawAll();
    }

    function drawAll()
    {
        Corners.forEach((corner, index) =>
        {
            const c = telemetry.reading.corners[index];
            const kpa = c.pressureBar * 100;
            const readout = readouts[index];
            readout.innerHTML = "";
            readout.append(
                el("span", { text: Hmi.format.pressure(kpa), style: { fontSize: "15px", color: kpa < SafeMinimumKpa || kpa > SafeMaximumKpa ? "var(--amber)" : "var(--text)" } }),
                el("span", { text: Hmi.format.temperature(c.tyreSurfaceCelsius), style: { fontSize: "12px", color: "var(--text-dim)" } }),
                el("span", { text: `rotor ${Math.round(c.brakeRotorCelsius)} °C`, style: { fontSize: "11px", color: "var(--text-faint)" } }),
            );
            const canvas = canvases[index];
            const width = canvas.clientWidth || 500, height = 70;
            const ratio = Math.min(window.devicePixelRatio || 1, 2);
            if (canvas.width !== Math.floor(width * ratio)) { canvas.width = Math.floor(width * ratio); canvas.height = Math.floor(height * ratio); }
            const ctx = canvas.getContext("2d");
            ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
            ctx.clearRect(0, 0, width, height);
            ctx.strokeStyle = "rgba(255,255,255,0.08)";
            ctx.lineWidth = 1;
            for (const y of [10, 35, 60]) { ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(width, y); ctx.stroke(); }
            const plot = (series, colour, minimum, maximum) =>
            {
                ctx.strokeStyle = colour;
                ctx.lineWidth = 1.8;
                ctx.beginPath();
                let started = false;
                series.forEach((v, i) =>
                {
                    if (v === null) return;
                    const x = (i / (SampleCount - 1)) * width;
                    const y = height - ((v - minimum) / (maximum - minimum)) * height;
                    if (!started) { ctx.moveTo(x, y); started = true; } else ctx.lineTo(x, y);
                });
                ctx.stroke();
            };
            const pressures = history[index].pressure.filter((v) => v !== null);
            const temps = history[index].temperature.filter((v) => v !== null);
            const pMin = Math.min(...pressures, kpa) - 8, pMax = Math.max(...pressures, kpa) + 8;
            const tMin = Math.min(...temps, c.tyreSurfaceCelsius) - 5, tMax = Math.max(...temps, c.tyreSurfaceCelsius) + 5;
            plot(history[index].pressure, "#ff7a1a", pMin, Math.max(pMax, pMin + 1));
            plot(history[index].temperature, "#38bdf8", tMin, Math.max(tMax, tMin + 1));
        });
        const warnings = Corners.filter((_, i) => { const k = telemetry.reading.corners[i].pressureBar * 100; return k < SafeMinimumKpa || k > SafeMaximumKpa; });
        summary.innerHTML = "";
        summary.append(
            el("div", { class: "hmi-section-title", text: "Status" }),
            el("div", { class: "nav-search-row" }, icon(warnings.length ? "fa-triangle-exclamation" : "fa-circle-check"), el("span", { text: warnings.length ? `Warning · ${warnings.join(", ")} outside band` : "All four corners inside the safe band", style: { color: warnings.length ? "var(--amber)" : "var(--green)" } })),
            el("div", { class: "nav-search-row" }, icon("fa-tachograph-digital"), el("span", { text: `${Hmi.format.speed(telemetry.reading.speedKph)} · ${telemetry.driveMode} mode` })),
        );
    }

    function exportCsv()
    {
        const lines = ["sample,corner,pressure_kpa,tyre_celsius"];
        for (let i = 0; i < SampleCount; i++)
        {
            for (let cIndex = 0; cIndex < Corners.length; cIndex++)
            {
                const p = history[cIndex].pressure[i], t = history[cIndex].temperature[i];
                if (p === null) continue;
                lines.push(`${i},${Corners[cIndex]},${p.toFixed(1)},${t.toFixed(1)}`);
            }
        }
        const blob = new Blob([lines.join("\n")], { type: "text/csv" });
        const url = URL.createObjectURL(blob);
        const a = el("a", { href: url, download: "frontier-tpms-log.csv" });
        document.body.appendChild(a);
        a.click();
        a.remove();
        setTimeout(() => URL.revokeObjectURL(url), 1000);
        Hmi.toast(`Exported ${lines.length - 1} samples`, "fa-download", "good");
    }

    const unsubscribe = telemetry.subscribe((reason) =>
    {
        if (reason !== "tick") return;
        accumulator += 1;
        if (accumulator % 5 !== 0) { drawAll(); return; }
        Corners.forEach((_, index) =>
        {
            const c = telemetry.reading.corners[index];
            history[index].pressure.push(c.pressureBar * 100);
            history[index].temperature.push(c.tyreSurfaceCelsius);
            history[index].pressure.shift();
            history[index].temperature.shift();
        });
        drawAll();
    });

    render();

    return {
        unmount() { unsubscribe(); layout.remove(); },
    };
}

Hmi.registerApp({
    id: "tyres",
    name: "TPMS Log",
    icon: "fa-tire",
    tint: "linear-gradient(145deg, #ff7a1a, #7c2d12)",
    removable: true,
    summary: "Tyre pressure · temperature traces",
    keywords: "tyres tpms pressure temperature log csv",
    mount,
});
