/*============================================================================================================================================
                                               LEVEL1BRIDGEAPPLICATION.JS
============================================================================================================================================*/
// Minimal-HUD Interactive Controller for the 100% Procedural Double-Deck Giant Suspension Bridge Showcase.

import { buildLevel1BridgeScene } from "./Level1BridgeGeometry.js";
import { Level1BridgeSimulation } from "./Level1BridgeSimulation.js";
import { Level1BridgeRenderer } from "./Level1BridgeRenderer.js";

export class Level1BridgeApplication
{
    constructor()
    {
        this.canvasEl = document.getElementById("BridgeCanvas");
        this.backendBadgeEl = document.getElementById("BackendBadge");
        this.meshStatsEl = document.getElementById("MeshStatsBadge");
        this.actionBtnEl = document.getElementById("ContextualActionBtn");
        this.deckToggleBtnEl = document.getElementById("DeckToggleBtn");
        this.takeRampBtnEl = document.getElementById("TakeRampBtn");
        this.rerollWorkBtnEl = document.getElementById("RerollWorkBtn");

        this.sim = new Level1BridgeSimulation();
        this.renderer = new Level1BridgeRenderer(this.canvasEl, (b) => {
            if (this.backendBadgeEl) this.backendBadgeEl.textContent = b.toUpperCase();
        });

        this.hasFoliageLoaded = false;
        this.lastTimeMs = performance.now();
        this.dragState = null;
        this.keysDown = new Set();
        this._lastHudDeck = this.sim.playerDeck;
        this._lastHudRamp = false;
    }

    async start()
    {
        this._resizeCanvas();
        window.addEventListener("resize", () => this._resizeCanvas());

        await this.renderer.initialize();
        this._rebuildBridgeScene(false);
        this._bindUi();
        this._syncHud();

        const loop = (nowMs) => {
            const dt = (nowMs - this.lastTimeMs) * 0.001;
            this.lastTimeMs = nowMs;
            this._applyDrivingKeys();
            this.sim.step(dt);
            const onRamp = Boolean(this.sim.playerCar.activeRamp);
            if (this.sim.playerDeck !== this._lastHudDeck || onRamp !== this._lastHudRamp)
            {
                this._lastHudDeck = this.sim.playerDeck;
                this._lastHudRamp = onRamp;
                this._syncHud();
            }
            this.renderer.render(this.sim);
            requestAnimationFrame(loop);
        };
        requestAnimationFrame(loop);
    }

    _applyDrivingKeys()
    {
        const k = this.keysDown;
        this.sim.playerInput.throttle = (k.has("KeyW") || k.has("ArrowUp")) ? 1 : 0;
        this.sim.playerInput.brake    = (k.has("KeyS") || k.has("ArrowDown")) ? 1 : 0;
        // Looking +X forward, +Y is left, -Y is right!
        const left  = (k.has("KeyA") || k.has("ArrowLeft")) ? 1 : 0;
        const right = (k.has("KeyD") || k.has("ArrowRight")) ? 1 : 0;
        this.sim.playerInput.steer = left - right;
    }

    _resizeCanvas()
    {
        const dpr = Math.min(window.devicePixelRatio || 1, 2.0);
        this.canvasEl.width = Math.max(1, Math.floor(window.innerWidth * dpr));
        this.canvasEl.height = Math.max(1, Math.floor(window.innerHeight * dpr));
    }

    _rebuildBridgeScene(abandonedMode)
    {
        this.hasFoliageLoaded = abandonedMode;
        const pack = buildLevel1BridgeScene({ abandonedMode });
        this.renderer.uploadScenePack(pack);
        if (this.meshStatsEl)
        {
            this.meshStatsEl.textContent =
                `${pack.stats.bridgeTriangles.toLocaleString()} tris · Double-Deck (${pack.stats.articulatedBays} bays) · 1,280m`;
        }
    }

    _switchMode(mode)
    {
        const needFoliage = mode === "abandoned";
        if (needFoliage !== this.hasFoliageLoaded)
        {
            this._rebuildBridgeScene(needFoliage);
        }
        this.sim.setMode(mode);
        this._syncHud();
    }

