/*============================================================================================================================================
                                                INTERACTIVECANVASES.JS
============================================================================================================================================*/
// High-craft interactive HTML5 Canvas renderers for Navigation Map & 3 Playable Game Centre Mini-Games

import { NavigationDestinations } from "./VehicleTelemetryKernel.js";

export class NavigationMapRenderer
{
    constructor(canvas)
    {
        this.canvas = canvas;
        this.ctx = canvas.getContext("2d");
        this.pulsePhase = 0.0;
    }

    renderFrame(dtSec, kernel)
    {
        const canvas = this.canvas;
        const ctx = this.ctx;
        if (!canvas || !ctx) return;

        const dpr = Math.min(2, window.devicePixelRatio || 1);
        const w = canvas.clientWidth || 900;
        const h = canvas.clientHeight || 540;
        if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr))
        {
            canvas.width = Math.round(w * dpr);
            canvas.height = Math.round(h * dpr);
        }

        this.pulsePhase += dtSec;
        const accent = kernel.getActiveAccent().hex;
        const dest = NavigationDestinations[kernel.navRouteIndex % NavigationDestinations.length];
        const zoom = kernel.navZoom || 1.0;

        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        ctx.fillStyle = "#0b0c10";
        ctx.fillRect(0, 0, w, h);

        // Subtle radial ambient behind map center
        const bgGrad = ctx.createRadialGradient(w * 0.48, h * 0.52, 20, w * 0.48, h * 0.52, w * 0.65);
        bgGrad.addColorStop(0, "rgba(28, 36, 48, 0.42)");
        bgGrad.addColorStop(1, "rgba(8, 9, 12, 0.0)");
        ctx.fillStyle = bgGrad;
        ctx.fillRect(0, 0, w, h);

        ctx.save();
        ctx.translate(w * 0.5 + (kernel.navPanX || 0), h * 0.5 + (kernel.navPanY || 0));
        if (kernel.navPerspective3D)
        {
            ctx.transform(1.0, 0.0, -0.14, 0.84, 0.0, 18.0);
        }
        ctx.scale(zoom, zoom);
        ctx.translate(-w * 0.5, -h * 0.5);

        // Topographic elevation curves
        ctx.strokeStyle = "rgba(255, 255, 255, 0.035)";
        ctx.lineWidth = 1.0;
        for (let c = 0; c < 8; c++)
        {
            ctx.beginPath();
            const r = 110 + c * 68;
            ctx.ellipse(w * 0.72, h * 0.25, r * 1.35, r * 0.78, -0.35, 0, Math.PI * 2);
            ctx.stroke();
        }

        // Architectural urban block grid & arterial avenues
        ctx.strokeStyle = "rgba(120, 136, 164, 0.10)";
        ctx.lineWidth = 1.0;
        for (let gx = -2; gx <= 12; gx++)
        {
            const x = gx * 92;
            ctx.beginPath();
            ctx.moveTo(x, -120);
            ctx.lineTo(x + 48, h + 120);
            ctx.stroke();
        }
        for (let gy = -2; gy <= 8; gy++)
        {
            const y = gy * 84;
            ctx.beginPath();
            ctx.moveTo(-120, y);
            ctx.lineTo(w + 120, y + 36);
            ctx.stroke();
        }

        // Major arterial highways
        ctx.strokeStyle = "rgba(180, 198, 224, 0.14)";
        ctx.lineWidth = 6.0;
        ctx.beginPath();
        ctx.moveTo(-80, h * 0.82);
        ctx.bezierCurveTo(w * 0.30, h * 0.78, w * 0.52, h * 0.34, w + 80, h * 0.24);
        ctx.stroke();

        ctx.strokeStyle = "rgba(180, 198, 224, 0.10)";
        ctx.lineWidth = 4.0;
        ctx.beginPath();
        ctx.moveTo(w * 0.18, -60);
        ctx.quadraticCurveTo(w * 0.34, h * 0.50, w * 0.58, h + 80);
        ctx.stroke();

        // Active GPS route polyline (glowing outer halo + crisp inner core + flowing dash)
        const pts = dest.waypoints.map(([nx, ny]) => [nx * w, ny * h]);
        if (pts.length >= 2)
        {
            const traceRoute = () => {
                ctx.beginPath();
                ctx.moveTo(pts[0][0], pts[0][1]);
                for (let i = 1; i < pts.length - 1; i++)
                {
                    const xc = (pts[i][0] + pts[i + 1][0]) * 0.5;
                    const yc = (pts[i][1] + pts[i + 1][1]) * 0.5;
                    ctx.quadraticCurveTo(pts[i][0], pts[i][1], xc, yc);
                }
                const last = pts[pts.length - 1];
                ctx.lineTo(last[0], last[1]);
            };

            ctx.save();
            ctx.lineCap = "round";
            ctx.lineJoin = "round";
            ctx.strokeStyle = accent;
            ctx.globalAlpha = 0.20;
            ctx.lineWidth = 18.0;
            traceRoute();
            ctx.stroke();

            ctx.globalAlpha = 0.95;
            ctx.lineWidth = 4.5;
            traceRoute();
            ctx.stroke();

            // Animated flow dashes
            ctx.strokeStyle = "#ffffff";
            ctx.globalAlpha = 0.65;
            ctx.lineWidth = 2.0;
            ctx.setLineDash([10, 18]);
            ctx.lineDashOffset = -this.pulsePhase * 34.0;
            traceRoute();
            ctx.stroke();
            ctx.setLineDash([]);
            ctx.restore();

            // Destination Beacon
            const endPt = pts[pts.length - 1];
            const ringR = 12 + (Math.sin(this.pulsePhase * 3.0) * 0.5 + 0.5) * 10;
            ctx.strokeStyle = accent;
            ctx.lineWidth = 1.6;
            ctx.globalAlpha = 0.45;
            ctx.beginPath();
            ctx.arc(endPt[0], endPt[1], ringR, 0, Math.PI * 2);
            ctx.stroke();
            ctx.globalAlpha = 1.0;

            ctx.fillStyle = accent;
            ctx.beginPath();
            ctx.arc(endPt[0], endPt[1], 6.5, 0, Math.PI * 2);
            ctx.fill();
            ctx.fillStyle = "#0b0c10";
            ctx.beginPath();
            ctx.arc(endPt[0], endPt[1], 2.5, 0, Math.PI * 2);
            ctx.fill();

            // Destination pill label
            ctx.fillStyle = "rgba(19, 20, 24, 0.92)";
            ctx.strokeStyle = "rgba(255, 255, 255, 0.14)";
            ctx.lineWidth = 1;
            const lblW = 144;
            ctx.beginPath();
            ctx.roundRect(endPt[0] - lblW * 0.5, endPt[1] - 38, lblW, 22, 11);
            ctx.fill();
            ctx.stroke();
            ctx.fillStyle = "#e8ecf4";
            ctx.font = "500 10.5px 'DM Sans', sans-serif";
            ctx.textAlign = "center";
            ctx.textBaseline = "middle";
            ctx.fillText(dest.title, endPt[0], endPt[1] - 27);

            // Moving / live vehicle position marker near start of route
            const carX = pts[0][0] + (pts[1][0] - pts[0][0]) * 0.25;
            const carY = pts[0][1] + (pts[1][1] - pts[0][1]) * 0.25;
            const ang = Math.atan2(pts[1][1] - pts[0][1], pts[1][0] - pts[0][0]);

            ctx.save();
            ctx.translate(carX, carY);
            ctx.rotate(ang + Math.PI * 0.5);
            // Radar cone
            const coneGrad = ctx.createRadialGradient(0, 0, 2, 0, -24, 34);
            coneGrad.addColorStop(0, "rgba(255,255,255,0.28)");
            coneGrad.addColorStop(1, "rgba(255,255,255,0)");
            ctx.fillStyle = coneGrad;
            ctx.beginPath();
            ctx.moveTo(0, 0);
            ctx.lineTo(-16, -34);
            ctx.lineTo(16, -34);
            ctx.closePath();
            ctx.fill();

            ctx.fillStyle = "#ffffff";
            ctx.beginPath();
            ctx.moveTo(0, -11);
            ctx.lineTo(8, 8);
            ctx.lineTo(0, 4);
            ctx.lineTo(-8, 8);
            ctx.closePath();
            ctx.fill();
            ctx.restore();
        }

        // POI Markers (Superchargers / Parking)
        const pois = [
            { x: w * 0.34, y: h * 0.36, tag: "350kW", color: "#2edba0" },
            { x: w * 0.66, y: h * 0.64, tag: "P",     color: "#94a3b8" },
        ];
        for (const poi of pois)
        {
            ctx.fillStyle = "rgba(19, 20, 24, 0.90)";
            ctx.strokeStyle = poi.color;
            ctx.lineWidth = 1.2;
            ctx.beginPath();
            ctx.roundRect(poi.x - 18, poi.y - 10, 36, 20, 10);
            ctx.fill();
            ctx.stroke();
            ctx.fillStyle = poi.color;
            ctx.font = "500 9.5px 'DM Sans', sans-serif";
            ctx.textAlign = "center";
            ctx.textBaseline = "middle";
            ctx.fillText(poi.tag, poi.x, poi.y);
        }

        ctx.restore();
    }
}

