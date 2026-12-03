/*============================================================================================================================================
                                               LEVEL2SHIPAPPLICATION.JS
============================================================================================================================================*/
// Unreal-Style WASD Freelook Controller & HUD for the Level 2 Collapsing Megaship WebGPU Demo.

import { buildLevel2MegashipScene } from "./Level2ShipGeometry.js";
import { Level2ShipSimulation } from "./Level2ShipSimulation.js";
import { Level2ShipRenderer } from "./Level2ShipRenderer.js";

export class Level2ShipApplication
{
    constructor()
    {
        this.canvasEl = document.getElementById("ShipCanvas");
        this.backendBadgeEl = document.getElementById("BackendBadge");
        this.statsEl = document.getElementById("MeshStatsBadge");
        this.rollBadgeEl = document.getElementById("RollReadoutBadge");
        this.telemetryBadgeEl = document.getElementById("TelemetryBadge");
        this.detachBtnEl = document.getElementById("DetachBtn");
        this.restartBtnEl = document.getElementById("RestartDescentBtn");
        this._lastHudRegime = null;

        this.sim = new Level2ShipSimulation();
        this.renderer = new Level2ShipRenderer(this.canvasEl, (b) => {
            if (this.backendBadgeEl) this.backendBadgeEl.textContent = b.toUpperCase();
        });

        this.keysDown = new Set();
        this.dragState = null;
        this.lastTimeMs = performance.now();
    }

    async start()
    {
        this._resizeCanvas();
        window.addEventListener("resize", () => this._resizeCanvas());

        await this.renderer.initialize();
        const pack = buildLevel2MegashipScene();
        this.renderer.uploadScenePack(pack);
        if (this.statsEl)
        {
            this.statsEl.textContent = `${pack.stats.shipTriangles.toLocaleString()} tris · ${pack.stats.sections} modules · 920m`;
        }

        this._bindUi();
        this._syncHud();

        const loop = (nowMs) => {
            const dt = (nowMs - this.lastTimeMs) * 0.001;
            this.lastTimeMs = nowMs;
            const moveInput = this._collectUnrealMoveInput();
            this.sim.step(dt, moveInput);

            if (this.rollBadgeEl)
            {
                const rollDeg = Math.round((this.sim.shipRollRad * 180.0) / Math.PI);
                const pitchDeg = Math.round((this.sim.shipPitchRad * 180.0) / Math.PI);
                this.rollBadgeEl.textContent = `ROLL ${rollDeg}° · PITCH ${pitchDeg}°`;
            }
            if (this.telemetryBadgeEl)
            {
                const altStr = this.sim.altitudeKm.toFixed(1);
                const machStr = this.sim.mach.toFixed(1);
                const gStr = (this.sim.effectiveG / 9.81).toFixed(2);
                this.telemetryBadgeEl.textContent = `ALT ${altStr} km · MACH ${machStr} · ${gStr}g`;
            }
            if (this._lastHudRegime !== this.sim.regime)
            {
                this._lastHudRegime = this.sim.regime;
                this._syncHud();
            }

            this.renderer.render(this.sim);
            requestAnimationFrame(loop);
        };
        requestAnimationFrame(loop);
    }

    _resizeCanvas()
    {
        const dpr = Math.min(window.devicePixelRatio || 1, 2.0);
        this.canvasEl.width = Math.max(1, Math.floor(window.innerWidth * dpr));
        this.canvasEl.height = Math.max(1, Math.floor(window.innerHeight * dpr));
    }

    _collectUnrealMoveInput()
    {
        const k = this.keysDown;
        const fwd   = (k.has("KeyW") || k.has("ArrowUp") ? 1 : 0) - (k.has("KeyS") || k.has("ArrowDown") ? 1 : 0);
        const right = (k.has("KeyD") || k.has("ArrowRight") ? 1 : 0) - (k.has("KeyA") || k.has("ArrowLeft") ? 1 : 0);
        const up    = (k.has("KeyE") || k.has("Space") ? 1 : 0) - (k.has("KeyQ") || k.has("KeyC") ? 1 : 0);
        const boost = k.has("ShiftLeft") || k.has("ShiftRight");
        return { fwd, right, up, boost };
    }

    _syncHud()
    {
        document.querySelectorAll("[data-regime]").forEach((btn) => {
            btn.classList.toggle("active", btn.dataset.regime === this.sim.regime);
        });
        document.querySelectorAll("[data-roll]").forEach((btn) => {
            btn.classList.toggle("active", btn.dataset.roll === this.sim.rollPreset);
        });
        if (this.detachBtnEl)
        {
            this.detachBtnEl.classList.toggle("active", this.sim.manualDetachHold);
            this.detachBtnEl.textContent = this.sim.manualDetachHold ? "Re-attach Modules" : "Detach Modules";
        }
    }

    _bindUi()
    {
        document.querySelectorAll("[data-regime]").forEach((btn) => {
            btn.addEventListener("click", () => {
                this.sim.setRegime(btn.dataset.regime);
                this._syncHud();
            });
        });

        document.querySelectorAll("[data-roll]").forEach((btn) => {
            btn.addEventListener("click", () => {
                this.sim.setRollPreset(btn.dataset.roll);
                this._syncHud();
            });
        });

        document.querySelectorAll("[data-cam]").forEach((btn) => {
            btn.addEventListener("click", () => {
                document.querySelectorAll("[data-cam]").forEach(b => b.classList.remove("active"));
                btn.classList.add("active");
                this.sim.setCameraBookmark(btn.dataset.cam);
            });
        });

        document.getElementById("ExplodeBtn")?.addEventListener("click", () => {
            const locX = -320.0 + Math.random() * 640.0;
            this.sim.spawnExplosion(locX, (Math.random() - 0.5) * 18.0, 4.0 + Math.random() * 6.0, 13.0);
        });

        this.restartBtnEl?.addEventListener("click", () => {
            this.sim.restartDescent(true);
            this._syncHud();
        });

        this.detachBtnEl?.addEventListener("click", () => {
            this.sim.triggerSectionDetach();
            this._syncHud();
        });

        this.canvasEl.addEventListener("contextmenu", (e) => e.preventDefault());
        this.canvasEl.addEventListener("pointerdown", (e) => {
            if (this.sim.followRacerIdx >= 0) this.sim.followRacerIdx = -1;
            this.dragState = { x: e.clientX, y: e.clientY };
            this.canvasEl.setPointerCapture(e.pointerId);
        });

        this.canvasEl.addEventListener("pointermove", (e) => {
            if (!this.dragState) return;
            const dx = e.clientX - this.dragState.x;
            const dy = e.clientY - this.dragState.y;
            this.dragState.x = e.clientX;
            this.dragState.y = e.clientY;
            this.sim.camYaw -= dx * 0.0042;
            this.sim.camPitch = Math.max(-1.45, Math.min(1.45, this.sim.camPitch - dy * 0.0042));
        });

        this.canvasEl.addEventListener("pointerup", () => { this.dragState = null; });
        this.canvasEl.addEventListener("pointercancel", () => { this.dragState = null; });

        this.canvasEl.addEventListener("wheel", (e) => {
            e.preventDefault();
            const factor = e.deltaY < 0 ? 1.15 : 0.87;
            this.sim.camMoveSpeed = Math.max(8.0, Math.min(160.0, this.sim.camMoveSpeed * factor));
        }, { passive: false });

        window.addEventListener("keydown", (e) => {
            this.keysDown.add(e.code);
            if (e.code === "Space") e.preventDefault();
        });
        window.addEventListener("keyup", (e) => {
            this.keysDown.delete(e.code);
        });
    }
}
