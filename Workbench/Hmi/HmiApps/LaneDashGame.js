/*============================================================================================================================================*/
/*                                                      LANEDASHGAME.JS                                                                     */
/*============================================================================================================================================*/
// 🧩 Lane Dash: top-down lane-avoidance driving game on a 2D canvas. Four lanes, ramping speed, traffic, coins and
//    near-miss bonuses; keyboard arrows / A-D, on-screen buttons or horizontal touch drag. Score is metres driven.

const LogicalWidth = 480;
const LogicalHeight = 720;
const LaneCount = 4;
const RoadLeft = 60;
const RoadWidth = LogicalWidth - 120;
const LaneWidth = RoadWidth / LaneCount;

const TrafficColours = ["#d7dbe2", "#2f3a52", "#8b1e1e", "#1f4d42", "#f0661c", "#5b6068"];

export class LaneDashGame
{
    constructor(canvas, callbacks = {})
    {
        this.canvas = canvas;
        this.ctx = canvas.getContext("2d");
        this.callbacks = callbacks;
        this.running = false;
        this.paused = false;
        this.request = 0;
        this.lastTimestamp = 0;
        this.lane = 1;
        this.carX = RoadLeft + LaneWidth * 1.5;
        this.traffic = [];
        this.coins = [];
        this.speed = 320;
        this.distance = 0;
        this.coinCount = 0;
        this.nearMisses = 0;
        this.spawnAccumulator = 0;
        this.coinAccumulator = 0;
        this.shake = 0;
        this.flash = 0;
        this.roadOffset = 0;
        this.keys = new Set();
        this.touchStartX = null;
        this.onKey = (e) =>
        {
            if (["ArrowLeft", "ArrowRight", "KeyA", "KeyD", "Space", "ArrowUp", "ArrowDown"].includes(e.code)) e.preventDefault();
            if (e.type === "keydown")
            {
                if ((e.code === "ArrowLeft" || e.code === "KeyA") && !this.keys.has(e.code)) this.steer(-1);
                if ((e.code === "ArrowRight" || e.code === "KeyD") && !this.keys.has(e.code)) this.steer(1);
                if (e.code === "Space" && this.callbacks.onPauseToggle) this.callbacks.onPauseToggle();
                this.keys.add(e.code);
            }
            else this.keys.delete(e.code);
        };
        window.addEventListener("keydown", this.onKey);
        window.addEventListener("keyup", this.onKey);
        canvas.addEventListener("pointerdown", (e) => { this.touchStartX = e.clientX; });
        canvas.addEventListener("pointermove", (e) =>
        {
            if (this.touchStartX === null) return;
            const delta = e.clientX - this.touchStartX;
            if (Math.abs(delta) > 40) { this.steer(Math.sign(delta)); this.touchStartX = e.clientX; }
        });
        canvas.addEventListener("pointerup", () => { this.touchStartX = null; });
        this.resize();
    }

    resize()
    {
        const ratio = Math.min(window.devicePixelRatio || 1, 2);
        this.canvas.width = LogicalWidth * ratio;
        this.canvas.height = LogicalHeight * ratio;
        this.ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
    }

    steer(direction)
    {
        if (!this.running || this.paused) return;
        this.lane = Math.max(0, Math.min(LaneCount - 1, this.lane + direction));
    }

    reset()
    {
        this.lane = 1;
        this.carX = RoadLeft + LaneWidth * 1.5;
        this.traffic = [];
        this.coins = [];
        this.speed = 320;
        this.distance = 0;
        this.coinCount = 0;
        this.nearMisses = 0;
        this.spawnAccumulator = 0;
        this.coinAccumulator = 0;
        this.shake = 0;
        this.flash = 0;
    }

    start()
    {
        this.reset();
        this.running = true;
        this.paused = false;
        this.lastTimestamp = performance.now();
        const loop = (nowMs) =>
        {
            if (!this.running) return;
            const dt = Math.min(0.05, Math.max(0.001, (nowMs - this.lastTimestamp) / 1000));
            this.lastTimestamp = nowMs;
            if (!this.paused) this.advance(dt);
            this.render();
            this.request = requestAnimationFrame(loop);
        };
        this.request = requestAnimationFrame(loop);
    }