export class GameCentreEngine
{
    constructor(canvas, onScoreUpdate)
    {
        this.canvas = canvas;
        this.ctx = canvas.getContext("2d");
        this.onScoreUpdate = onScoreUpdate;

        this.activeMode = "runner"; // "runner" | "drift" | "park"
        this.running = true;
        this.score = 0;
        this.combo = 1;
        this.t = 0;

        // Runner fields
        this.playerLane = 1;
        this.laneX = 1.0;
        this.nitroSec = 0.0;
        this.rivals = [
            { lane: 0, z: 0.25, color: "#ef4444" },
            { lane: 2, z: 0.62, color: "#38bdf8" },
            { lane: 1, z: 0.94, color: "#f59e38" },
        ];
        this.orb = { lane: 2, z: 0.45 };
        this.runnerSparks = [];

        // Drift fields
        this.driftAngle = 0.0;
        this.driftRadius = 115.0;
        this.driftSpeed = 1.65;
        this.driftSteer = 0.0;
        this.driftSmoke = [];

        // Parktronic fields
        this.parkCarX = 0.22;
        this.parkCarY = 0.56;
        this.parkCarHeading = 0.0;
        this.parkSteer = 0.0;
        this.parkThrottle = 0.0;
    }

    setMode(mode)
    {
        this.activeMode = mode;
        this.score = 0;
        this.combo = 1;
        this.driftSmoke = [];
        this.runnerSparks = [];
        if (mode === "park")
        {
            this.parkCarX = 0.20;
            this.parkCarY = 0.56;
            this.parkCarHeading = 0.0;
        }
    }

