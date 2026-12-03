/*============================================================================================================================================
                                                 ROBOTBAYAPPLICATION.JS
============================================================================================================================================*/
// Minimal matte UI orchestration for the 5-Robot WebGPU Service Bay (Tyre Drills FL/RR, Arc Welder, Refuel Arm, Spray-Paint Gantry)

import { RobotBayKinematics, PaintFinishSwatches, TyreCompoundCatalog } from "./RobotBayKinematics.js";
import { WebGpuRobotBayRenderer } from "./WebGpuRobotBayRenderer.js";

function escapeHtml(raw)
{
    return String(raw)
        .replace(/&/g, "&amp;")
        .replace(/</g, "&lt;")
        .replace(/>/g, "&gt;")
        .replace(/"/g, "&quot;");
}

export class RobotBayApplication
{
    constructor(rootEl)
    {
        this.rootEl = rootEl;
        this.canvasEl = rootEl.querySelector("#bay-gpu-canvas");
        this.topBarEl = rootEl.querySelector("#bay-top-bar");
        this.dockEl = rootEl.querySelector("#bay-bottom-dock");

        this.kinematics = new RobotBayKinematics();
        this.lastMs = performance.now();
        this.uiSyncAccum = 0.0;

        this.renderer = new WebGpuRobotBayRenderer(this.canvasEl, (mode) => {
            this.backendLabel = mode;
            this._renderTopBar();
        });
        this.backendLabel = "WebGPU Init";

        this._bindPointerOrbit();
        this._bindUiEvents();
        this._renderTopBar();
        this._renderBottomDock();
        requestAnimationFrame((ms) => this._tickLoop(ms));
    }

    _bindPointerOrbit()
    {
        let dragging = false;
        let lastX = 0;
        let lastY = 0;

        this.canvasEl.addEventListener("pointerdown", (ev) => {
            dragging = true;
            lastX = ev.clientX;
            lastY = ev.clientY;
        });
        window.addEventListener("pointermove", (ev) => {
            if (!dragging) return;
            const dx = ev.clientX - lastX;
            const dy = ev.clientY - lastY;
            lastX = ev.clientX;
            lastY = ev.clientY;
            this.renderer.orbitYaw -= dx * 0.0075;
            this.renderer.orbitPitch = Math.max(0.08, Math.min(1.22, this.renderer.orbitPitch + dy * 0.006));
        });
        window.addEventListener("pointerup", () => { dragging = false; });

        this.canvasEl.addEventListener("wheel", (ev) => {
            ev.preventDefault();
            this.renderer.orbitDist = Math.max(4.0, Math.min(13.5, this.renderer.orbitDist + ev.deltaY * 0.004));
        }, { passive: false });
    }

    _bindUiEvents()
    {
        this.topBarEl.addEventListener("click", (ev) => {
            const btn = ev.target.closest("[data-bay-cmd]");
            if (!btn) return;
            const cmd = btn.dataset.bayCmd;
            if (cmd === "all-run")
            {
                this.kinematics.setAllEnabled(true);
                this._renderBottomDock();
            }
            else if (cmd === "all-park")
            {
                this.kinematics.setAllEnabled(false);
                this._renderBottomDock();
            }
            else if (cmd === "toggle-lift")
            {
                this.kinematics.setLiftEnabled(!this.kinematics.liftEnabled);
                this._renderTopBar();
            }
            else if (cmd === "reset-cam")
            {
                this.renderer.orbitYaw = 0.56;
                this.renderer.orbitPitch = 0.42;
                this.renderer.orbitDist = 8.8;
            }
        });

        this.dockEl.addEventListener("click", (ev) => {
            const btn = ev.target.closest("[data-dock-cmd]");
            if (!btn) return;
            const cmd = btn.dataset.dockCmd;
            if (cmd === "select-robot")
            {
                this.kinematics.selectedRobotId = btn.dataset.id;
                this._renderBottomDock();
            }
            else if (cmd === "toggle-robot")
            {
                const r = this.kinematics.getRobot(this.kinematics.selectedRobotId);
                this.kinematics.setRobotEnabled(r.id, !r.enabled);
                this._renderBottomDock();
            }
            else if (cmd === "cycle-robot")
            {
                this.kinematics.triggerRobotCycle(this.kinematics.selectedRobotId);
                this._renderBottomDock();
            }
            else if (cmd === "pick-paint")
            {
                this.kinematics.selectPaintSwatch(Number(btn.dataset.idx));
                this._renderBottomDock();
            }
            else if (cmd === "pick-tyre")
            {
                this.kinematics.selectTyreCompound(Number(btn.dataset.idx));
                this._renderBottomDock();
            }
            else if (cmd === "pick-r4-mode")
            {
                this.kinematics.setR4Mode(btn.dataset.mode);
                this._renderTopBar();
                this._renderBottomDock();
            }
            else if (cmd === "jump-r7-task")
            {
                const r7 = this.kinematics.getRobot("r7");
                r7.enabled = true;
                r7.cycleTime = Number(btn.dataset.time);
                this._renderBottomDock();
            }
        });

        this.dockEl.addEventListener("input", (ev) => {
            const el = ev.target;
            if (el.dataset.dockInput === "speed")
            {
                const r = this.kinematics.getRobot(this.kinematics.selectedRobotId);
                r.speedMult = Number(el.value);
                const lbl = this.dockEl.querySelector("#robot-speed-readout");
                if (lbl) lbl.textContent = `${r.speedMult.toFixed(1)}x`;
            }
        });
    }

    _renderTopBar()
    {
        const k = this.kinematics;
        const clrCm = Math.round(k.minClearanceM * 100);
        const energyLbl = k.r4Mode === "fuel" ? "Fuel" : "Charge";
        this.topBarEl.innerHTML = `
            <div class="hud-cluster">
                <span class="gpu-chip"><i class="live-dot"></i>${escapeHtml(this.backendLabel)}</span>
                <span class="safety-chip" id="safety-readout">${k.collisionCount} Collisions · ${clrCm} cm Clearance</span>
            </div>
            <div class="hud-cluster">
                <span class="veh-stat-chip" id="veh-stat-readout">${energyLbl} ${Math.round(k.fuelPct)}% · Repair ${Math.round(k.repairPct)}% · Gloss ${Math.round(k.polishPct)}%</span>
                <button class="mini-btn ${k.liftEnabled ? "lit" : ""}" data-bay-cmd="toggle-lift">Jack Lift</button>
                <button class="mini-btn" data-bay-cmd="all-run">Run All 7</button>
                <button class="mini-btn" data-bay-cmd="all-park">Park All</button>
                <button class="mini-btn" data-bay-cmd="reset-cam">Reset View</button>
                <a class="mini-btn" href="./ReadyPlayerOneRace.html" style="text-decoration:none;display:inline-flex;align-items:center;">OASIS Race</a>
            </div>
        `;
    }

    _renderBottomDock()
    {
        const k = this.kinematics;
        const sel = k.getRobot(k.selectedRobotId);

        let extraControls = "";
        if (sel.id === "r5")
        {
            extraControls = `
                <div class="paint-dots">
                    ${PaintFinishSwatches.map((sw, idx) => `
                        <button class="p-dot ${k.paintIndex === idx ? "active" : ""}"
                                style="background:rgb(${Math.round(sw.rgb[0] * 255)},${Math.round(sw.rgb[1] * 255)},${Math.round(sw.rgb[2] * 255)})"
                                data-dock-cmd="pick-paint" data-idx="${idx}" title="${escapeHtml(sw.label)}"></button>
                    `).join("")}
                </div>
            `;
        }
        else if (sel.id === "r1" || sel.id === "r2")
        {
            extraControls = `
                <div class="mode-pills" title="Electronic Tyre Track Compound">
                    ${TyreCompoundCatalog.map((tc, idx) => `
                        <button class="mini-btn ${k.tyreTypeIndex === idx ? "lit" : ""}"
                                data-dock-cmd="pick-tyre" data-idx="${idx}">
                            <i class="t-swatch" style="background:rgb(${Math.round(tc.rimRgb[0] * 255)},${Math.round(tc.rimRgb[1] * 255)},${Math.round(tc.rimRgb[2] * 255)})"></i>
                            ${escapeHtml(tc.label.split(" ")[0])}
                        </button>
                    `).join("")}
                </div>
            `;
        }
        else if (sel.id === "r4")
        {
            extraControls = `
                <div class="mode-pills">
                    <button class="mini-btn ${k.r4Mode === "ev" ? "lit" : ""}" data-dock-cmd="pick-r4-mode" data-mode="ev">EV 800V</button>
                    <button class="mini-btn ${k.r4Mode === "fuel" ? "lit" : ""}" data-dock-cmd="pick-r4-mode" data-mode="fuel">Fuel Pump</button>
                </div>
            `;
        }
        else if (sel.id === "r7")
        {
            extraControls = `
                <div class="mode-pills">
                    <button class="mini-btn ${k.r7PhaseKind === "battery" ? "lit" : ""}" data-dock-cmd="jump-r7-task" data-time="0.2">Battery</button>
                    <button class="mini-btn ${k.r7PhaseKind === "parts" ? "lit" : ""}" data-dock-cmd="jump-r7-task" data-time="4.6">Parts</button>
                    <button class="mini-btn ${k.r7PhaseKind === "clean" ? "lit" : ""}" data-dock-cmd="jump-r7-task" data-time="9.6">Clean</button>
                </div>
            `;
        }

        this.dockEl.innerHTML = `
            <div class="robot-control-strip">
                <div class="rcs-info">
                    <strong>${escapeHtml(sel.code)} · ${escapeHtml(sel.title)}</strong>
                    <span>${escapeHtml(sel.equipment)} · <em id="sel-robot-status">${escapeHtml(sel.statusText)}</em></span>
                </div>
                ${extraControls}
                <div class="rcs-actions">
                    <label class="spd-wrap">
                        <span>Speed <b id="robot-speed-readout">${sel.speedMult.toFixed(1)}x</b></span>
                        <input type="range" min="0.4" max="2.2" step="0.1" value="${sel.speedMult}" data-dock-input="speed" />
                    </label>
                    <button class="mini-btn ${sel.enabled ? "lit" : ""}" data-dock-cmd="toggle-robot">${sel.enabled ? "Active" : "Parked"}</button>
                    <button class="mini-btn" data-dock-cmd="cycle-robot">Restart</button>
                </div>
            </div>

            <div class="robot-selector-row">
                ${k.robots.map((r) => {
                    const hex = `rgb(${Math.round(r.accent[0] * 255)},${Math.round(r.accent[1] * 255)},${Math.round(r.accent[2] * 255)})`;
                    return `
                        <button class="robot-tab ${r.id === sel.id ? "active" : ""}" data-dock-cmd="select-robot" data-id="${r.id}">
                            <i class="r-ind ${r.enabled ? "on" : ""}" style="background:${r.enabled ? hex : "#475569"}"></i>
                            <span class="r-code">${escapeHtml(r.code)}</span>
                            <span class="r-name">${escapeHtml(r.title)}</span>
                        </button>
                    `;
                }).join("")}
            </div>
        `;
    }

    _tickLoop(nowMs)
    {
        const dt = Math.min(0.05, Math.max(0.001, (nowMs - this.lastMs) * 0.001));
        this.lastMs = nowMs;

        this.kinematics.step(dt);
        this.renderer.renderFrame(this.kinematics);

        this.uiSyncAccum += dt;
        if (this.uiSyncAccum >= 0.14)
        {
            this.uiSyncAccum = 0.0;
            const safeEl = this.topBarEl.querySelector("#safety-readout");
            if (safeEl)
            {
                safeEl.textContent = `${this.kinematics.collisionCount} Collisions · ${Math.round(this.kinematics.minClearanceM * 100)} cm Clearance`;
            }
            const vehEl = this.topBarEl.querySelector("#veh-stat-readout");
            if (vehEl)
            {
                const energyLbl = this.kinematics.r4Mode === "fuel" ? "Fuel" : "Charge";
                vehEl.textContent = `${energyLbl} ${Math.round(this.kinematics.fuelPct)}% · Repair ${Math.round(this.kinematics.repairPct)}% · Gloss ${Math.round(this.kinematics.polishPct)}%`;
            }
            const stEl = this.dockEl.querySelector("#sel-robot-status");
            if (stEl)
            {
                stEl.textContent = this.kinematics.getRobot(this.kinematics.selectedRobotId).statusText;
            }
        }

        requestAnimationFrame((ms) => this._tickLoop(ms));
    }
}
