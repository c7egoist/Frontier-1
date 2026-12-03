/*============================================================================================================================================
                                                  OSVISUALCRAFTS.JS
============================================================================================================================================*/
// Bespoke multi-layered app icon artwork (ARUI / iOS7 inspired) + live animated Canvas gauges (Steer-Arc Radar & TPMS Quad Ring)

export function buildRichAppIconTile(appId, title, badgeText = "", osId = "aero")
{
    const palette = {
        vehicle:    { top: "#3b82f6", bot: "#1d4ed8", glow: "#60a5fa", glyph: "car" },
        navigation: { top: "#10b981", bot: "#047857", glow: "#34d399", glyph: "nav" },
        messaging:  { top: "#0ea5e9", bot: "#0369a1", glow: "#38bdf8", glyph: "msg" },
        games:      { top: "#f97316", bot: "#c2410c", glow: "#fb923c", glyph: "game" },
        market:     { top: "#ef4444", bot: "#b91c1c", glow: "#f87171", glyph: "market" },
        feed:       { top: "#ec4899", bot: "#9d174d", glow: "#f472b6", glyph: "feed" },
        display:    { top: "#eab308", bot: "#a16207", glow: "#facc15", glyph: "display" },
        ota:        { top: "#6366f1", bot: "#3730a3", glow: "#818cf8", glyph: "ota" },
        xray:       { top: "#06b6d4", bot: "#0e7490", glow: "#22d3ee", glyph: "xray" },
        climate:    { top: "#14b8a6", bot: "#0f766e", glow: "#2dd4bf", glyph: "climate" },
        tracktimer: { top: "#f43f5e", bot: "#be123c", glow: "#fb7185", glyph: "timer" },
        chargegrid: { top: "#22c55e", bot: "#15803d", glow: "#4ade80", glyph: "bolt" },
        sentryvault:{ top: "#0284c7", bot: "#0369a1", glow: "#38bdf8", glyph: "shield" },
        trailatlas: { top: "#d97706", bot: "#92400e", glow: "#fbbf24", glyph: "map" },
        zenithsky:  { top: "#38bdf8", bot: "#0284c7", glow: "#7dd3fc", glyph: "cloud" },
        driftcoach: { top: "#a855f7", bot: "#6b21a8", glow: "#c084fc", glyph: "gauge" },
    }[appId] ?? { top: "#475569", bot: "#1e293b", glow: "#94a3b8", glyph: "car" };

    const innerSvg = {
        car:     `<path d="M9 21h14l1.6-4.5c.3-.8-.1-1.7-.9-2.1L22 13.5l-1.8-4.1c-.4-.9-1.3-1.4-2.3-1.4h-3.8c-1 0-1.9.5-2.3 1.4L10 13.5l-1.7.9c-.8.4-1.2 1.3-.9 2.1L9 21z" fill="rgba(255,255,255,0.92)"/><circle cx="11.5" cy="17.5" r="1.4" fill="${palette.bot}"/><circle cx="20.5" cy="17.5" r="1.4" fill="${palette.bot}"/>`,
        nav:     `<polygon points="16,6 25,24 16,20.5 7,24" fill="rgba(255,255,255,0.95)"/><polygon points="16,6 25,24 16,20.5" fill="rgba(255,255,255,0.65)"/>`,
        msg:     `<path d="M7 10.5C7 8.6 8.6 7 10.5 7h11C23.4 7 25 8.6 25 10.5v7c0 1.9-1.6 3.5-3.5 3.5H13l-4.5 3.5V21C7.6 20.6 7 19.6 7 18.5v-8z" fill="rgba(255,255,255,0.94)"/><circle cx="12.5" cy="14" r="1.3" fill="${palette.bot}"/><circle cx="16" cy="14" r="1.3" fill="${palette.bot}"/><circle cx="19.5" cy="14" r="1.3" fill="${palette.bot}"/>`,
        game:    `<rect x="6" y="10" width="20" height="12" rx="6" fill="rgba(255,255,255,0.94)"/><path d="M10.5 14v4M8.5 16h4" stroke="${palette.bot}" stroke-width="2" stroke-linecap="round"/><circle cx="20" cy="14.5" r="1.3" fill="${palette.bot}"/><circle cx="22.5" cy="17" r="1.3" fill="${palette.bot}"/>`,
        market:  `<path d="M8 11h16l-1.2 12.5c-.1.9-.9 1.5-1.8 1.5H11c-.9 0-1.7-.6-1.8-1.5L8 11z" fill="rgba(255,255,255,0.94)"/><path d="M12 11V9a4 4 0 0 1 8 0v2" fill="none" stroke="rgba(255,255,255,0.94)" stroke-width="2.2" stroke-linecap="round"/>`,
        feed:    `<rect x="7" y="7" width="18" height="18" rx="3" fill="rgba(255,255,255,0.94)"/><rect x="10" y="10.5" width="12" height="5" rx="1.2" fill="${palette.bot}"/><rect x="10" y="17.5" width="8" height="2" rx="1" fill="${palette.bot}" opacity="0.65"/><rect x="10" y="20.8" width="11" height="2" rx="1" fill="${palette.bot}" opacity="0.45"/>`,
        display: `<circle cx="16" cy="16" r="5" fill="rgba(255,255,255,0.96)"/><g stroke="rgba(255,255,255,0.92)" stroke-width="2" stroke-linecap="round"><line x1="16" y1="6" x2="16" y2="8.5"/><line x1="16" y1="23.5" x2="16" y2="26"/><line x1="6" y1="16" x2="8.5" y2="16"/><line x1="23.5" y1="16" x2="26" y2="16"/><line x1="9" y1="9" x2="10.8" y2="10.8"/><line x1="21.2" y1="21.2" x2="23" y2="23"/><line x1="23" y1="9" x2="21.2" y2="10.8"/><line x1="10.8" y1="21.2" x2="9" y2="23"/></g>`,
        ota:     `<circle cx="16" cy="16" r="9" fill="none" stroke="rgba(255,255,255,0.92)" stroke-width="2.2"/><path d="M16 11v8M12.5 15.5L16 19l3.5-3.5" fill="none" stroke="rgba(255,255,255,0.95)" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/>`,
        xray:    `<rect x="7" y="8" width="18" height="16" rx="4" fill="none" stroke="rgba(255,255,255,0.9)" stroke-width="2"/><line x1="16" y1="6" x2="16" y2="26" stroke="#a5f3fc" stroke-width="2"/><circle cx="16" cy="16" r="3.5" fill="rgba(255,255,255,0.9)"/>`,
        climate: `<path d="M8 13h11a2.5 2.5 0 1 0-2.5-2.5M7 17h14a2.5 2.5 0 1 1-2.5 2.5" fill="none" stroke="rgba(255,255,255,0.95)" stroke-width="2.2" stroke-linecap="round"/>`,
        timer:   `<circle cx="16" cy="17" r="8" fill="none" stroke="rgba(255,255,255,0.94)" stroke-width="2.2"/><path d="M16 13v4l3 2M13 6h6" stroke="rgba(255,255,255,0.94)" stroke-width="2" stroke-linecap="round"/>`,
        bolt:    `<polygon points="17.5,6 9.5,17 15.5,17 14.5,26 22.5,15 16.5,15" fill="rgba(255,255,255,0.95)"/>`,
        shield:  `<path d="M16 6l8 3.2v6.5c0 5-3.4 9.2-8 10.5-4.6-1.3-8-5.5-8-10.5V9.2L16 6z" fill="rgba(255,255,255,0.92)"/>`,
        map:     `<polygon points="6,9 12.5,6.5 19.5,9 26,6.5 26,23 19.5,25.5 12.5,23 6,25.5" fill="rgba(255,255,255,0.92)"/>`,
        cloud:   `<path d="M10 22h12a4.5 4.5 0 0 0 .8-8.9A6 6 0 0 0 11.2 11a4.8 4.8 0 0 0-1.2 11z" fill="rgba(255,255,255,0.95)"/>`,
        gauge:   `<path d="M8.5 21.5a9.5 9.5 0 1 1 15 0" fill="none" stroke="rgba(255,255,255,0.92)" stroke-width="2.4" stroke-linecap="round"/><line x1="16" y1="16" x2="21" y2="11" stroke="rgba(255,255,255,0.98)" stroke-width="2.2" stroke-linecap="round"/>`,
    }[palette.glyph];

    const styleBg = osId === "aero"
        ? `linear-gradient(155deg, ${palette.top}38, #14161e 85%)`
        : (osId === "monolith"
            ? `linear-gradient(160deg, ${palette.top}, ${palette.bot})`
            : `linear-gradient(150deg, ${palette.top}dd, #111817 95%)`);

    const borderCol = osId === "aero" ? `${palette.glow}66` : "rgba(255,255,255,0.18)";
    const badgeHtml = badgeText ? `<span class="icon-corner-badge">${badgeText}</span>` : "";

    return `
        <div class="rich-squircle" style="background:${styleBg}; border-color:${borderCol}; box-shadow: 0 8px 20px ${palette.bot}44, inset 0 1px 0 rgba(255,255,255,0.28);">
            ${badgeHtml}
            <svg viewBox="0 0 32 32" class="rich-squircle-svg">${innerSvg}</svg>
        </div>
        ${title ? `<span class="rich-squircle-lbl">${title}</span>` : ""}
    `;
}