    triggerInput(kind)
    {
        if (this.activeMode === "runner")
        {
            if (kind === "left") this.playerLane = Math.max(0, this.playerLane - 1);
            if (kind === "right") this.playerLane = Math.min(2, this.playerLane + 1);
            if (kind === "boost") this.nitroSec = 1.6;
        }
        else if (this.activeMode === "drift")
        {
            if (kind === "left") this.driftSteer = -1.0;
            if (kind === "right") this.driftSteer = 1.0;
            if (kind === "boost") this.driftSpeed = 2.45;
            if (kind === "release") { this.driftSteer = 0.0; this.driftSpeed = 1.65; }
        }
        else if (this.activeMode === "park")
        {
            if (kind === "left") this.parkSteer = -1.0;
            if (kind === "right") this.parkSteer = 1.0;
            if (kind === "boost") this.parkThrottle = 1.0;
            if (kind === "reverse") this.parkThrottle = -1.0;
            if (kind === "release") { this.parkSteer = 0.0; this.parkThrottle = 0.0; }
        }
    }

    stepAndRender(dtSec, kernel)
    {
        const canvas = this.canvas;
        const ctx = this.ctx;
        if (!canvas || !ctx) return;

        const dpr = Math.min(2, window.devicePixelRatio || 1);
        const w = canvas.clientWidth || 860;
        const h = canvas.clientHeight || 460;
        if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr))
        {
            canvas.width = Math.round(w * dpr);
            canvas.height = Math.round(h * dpr);
        }

        const dt = Math.min(0.05, Math.max(0.001, dtSec));
        this.t += dt;
        const accent = kernel.getActiveAccent().hex;

        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        ctx.fillStyle = "#090a0e";
        ctx.fillRect(0, 0, w, h);

        if (this.activeMode === "runner")
        {
            this._renderRunner(dt, w, h, accent);
        }
        else if (this.activeMode === "drift")
        {
            this._renderDrift(dt, w, h, accent);
        }
        else
        {
            this._renderPark(dt, w, h, accent);
        }

        if (this.onScoreUpdate)
        {
            this.onScoreUpdate(this.activeMode, Math.round(this.score), this.combo);
        }
    }

    _renderRunner(dt, w, h, accent)
    {
        this.laneX += (this.playerLane - this.laneX) * Math.min(1, dt * 14);
        const boosting = this.nitroSec > 0;
        if (boosting) this.nitroSec = Math.max(0, this.nitroSec - dt);
        const scrollRate = boosting ? 1.15 : 0.62;
        this.score += dt * (boosting ? 180 : 85);

        const horizonY = h * 0.24;
        const roadBottomW = w * 0.72;
        const roadTopW = w * 0.14;
        const cx = w * 0.5;

        // Night sky glow
        const sky = ctx.createLinearGradient(0, 0, 0, horizonY);
        sky.addColorStop(0, "#07080c");
        sky.addColorStop(1, "#131722");
        ctx.fillStyle = sky;
        ctx.fillRect(0, 0, w, horizonY);

        // Highway trapezoid
        ctx.fillStyle = "#11131a";
        ctx.beginPath();
        ctx.moveTo(cx - roadTopW * 0.5, horizonY);
        ctx.lineTo(cx + roadTopW * 0.5, horizonY);
        ctx.lineTo(cx + roadBottomW * 0.5, h);
        ctx.lineTo(cx - roadBottomW * 0.5, h);
        ctx.closePath();
        ctx.fill();

        // Neon highway edge rails
        ctx.strokeStyle = accent;
        ctx.lineWidth = 2.0;
        ctx.beginPath();
        ctx.moveTo(cx - roadTopW * 0.5, horizonY);
        ctx.lineTo(cx - roadBottomW * 0.5, h);
        ctx.moveTo(cx + roadTopW * 0.5, horizonY);
        ctx.lineTo(cx + roadBottomW * 0.5, h);
        ctx.stroke();

        // Perspective lane dashes
        const dashPhase = (this.t * scrollRate * 4.0) % 1.0;
        ctx.strokeStyle = "rgba(255,255,255,0.22)";
        ctx.lineWidth = 1.6;
        for (const laneEdge of [-1 / 6, 1 / 6])
        {
            for (let s = 0; s < 10; s++)
            {
                const z0 = (s + dashPhase) / 10.0;
                const z1 = Math.min(1.0, z0 + 0.045);
                const p0 = z0 * z0;
                const p1 = z1 * z1;
                const y0 = horizonY + p0 * (h - horizonY);
                const y1 = horizonY + p1 * (h - horizonY);
                const w0 = roadTopW + p0 * (roadBottomW - roadTopW);
                const w1 = roadTopW + p1 * (roadBottomW - roadTopW);
                ctx.beginPath();
                ctx.moveTo(cx + laneEdge * w0, y0);
                ctx.lineTo(cx + laneEdge * w1, y1);
                ctx.stroke();
            }
        }

        const projectLane = (lane, z) => {
            const p = z * z;
            const y = horizonY + p * (h - horizonY);
            const rw = roadTopW + p * (roadBottomW - roadTopW);
            const x = cx + ((lane - 1) / 3.0) * rw;
            return { x, y, scale: 0.22 + p * 0.92 };
        };

        // Energy orb
        this.orb.z += dt * scrollRate * 0.85;
        if (this.orb.z > 1.04)
        {
            this.orb.z = 0.05;
            this.orb.lane = Math.floor(Math.random() * 3);
        }
        if (this.orb.z > 0.78 && this.orb.z < 0.92 && Math.abs(this.orb.lane - this.laneX) < 0.45)
        {
            this.score += 250 * this.combo;
            this.combo = Math.min(8, this.combo + 1);
            this.nitroSec = Math.max(this.nitroSec, 1.1);
            const op = projectLane(this.orb.lane, this.orb.z);
            for (let k = 0; k < 14; k++)
            {
                this.runnerSparks.push({ x: op.x, y: op.y, vx: (Math.random() - 0.5) * 180, vy: (Math.random() - 0.5) * 180, life: 1.0, color: accent });
            }
            this.orb.z = 0.04;
            this.orb.lane = Math.floor(Math.random() * 3);
        }
        const orbPos = projectLane(this.orb.lane, this.orb.z);
        ctx.fillStyle = accent;
        ctx.beginPath();
        ctx.arc(orbPos.x, orbPos.y, 11 * orbPos.scale, 0, Math.PI * 2);
        ctx.fill();

        // Rival cars
        for (const rv of this.rivals)
        {
            rv.z += dt * scrollRate * 0.72;
            if (rv.z > 1.08)
            {
                rv.z = 0.03;
                rv.lane = Math.floor(Math.random() * 3);
            }
            if (rv.z > 0.80 && rv.z < 0.92 && Math.abs(rv.lane - this.laneX) < 0.42)
            {
                this.combo = 1;
                this.score = Math.max(0, this.score - 120);
                rv.z = 0.04;
                rv.lane = (this.playerLane + 1) % 3;
            }
            const rp = projectLane(rv.lane, rv.z);
            const cw = 52 * rp.scale;
            const ch = 28 * rp.scale;
            ctx.fillStyle = "#181a22";
            ctx.strokeStyle = rv.color;
            ctx.lineWidth = 1.6;
            ctx.beginPath();
            ctx.roundRect(rp.x - cw * 0.5, rp.y - ch * 0.5, cw, ch, 6 * rp.scale);
            ctx.fill();
            ctx.stroke();
            // Tail light bar
            ctx.fillStyle = rv.color;
            ctx.fillRect(rp.x - cw * 0.42, rp.y + ch * 0.25, cw * 0.84, Math.max(2, 4 * rp.scale));
        }

        // Player GT silhouette
        const pp = projectLane(this.laneX, 0.86);
        const pw = 76;
        const ph = 38;
        ctx.save();
        ctx.translate(pp.x, pp.y);
        ctx.rotate((this.playerLane - this.laneX) * 0.14);
        if (boosting)
        {
            ctx.fillStyle = accent;
            ctx.globalAlpha = 0.75;
            ctx.beginPath();
            ctx.ellipse(-18, 22, 6, 16 + Math.random() * 10, 0, 0, Math.PI * 2);
            ctx.ellipse(18, 22, 6, 16 + Math.random() * 10, 0, 0, Math.PI * 2);
            ctx.fill();
            ctx.globalAlpha = 1.0;
        }
        ctx.fillStyle = "#1a1d26";
        ctx.strokeStyle = "#e8eef8";
        ctx.lineWidth = 1.8;
        ctx.beginPath();
        ctx.roundRect(-pw * 0.5, -ph * 0.5, pw, ph, 10);
        ctx.fill();
        ctx.stroke();
        ctx.fillStyle = "#ef4444";
        ctx.fillRect(-pw * 0.42, ph * 0.28, pw * 0.84, 3.5);
        ctx.restore();

        // Sparks
        for (let i = this.runnerSparks.length - 1; i >= 0; i--)
        {
            const sp = this.runnerSparks[i];
            sp.x += sp.vx * dt;
            sp.y += sp.vy * dt;
            sp.life -= dt * 2.2;
            if (sp.life <= 0) { this.runnerSparks.splice(i, 1); continue; }
            ctx.globalAlpha = sp.life;
            ctx.fillStyle = sp.color;
            ctx.beginPath();
            ctx.arc(sp.x, sp.y, 3.2 * sp.life, 0, Math.PI * 2);
            ctx.fill();
        }
        ctx.globalAlpha = 1.0;
    }

    _renderDrift(dt, w, h, accent)
    {
        const cx = w * 0.5;
        const cy = h * 0.5;
        this.driftRadius = Math.max(78, Math.min(168, this.driftRadius + this.driftSteer * dt * 80));
        this.driftAngle = (this.driftAngle + this.driftSpeed * dt) % (Math.PI * 2.0);
        const inZone = Math.abs(this.driftRadius - 122) < 26;
        if (inZone)
        {
            this.score += dt * 140 * this.combo;
            if (Math.random() < 0.04) this.combo = Math.min(6, this.combo + 1);
        }

        // Asphalt ring
        ctx.strokeStyle = "rgba(255,255,255,0.08)";
        ctx.lineWidth = 74;
        ctx.beginPath();
        ctx.arc(cx, cy, 122, 0, Math.PI * 2);
        ctx.stroke();

        // Target drift clipping line
        ctx.strokeStyle = accent;
        ctx.lineWidth = 1.6;
        ctx.setLineDash([8, 8]);
        ctx.beginPath();
        ctx.arc(cx, cy, 122, 0, Math.PI * 2);
        ctx.stroke();
        ctx.setLineDash([]);

        // Center apex tower
        ctx.fillStyle = "#161820";
        ctx.strokeStyle = accent;
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(cx, cy, 24, 0, Math.PI * 2);
        ctx.fill();
        ctx.stroke();

        const carX = cx + Math.cos(this.driftAngle) * this.driftRadius;
        const carY = cy + Math.sin(this.driftAngle) * this.driftRadius;

        this.driftSmoke.push({ x: carX, y: carY, life: 1.0, r: 4 });
        if (this.driftSmoke.length > 90) this.driftSmoke.shift();
        for (let i = this.driftSmoke.length - 1; i >= 0; i--)
        {
            const sm = this.driftSmoke[i];
            sm.life -= dt * 1.1;
            sm.r += dt * 14;
            if (sm.life <= 0) { this.driftSmoke.splice(i, 1); continue; }
            ctx.fillStyle = inZone ? `rgba(56, 209, 250, ${sm.life * 0.22})` : `rgba(200, 210, 224, ${sm.life * 0.16})`;
            ctx.beginPath();
            ctx.arc(sm.x, sm.y, sm.r, 0, Math.PI * 2);
            ctx.fill();
        }

        ctx.save();
        ctx.translate(carX, carY);
        ctx.rotate(this.driftAngle + Math.PI * 0.5 - 0.42);
        ctx.fillStyle = "#1d2029";
        ctx.strokeStyle = "#ffffff";
        ctx.lineWidth = 1.6;
        ctx.beginPath();
        ctx.roundRect(-16, -28, 32, 56, 8);
        ctx.fill();
        ctx.stroke();
        ctx.fillStyle = "#ef4444";
        ctx.fillRect(-12, 22, 24, 3);
        ctx.restore();
    }

    _renderPark(dt, w, h, accent)
    {
        this.parkCarHeading += this.parkSteer * this.parkThrottle * dt * 1.65;
        this.parkCarX = Math.max(0.12, Math.min(0.88, this.parkCarX + Math.cos(this.parkCarHeading) * this.parkThrottle * dt * 0.16));
        this.parkCarY = Math.max(0.18, Math.min(0.82, this.parkCarY + Math.sin(this.parkCarHeading) * this.parkThrottle * dt * 0.16));

        const bayX = w * 0.74;
        const bayY = h * 0.50;
        const carPx = this.parkCarX * w;
        const carPy = this.parkCarY * h;
        const dist = Math.hypot(carPx - bayX, carPy - bayY);
        const alignPct = Math.max(0, Math.min(100, Math.round(100 - dist * 0.26)));
        this.score = alignPct;
        this.combo = alignPct >= 90 ? 3 : 1;

        // Parking bay markings
        ctx.strokeStyle = alignPct >= 88 ? "#2edba0" : accent;
        ctx.lineWidth = 2.0;
        ctx.setLineDash([8, 6]);
        ctx.strokeRect(bayX - 56, bayY - 32, 112, 64);
        ctx.setLineDash([]);

        // Ultrasonic proximity arcs around car
        for (let r = 1; r <= 3; r++)
        {
            ctx.strokeStyle = dist < 45 ? "rgba(46, 219, 160, 0.35)" : "rgba(245, 158, 56, 0.25)";
            ctx.lineWidth = 1.2;
            ctx.beginPath();
            ctx.arc(carPx, carPy, 32 + r * 18, 0, Math.PI * 2);
            ctx.stroke();
        }

        ctx.save();
        ctx.translate(carPx, carPy);
        ctx.rotate(this.parkCarHeading);
        ctx.fillStyle = "#191c24";
        ctx.strokeStyle = "#f1f5f9";
        ctx.lineWidth = 1.6;
        ctx.beginPath();
        ctx.roundRect(-36, -18, 72, 36, 9);
        ctx.fill();
        ctx.stroke();
        ctx.fillStyle = accent;
        ctx.fillRect(28, -14, 4, 8);
        ctx.fillRect(28, 6, 4, 8);
        ctx.restore();
    }
}
