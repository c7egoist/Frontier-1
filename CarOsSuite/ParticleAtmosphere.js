/*============================================================================================================================================
                                                PARTICLEATMOSPHERE.JS
============================================================================================================================================*/
// Layered Canvas2D particle & optical-effect field tailored per OS (Aero wind streaks, Monolith bokeh motes, Terra topo sparks)

export class ParticleAtmosphere
{
    constructor(canvas)
    {
        this.canvas = canvas;
        this.ctx = canvas.getContext("2d");
        this.motes = [];
        this.bursts = [];
        this.seedMotes();
    }

    seedMotes()
    {
        this.motes = [];
        for (let i = 0; i < 84; i++)
        {
            this.motes.push({
                x: Math.random(),
                y: Math.random(),
                z: 0.25 + Math.random() * 0.75,
                radius: 0.9 + Math.random() * 2.2,
                vx: (Math.random() - 0.5) * 0.015,
                vy: (Math.random() - 0.5) * 0.012,
                phase: Math.random() * Math.PI * 2.0,
            });
        }
    }

    emitBurst(normX, normY, hexColor, count = 24)
    {
        for (let i = 0; i < count; i++)
        {
            const ang = (i / count) * Math.PI * 2.0 + Math.random() * 0.35;
            const spd = 0.08 + Math.random() * 0.34;
            this.bursts.push({
                x: normX,
                y: normY,
                vx: Math.cos(ang) * spd,
                vy: Math.sin(ang) * spd,
                life: 1.0,
                decay: 0.95 + Math.random() * 0.9,
                size: 1.4 + Math.random() * 2.8,
                color: hexColor,
            });
        }
        if (this.bursts.length > 260) this.bursts.splice(0, this.bursts.length - 260);
    }

