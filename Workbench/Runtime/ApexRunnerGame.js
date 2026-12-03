/*============================================================================================================================================
                                                       APEXRUNNERGAME.JS
============================================================================================================================================*/
// Parked-only three-lane canvas game with touch, keyboard, collision, scoring and persistent local best.

export class ApexRunnerGame
{
    constructor(canvas, callbacks = {})
    {
        this.canvas = canvas;
        this.ctx = canvas.getContext("2d");
        this.callbacks = callbacks;
        this.running = false;
        this.playerLane = 1;
        this.targetLane = 1;
        this.obstacles = [];
        this.distance = 0;
        this.score = 0;
        this.speed = 150;
        this.spawnClock = 0;
        this.lastTime = performance.now();
        this.best = this.readBest();
        this.resizeObserver = new ResizeObserver(() => this.resize());
        this.resizeObserver.observe(canvas);
        this.keyHandler = event => this.handleKey(event);
        window.addEventListener("keydown", this.keyHandler);
        this.resize();
    }

    readBest()
    {
        try { return Number(localStorage.getItem("frontier-apex-best") || 0); }
        catch { return 0; }
    }

    resize()
    {
        const rect = this.canvas.getBoundingClientRect();
        const dpr = Math.min(window.devicePixelRatio || 1, 2);
        this.width = Math.max(320, rect.width || 800);
        this.height = Math.max(260, rect.height || 480);
        this.canvas.width = Math.round(this.width * dpr);
        this.canvas.height = Math.round(this.height * dpr);
        this.ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        this.draw();
    }

    handleKey(event)
    {
        if (!this.running) return;
        if (["ArrowLeft", "ArrowRight", "KeyA", "KeyD", "Space"].includes(event.code)) event.preventDefault();
        if (event.code === "ArrowLeft" || event.code === "KeyA") this.shift(-1);
        if (event.code === "ArrowRight" || event.code === "KeyD") this.shift(1);
        if (event.code === "Space") this.callbacks.onPauseRequested?.();
    }

    shift(direction)
    {
        if (!this.running) return;
        this.targetLane = Math.max(0, Math.min(2, this.targetLane + direction));
    }

    start()
    {
        cancelAnimationFrame(this.raf);
        this.running = true;
        this.playerLane = 1;
        this.targetLane = 1;
        this.obstacles = [];
        this.distance = 0;
        this.score = 0;
        this.speed = 150;
        this.spawnClock = 0.35;
        this.lastTime = performance.now();
        this.raf = requestAnimationFrame(time => this.tick(time));
    }

    stop()
    {
        this.running = false;
        cancelAnimationFrame(this.raf);
    }

    destroy()
    {
        this.stop();
        this.resizeObserver.disconnect();
        window.removeEventListener("keydown", this.keyHandler);
    }

    tick(time)
    {
        if (!this.running) return;
        const dt = Math.min(0.04, Math.max(0.001, (time - this.lastTime) / 1000));
        this.lastTime = time;
        this.speed = Math.min(285, this.speed + dt * 2.2);
        this.distance += dt * this.speed * 0.004;
        this.score += dt * this.speed * 0.12;
        this.playerLane += (this.targetLane - this.playerLane) * Math.min(1, dt * 11);
        this.spawnClock -= dt;
        if (this.spawnClock <= 0)
        {
            const lane = Math.floor(Math.random() * 3);
            this.obstacles.push({ lane, progress: 0, passed: false });
            this.spawnClock = Math.max(0.44, 0.94 - this.speed / 620) + Math.random() * 0.25;
        }
        for (const obstacle of this.obstacles)
        {
            obstacle.progress += dt * (0.19 + this.speed / 1050);
            if (!obstacle.passed && obstacle.progress > 0.84)
            {
                obstacle.passed = true;
                if (Math.abs(this.playerLane - obstacle.lane) < 0.43)
                {
                    this.finish();
                    return;
                }
                this.score += 25;
            }
        }
        this.obstacles = this.obstacles.filter(obstacle => obstacle.progress < 1.15);
        this.callbacks.onScore?.(Math.floor(this.score), Math.round(this.speed));
        this.draw();
        this.raf = requestAnimationFrame(next => this.tick(next));
    }

    finish()
    {
        this.stop();
        const finalScore = Math.floor(this.score);
        this.best = Math.max(this.best, finalScore);
        try { localStorage.setItem("frontier-apex-best", String(this.best)); }
        catch { /* Storage may be disabled; the current session still works. */ }
        this.draw(true);
        this.callbacks.onGameOver?.(finalScore, this.best);
    }

    roadWidthAt(y)
    {
        const horizon = this.height * 0.15;
        const t = Math.max(0, Math.min(1, (y - horizon) / (this.height - horizon)));
        return this.width * (0.16 + t * 0.82);
    }

    laneX(lane, y)
    {
        return this.width * 0.5 + (lane - 1) * this.roadWidthAt(y) / 3;
    }

    roundedRect(x, y, w, h, radius)
    {
        const ctx = this.ctx;
        const r = Math.min(radius, w * 0.5, h * 0.5);
        ctx.beginPath();
        ctx.moveTo(x + r, y);
        ctx.arcTo(x + w, y, x + w, y + h, r);
        ctx.arcTo(x + w, y + h, x, y + h, r);
        ctx.arcTo(x, y + h, x, y, r);
        ctx.arcTo(x, y, x + w, y, r);
        ctx.closePath();
    }