export class SteerRadarCanvas
{
    constructor(canvas)
    {
        this.canvas = canvas;
        this.ctx = canvas.getContext("2d");
    }

    renderFrame(kernel)
    {
        const canvas = this.canvas;
        const ctx = this.ctx;
        if (!canvas || !ctx) return;

        const dpr = Math.min(2, window.devicePixelRatio || 1);
        const w = canvas.clientWidth || 380;
        const h = canvas.clientHeight || 220;
        if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr))
        {
            canvas.width = Math.round(w * dpr);
            canvas.height = Math.round(h * dpr);
        }

        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        ctx.clearRect(0, 0, w, h);

        const cx = w * 0.5;
        const cy = h * 1.18;
        const accent = kernel.getActiveAccent().hex;
        const t = kernel.elapsedSec;
        const steerFrac = Math.max(-1, Math.min(1, (kernel.frontSteerDeg || 0) / 32.0));

        // Concentric 25cm / 50cm / 75cm / 100cm proximity rings (f4a32b90.jpg)
        const radii = [h * 0.52, h * 0.68, h * 0.84, h * 1.00];
        const labels = ["25cm", "50cm", "75cm", "100cm"];
        for (let i = 0; i < radii.length; i++)
        {
            ctx.strokeStyle = `rgba(200, 212, 232, ${0.26 - i * 0.04})`;
            ctx.lineWidth = 1.0;
            ctx.beginPath();
            ctx.arc(cx, cy, radii[i], Math.PI * 1.18, Math.PI * 1.82);
            ctx.stroke();

            ctx.fillStyle = "rgba(180, 194, 214, 0.72)";
            ctx.font = "400 8.5px 'DM Sans', sans-serif";
            ctx.textAlign = "center";
            ctx.fillText(labels[i], cx, cy - radii[i] + 10);
        }

        // Crimson hatched obstacle sector on front-left quadrant (f4a32b90.jpg)
        const pulse = 0.55 + 0.45 * Math.sin(t * 3.0);
        ctx.save();
        ctx.beginPath();
        ctx.arc(cx, cy, radii[2], Math.PI * 1.24, Math.PI * 1.40);
        ctx.arc(cx, cy, radii[0], Math.PI * 1.40, Math.PI * 1.24, true);
        ctx.closePath();
        ctx.fillStyle = `rgba(239, 68, 68, ${0.14 + 0.12 * pulse})`;
        ctx.fill();
        ctx.strokeStyle = "rgba(248, 113, 113, 0.85)";
        ctx.lineWidth = 1.3;
        ctx.stroke();
        ctx.restore();

        // Graduated steer tick arc at outer rim
        const scaleR = h * 1.08;
        ctx.strokeStyle = "rgba(255, 255, 255, 0.25)";
        ctx.lineWidth = 1.0;
        ctx.beginPath();
        ctx.arc(cx, cy, scaleR, Math.PI * 1.26, Math.PI * 1.74);
        ctx.stroke();

        for (let tick = -16; tick <= 16; tick++)
        {
            const a = -Math.PI * 0.5 + (tick / 16) * 0.68;
            const maj = tick % 4 === 0;
            const r0 = scaleR - (maj ? 8 : 4);
            ctx.strokeStyle = Math.abs(tick - steerFrac * 16) < 1.5 ? "#ef4444" : "rgba(220,230,245,0.45)";
            ctx.beginPath();
            ctx.moveTo(cx + Math.cos(a) * r0, cy + Math.sin(a) * r0);
            ctx.lineTo(cx + Math.cos(a) * scaleR, cy + Math.sin(a) * scaleR);
            ctx.stroke();
        }

        // Active Steer Needle
        const needleA = -Math.PI * 0.5 + steerFrac * 0.68;
        ctx.strokeStyle = "#ef4444";
        ctx.lineWidth = 2.0;
        ctx.beginPath();
        ctx.moveTo(cx + Math.cos(needleA) * radii[1], cy + Math.sin(needleA) * radii[1]);
        ctx.lineTo(cx + Math.cos(needleA) * (scaleR + 4), cy + Math.sin(needleA) * (scaleR + 4));
        ctx.stroke();

        // Steer angle badge
        ctx.fillStyle = "#f8fafc";
        ctx.font = "500 10.5px 'DM Sans', sans-serif";
        ctx.textAlign = "center";
        ctx.fillText(`STEER ${kernel.frontSteerDeg >= 0 ? "+" : ""}${Math.round(kernel.frontSteerDeg)}°`, cx, 13);
    }
}

