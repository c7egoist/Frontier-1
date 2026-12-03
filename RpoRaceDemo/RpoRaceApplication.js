/*============================================================================================================================================
                                                  RPORACEAPPLICATION.JS
============================================================================================================================================*/
// Minimal HUD & Input Controller for OASIS Sector 99 Skyway Gauntlet

import { RpoTrackSimulation, TrackLengthM } from "./RpoTrackSimulation.js";
import { RpoWebGpuRenderer } from "./RpoWebGpuRenderer.js";

function escapeHtml(raw)
{
    return String(raw)
        .replace(/&/g, "&amp;")
        .replace(/</g, "&lt;")
        .replace(/>/g, "&gt;")
        .replace(/"/g, "&quot;");
}

export class RpoRaceApplication
{
    constructor(rootEl)
    {
        this.rootEl = rootEl;
        this.canvasEl = rootEl.querySelector("#rpo-canvas");
        this.hudTopEl = rootEl.querySelector("#rpo-hud-top");
        this.hudBottomEl = rootEl.querySelector("#rpo-hud-bottom");
        this.overlayEl = rootEl.querySelector("#rpo-overlay");

        this.sim = new RpoTrackSimulation();
        this.backendLabel = "WebGPU Init";
        this.renderer = new RpoWebGpuRenderer(this.canvasEl, (mode) => {
            this.backendLabel = mode;
            this._syncHud();
        });

        this.lastMs = performance.now();
        this.uiAccum = 0.0;
        this._bindInputs();
        this._syncHud();
        requestAnimationFrame((ms) => this._loop(ms));
    }

    _bindInputs()
    {
        const setKey = (code, down) => {
            const k = this.sim.keys;
            if (code === "KeyW" || code === "ArrowUp") k.throttle = down;
            else if (code === "KeyS" || code === "ArrowDown") k.brake = down;
            else if (code === "KeyA" || code === "ArrowLeft") k.left = down;
            else if (code === "KeyD" || code === "ArrowRight") k.right = down;
            else if (code === "ShiftLeft" || code === "ShiftRight") k.boost = down;
            else if (code === "Space") k.drift = down;
        };

        window.addEventListener("keydown", (ev) => {
            if (["ArrowUp", "ArrowDown", "ArrowLeft", "ArrowRight", "Space"].includes(ev.code)) ev.preventDefault();
            setKey(ev.code, true);
            if (ev.code === "KeyR") { this.sim.resetRun(); this._syncHud(); }
            if (ev.code === "KeyC") { this.sim.cameraMode = this.sim.cameraMode === "chase" ? "hood" : "chase"; }
        });

        window.addEventListener("keyup", (ev) => setKey(ev.code, false));

        this.rootEl.addEventListener("click", (ev) => {
            const btn = ev.target.closest("[data-rpo-cmd]");
            if (!btn) return;
            const cmd = btn.dataset.rpoCmd;
            if (cmd === "restart") { this.sim.resetRun(); this._syncHud(); }
            else if (cmd === "cam") { this.sim.cameraMode = this.sim.cameraMode === "chase" ? "hood" : "chase"; }
        });

        const holdBind = (selector, prop) => {
            this.rootEl.addEventListener("pointerdown", (ev) => {
                if (ev.target.closest(selector)) this.sim.keys[prop] = true;
            });
            window.addEventListener("pointerup", () => { this.sim.keys[prop] = false; });
        };
        holdBind('[data-hold="throttle"]', "throttle");
        holdBind('[data-hold="left"]', "left");
        holdBind('[data-hold="right"]', "right");
        holdBind('[data-hold="boost"]', "boost");
    }

    _syncHud()
    {
        const s = this.sim;
        const p = s.player;
        const kmh = Math.round(Math.abs(p.vx) * 3.6);
        const pct = Math.min(100, Math.round((p.x / TrackLengthM) * 100));
        const rank = s.getPlayerRank();

        this.hudTopEl.innerHTML = `
            <div class="hud-cluster">
                <span class="chip"><i class="dot"></i>${escapeHtml(this.backendLabel)}</span>
                <span class="chip rank">#${rank} / 3</span>
                <span class="chip coins">${p.coins} Coins</span>
                <span class="chip time">${s.raceTimerSec.toFixed(1)}s</span>
            </div>
            <div class="hud-cluster">
                <span class="chip alert">${escapeHtml(s.alertText)}</span>
            </div>
            <div class="hud-cluster">
                <button class="pill-btn" data-rpo-cmd="cam">Cam (C)</button>
                <button class="pill-btn" data-rpo-cmd="restart">Restart (R)</button>
                <a class="pill-btn" href="./IndustrialRobotBay.html">Service Bay</a>
            </div>
        `;

        this.hudBottomEl.innerHTML = `
            <div class="dash-card">
                <div class="speed-box">
                    <b>${kmh}</b>
                    <span>KM/H</span>
                </div>
                <div class="bars-box">
                    <div class="bar-row"><span>NITRO (SHIFT)</span><div class="track"><i style="width:${Math.round(p.nitro)}%;background:#22d3ee"></i></div></div>
                    <div class="bar-row"><span>SHIELD</span><div class="track"><i style="width:${Math.round(p.shield)}%;background:${p.shield < 35 ? "#ef4444" : "#34d399"}"></i></div></div>
                    <div class="bar-row"><span>SECTOR 99 (${pct}%)</span><div class="track"><i style="width:${pct}%;background:#f59e0b"></i></div></div>
                </div>
                <div class="touch-pad">
                    <button class="pill-btn" data-hold="left">◀</button>
                    <button class="pill-btn" data-hold="throttle">GAS (W)</button>
                    <button class="pill-btn boost" data-hold="boost">NITRO</button>
                    <button class="pill-btn" data-hold="right">▶</button>
                </div>
            </div>
        `;

        if (s.raceState === "finished" || s.raceState === "wrecked")
        {
            this.overlayEl.style.display = "flex";
            const won = s.raceState === "finished";
            this.overlayEl.innerHTML = `
                <div class="modal-card">
                    <h2>${won ? "OASIS KEY CLAIMED!" : "VEHICLE DISABLED"}</h2>
                    <p>${escapeHtml(s.alertText)}</p>
                    <div class="modal-stats">
                        <span>Rank: #${rank}</span>
                        <span>Time: ${s.raceTimerSec.toFixed(2)}s</span>
                        <span>Coins: ${p.coins}</span>
                    </div>
                    <div class="modal-actions">
                        <button class="pill-btn boost" data-rpo-cmd="restart">Race Again (R)</button>
                        <a class="pill-btn" href="./IndustrialRobotBay.html">Back to Service Bay</a>
                    </div>
                </div>
            `;
        }
        else
        {
            this.overlayEl.style.display = "none";
        }
    }

    _loop(nowMs)
    {
        const dt = Math.min(0.05, Math.max(0.001, (nowMs - this.lastMs) * 0.001));
        this.lastMs = nowMs;

        this.sim.step(dt);
        this.renderer.renderFrame(this.sim);

        this.uiAccum += dt;
        if (this.uiAccum >= 0.08)
        {
            this.uiAccum = 0.0;
            this._syncHud();
        }
        requestAnimationFrame((ms) => this._loop(ms));
    }
}