    stop()
    {
        this.running = false;
        if (this.request) cancelAnimationFrame(this.request);
    }

    dispose()
    {
        this.stop();
        window.removeEventListener("keydown", this.onKey);
        window.removeEventListener("keyup", this.onKey);
    }

    score()
    {
        return Math.floor(this.distance) + this.coinCount * 50 + this.nearMisses * 25;
    }

    advance(dt)
    {
        this.speed = Math.min(900, this.speed + 14 * dt);
        const scrollPx = this.speed * dt;
        this.roadOffset = (this.roadOffset + scrollPx) % 80;
        this.distance += scrollPx / 7;
        const targetX = RoadLeft + LaneWidth * (this.lane + 0.5);
        this.carX += (targetX - this.carX) * Math.min(1, dt * 14);

        this.spawnAccumulator += dt;
        const spawnInterval = Math.max(0.42, 1.15 - this.speed / 1400);
        if (this.spawnAccumulator > spawnInterval)
        {
            this.spawnAccumulator = 0;
            const lane = Math.floor(Math.random() * LaneCount);
            const tooClose = this.traffic.some((t) => t.lane === lane && t.y < 160);
            if (!tooClose) this.traffic.push({ lane, y: -140, colour: TrafficColours[Math.floor(Math.random() * TrafficColours.length)], speedBoost: 0, passed: false });
        }
        this.coinAccumulator += dt;
        if (this.coinAccumulator > 1.6)
        {
            this.coinAccumulator = 0;
            const lane = Math.floor(Math.random() * LaneCount);
            if (!this.traffic.some((t) => t.lane === lane && t.y < 100)) this.coins.push({ lane, y: -40, phase: Math.random() * Math.PI * 2 });
        }

        const playerY = LogicalHeight - 170;
        for (const car of this.traffic)
        {
            car.y += (scrollPx + 60 * dt);
            const sameLane = Math.abs(RoadLeft + LaneWidth * (car.lane + 0.5) - this.carX) < LaneWidth * 0.6;
            if (sameLane && car.y + 110 > playerY && car.y < playerY + 120)
            {
                this.crash();
                return;
            }
            if (!car.passed && car.y > playerY + 130)
            {
                car.passed = true;
                if (Math.abs(car.lane - this.lane) === 1) { this.nearMisses++; this.flash = 0.25; }
            }
        }
        this.traffic = this.traffic.filter((t) => t.y < LogicalHeight + 160);
        for (const coin of this.coins)
        {
            coin.y += scrollPx;
            coin.phase += dt * 6;
            const cx = RoadLeft + LaneWidth * (coin.lane + 0.5);
            if (Math.abs(cx - this.carX) < 40 && Math.abs(coin.y - (playerY + 60)) < 70)
            {
                coin.collected = true;
                this.coinCount++;
                if (this.callbacks.onCoin) this.callbacks.onCoin();
            }
        }
        this.coins = this.coins.filter((c) => !c.collected && c.y < LogicalHeight + 60);
        this.shake = Math.max(0, this.shake - dt * 3);
        this.flash = Math.max(0, this.flash - dt);
        if (this.callbacks.onHud) this.callbacks.onHud(this);
    }

    crash()
    {
        this.running = false;
        if (this.request) cancelAnimationFrame(this.request);
        this.render(true);
        if (this.callbacks.onCrash) this.callbacks.onCrash(this);
    }

