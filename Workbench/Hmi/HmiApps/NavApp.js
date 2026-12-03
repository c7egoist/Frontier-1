/*============================================================================================================================================*/
/*                                                      NAVAPP.JS                                                                           */
/*============================================================================================================================================*/
// 🧩 Nav (installable from the App Store): camera-follow map drawn on a 2D canvas over a local street grid, route
//    from the vehicle's current position to a chosen destination, turn list with distances, live ETA driven by the
//    telemetry speed. Routes are simulated on the HMI's own road graph — no map tiles are fetched.

import { Hmi, telemetry } from "../HmiKernel.js";
import { el, icon } from "../HmiDom.js";

const GridSpacing = 120; // metres between streets
const PixelsPerMetre = 1.9;

const Destinations = Object.freeze([
    { id: "home", name: "Home", sub: "Benoni · Lakefield", icon: "fa-house", gx: 6, gy: -4 },
    { id: "work", name: "Work", sub: "Sandton · Grayston Dr", icon: "fa-briefcase", gx: -7, gy: 8 },
    { id: "dealer", name: "Frontier Benoni", sub: "Dealer · service", icon: "fa-screwdriver-wrench", gx: -2, gy: 2 },
    { id: "charger", name: "Lakefield Mall", sub: "Charger · 150 kW DC", icon: "fa-charging-station", gx: 3, gy: 7 },
]);

function routeBetween(from, to)
{
    const midX = { x: to.gx, y: from.y };
    const points = [{ x: from.x, y: from.y }];
    if (Math.abs(to.gx - from.x) > 0 && Math.abs(to.gy - from.y) > 0) points.push(midX);
    points.push({ x: to.gx, y: to.gy });
    return points;
}

function buildTurns(route, travelledMetres)
{
    const turns = [];
    let cumulative = 0;
    for (let i = 0; i < route.length - 1; i++)
    {
        const a = route[i], b = route[i + 1];
        const length = Math.hypot((b.x - a.x) * GridSpacing, (b.y - a.y) * GridSpacing);
        const headingA = i === 0 ? Math.atan2(b.y - a.y, b.x - a.x) : Math.atan2(a.y - route[i - 1].y, a.x - route[i - 1].x);
        const headingB = Math.atan2(b.y - a.y, b.x - a.x);
        let delta = headingB - headingA;
        while (delta > Math.PI) delta -= Math.PI * 2;
        while (delta < -Math.PI) delta += Math.PI * 2;
        if (Math.abs(delta) > 0.3) turns.push({ kind: delta > 0 ? "right" : "left", at: cumulative, length });
        else if (i === 0) turns.push({ kind: "straight", at: cumulative, length });
        cumulative += length;
    }
    return turns.map((t) => ({ ...t, remaining: Math.max(0, t.at - travelledMetres) }));
}

