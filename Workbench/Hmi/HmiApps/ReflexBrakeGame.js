/*============================================================================================================================================*/
/*                                                      REFLEXBRAKEGAME.JS                                                                  */
/*============================================================================================================================================*/
// 🧩 Reflex Brake: five-round brake-reaction test. A pedestrian steps into the road at a random moment; the driver
//    presses Space / taps. Reports milliseconds per round, flags false starts and tracks the best average.

const LogicalWidth = 720;
const LogicalHeight = 360;

export class ReflexBrakeGame
{
    constructor(canvas, callbacks = {})
    {
        this.canvas = canvas;
        this.ctx = canvas.getContext("2d");
        this.callbacks = callbacks;
        this.phase = "idle";
        this.round = 0;
        this.results = [];
        this.brakeAt = 0;
        this.timer = 0;
        this.request = 0;
        this.pedestrianX = 0;
        this.message = "Press Start";
        this.onKey = (e) =>
        {
            if (e.code === "Space" || e.code === "Enter")
            {
                e.preventDefault();
                if (e.type === "keydown") this.press();
            }
        };
        window.addEventListener("keydown", this.onKey);
        canvas.addEventListener("pointerdown", () => this.press());
        const ratio = Math.min(window.devicePixelRatio || 1, 2);
        this.canvas.width = LogicalWidth * ratio;
        this.canvas.height = LogicalHeight * ratio;
        this.ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
        this.render();
    }

    start()
    {
        this.round = 0;
        this.results = [];
        this.beginRound();
        const loop = () =>
        {
            this.render();
            this.request = requestAnimationFrame(loop);
        };
        this.request = requestAnimationFrame(loop);
    }

    beginRound()
    {
        this.round++;
        this.phase = "waiting";
        this.message = `Round ${this.round} of 5 · wait for the pedestrian…`;
        this.pedestrianX = 0;
        clearTimeout(this.timer);
        this.timer = setTimeout(() =>
        {
            this.phase = "brake";
            this.brakeAt = performance.now();
            this.message = "BRAKE!";
            if (this.callbacks.onBrake) this.callbacks.onBrake();
        }, 1500 + Math.random() * 2600);
    }

    press()
    {
        if (this.phase === "idle" || this.phase === "done")
        {
            this.start();
            return;
        }
        if (this.phase === "result") return;
        if (this.phase === "waiting")
        {
            clearTimeout(this.timer);
            this.phase = "result";
            this.results.push(null);
            this.message = "False start! Wait for the pedestrian.";
            this.afterRound();
            return;
        }
        if (this.phase === "brake")
        {
            const reaction = performance.now() - this.brakeAt;
            this.results.push(reaction);
            this.phase = "result";
            this.message = `${Math.round(reaction)} ms${reaction < 300 ? " · racer reflexes" : reaction < 450 ? " · good" : " · keep practising"}`;
            this.afterRound();
        }
    }

    afterRound()
    {
        setTimeout(() =>
        {
            if (this.results.length >= 5)
            {
                this.phase = "done";
                this.message = "Done";
                if (this.callbacks.onFinish) this.callbacks.onFinish(this.results);
            }
            else this.beginRound();
        }, 1400);
    }

    dispose()
    {
        clearTimeout(this.timer);
        if (this.request) cancelAnimationFrame(this.request);
        window.removeEventListener("keydown", this.onKey);
    }

    render()
    {
        const ctx = this.ctx;
        ctx.fillStyle = "#0a0b0d";
        ctx.fillRect(0, 0, LogicalWidth, LogicalHeight);
        ctx.fillStyle = "#1b1d22";
        ctx.fillRect(0, 140, LogicalWidth, 160);
        ctx.strokeStyle = "rgba(255,255,255,0.45)";
        ctx.lineWidth = 4;
        ctx.setLineDash([30, 30]);
        ctx.beginPath(); ctx.moveTo(0, 220); ctx.lineTo(LogicalWidth, 220); ctx.stroke();
        ctx.setLineDash([]);
        ctx.fillStyle = "#2a2d33";
        ctx.fillRect(0, 300, LogicalWidth, 60);
        ctx.fillStyle = "#ff7a1a";
        this.drawCar(ctx, 150, 180);
        if (this.phase === "brake")
        {
            ctx.fillStyle = "#f2d6c8";
            ctx.beginPath(); ctx.arc(560, 160, 14, 0, Math.PI * 2); ctx.fill();
            ctx.fillStyle = "#38bdf8";
            ctx.fillRect(546, 176, 28, 60);
            ctx.fillStyle = "#f2d6c8";
            ctx.fillRect(548, 236, 10, 50);
            ctx.fillRect(562, 236, 10, 50);
        }
        ctx.fillStyle = this.phase === "brake" ? "#ff4d4d" : (this.phase === "waiting" ? "#f5b942" : "#3dd68c");
        ctx.beginPath(); ctx.arc(680, 60, 20, 0, Math.PI * 2); ctx.fill();
        ctx.fillStyle = "rgba(255,255,255,0.9)";
        ctx.font = "600 22px system-ui, sans-serif";
        ctx.textAlign = "center";
        ctx.fillText(this.message, LogicalWidth / 2, 48);
        ctx.font = "14px system-ui, sans-serif";
        ctx.fillStyle = "rgba(255,255,255,0.55)";
        ctx.fillText(this.results.map((r) => (r === null ? "FS" : `${Math.round(r)}`)).join("  ·  ") || "Results appear here", LogicalWidth / 2, 80);
    }

    drawCar(ctx, x, y)
    {
        ctx.save();
        ctx.translate(x, y);
        this.roundRect(ctx, -60, -30, 120, 60, 16);
        ctx.fill();
        ctx.fillStyle = "rgba(0,0,0,0.35)";
        this.roundRect(ctx, -20, -24, 50, 20, 6);
        ctx.fill();
        ctx.fillStyle = "#fff6e5";
        ctx.fillRect(54, -22, 8, 10);
        ctx.fillRect(54, 12, 8, 10);
        ctx.fillStyle = "#15171b";
        ctx.beginPath(); ctx.arc(-36, 30, 12, 0, Math.PI * 2); ctx.fill();
        ctx.beginPath(); ctx.arc(36, 30, 12, 0, Math.PI * 2); ctx.fill();
        ctx.restore();
    }

    roundRect(ctx, x, y, w, h, r)
    {
        ctx.beginPath();
        ctx.moveTo(x + r, y);
        ctx.arcTo(x + w, y, x + w, y + h, r);
        ctx.arcTo(x + w, y + h, x, y + h, r);
        ctx.arcTo(x, y + h, x, y, r);
        ctx.arcTo(x, y, x + w, y, r);
        ctx.closePath();
    }
}
