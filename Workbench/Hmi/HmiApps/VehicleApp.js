/*============================================================================================================================================
                                                 VEHICLEAPP.JS
============================================================================================================================================*/
// 🧩 Vehicle app: live 3D ControlVehicle (hero / x-ray / surround tabs), body-electric controls, elevation profile,
//    barometric + odometer readouts, TPMS corner cards and the dual-zone climate bar with orange AC pods.

import { Hmi, settings, telemetry } from "../HmiKernel.js";
import { el, icon, clear, segmentedControl } from "../HmiDom.js";
import { createVehicleStage } from "../HmiVehicleStage.js";
import { ViewMode, BodyFamily } from "../HmiVehicleViewport.js";

const CornerOrder = ["FL", "FR", "RL", "RR"];
const CornerSimIndex = { FL: 0, FR: 1, RL: 2, RR: 3 };

function buildDial(side)
{
    const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
    svg.setAttribute("viewBox", "0 0 72 72");
    svg.setAttribute("class", "veh-dial-svg");
    const ring = document.createElementNS("http://www.w3.org/2000/svg", "circle");
    ring.setAttribute("cx", "36"); ring.setAttribute("cy", "36"); ring.setAttribute("r", "28");
    ring.setAttribute("fill", "none"); ring.setAttribute("stroke", "rgba(255,255,255,0.12)"); ring.setAttribute("stroke-width", "3");
    const arc = document.createElementNS("http://www.w3.org/2000/svg", "circle");
    arc.setAttribute("cx", "36"); arc.setAttribute("cy", "36"); arc.setAttribute("r", "28");
    arc.setAttribute("fill", "none"); arc.setAttribute("stroke", "#ffffff"); arc.setAttribute("stroke-width", "3");
    arc.setAttribute("stroke-linecap", "round"); arc.setAttribute("stroke-dasharray", "176");
    arc.setAttribute("transform", "rotate(-90 36 36)");
    const tempText = document.createElementNS("http://www.w3.org/2000/svg", "text");
    tempText.setAttribute("x", "36"); tempText.setAttribute("y", "35"); tempText.setAttribute("text-anchor", "middle");
    tempText.setAttribute("font-size", "18");
    const fanText = document.createElementNS("http://www.w3.org/2000/svg", "text");
    fanText.setAttribute("x", "36"); fanText.setAttribute("y", "52"); fanText.setAttribute("text-anchor", "middle");
    fanText.setAttribute("font-size", "13"); fanText.setAttribute("fill", "#9a9ea6");
    svg.append(ring, arc, tempText, fanText);
    return { svg, arc, tempText, fanText, side };
}

function dialButton(glyph, label, onClick)
{
    const button = el("button", { class: "veh-dial-btn", type: "button", title: label, on: { click: onClick } }, icon(glyph));
    return button;
}

function buildTpmsPanel()
{
    const panel = el("div", { class: "veh-tpms" });
    const car = el("div", { class: "veh-tpms-car" });
    car.innerHTML = `
        <svg viewBox="0 0 64 150" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="10" y="14" width="8" height="26" rx="2" fill="#ff7a1a" opacity="0.9"/>
            <rect x="46" y="14" width="8" height="26" rx="2" fill="#ff7a1a" opacity="0.9"/>
            <rect x="10" y="110" width="8" height="26" rx="2" fill="#ff7a1a" opacity="0.9"/>
            <rect x="46" y="110" width="8" height="26" rx="2" fill="#ff7a1a" opacity="0.9"/>
            <path d="M32 4 C46 4 54 14 54 34 L54 116 C54 136 46 146 32 146 C18 146 10 136 10 116 L10 34 C10 14 18 4 32 4 Z" stroke="rgba(255,255,255,0.55)" stroke-width="1.6"/>
            <path d="M20 44 C24 36 40 36 44 44 L46 70 C46 76 18 76 18 70 Z" fill="rgba(255,255,255,0.08)" stroke="rgba(255,255,255,0.35)" stroke-width="1"/>
            <path d="M19 108 C23 100 41 100 45 108 L46 126 L18 126 Z" fill="rgba(255,255,255,0.08)" stroke="rgba(255,255,255,0.35)" stroke-width="1"/>
            <line x1="32" y1="76" x2="32" y2="100" stroke="rgba(255,255,255,0.25)" stroke-width="1"/>
        </svg>`;
    panel.appendChild(car);
    const cards = {};
    for (const corner of CornerOrder)
    {
        const card = el("div", { class: `veh-tpms-card ${corner.toLowerCase()}` });
        card.innerHTML = `<div class="veh-tpms-kpa">—</div><div class="veh-tpms-unit">kPa</div><div class="veh-tpms-temp"><i class="fa-solid fa-temperature-half"></i><span>—</span></div>`;
        card.addEventListener("click", () =>
        {
            const c = telemetry.reading.corners[CornerSimIndex[corner]];
            Hmi.toast(`${corner} · rotor ${Math.round(c.brakeRotorCelsius)} °C · load ${Math.round(c.verticalLoadNewtons)} N`, "fa-tire");
        });
        panel.appendChild(card);
        cards[corner] = card;
    }
    return { panel, cards };
}