    _syncHud()
    {
        document.querySelectorAll("[data-mode]").forEach((btn) => {
            btn.classList.toggle("active", btn.dataset.mode === this.sim.mode);
        });
        document.querySelectorAll("[data-cam]").forEach((btn) => {
            btn.classList.toggle("active", btn.dataset.cam === this.sim.camPreset);
        });

        if (this.deckToggleBtnEl)
        {
            const isBot = this.sim.playerDeck === "bottom";
            this.deckToggleBtnEl.textContent = isBot ? "Deck: Bottom (B)" : "Deck: Top (B)";
            this.deckToggleBtnEl.classList.toggle("active", isBot);
        }

        if (this.takeRampBtnEl)
        {
            const onRamp = Boolean(this.sim.playerCar.activeRamp);
            const targetLabel = this.sim.playerDeck === "bottom" ? "Ramp ↑ Top (R)" : "Ramp ↓ Bot (R)";
            this.takeRampBtnEl.textContent = onRamp ? "On Ramp..." : targetLabel;
            this.takeRampBtnEl.classList.toggle("active", onRamp);
            this.takeRampBtnEl.hidden = this.sim.mode === "abandoned";
        }

        if (this.rerollWorkBtnEl)
        {
            this.rerollWorkBtnEl.hidden = this.sim.mode === "abandoned";
        }

        if (this.actionBtnEl)
        {
            if (this.sim.mode === "seismic")
            {
                this.actionBtnEl.hidden = false;
                this.actionBtnEl.textContent = this.sim.bridgeSnapped ? "Restore Mid-Span" : "Snap Mid-Span";
                this.actionBtnEl.classList.toggle("danger", !this.sim.bridgeSnapped);
            }
            else if (this.sim.mode === "abandoned")
            {
                this.actionBtnEl.hidden = false;
                this.actionBtnEl.textContent = this.sim.faultsDropped ? "Restore Faulted Bays" : "Drop Faulted Bays";
                this.actionBtnEl.classList.toggle("danger", !this.sim.faultsDropped);
            }
            else
            {
                this.actionBtnEl.hidden = true;
            }
        }
    }

    _bindUi()
    {
        document.querySelectorAll("[data-mode]").forEach((btn) => {
            btn.addEventListener("click", () => this._switchMode(btn.dataset.mode));
        });

        document.querySelectorAll("[data-cam]").forEach((btn) => {
            btn.addEventListener("click", () => {
                this.sim.setCameraPreset(btn.dataset.cam);
                this._syncHud();
            });
        });

        this.deckToggleBtnEl?.addEventListener("click", () => {
            this.sim.togglePlayerDeck();
            this.sim.setCameraPreset("driver");
            this._syncHud();
        });

        this.takeRampBtnEl?.addEventListener("click", () => {
            this.sim.guidePlayerToNextRamp();
            this.sim.setCameraPreset("driver");
            this._syncHud();
        });

        this.rerollWorkBtnEl?.addEventListener("click", () => {
            this.sim.rerollConstructionZones();
        });

        this.actionBtnEl?.addEventListener("click", () => {
            if (this.sim.mode === "seismic") this.sim.triggerSeismicSnap();
            else if (this.sim.mode === "abandoned") this.sim.triggerAbandonedFaultCollapse();
            this._syncHud();
        });

        this.canvasEl.addEventListener("contextmenu", (e) => e.preventDefault());
        this.canvasEl.addEventListener("pointerdown", (e) => {
            if (this.sim.camPreset === "driver")
            {
                this.sim.camPreset = "orbit";
                this._syncHud();
            }
            this.dragState = {
                mode: (e.button === 2 || e.shiftKey) ? "pan" : "orbit",
                x: e.clientX,
                y: e.clientY,
            };
            this.canvasEl.setPointerCapture(e.pointerId);
        });

        this.canvasEl.addEventListener("pointermove", (e) => {
            if (!this.dragState) return;
            const dx = e.clientX - this.dragState.x;
            const dy = e.clientY - this.dragState.y;
            this.dragState.x = e.clientX;
            this.dragState.y = e.clientY;

            if (this.dragState.mode === "orbit")
            {
                this.sim.camYaw -= dx * 0.0055;
                this.sim.camPitch = Math.max(-0.35, Math.min(1.25, this.sim.camPitch + dy * 0.0055));
                this.sim.camPreset = "orbit";
            }
            else
            {
                const cy = Math.cos(this.sim.camYaw);
                const sy = Math.sin(this.sim.camYaw);
                const scale = this.sim.camDist * 0.0014;
                this.sim.camTarget[0] += (-sy * dx - cy * dy) * scale;
                this.sim.camTarget[1] += ( cy * dx - sy * dy) * scale;
            }
        });

        this.canvasEl.addEventListener("pointerup", () => { this.dragState = null; });
        this.canvasEl.addEventListener("pointercancel", () => { this.dragState = null; });

        this.canvasEl.addEventListener("wheel", (e) => {
            e.preventDefault();
            this.sim.camDist = Math.max(18.0, Math.min(950.0, this.sim.camDist * (1.0 + e.deltaY * 0.001)));
        }, { passive: false });

        window.addEventListener("keydown", (e) => {
            this.keysDown.add(e.code);
            if (e.code === "KeyB")
            {
                this.sim.togglePlayerDeck();
                this.sim.setCameraPreset("driver");
                this._syncHud();
            }
            else if (e.code === "KeyR")
            {
                this.sim.guidePlayerToNextRamp();
                this.sim.setCameraPreset("driver");
                this._syncHud();
            }
            else if (e.code === "Space")
            {
                e.preventDefault();
                if (this.sim.mode === "seismic") this.sim.triggerSeismicSnap();
                else if (this.sim.mode === "abandoned") this.sim.triggerAbandonedFaultCollapse();
                else this._switchMode("seismic");
                this._syncHud();
            }
        });
        window.addEventListener("keyup", (e) => {
            this.keysDown.delete(e.code);
        });
    }
}