    renderFrame(dtSec, kernel)
    {
        const canvas = this.canvas;
        const ctx = this.ctx;
        if (!canvas || !ctx) return;

        const dpr = Math.min(2, window.devicePixelRatio || 1);
        const w = canvas.clientWidth || 1280;
        const h = canvas.clientHeight || 720;
        if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr))
        {
            canvas.width = Math.round(w * dpr);
            canvas.height = Math.round(h * dpr);
        }

        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        ctx.clearRect(0, 0, w, h);

        const intensity = kernel.particleIntensity01 ?? 0.8;
        if (intensity <= 0.02) return;

        const profile = kernel.getActiveProfile();
        const accent = kernel.getActiveAccent();
        const osId = profile.osId;
        const speedNorm = Math.min(1.0, (kernel.speedKph ?? 0) / 110.0);
        const t = kernel.elapsedSec;

        // Subtle OS-specific atmospheric aura glow
        if (osId === "aero")
        {
            const grad = ctx.createRadialGradient(w * 0.54, h * 0.46, 30, w * 0.54, h * 0.46, w * 0.48);
            grad.addColorStop(0, `rgba(${Math.round(accent.rgb[0] * 255)}, ${Math.round(accent.rgb[1] * 255)}, ${Math.round(accent.rgb[2] * 255)}, ${0.09 * intensity})`);
            grad.addColorStop(1, "rgba(0,0,0,0)");
            ctx.fillStyle = grad;
            ctx.fillRect(0, 0, w, h);
        }
        else if (osId === "monolith")
        {
            const grad = ctx.createRadialGradient(w * 0.5, h * 0.22, 20, w * 0.5, h * 0.22, w * 0.55);
            grad.addColorStop(0, `rgba(210, 224, 248, ${0.055 * intensity})`);
            grad.addColorStop(1, "rgba(0,0,0,0)");
            ctx.fillStyle = grad;
            ctx.fillRect(0, 0, w, h);
        }
        else
        {
            const grad = ctx.createRadialGradient(w * 0.5, h * 0.52, 40, w * 0.5, h * 0.52, w * 0.44);
            grad.addColorStop(0, `rgba(46, 219, 160, ${0.065 * intensity})`);
            grad.addColorStop(0.55, `rgba(245, 158, 56, ${0.03 * intensity})`);
            grad.addColorStop(1, "rgba(0,0,0,0)");
            ctx.fillStyle = grad;
            ctx.fillRect(0, 0, w, h);
        }

        // Ambient floating motes / aero streaks
        const count = Math.round(this.motes.length * (0.35 + 0.65 * intensity));
        for (let i = 0; i < count; i++)
        {
            const m = this.motes[i];
            if (osId === "aero")
            {
                const flowSpeed = (0.045 + speedNorm * 0.34) * m.z;
                m.x -= flowSpeed * dtSec;
                m.y += Math.sin(t * 1.4 + m.phase) * 0.004 * dtSec;
                if (m.x < -0.05) { m.x = 1.05; m.y = Math.random(); }

                const px = m.x * w;
                const py = m.y * h;
                const streakLen = 10 + speedNorm * 68 * m.z;
                const alpha = (0.14 + 0.24 * m.z) * intensity;
                ctx.strokeStyle = i % 5 === 0
                    ? `rgba(245, 71, 92, ${alpha})`
                    : `rgba(${Math.round(accent.rgb[0] * 255)}, ${Math.round(accent.rgb[1] * 255)}, ${Math.round(accent.rgb[2] * 255)}, ${alpha})`;
                ctx.lineWidth = 0.8 + m.z * 0.9;
                ctx.beginPath();
                ctx.moveTo(px, py);
                ctx.lineTo(px + streakLen, py - streakLen * 0.06);
                ctx.stroke();
            }
            else if (osId === "monolith")
            {
                m.x += (m.vx * 0.35 + Math.sin(t * 0.3 + m.phase) * 0.004) * dtSec;
                m.y += (m.vy * 0.35 - 0.006 * m.z) * dtSec;
                if (m.y < -0.04) m.y = 1.04;
                if (m.x < -0.04) m.x = 1.04;
                if (m.x > 1.04) m.x = -0.04;

                const px = m.x * w;
                const py = m.y * h;
                const twinkle = 0.45 + 0.55 * Math.sin(t * 1.6 + m.phase);
                const alpha = 0.20 * m.z * twinkle * intensity;
                ctx.fillStyle = `rgba(218, 228, 245, ${alpha})`;
                ctx.beginPath();
                ctx.arc(px, py, m.radius * (0.9 + 0.5 * m.z), 0, Math.PI * 2);
                ctx.fill();
            }
            else
            {
                // Terra Expedition: drifting canyon dust + subtle LiDAR ping motes
                m.x += (0.014 * m.z + Math.cos(t * 0.7 + m.phase) * 0.006) * dtSec;
                m.y += Math.sin(t * 0.9 + m.phase) * 0.008 * dtSec;
                if (m.x > 1.04) m.x = -0.04;
                const px = m.x * w;
                const py = m.y * h;
                const alpha = (0.16 + 0.22 * Math.sin(t * 2.1 + m.phase) * 0.5) * intensity;
                ctx.fillStyle = i % 3 === 0
                    ? `rgba(245, 158, 56, ${alpha})`
                    : `rgba(46, 219, 160, ${alpha})`;
                ctx.beginPath();
                ctx.arc(px, py, m.radius * 0.95, 0, Math.PI * 2);
                ctx.fill();
            }
        }

        // Interactive touch/paint/OTA burst particles
        for (let i = this.bursts.length - 1; i >= 0; i--)
        {
            const b = this.bursts[i];
            b.x += b.vx * dtSec * 0.35;
            b.y += b.vy * dtSec * 0.55;
            b.vx *= 0.96;
            b.vy *= 0.96;
            b.life -= b.decay * dtSec;
            if (b.life <= 0)
            {
                this.bursts.splice(i, 1);
                continue;
            }
            ctx.globalAlpha = Math.max(0, b.life * intensity);
            ctx.fillStyle = b.color;
            ctx.beginPath();
            ctx.arc(b.x * w, b.y * h, b.size * (0.4 + 0.6 * b.life), 0, Math.PI * 2);
            ctx.fill();
        }
        ctx.globalAlpha = 1.0;
    }
}