function buildStat(glyph, readingHtml, label)
{
    const node = el("div", { class: "veh-stat" }, icon(glyph), el("div", {}, el("div", { class: "hmi-reading", html: readingHtml }), el("div", { class: "hmi-reading-sub", text: label })));
    return node;
}

function mount(host)
{
    const layout = el("div", { class: "veh-layout" });
    host.appendChild(layout);

    const tabs = segmentedControl([
        { label: "Overview", icon: "fa-car-side" },
        { label: "X-Ray", icon: "fa-wave-square" },
        { label: "Surround", icon: "fa-satellite-dish" },
    ], 0, (index) => activateTab(index));
    tabs.classList.add("veh-tabs");
    layout.appendChild(tabs);

    // ---- Left column: elevation chart, barometric, odometer, body-electric controls
    const left = el("div", { class: "veh-left" });
    const chart = el("div", { class: "veh-chart" }, el("div", { class: "hmi-chart-caption", text: "Elevation · last 8 km" }));
    const chartCanvas = el("canvas");
    chart.appendChild(chartCanvas);
    const baroStat = buildStat("fa-gauge", `${telemetry.baroKpa.toFixed(1)}<small>kPa</small>`, "Barometric pressure");
    const odoStat = buildStat("fa-road", `${telemetry.odometerKm().toFixed(1)}<small>km</small>`, "Odometer");
    const speedStat = buildStat("fa-gauge-high", `${Math.round(telemetry.reading.speedKph)}<small>km/h</small>`, `${telemetry.reading.activeGear} · ${Math.round(telemetry.reading.engineRpm)} rpm`);
    left.append(chart, baroStat, odoStat, speedStat);

    const controls = el("div", { class: "veh-controls" });
    const ctlLights = el("button", { class: "veh-ctl", type: "button" }, icon("fa-lightbulb"), el("span", { text: "Lights" }));
    const ctlLock = el("button", { class: "veh-ctl green", type: "button" }, icon("fa-lock"), el("span", { text: "Lock" }));
    const ctlHazard = el("button", { class: "veh-ctl", type: "button" }, icon("fa-triangle-exclamation"), el("span", { text: "Hazard" }));
    const ctlHorn = el("button", { class: "veh-ctl blue", type: "button" }, icon("fa-bell"), el("span", { text: "Horn" }));
    const ctlMode = el("button", { class: "veh-ctl", type: "button" }, icon("fa-gauge-high"), el("span", { text: telemetry.driveMode }));
    const ctlOrbit = el("button", { class: "veh-ctl", type: "button" }, icon("fa-arrows-rotate"), el("span", { text: "Orbit" }));
    controls.append(ctlLights, ctlLock, ctlHazard, ctlHorn, ctlMode, ctlOrbit);
    left.appendChild(controls);

    // ---- Center stage
    const stageHost = el("div", { class: "veh-stage" });

    // ---- Right column: TPMS + energy stats
    const right = el("div", { class: "veh-right" });
    const tpms = buildTpmsPanel();
    const fuelStat = buildStat("fa-gas-pump", `${Math.round(telemetry.reading.fuelLevel01 * 100)}<small>%</small>`, "Fuel · auto lap");
    const batteryStat = buildStat("fa-car-battery", `${Math.round(telemetry.reading.batteryState01 * 100)}<small>%</small>`, "Traction battery");
    const coolantStat = buildStat("fa-temperature-half", `${Math.round(telemetry.reading.coolantCelsius)}<small>°C</small>`, `Oil ${Math.round(telemetry.reading.oilCelsius)} °C`);
    right.append(tpms.panel, fuelStat, batteryStat, coolantStat);

    // ---- Climate bar
    const climate = el("div", { class: "veh-climate" });
    const leftDial = buildDial("left"), rightDial = buildDial("right");
    const leftTempCol = el("div", { class: "veh-dial-col" },
        dialButton("fa-caret-up", "Warmer", () => telemetry.setClimate({ leftCelsius: telemetry.cabin.leftCelsius + 0.5 })),
        el("span", { class: "veh-dial-fan", text: "Driver" }),
        dialButton("fa-caret-down", "Cooler", () => telemetry.setClimate({ leftCelsius: telemetry.cabin.leftCelsius - 0.5 })),
    );
    const leftFanCol = el("div", { class: "veh-dial-stack" },
        dialButton("fa-plus", "Fan up", () => telemetry.setClimate({ fanLevel: telemetry.cabin.fanLevel + 1 })),
        dialButton("fa-minus", "Fan down", () => telemetry.setClimate({ fanLevel: telemetry.cabin.fanLevel - 1 })),
    );
    const rightTempCol = el("div", { class: "veh-dial-col" },
        dialButton("fa-caret-up", "Warmer", () => telemetry.setClimate({ rightCelsius: telemetry.cabin.rightCelsius + 0.5 })),
        el("span", { class: "veh-dial-fan", text: "Passenger" }),
        dialButton("fa-caret-down", "Cooler", () => telemetry.setClimate({ rightCelsius: telemetry.cabin.rightCelsius - 0.5 })),
    );
    const rightFanCol = el("div", { class: "veh-dial-stack" },
        dialButton("fa-plus", "Fan up", () => telemetry.setClimate({ fanLevel: telemetry.cabin.fanLevel + 1 })),
        dialButton("fa-minus", "Fan down", () => telemetry.setClimate({ fanLevel: telemetry.cabin.fanLevel - 1 })),
    );
    const leftDialWrap = el("div", { class: "veh-dial" }, leftDial.svg, leftTempCol, leftFanCol);
    const rightDialWrap = el("div", { class: "veh-dial" }, rightDial.svg, rightTempCol, rightFanCol);

    const ctlSeatHeat = el("button", { class: "veh-ctl", type: "button", title: "Driver seat heating" }, icon("fa-chair"), el("span", { text: "Seats" }));
    const ctlSync = el("button", { class: "veh-ctl", type: "button", title: "Sync passenger to driver" }, icon("fa-border-all"), el("span", { text: "Sync" }));
    const ctlRear = el("button", { class: "veh-ctl", type: "button", title: "Rear defrost" }, icon("fa-square"), el("span", { text: "Rear" }));
    const podLeft = el("div", { class: "veh-pod" });
    const podCar = icon("fa-car-side", "veh-pod-car lit");
    const podRight = el("div", { class: "veh-pod" });
    const pods = el("div", { class: "veh-pods" }, podLeft, podCar, podRight);
    pods.title = "Tap to toggle the AC vent pods";
    pods.addEventListener("click", () => telemetry.setClimate({ podsActive: !telemetry.cabin.podsActive }));
    const ctlCirc = el("button", { class: "veh-ctl", type: "button", title: "Recirculation" }, icon("fa-wind"), el("span", { text: "Air" }));
    const ctlAc = el("button", { class: "veh-ctl", type: "button", title: "AC compressor" }, icon("fa-snowflake"), el("span", { text: "A/C" }));
    const ctlChat = el("button", { class: "veh-ctl blue", type: "button", title: "Open Chat" }, icon("fa-comment-dots"), el("span", { text: "Chat" }));
    ctlChat.addEventListener("click", () => Hmi.openApp("chat"));
    const ctlWheelHeat = el("button", { class: "veh-ctl", type: "button", title: "Steering wheel heating" }, icon("fa-life-ring"), el("span", { text: "Wheel" }));

    climate.append(
        leftDialWrap, el("div", { class: "veh-climate-sep" }),
        ctlSeatHeat, ctlSync, ctlRear, pods, ctlCirc, ctlAc, ctlChat, ctlWheelHeat,
        el("div", { class: "veh-climate-sep" }), rightDialWrap,
    );

    layout.append(left, stageHost, right, climate);

    // ---- Stage management per tab
    let activeTab = 0;
    let stages = [];
    let radarCanvas = null;
    let radarLoop = 0;
    let radarPhase = 0;
    let obstacles = [];

    function disposeStages()
    {
        for (const stage of stages) stage.dispose();
        stages = [];
        if (radarLoop) cancelAnimationFrame(radarLoop);
        radarLoop = 0;
        clear(stageHost);
    }

    function onPick(family)
    {
        if (family === BodyFamily.Headlamp || family === BodyFamily.Taillamp)
        {
            telemetry.setBody({ headlights: !telemetry.body.headlights });
            Hmi.toast(telemetry.body.headlights ? "Headlamps and tail lamps on" : "Lamps off", "fa-lightbulb");
            return;
        }
        if (family === BodyFamily.Paint)
        {
            const c = telemetry.resolvedConfiguration();
            Hmi.toast(`${c.paint.label} · open Configurator to repaint`, "fa-swatchbook");
            return;
        }
        if (family === BodyFamily.Glass || family === BodyFamily.Canopy)
        {
            Hmi.toast(`Glass tint ${Math.round(telemetry.configuration.glassTint01 * 100)} %`, "fa-droplet");
            return;
        }
        if (family >= 0) Hmi.toast(telemetry.body.locked ? "Vehicle locked · tap Lock to unlock" : "Vehicle unlocked", "fa-lock");
    }

    function activateTab(index)
    {
        activeTab = index;
        disposeStages();
        if (index === 0)
        {
            const chips = el("div", { class: "veh-stage-chips" });
            const stage = createVehicleStage(stageHost, { preset: "hero", autoOrbit: ctlOrbit.classList.contains("on"), spinWheels: true, liveSteer: true, onPick });
            stageHost.appendChild(chips);
            stageHost.appendChild(el("div", { class: "veh-stage-hint", text: "Drag to orbit · wheel to zoom · tap lamps or body" }));
            const paintDot = el("span", { class: "veh-paint-dot" });
            const paintChip = el("span", { class: "hmi-chip" }, paintDot, el("span", { text: "Paint" }));
            const modeChip = el("span", { class: "hmi-chip on" }, icon("fa-gauge-high"), el("span", { text: telemetry.driveMode }));
            const tripChip = el("span", { class: "hmi-chip" }, icon("fa-route"), el("span", { text: "Trip 0.0 km" }));
            chips.append(paintChip, modeChip, tripChip);
            stage.paintChip = paintChip; stage.modeChip = modeChip; stage.tripChip = tripChip;
            stages.push(stage);
        }
        else if (index === 1)
        {
            const grid = el("div", { class: "veh-xray-grid" });
            stageHost.appendChild(grid);
            const cells = [["top", "Plan · body + wheel edges"], ["bottom", "Underside · aero + wheel edges"], ["front", "Front elevation · orthographic"], ["side", "Side elevation · orthographic"]];
            for (const [preset, label] of cells)
            {
                const cell = el("div", { class: "veh-xray-cell" },
                    el("div", { class: "veh-xray-corner tl" }), el("div", { class: "veh-xray-corner tr" }),
                    el("div", { class: "veh-xray-corner bl" }), el("div", { class: "veh-xray-corner br" }),
                    el("div", { class: "veh-xray-label", text: label }));
                grid.appendChild(cell);
                stages.push(createVehicleStage(cell, { mode: ViewMode.Xray, preset, orthographic: true }));
            }
        }
        else
        {
            const wrap = el("div", { class: "veh-surround" });
            const stageWrap = el("div", { class: "veh-surround-stage" });
            radarCanvas = el("canvas", { class: "veh-radar-overlay" });
            stageWrap.appendChild(radarCanvas);
            wrap.appendChild(stageWrap);
            const legend = el("div", { class: "veh-surround-legend" },
                el("span", { class: "hmi-chip on" }, icon("fa-satellite-dish"), el("span", { text: "Corner radar 77 GHz" })),
                el("span", { class: "hmi-chip" }, icon("fa-tire"), el("span", { text: "Park assist sensors ×12" })),
                el("span", { class: "hmi-chip" }, icon("fa-shield-halved"), el("span", { text: "Blind-spot arcs" })),
            );
            const readings = el("div", { class: "veh-surround-readings" },
                buildStat("fa-tire", `—<small>cm</small>`, "Nearest obstacle"),
                buildStat("fa-tower-broadcast", `—<small>m</small>`, "Radar range"),
            );
            wrap.append(legend, readings);
            stageHost.appendChild(wrap);
            obstacles = [
                { angle: 0.4, distance: 2.9, kind: "car", drift: 0.15 },
                { angle: 2.4, distance: 1.6, kind: "post", drift: -0.05 },
                { angle: 4.1, distance: 3.4, kind: "car", drift: 0.1 },
                { angle: 5.5, distance: 2.2, kind: "wall", drift: 0.0 },
            ];
            const stage = createVehicleStage(stageWrap, { preset: "top", orthographic: true });
            stages.push(stage);
            radarPhase = 0;
            const draw = () =>
            {
                radarLoop = requestAnimationFrame(draw);
                radarPhase += 0.012;
                drawRadar(radarCanvas, stage.viewport, obstacles, radarPhase);
            };
            radarLoop = requestAnimationFrame(draw);
        }
    }

    function drawRadar(canvas, viewport, obstacleList, phase)
    {
        const parent = canvas.parentElement;
        const width = parent.clientWidth, height = parent.clientHeight;
        const ratio = Math.min(window.devicePixelRatio || 1, 2);
        if (canvas.width !== Math.floor(width * ratio) || canvas.height !== Math.floor(height * ratio))
        {
            canvas.width = Math.floor(width * ratio);
            canvas.height = Math.floor(height * ratio);
            canvas.style.width = `${width}px`;
            canvas.style.height = `${height}px`;
        }
        const ctx = canvas.getContext("2d");
        ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
        ctx.clearRect(0, 0, width, height);
        const cx = width / 2, cy = height / 2;
        // Orthographic top view: pixels per metre from the viewport camera distance.
        const metresToPixels = viewport ? (height / 2) / (viewport.view.dist * Math.tan(viewport.fovRadians * 0.5)) : 60;
        const carLength = 6.2 * metresToPixels, carWidth = 2.5 * metresToPixels;
        ctx.save();
        ctx.translate(cx, cy);
        // Concentric range rings (1 m, 2 m, 3 m)
        ctx.strokeStyle = "rgba(255,255,255,0.14)";
        ctx.lineWidth = 1;
        for (const r of [1, 2, 3])
        {
            ctx.beginPath();
            ctx.ellipse(0, 0, carWidth / 2 + r * metresToPixels, carLength / 2 + r * metresToPixels, 0, 0, Math.PI * 2);
            ctx.stroke();
        }
        // Side arcs (blind-spot zones)
        ctx.strokeStyle = "rgba(255,255,255,0.55)";
        ctx.lineWidth = 14;
        for (const side of [-1, 1])
        {
            ctx.beginPath();
            ctx.ellipse(0, 0, carWidth / 2 + 1.15 * metresToPixels, carLength / 2 + 0.2 * metresToPixels, 0, side > 0 ? -0.55 : Math.PI - 0.35, side > 0 ? 0.55 : Math.PI + 0.35);
            ctx.stroke();
        }
        // Horizontal bearing lines with end caps
        ctx.strokeStyle = "rgba(255,255,255,0.28)";
        ctx.lineWidth = 1;
        for (const side of [-1, 1])
        {
            const y = 0;
            const x0 = side * (carWidth / 2 + 1.4 * metresToPixels), x1 = side * (Math.min(width, height * 1.35) / 2 - 10);
            ctx.beginPath(); ctx.moveTo(x0, y); ctx.lineTo(x1, y); ctx.stroke();
            ctx.fillStyle = "rgba(255,255,255,0.5)";
            ctx.fillRect(x1 - 3, y - 3, 6, 6);
        }
        // Sweep
        ctx.strokeStyle = "rgba(255,122,26,0.55)";
        ctx.lineWidth = 1.5;
        ctx.beginPath(); ctx.moveTo(0, 0);
        ctx.lineTo(Math.cos(phase) * (Math.max(width, height)), Math.sin(phase) * (Math.max(width, height)));
        ctx.stroke();
        const sweepGradient = ctx.createConicGradient ? ctx.createConicGradient(phase, 0, 0) : null;
        if (sweepGradient)
        {
            sweepGradient.addColorStop(0, "rgba(255,122,26,0.28)");
            sweepGradient.addColorStop(0.12, "rgba(255,122,26,0)");
            sweepGradient.addColorStop(1, "rgba(255,122,26,0)");
            ctx.fillStyle = sweepGradient;
            ctx.beginPath(); ctx.arc(0, 0, Math.max(width, height), 0, Math.PI * 2); ctx.fill();
        }
        // Corner radar triangles (front-left, front-right, rear-left, rear-right)
        const tri = 9;
        ctx.fillStyle = `rgba(255,122,26,${0.55 + 0.45 * Math.sin(phase * 2)})`;
        for (const [sx, sy] of [[-1, -1], [1, -1], [-1, 1], [1, 1]])
        {
            const x = sx * (carWidth / 2 + 0.55 * metresToPixels), y = sy * (carLength / 2 + 0.1 * metresToPixels);
            ctx.beginPath();
            const dir = Math.atan2(-sy, -sx);
            ctx.moveTo(x + Math.cos(dir) * tri, y + Math.sin(dir) * tri);
            ctx.lineTo(x + Math.cos(dir + 2.3) * tri, y + Math.sin(dir + 2.3) * tri);
            ctx.lineTo(x + Math.cos(dir - 2.3) * tri, y + Math.sin(dir - 2.3) * tri);
            ctx.closePath(); ctx.fill();
        }
        // Obstacles
        let nearest = Infinity;
        for (const obstacle of obstacleList)
        {
            obstacle.distance += Math.sin(phase * 1.7 + obstacle.angle) * obstacle.drift * 0.01;
            const r = carLength / 2 + obstacle.distance * metresToPixels;
            const x = Math.cos(obstacle.angle) * r, y = -Math.sin(obstacle.angle) * r * (carLength / carWidth) * 0.5;
            nearest = Math.min(nearest, obstacle.distance);
            ctx.fillStyle = obstacle.kind === "car" ? "#ff7a1a" : "rgba(255,255,255,0.75)";
            ctx.beginPath(); ctx.arc(x, y, obstacle.kind === "car" ? 5 : 3.5, 0, Math.PI * 2); ctx.fill();
        }
        ctx.restore();
        const nearestNode = stageHost.querySelector(".veh-surround-readings .veh-stat .hmi-reading");
        if (nearestNode) nearestNode.innerHTML = `${Math.round(nearest * 100)}<small>cm</small>`;
    }

    // ---- Control wiring
    ctlLights.addEventListener("click", () => telemetry.setBody({ headlights: !telemetry.body.headlights }));
    ctlLock.addEventListener("click", () =>
    {
        telemetry.setBody({ locked: !telemetry.body.locked });
        Hmi.toast(telemetry.body.locked ? "Vehicle locked" : "Vehicle unlocked", telemetry.body.locked ? "fa-lock" : "fa-lock-open", telemetry.body.locked ? "good" : "warn");
    });
    ctlHazard.addEventListener("click", () => telemetry.setBody({ hazard: !telemetry.body.hazard }));
    ctlHorn.addEventListener("click", () => { telemetry.toggleHorn(); Hmi.tone(415, 0.42, 0.08, "sawtooth"); Hmi.tone(523, 0.42, 0.06, "sawtooth"); });
    ctlMode.addEventListener("click", () =>
    {
        const order = ["Comfort", "Sport", "Race"];
        const next = order[(order.indexOf(telemetry.driveMode) + 1) % order.length];
        telemetry.setDriveMode(next);
        Hmi.toast(`${next} drive mode engaged`, "fa-gauge-high");
    });
    ctlOrbit.addEventListener("click", () =>
    {
        const on = !ctlOrbit.classList.contains("on");
        ctlOrbit.classList.toggle("on", on);
        for (const stage of stages) stage.viewport?.setAutoOrbit(on);
    });
    ctlSeatHeat.addEventListener("click", () =>
    {
        const next = (telemetry.cabin.seatHeat.FL + 1) % 4;
        telemetry.setClimate({ seatHeat: { FL: next, FR: next } });
        Hmi.toast(next ? `Seat heating level ${next}` : "Seat heating off", "fa-chair");
    });
    ctlSync.addEventListener("click", () => { telemetry.setClimate({ sync: true }); Hmi.toast("Passenger zone synced to driver", "fa-border-all", "good"); });
    ctlRear.addEventListener("click", () => telemetry.setClimate({ rearDefrost: !telemetry.cabin.rearDefrost }));
    ctlCirc.addEventListener("click", () => { telemetry.cabin.recirculation = !telemetry.cabin.recirculation; refreshClimate(); Hmi.toast(telemetry.cabin.recirculation ? "Recirculation on" : "Fresh air intake", "fa-wind"); });
    ctlAc.addEventListener("click", () => telemetry.setClimate({ podsActive: !telemetry.cabin.podsActive }));
    ctlWheelHeat.addEventListener("click", () =>
    {
        const next = (telemetry.cabin.steeringHeat + 1) % 4;
        telemetry.setClimate({ steeringHeat: next });
        Hmi.toast(next ? `Steering wheel heating ${next}` : "Steering wheel heating off", "fa-life-ring");
    });

    // ---- Live refresh
    function refreshClimate()
    {
        for (const dial of [leftDial, rightDial])
        {
            const celsius = dial.side === "left" ? telemetry.cabin.leftCelsius : telemetry.cabin.rightCelsius;
            const t = (celsius - 16) / 14;
            dial.arc.setAttribute("stroke-dasharray", `${Math.max(2, 176 * t)} 176`);
            dial.tempText.textContent = `${Math.round(celsius)}°`;
            dial.fanText.textContent = String(telemetry.cabin.fanLevel);
        }
        const podsOn = telemetry.cabin.podsActive;
        podLeft.classList.toggle("off", !podsOn);
        podRight.classList.toggle("off", !podsOn);
        podCar.classList.toggle("lit", podsOn);
        ctlAc.classList.toggle("on", podsOn);
        ctlAc.querySelector("span").textContent = podsOn ? "A/C" : "A/C off";
        ctlRear.classList.toggle("on", telemetry.cabin.rearDefrost);
        ctlSeatHeat.classList.toggle("on", telemetry.cabin.seatHeat.FL > 0);
        ctlSeatHeat.querySelector("span").textContent = telemetry.cabin.seatHeat.FL ? `Seats ${telemetry.cabin.seatHeat.FL}` : "Seats";
        ctlWheelHeat.classList.toggle("on", telemetry.cabin.steeringHeat > 0);
        ctlWheelHeat.querySelector("span").textContent = telemetry.cabin.steeringHeat ? `Wheel ${telemetry.cabin.steeringHeat}` : "Wheel";
        ctlCirc.classList.toggle("on", !!telemetry.cabin.recirculation);
    }

    function refreshReadouts()
    {
        const r = telemetry.reading;
        const baroReading = Hmi.format.pressure(telemetry.baroKpa, 1).split(" ");
        baroStat.querySelector(".hmi-reading").innerHTML = `${baroReading[0]}<small>${baroReading[1]}</small>`;
        odoStat.querySelector(".hmi-reading").innerHTML = settings.units.distance === "mi"
            ? `${(telemetry.odometerKm() * 0.621371).toFixed(1)}<small>mi</small>`
            : `${telemetry.odometerKm().toFixed(1)}<small>km</small>`;
        speedStat.querySelector(".hmi-reading").innerHTML = `${Hmi.format.speed(r.speedKph).replace(" km/h", "<small>km/h</small>").replace(" mph", "<small>mph</small>")}`;
        speedStat.querySelector(".hmi-reading-sub").textContent = `${r.activeGear} · ${Math.round(r.engineRpm)} rpm · ${telemetry.driveMode}`;
        fuelStat.querySelector(".hmi-reading").innerHTML = `${Math.round(r.fuelLevel01 * 100)}<small>%</small>`;
        batteryStat.querySelector(".hmi-reading").innerHTML = `${Math.round(r.batteryState01 * 100)}<small>%</small>`;
        coolantStat.querySelector(".hmi-reading").innerHTML = `${Hmi.format.temperature(r.coolantCelsius).replace(" °C", "<small>°C</small>").replace(" °F", "<small>°F</small>")}`;
        coolantStat.querySelector(".hmi-reading-sub").textContent = `Oil ${Hmi.format.temperature(r.oilCelsius)}`;
        for (const corner of CornerOrder)
        {
            const c = r.corners[CornerSimIndex[corner]];
            const kpa = c.pressureBar * 100;
            const card = tpms.cards[corner];
            const showPsi = settings.units.pressure === "psi", showBar = settings.units.pressure === "bar";
            card.querySelector(".veh-tpms-kpa").textContent = showPsi ? (kpa * 0.145038).toFixed(1) : (showBar ? (kpa / 100).toFixed(2) : kpa.toFixed(0));
            card.querySelector(".veh-tpms-unit").textContent = showPsi ? "psi" : (showBar ? "bar" : "kPa");
            card.querySelector(".veh-tpms-temp span").textContent = Hmi.format.temperature(c.tyreSurfaceCelsius);
            card.classList.toggle("warn", kpa < 200 || kpa > 300);
        }
        ctlLights.classList.toggle("on", telemetry.body.headlights);
        ctlLock.classList.toggle("on", telemetry.body.locked);
        ctlLock.querySelector("span").textContent = telemetry.body.locked ? "Locked" : "Unlocked";
        ctlLock.querySelector("i").className = `fa-solid ${telemetry.body.locked ? "fa-lock" : "fa-lock-open"}`;
        ctlHazard.classList.toggle("on", telemetry.body.hazard);
        ctlHorn.classList.toggle("on", telemetry.body.hornActive);
        ctlMode.querySelector("span").textContent = telemetry.driveMode;
        for (const stage of stages)
        {
            if (stage.modeChip) stage.modeChip.querySelector("span:last-child").textContent = telemetry.driveMode;
            if (stage.paintChip)
            {
                const c = telemetry.resolvedConfiguration();
                stage.paintChip.querySelector(".veh-paint-dot").style.background = c.paint.hex;
                stage.paintChip.querySelector("span:last-child").textContent = c.paint.label;
            }
            if (stage.tripChip) stage.tripChip.querySelector("span:last-child").textContent = `Trip ${telemetry.tripKm.toFixed(1)} km`;
        }
        drawElevationChart(chartCanvas);
    }

    function drawElevationChart(canvas)
    {
        const parent = canvas.parentElement;
        const width = parent.clientWidth - 24, height = parent.clientHeight - 22;
        if (width <= 0 || height <= 0) return;
        const ratio = Math.min(window.devicePixelRatio || 1, 2);
        if (canvas.width !== Math.floor(width * ratio)) { canvas.width = Math.floor(width * ratio); canvas.height = Math.floor(height * ratio); canvas.style.width = `${width}px`; canvas.style.height = `${height}px`; }
        const ctx = canvas.getContext("2d");
        ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
        ctx.clearRect(0, 0, width, height);
        const history = telemetry.altitudeHistory;
        let min = Infinity, max = -Infinity;
        for (const v of history) { min = Math.min(min, v); max = Math.max(max, v); }
        const span = Math.max(40, max - min);
        min -= span * 0.15; max += span * 0.15;
        const px = (i) => (i / (history.length - 1)) * width;
        const py = (v) => height - ((v - min) / (max - min)) * height;
        // Stacked ridge lines for depth
        for (let layer = 2; layer >= 0; layer--)
        {
            ctx.beginPath();
            for (let i = 0; i < history.length; i++)
            {
                const x = px(i), y = py(history[i]) + layer * 9;
                if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
            }
            ctx.strokeStyle = `rgba(255,122,26,${layer === 0 ? 0.95 : 0.35 - layer * 0.1})`;
            ctx.lineWidth = layer === 0 ? 1.6 : 1;
            ctx.stroke();
            if (layer === 0)
            {
                ctx.lineTo(width, height); ctx.lineTo(0, height); ctx.closePath();
                const fill = ctx.createLinearGradient(0, 0, 0, height);
                fill.addColorStop(0, "rgba(255,122,26,0.28)");
                fill.addColorStop(1, "rgba(255,122,26,0)");
                ctx.fillStyle = fill; ctx.fill();
            }
        }
        ctx.fillStyle = "rgba(255,255,255,0.5)";
        ctx.font = "10px system-ui, sans-serif";
        ctx.textAlign = "right";
        ctx.fillText(`${Math.round(telemetry.altitudeMetres)} m`, width - 4, 12);
    }

    const unsubscribe = telemetry.subscribe((reason) =>
    {
        if (reason === "tick" || reason === "body" || reason === "driveMode") refreshReadouts();
        if (reason === "climate" || reason === "tick") refreshClimate();
        if (reason === "settings") refreshReadouts();
    });
    Hmi.on("settings", refreshReadouts);

    activateTab(0);
    refreshReadouts();
    refreshClimate();

    return {
        unmount()
        {
            unsubscribe();
            disposeStages();
            layout.remove();
        },
        onBack()
        {
            if (activeTab !== 0) { tabs.querySelectorAll("button").forEach((b, i) => b.classList.toggle("active", i === 0)); activateTab(0); return true; }
            return false;
        },
    };
}

Hmi.registerApp({
    id: "vehicle",
    name: "Vehicle",
    icon: "fa-car-side",
    tint: "linear-gradient(145deg, #ff7a1a, #c2410c)",
    dock: true,
    summary: "3D vehicle · lamps · lock · climate · TPMS",
    keywords: "car tpms climate aircon lights lock hazard horn xray surround radar tyres pressure",
    mount,
});