    render(crashed = false)
    {
        const ctx = this.ctx;
        ctx.save();
        if (this.shake > 0) ctx.translate((Math.random() - 0.5) * 10 * this.shake, (Math.random() - 0.5) * 10 * this.shake);
        ctx.fillStyle = "#07080a";
        ctx.fillRect(-20, -20, LogicalWidth + 40, LogicalHeight + 40);
        ctx.fillStyle = "#15171b";
        ctx.fillRect(RoadLeft, 0, RoadWidth, LogicalHeight);
        ctx.fillStyle = "#f5b942";
        ctx.fillRect(RoadLeft, 0, 4, LogicalHeight);
        ctx.fillRect(RoadLeft + RoadWidth - 4, 0, 4, LogicalHeight);
        ctx.strokeStyle = "rgba(255,255,255,0.55)";
        ctx.lineWidth = 4;
        ctx.setLineDash([36, 44]);
        ctx.lineDashOffset = -this.roadOffset;
        for (let i = 1; i < LaneCount; i++)
        {
            ctx.beginPath(); ctx.moveTo(RoadLeft + LaneWidth * i, 0); ctx.lineTo(RoadLeft + LaneWidth * i, LogicalHeight); ctx.stroke();
        }
        ctx.setLineDash([]);
        // Roadside glow
        const glowLeft = ctx.createLinearGradient(RoadLeft - 60, 0, RoadLeft, 0);
        glowLeft.addColorStop(0, "rgba(255,122,26,0)");
        glowLeft.addColorStop(1, "rgba(255,122,26,0.12)");
        ctx.fillStyle = glowLeft; ctx.fillRect(RoadLeft - 60, 0, 60, LogicalHeight);
        for (const coin of this.coins) this.drawCoin(ctx, coin);
        for (const car of this.traffic) this.drawCar(ctx, RoadLeft + LaneWidth * (car.lane + 0.5), car.y, car.colour, false);
        this.drawCar(ctx, this.carX, LogicalHeight - 170, "#ff7a1a", true, crashed);
        if (this.flash > 0)
        {
            ctx.fillStyle = `rgba(255,255,255,${this.flash * 0.6})`;
            ctx.fillRect(0, 0, LogicalWidth, LogicalHeight);
        }
        ctx.restore();
    }

    drawCar(ctx, x, y, colour, player, crashed = false)
    {
        const w = 54, h = 110;
        ctx.save();
        ctx.translate(x, y);
        ctx.shadowColor = "rgba(0,0,0,0.6)";
        ctx.shadowBlur = 18;
        ctx.fillStyle = colour;
        this.roundRect(ctx, -w / 2, -h / 2, w, h, 14);
        ctx.fill();
        ctx.shadowBlur = 0;
        ctx.fillStyle = "rgba(0,0,0,0.3)";
        this.roundRect(ctx, -w / 2 + 6, -h / 2 + 16, w - 12, 28, 8);
        ctx.fill();
        this.roundRect(ctx, -w / 2 + 6, h / 2 - 34, w - 12, 20, 6);
        ctx.fill();
        ctx.fillStyle = player ? "#fff6e5" : "#e8f0ff";
        ctx.fillRect(-w / 2 + 8, -h / 2 + 2, 12, 6);
        ctx.fillRect(w / 2 - 20, -h / 2 + 2, 12, 6);
        ctx.fillStyle = crashed ? "#ff2d2d" : "#ff4d4d";
        ctx.fillRect(-w / 2 + 8, h / 2 - 8, 12, 5);
        ctx.fillRect(w / 2 - 20, h / 2 - 8, 12, 5);
        ctx.restore();
    }

    drawCoin(ctx, coin)
    {
        const x = RoadLeft + LaneWidth * (coin.lane + 0.5);
        ctx.save();
        ctx.translate(x, coin.y);
        ctx.scale(Math.abs(Math.cos(coin.phase)) * 0.6 + 0.4, 1);
        ctx.fillStyle = "#f5b942";
        ctx.shadowColor = "rgba(245,185,66,0.8)";
        ctx.shadowBlur = 12;
        ctx.beginPath(); ctx.arc(0, 0, 14, 0, Math.PI * 2); ctx.fill();
        ctx.shadowBlur = 0;
        ctx.fillStyle = "#7a4e00";
        ctx.font = "bold 14px system-ui";
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText("R", 0, 1);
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