function mount(host)
{
    const layout = el("div", { class: "nav-layout" });
    const stage = el("div", { class: "nav-stage" });
    const canvas = el("canvas");
    const maneuver = el("div", { class: "nav-maneuver" }, icon("fa-arrow-up"), el("div", {}, el("div", { class: "nav-maneuver-dist", text: "—" }), el("div", { class: "nav-maneuver-label", text: "Head north" })));
    const eta = el("div", { class: "nav-eta" }, el("div", { class: "nav-eta-time", text: "—" }), el("div", { class: "nav-eta-sub", text: "ETA · — km" }));
    stage.append(canvas, maneuver, eta);
    const side = el("div", { class: "nav-side" });
    const search = el("div", { class: "nav-search" },
        el("div", { class: "nav-search-row" }, icon("fa-location-dot"), el("span", { text: "Current position" })),
        el("div", { class: "nav-search-row to" }, icon("fa-flag-checkered"), el("span", { class: "nav-destination-name", text: "Choose a destination" })),
    );
    const destinations = el("div", { class: "nav-turns hmi-scroll" });
    side.append(search, destinations);
    layout.append(stage, side);
    host.appendChild(layout);

    const car = { x: -8, y: 6 };
    let route = null;
    let destination = null;
    let travelledMetres = 0;
    let request = 0;
    let lastTimestamp = performance.now();
    let lastBucket = -1;

    function setDestination(d)
    {
        destination = d;
        const snapped = { x: Math.round(car.x), y: Math.round(car.y) };
        route = routeBetween(snapped, d);
        travelledMetres = 0;
        search.querySelector(".nav-destination-name").textContent = `${d.name} · ${d.sub}`;
        renderDestinations();
    }

    function renderDestinations()
    {
        destinations.innerHTML = "";
        if (route)
        {
            const turns = buildTurns(route, travelledMetres);
            turns.forEach((turn, index) =>
            {
                destinations.appendChild(el("div", { class: `nav-turn${index === 0 ? " next" : ""}` },
                    icon(turn.kind === "left" ? "fa-arrow-left" : turn.kind === "right" ? "fa-arrow-right" : "fa-arrow-up"),
                    el("span", { text: turn.kind === "left" ? "Turn left" : turn.kind === "right" ? "Turn right" : "Continue straight" }),
                    el("span", { class: "nav-turn-dist", text: `${Math.round(turn.remaining / 10) * 10} m` })));
            });
            destinations.appendChild(el("div", { class: "nav-turn" }, icon("fa-flag-checkered"), el("span", { text: `Arrive · ${destination.name}` }), el("span", { class: "nav-turn-dist", text: destination.sub })));
        }
        for (const d of Destinations)
        {
            const node = el("button", { class: "hmi-row", type: "button", style: { cursor: "pointer", width: "100%", textAlign: "left" } },
                el("div", { class: "hmi-row-icon", style: { background: "linear-gradient(145deg,#ff7a1a,#c2410c)" } }, icon(d.icon)),
                el("div", { class: "hmi-row-main" }, el("div", { class: "hmi-row-title", text: d.name }), el("div", { class: "hmi-row-sub", text: d.sub })),
                destination?.id === d.id ? el("span", { class: "hmi-chip on" }, icon("fa-route"), el("span", { text: "Routing" })) : el("span", { class: "hmi-chip" }, el("span", { text: "Go" })),
            );
            node.addEventListener("click", () => { setDestination(d); Hmi.toast(`Routing to ${d.name}`, "fa-route"); });
            destinations.appendChild(node);
        }
    }

    function totalLength()
    {
        let total = 0;
        for (let i = 0; i < route.length - 1; i++) total += Math.hypot((route[i + 1].x - route[i].x) * GridSpacing, (route[i + 1].y - route[i].y) * GridSpacing);
        return total;
    }

    function positionAt(metres)
    {
        let remaining = metres;
        for (let i = 0; i < route.length - 1; i++)
        {
            const a = route[i], b = route[i + 1];
            const length = Math.hypot((b.x - a.x) * GridSpacing, (b.y - a.y) * GridSpacing);
            if (remaining <= length || i === route.length - 2)
            {
                const t = length ? Math.min(1, remaining / length) : 0;
                return { x: a.x + (b.x - a.x) * t, y: a.y + (b.y - a.y) * t, heading: Math.atan2(b.y - a.y, b.x - a.x) };
            }
            remaining -= length;
        }
        return { x: route[route.length - 1].x, y: route[route.length - 1].y, heading: 0 };
    }

    function advance(dt)
    {
        if (!route) return;
        const speedMetres = telemetry.reading.speedKph / 3.6;
        travelledMetres += speedMetres * dt;
        if (travelledMetres >= totalLength())
        {
            travelledMetres = 0;
            car.x = route[route.length - 1].x; car.y = route[route.length - 1].y;
            route = routeBetween({ x: Math.round(car.x), y: Math.round(car.y) }, destination);
            Hmi.toast(`Arrived at ${destination.name} · routing back`, "fa-flag-checkered", "good");
        }
        const p = positionAt(travelledMetres);
        car.x = p.x; car.y = p.y; car.heading = p.heading;
    }

    function draw()
    {
        const width = stage.clientWidth, height = stage.clientHeight;
        if (!width || !height) return;
        const ratio = Math.min(window.devicePixelRatio || 1, 2);
        if (canvas.width !== Math.floor(width * ratio)) { canvas.width = Math.floor(width * ratio); canvas.height = Math.floor(height * ratio); canvas.style.width = `${width}px`; canvas.style.height = `${height}px`; }
        const ctx = canvas.getContext("2d");
        ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
        ctx.fillStyle = "#0b0d10";
        ctx.fillRect(0, 0, width, height);
        const cx = width / 2, cy = height / 2;
        const toScreen = (gx, gy) => [cx + (gx - car.x) * GridSpacing * PixelsPerMetre, cy - (gy - car.y) * GridSpacing * PixelsPerMetre];
        const visibleGridX = Math.ceil(width / (GridSpacing * PixelsPerMetre)) + 2;
        const visibleGridY = Math.ceil(height / (GridSpacing * PixelsPerMetre)) + 2;
        const startX = Math.floor(car.x) - visibleGridX, endX = Math.floor(car.x) + visibleGridX;
        const startY = Math.floor(car.y) - visibleGridY, endY = Math.floor(car.y) + visibleGridY;
        ctx.lineWidth = 1;
        ctx.strokeStyle = "rgba(255,255,255,0.14)";
        for (let gx = startX; gx <= endX; gx++)
        {
            const [x0, y0] = toScreen(gx, startY), [x1, y1] = toScreen(gx, endY);
            ctx.beginPath(); ctx.moveTo(x0, y0); ctx.lineTo(x1, y1); ctx.stroke();
        }
        for (let gy = startY; gy <= endY; gy++)
        {
            const [x0, y0] = toScreen(startX, gy), [x1, y1] = toScreen(endX, gy);
            ctx.beginPath(); ctx.moveTo(x0, y0); ctx.lineTo(x1, y1); ctx.stroke();
        }
        ctx.strokeStyle = "rgba(255,255,255,0.32)";
        ctx.lineWidth = 4;
        {
            const [x0, y0] = toScreen(0, startY), [x1, y1] = toScreen(0, endY);
            ctx.beginPath(); ctx.moveTo(x0, y0); ctx.lineTo(x1, y1); ctx.stroke();
            const [u0, v0] = toScreen(startX, 0), [u1, v1] = toScreen(endX, 0);
            ctx.beginPath(); ctx.moveTo(u0, v0); ctx.lineTo(u1, v1); ctx.stroke();
        }
        ctx.fillStyle = "rgba(255,255,255,0.35)";
        ctx.font = "11px system-ui, sans-serif";
        const [r21x, r21y] = toScreen(0, car.y + 4);
        ctx.fillText("R21", r21x + 6, r21y);
        const [n12x, n12y] = toScreen(car.x + 4, 0);
        ctx.fillText("N12", n12x, n12y - 6);
        if (route)
        {
            ctx.strokeStyle = "#ff7a1a";
            ctx.lineWidth = 7;
            ctx.lineJoin = "round";
            ctx.lineCap = "round";
            ctx.beginPath();
            route.forEach((p, i) => { const [x, y] = toScreen(p.x, p.y); if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y); });
            ctx.stroke();
            const dest = route[route.length - 1];
            const [dx, dy] = toScreen(dest.x, dest.y);
            ctx.fillStyle = "#ff7a1a";
            ctx.beginPath(); ctx.arc(dx, dy, 9, 0, Math.PI * 2); ctx.fill();
            ctx.fillStyle = "#fff";
            ctx.beginPath(); ctx.arc(dx, dy, 4, 0, Math.PI * 2); ctx.fill();
            ctx.font = "600 12px system-ui, sans-serif";
            ctx.fillText(destination.name, dx + 14, dy + 4);
        }
        ctx.save();
        ctx.translate(cx, cy);
        ctx.rotate(-car.heading);
        ctx.fillStyle = "#ffffff";
        ctx.shadowColor = "rgba(0,0,0,0.6)";
        ctx.shadowBlur = 12;
        ctx.beginPath();
        ctx.moveTo(14, 0); ctx.lineTo(6, -7); ctx.lineTo(-12, -7); ctx.lineTo(-12, 7); ctx.lineTo(6, 7);
        ctx.closePath(); ctx.fill();
        ctx.restore();
        ctx.fillStyle = "rgba(255,255,255,0.45)";
        ctx.font = "11px system-ui, sans-serif";
        ctx.fillText("N ↑", width - 30, 24);
        ctx.fillRect(width - 100, height - 22, GridSpacing * PixelsPerMetre * 0.5, 2);
        ctx.fillText("60 m", width - 100, height - 28);
    }

    function updateHud()
    {
        if (!route) { maneuver.querySelector(".nav-maneuver-dist").textContent = "—"; maneuver.querySelector(".nav-maneuver-label").textContent = "Choose a destination"; eta.querySelector(".nav-eta-time").textContent = "—"; eta.querySelector(".nav-eta-sub").textContent = "ETA · — km"; return; }
        const remaining = Math.max(0, totalLength() - travelledMetres);
        const minutes = remaining / Math.max(20, telemetry.reading.speedKph / 3.6) / 60;
        const now = new Date(Date.now() + minutes * 60000);
        eta.querySelector(".nav-eta-time").textContent = Hmi.format.clock(now);
        eta.querySelector(".nav-eta-sub").textContent = `ETA · ${(remaining / 1000).toFixed(1)} km · ${Math.max(1, Math.round(minutes))} min`;
        const turns = buildTurns(route, travelledMetres);
        const next = turns.find((t) => t.remaining > 0) ?? turns[turns.length - 1];
        if (next)
        {
            maneuver.querySelector(".nav-maneuver-dist").textContent = next.remaining >= 1000 ? `${(next.remaining / 1000).toFixed(1)} km` : `${Math.round(next.remaining / 10) * 10} m`;
            maneuver.querySelector(".nav-maneuver-label").textContent = next.kind === "left" ? "Turn left" : next.kind === "right" ? "Turn right" : "Continue straight";
            maneuver.querySelector("i").className = `fa-solid ${next.kind === "left" ? "fa-arrow-left" : next.kind === "right" ? "fa-arrow-right" : "fa-arrow-up"}`;
        }
        const bucket = Math.floor(travelledMetres / 50);
        if (bucket !== lastBucket) { lastBucket = bucket; renderDestinations(); }
    }

    const loop = (nowMs) =>
    {
        const dt = Math.min(0.05, Math.max(0.001, (nowMs - lastTimestamp) / 1000));
        lastTimestamp = nowMs;
        advance(dt);
        draw();
        updateHud();
        request = requestAnimationFrame(loop);
    };
    setDestination(Destinations[0]);
    request = requestAnimationFrame(loop);

    return {
        unmount() { cancelAnimationFrame(request); layout.remove(); },
    };
}

Hmi.registerApp({
    id: "nav",
    name: "Nav",
    icon: "fa-route",
    tint: "linear-gradient(145deg, #2f9bff, #1e3a8a)",
    removable: true,
    summary: "Routes · ETA · turn list",
    keywords: "nav navigation map route directions eta",
    mount,
});