export class TpmsRingCanvas
{
    constructor(canvas)
    {
        this.canvas = canvas;
        this.ctx = canvas.getContext("2d");
    }

    renderFrame(kernel)
    {
        const canvas = this.canvas;
        const ctx = this.ctx;
        if (!canvas || !ctx) return;

        const dpr = Math.min(2, window.devicePixelRatio || 1);
        const w = canvas.clientWidth || 184;
        const h = canvas.clientHeight || 184;
        if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr))
        {
            canvas.width = Math.round(w * dpr);
            canvas.height = Math.round(h * dpr);
        }

        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        ctx.clearRect(0, 0, w, h);

        const cx = w * 0.5;
        const cy = h * 0.5;
        const rOut = Math.min(w, h) * 0.44;
        const rIn = rOut * 0.56;

        // 4 quadrant pressure sectors (modeled directly on 1464f9fd.jpg)
        const quads = [
            { idx: 0, lbl: "FL", start: Math.PI * 1.04, end: Math.PI * 1.46, tx: -0.58, ty: -0.45 },
            { idx: 1, lbl: "FR", start: Math.PI * 1.54, end: Math.PI * 1.96, tx:  0.58, ty: -0.45 },
            { idx: 2, lbl: "RL", start: Math.PI * 0.54, end: Math.PI * 0.96, tx: -0.58, ty:  0.48 },
            { idx: 3, lbl: "RR", start: Math.PI * 0.04, end: Math.PI * 0.46, tx:  0.58, ty:  0.48 },
        ];

        for (const q of quads)
        {
            const bar = kernel.tyreBar[q.idx] ?? 2.5;
            const warn = bar < 2.1 || bar > 2.9;
            const col = warn ? "#ef4444" : "#22c55e";
            ctx.beginPath();
            ctx.arc(cx, cy, rOut, q.start, q.end);
            ctx.arc(cx, cy, rIn, q.end, q.start, true);
            ctx.closePath();
            ctx.fillStyle = warn ? "rgba(239, 68, 68, 0.18)" : "rgba(34, 197, 94, 0.14)";
            ctx.fill();
            ctx.strokeStyle = col;
            ctx.lineWidth = 1.6;
            ctx.stroke();

            ctx.fillStyle = col;
            ctx.font = "500 10.5px 'DM Sans', sans-serif";
            ctx.textAlign = "center";
            ctx.textBaseline = "middle";
            ctx.fillText(`${bar.toFixed(1)}`, cx + q.tx * rOut * 0.92, cy + q.ty * rOut * 0.92);
        }

        // Top-down glowing blue-cyan X-ray car silhouette in center
        ctx.save();
        ctx.translate(cx, cy);
        ctx.fillStyle = "rgba(56, 189, 248, 0.18)";
        ctx.strokeStyle = "#38bdf8";
        ctx.lineWidth = 1.4;
        ctx.beginPath();
        ctx.roundRect(-14, -26, 28, 52, 9);
        ctx.fill();
        ctx.stroke();
        ctx.strokeStyle = "rgba(186, 230, 253, 0.55)";
        ctx.beginPath();
        ctx.roundRect(-9, -12, 18, 22, 4);
        ctx.stroke();
        ctx.restore();
    }
}