    draw(crashed = false)
    {
        const ctx = this.ctx;
        const w = this.width;
        const h = this.height;
        const horizon = h * 0.15;
        const sky = ctx.createLinearGradient(0, 0, 0, h);
        sky.addColorStop(0, "#101922");
        sky.addColorStop(0.45, "#17222a");
        sky.addColorStop(1, "#070a0d");
        ctx.fillStyle = sky;
        ctx.fillRect(0, 0, w, h);

        const glow = ctx.createRadialGradient(w * 0.5, horizon, 0, w * 0.5, horizon, w * 0.42);
        glow.addColorStop(0, "rgba(244,163,64,.18)");
        glow.addColorStop(1, "rgba(244,163,64,0)");
        ctx.fillStyle = glow;
        ctx.fillRect(0, 0, w, h * 0.6);

        ctx.fillStyle = "#151b20";
        for (let i = 0; i < 18; i++)
        {
            const bw = 15 + (i * 17 % 42);
            const bh = 20 + (i * 41 % 85);
            const x = (i / 17) * w - bw * 0.5;
            ctx.fillRect(x, horizon - bh, bw, bh);
            ctx.fillStyle = i % 3 === 0 ? "#1c252c" : "#151b20";
        }

        ctx.beginPath();
        ctx.moveTo(w * 0.42, horizon);
        ctx.lineTo(w * 0.99, h);
        ctx.lineTo(w * 0.01, h);
        ctx.lineTo(w * 0.58, horizon);
        ctx.closePath();
        const asphalt = ctx.createLinearGradient(0, horizon, 0, h);
        asphalt.addColorStop(0, "#282e33");
        asphalt.addColorStop(1, "#14191d");
        ctx.fillStyle = asphalt;
        ctx.fill();

        ctx.strokeStyle = "#e5e8e9";
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.moveTo(w * 0.42, horizon); ctx.lineTo(w * 0.01, h);
        ctx.moveTo(w * 0.58, horizon); ctx.lineTo(w * 0.99, h);
        ctx.stroke();

        for (let laneBoundary = 0.5; laneBoundary <= 1.5; laneBoundary += 1)
        {
            for (let i = -1; i < 14; i++)
            {
                const p0 = ((i / 12 + this.distance * 0.35) % 1.15 + 1.15) % 1.15;
                const p1 = Math.min(1.12, p0 + 0.035 + p0 * 0.025);
                const y0 = horizon + Math.pow(p0, 1.6) * (h - horizon);
                const y1 = horizon + Math.pow(p1, 1.6) * (h - horizon);
                if (y0 < horizon || y0 > h) continue;
                ctx.strokeStyle = "rgba(230,235,238,.65)";
                ctx.lineWidth = 1 + p0 * 3;
                ctx.beginPath();
                ctx.moveTo(this.laneX(laneBoundary, y0), y0);
                ctx.lineTo(this.laneX(laneBoundary, y1), y1);
                ctx.stroke();
            }
        }

        for (const obstacle of this.obstacles)
        {
            const p = obstacle.progress;
            const y = horizon + Math.pow(p, 1.6) * (h - horizon);
            const x = this.laneX(obstacle.lane, y);
            const size = 5 + p * 38;
            ctx.fillStyle = "rgba(0,0,0,.28)";
            ctx.beginPath(); ctx.ellipse(x, y + size * 0.5, size * 0.72, size * 0.18, 0, 0, Math.PI * 2); ctx.fill();
            ctx.fillStyle = "#f58d35";
            ctx.beginPath(); ctx.moveTo(x, y - size); ctx.lineTo(x + size * 0.48, y + size * 0.45); ctx.lineTo(x - size * 0.48, y + size * 0.45); ctx.closePath(); ctx.fill();
            ctx.fillStyle = "#eef0e9";
            ctx.fillRect(x - size * 0.25, y - size * 0.12, size * 0.5, size * 0.16);
            ctx.fillStyle = "#34393d";
            ctx.fillRect(x - size * 0.62, y + size * 0.4, size * 1.24, size * 0.16);
        }

        const carX = this.laneX(this.playerLane, h * 0.82);
        const carY = h * 0.82;
        const carW = Math.min(66, w * 0.075);
        const carH = carW * 1.65;
        ctx.fillStyle = "rgba(0,0,0,.45)";
        ctx.beginPath(); ctx.ellipse(carX, carY + carH * 0.35, carW * 0.7, carH * 0.18, 0, 0, Math.PI * 2); ctx.fill();
        ctx.fillStyle = "#090b0d";
        ctx.fillRect(carX - carW * 0.58, carY - carH * 0.32, carW * 0.13, carH * 0.35);
        ctx.fillRect(carX + carW * 0.45, carY - carH * 0.32, carW * 0.13, carH * 0.35);
        ctx.fillStyle = crashed ? "#c94c3d" : "#f4a340";
        this.roundedRect(carX - carW * 0.48, carY - carH * 0.52, carW * 0.96, carH, carW * 0.22);
        ctx.fill();
        ctx.fillStyle = "#202a33";
        this.roundedRect(carX - carW * 0.35, carY - carH * 0.24, carW * 0.7, carH * 0.38, carW * 0.12);
        ctx.fill();
        ctx.fillStyle = "#e8f4f6";
        ctx.fillRect(carX - carW * 0.32, carY - carH * 0.47, carW * 0.18, 3);
        ctx.fillRect(carX + carW * 0.14, carY - carH * 0.47, carW * 0.18, 3);
        ctx.fillStyle = "#ff5e52";
        ctx.fillRect(carX - carW * 0.31, carY + carH * 0.38, carW * 0.2, 3);
        ctx.fillRect(carX + carW * 0.11, carY + carH * 0.38, carW * 0.2, 3);
    }
}
