/*============================================================================================================================================
                                               SPIDERWEBSTUDIOAPP.JS
============================================================================================================================================*/
// Interactive Procedural Spider Web Generation Studio:
//   - Left Outliner: 7-Stage Procedural Node Pipeline (enable/disable, inspect live vertex/strand/ms metrics)
//   - Center Viewport: WebGPU/WebGL2 3D Viewport with Orbit + Unreal WASD Freelook + Layer Toggles + Reference Presets
//   - Right Inspector: Selected Node Parameters, Host Scene Switcher, Random Seed, Silk Optics & .OBJ/.PY/.JSON Export

import { HostSceneSpecs, buildHostEnvironment } from "./HostEnvironmentBuilder.js";
import {
    createDefaultPipelineNodes,
    WebPresets,
    executeProceduralWebGraph,
    exportWebAsObj,
    exportBlenderGeometryNodesScript,
} from "./ProceduralNodeGraph.js";
import { SilkGpuRenderer } from "./SilkGpuRenderer.js";

const PARAM_META = {
    rayCount:       { label: "Raycast Probes", min: 40, max: 360, step: 10 },
    maxReach:       { label: "Max Reach (m)", min: 3.0, max: 16.0, step: 0.5 },
    adhesionOffset: { label: "Surface Offset (m)", min: 0.01, max: 0.14, step: 0.01 },
    apronRadius:    { label: "Apron Radius (m)", min: 1.0, max: 5.0, step: 0.1 },
    throatDepth:    { label: "Throat Depth (m)", min: 1.2, max: 5.5, step: 0.1 },
    spiralRings:    { label: "Spiral Rings", min: 6, max: 32, step: 1 },
    radialGuides:   { label: "Radial Guides", min: 8, max: 48, step: 2 },
    sag:            { label: "Catenary Sag", min: 0.02, max: 0.75, step: 0.02 },
    pointDensity:   { label: "Delaunay Samples", min: 40, max: 240, step: 5 },
    holeCount:      { label: "Torn Oval Holes", min: 0, max: 14, step: 1 },
    holeSize:       { label: "Hole Radius Scale", min: 0.20, max: 1.20, step: 0.04 },
    drapeSag:       { label: "Sheet Gravity Sag", min: 0.05, max: 0.90, step: 0.02 },
    surfaceConform: { label: "Terrain Conform", min: 0.0, max: 1.0, step: 0.05 },
    subdivisionsU:  { label: "Curtain U Grid", min: 10, max: 36, step: 2 },
    subdivisionsV:  { label: "Curtain V Grid", min: 8, max: 28, step: 2 },
    curtainSag:     { label: "Curtain Tension Sag", min: 0.15, max: 1.40, step: 0.05 },
    rippleAmp:      { label: "Wind Fold Ripple", min: 0.0, max: 0.40, step: 0.02 },
    edgeFray:       { label: "Scalloped Fray", min: 0.0, max: 0.85, step: 0.05 },
    probeCount:     { label: "Crevice Probes", min: 30, max: 240, step: 10 },
    maxGap:         { label: "Max Bridge Span", min: 1.2, max: 6.0, step: 0.2 },
    bridgeStrands:  { label: "Max Cavity Links", min: 16, max: 160, step: 4 },
    cellSeeds:      { label: "Voronoi Cell Seeds", min: 24, max: 150, step: 4 },
    pruneRate:      { label: "Stochastic Prune", min: 0.0, max: 0.55, step: 0.02 },
    tensionJitter:  { label: "Polygon Jitter", min: 0.02, max: 0.55, step: 0.02 },
    yForkDepth:     { label: "Y-Fork Density", min: 0, max: 3, step: 1 },
    layerCount:     { label: "Silk Layer Depth", min: 1, max: 6, step: 1 },
    layerSpread:    { label: "Layer Offset (m)", min: 0.05, max: 0.55, step: 0.02 },
    strandGauge:    { label: "Strand Thickness", min: 0.004, max: 0.024, step: 0.001 },
    microFibers:    { label: "Gossamer Fibers", min: 0, max: 360, step: 10 },
    dewMotes:       { label: "Dew / Dust Motes", min: 0, max: 600, step: 20 },
};

export class SpiderWebStudioApp
{
    constructor()
    {
        this.canvasEl = document.getElementById("WebCanvas");
        this.backendBadgeEl = document.getElementById("BackendBadge");
        this.statsBadgeEl = document.getElementById("StatsBadge");
        this.outlinerEl = document.getElementById("NodeOutlinerList");
        this.inspectorEl = document.getElementById("NodeInspectorBody");
        this.nodeTitleEl = document.getElementById("InspectorNodeTitle");

        this.sceneId = "funnel_burrow";
        this.seed = 2048;
        this.showOrganics = true;
        this.showSheets = true;
        this.showStrands = true;
        this.showMotes = true;
        this.showAnchors = false;
        this.silkOpacityMul = 1.05;
        this.shaftIntensity = 0.85;

        this.nodes = createDefaultPipelineNodes();
        this.selectedNodeId = "funnel_retreat";

        this.hostEnv = null;
        this.generated = null;

        // Camera State (Unreal Freelook + Smooth Orbit)
        this.camPos = [0.0, -7.2, 2.5];
        this.camYaw = 1.57;
        this.camPitch = -0.22;
        this.camSpeed = 5.0;
        this.keysDown = new Set();
        this.dragState = null;
        this.timeSec = 0.0;
        this.lastTimeMs = performance.now();

        this.renderer = new SilkGpuRenderer(this.canvasEl, (b) => {
            if (this.backendBadgeEl) this.backendBadgeEl.textContent = b.toUpperCase();
        });
    }

    async start()
    {
        this._resizeCanvas();
        window.addEventListener("resize", () => this._resizeCanvas());

        await this.renderer.initialize();
        this.applyPreset("funnel_burrow", true);
        this._bindEvents();

        const loop = (nowMs) => {
            const dt = Math.min(0.05, Math.max(0.001, (nowMs - this.lastTimeMs) * 0.001));
            this.lastTimeMs = nowMs;
            this.timeSec += dt;
            this._stepCamera(dt);

            if (this.hostEnv && this.generated)
            {
                const cy = Math.cos(this.camYaw), sy = Math.sin(this.camYaw);
                const cp = Math.cos(this.camPitch), sp = Math.sin(this.camPitch);
                const target = [
                    this.camPos[0] + cp * cy * 5.0,
                    this.camPos[1] + cp * sy * 5.0,
                    this.camPos[2] + sp * 5.0,
                ];
                this.renderer.render({
                    hostSpec: this.hostEnv.spec,
                    camPos: this.camPos,
                    camTarget: target,
                    timeSec: this.timeSec,
                    shaftIntensity: this.shaftIntensity,
                    silkOpacityMul: this.silkOpacityMul,
                    showSheets: this.showSheets,
                    showStrands: this.showStrands,
                    showMotes: this.showMotes,
                    showAnchors: this.showAnchors,
                });
            }
            requestAnimationFrame(loop);
        };
        requestAnimationFrame(loop);
    }

    _resizeCanvas()
    {
        const rect = this.canvasEl.parentElement.getBoundingClientRect();
        const dpr = Math.min(window.devicePixelRatio || 1, 2.0);
        this.canvasEl.width = Math.max(1, Math.floor(rect.width * dpr));
        this.canvasEl.height = Math.max(1, Math.floor(rect.height * dpr));
    }

    applyPreset(presetId, resetCam = true)
    {
        const preset = WebPresets[presetId] || WebPresets.funnel_burrow;
        this.sceneId = preset.sceneId;
        for (const node of this.nodes)
        {
            const ov = preset.overrides[node.id];
            if (ov)
            {
                node.enabled = ov.enabled;
                for (const [k, v] of Object.entries(ov))
                {
                    if (k !== "enabled") node.params[k] = v;
                }
            }
        }
        if (resetCam)
        {
            const spec = HostSceneSpecs[this.sceneId];
            this.camPos = [...spec.camPos];
            this.camYaw = spec.camYaw;
            this.camPitch = spec.camPitch;
        }
        this.rebuildScene();
        this._syncPresetButtons();
    }

    rebuildScene()
    {
        this.hostEnv = buildHostEnvironment(this.sceneId, this.seed, this.showOrganics);
        this.renderer.uploadHostMesh(this.hostEnv.mesh);
        this.rebuildWebOnly();
    }

    rebuildWebOnly()
    {
        if (!this.hostEnv) return;
        this.generated = executeProceduralWebGraph(this.hostEnv, this.nodes, this.seed);
        this.renderer.uploadGeneratedWeb(this.generated);

        if (this.statsBadgeEl)
        {
            const st = this.generated.stats;
            this.statsBadgeEl.textContent = `${st.sheetTriangles.toLocaleString()} sheet tris · ${st.strandCount.toLocaleString()} strands · ${st.anchorCount} anchors · ${st.totalMs} ms`;
        }
        this._renderOutliner();
        this._renderInspector();
    }

    _syncPresetButtons()
    {
        document.querySelectorAll("[data-preset]").forEach((b) => {
            b.classList.toggle("active", b.dataset.preset === this.sceneId);
        });
    }

    _renderOutliner()
    {
        if (!this.outlinerEl) return;
        this.outlinerEl.innerHTML = "";
        for (const node of this.nodes)
        {
            const row = document.createElement("div");
            row.className = `node-row ${node.id === this.selectedNodeId ? "active" : ""} ${node.enabled ? "" : "muted"}`;
            row.innerHTML = `
                <label class="node-toggle" title="Toggle procedural node">
                    <input type="checkbox" ${node.enabled ? "checked" : ""} />
                </label>
                <div class="node-info">
                    <div class="node-stage">${node.stage}</div>
                    <div class="node-name">${node.name}</div>
                </div>
                <div class="node-metric">
                    <span>${node.stats.items}</span>
                    <small>${node.stats.ms}ms</small>
                </div>
            `;
            row.querySelector("input").addEventListener("change", (e) => {
                e.stopPropagation();
                node.enabled = e.target.checked;
                this.rebuildWebOnly();
            });
            row.addEventListener("click", (e) => {
                if (e.target.tagName === "INPUT") return;
                this.selectedNodeId = node.id;
                this._renderOutliner();
                this._renderInspector();
            });
            this.outlinerEl.appendChild(row);
        }
    }

    _renderInspector()
    {
        if (!this.inspectorEl) return;
        const node = this.nodes.find(n => n.id === this.selectedNodeId) || this.nodes[0];
        if (this.nodeTitleEl) this.nodeTitleEl.textContent = `${node.stage} · ${node.name}`;

        this.inspectorEl.innerHTML = "";
        for (const [key, val] of Object.entries(node.params))
        {
            const meta = PARAM_META[key] || { label: key, min: 0, max: 100, step: 1 };
            const wrap = document.createElement("div");
            wrap.className = "param-row";
            wrap.innerHTML = `
                <div class="param-head">
                    <span>${meta.label}</span>
                    <strong>${Number(val).toFixed(meta.step < 0.01 ? 3 : meta.step < 1 ? 2 : 0)}</strong>
                </div>
                <input type="range" min="${meta.min}" max="${meta.max}" step="${meta.step}" value="${val}" />
            `;
            const rangeEl = wrap.querySelector("input");
            const valEl = wrap.querySelector("strong");
            rangeEl.addEventListener("input", () => {
                const nv = parseFloat(rangeEl.value);
                node.params[key] = nv;
                valEl.textContent = Number(nv).toFixed(meta.step < 0.01 ? 3 : meta.step < 1 ? 2 : 0);
                this.rebuildWebOnly();
            });
            this.inspectorEl.appendChild(wrap);
        }
    }

    _stepCamera(dt)
    {
        const k = this.keysDown;
        const fwdIn   = (k.has("KeyW") || k.has("ArrowUp") ? 1 : 0) - (k.has("KeyS") || k.has("ArrowDown") ? 1 : 0);
        const rightIn = (k.has("KeyD") || k.has("ArrowRight") ? 1 : 0) - (k.has("KeyA") || k.has("ArrowLeft") ? 1 : 0);
        const upIn    = (k.has("KeyE") || k.has("Space") ? 1 : 0) - (k.has("KeyQ") || k.has("KeyC") ? 1 : 0);
        if (fwdIn === 0 && rightIn === 0 && upIn === 0) return;

        const cy = Math.cos(this.camYaw), sy = Math.sin(this.camYaw);
        const cp = Math.cos(this.camPitch), sp = Math.sin(this.camPitch);
        const fwd = [cp * cy, cp * sy, sp];
        const right = [sy, -cy, 0.0];
        const speed = this.camSpeed * (k.has("ShiftLeft") || k.has("ShiftRight") ? 2.4 : 1.0);

        this.camPos[0] += (fwd[0] * fwdIn + right[0] * rightIn) * speed * dt;
        this.camPos[1] += (fwd[1] * fwdIn + right[1] * rightIn) * speed * dt;
        this.camPos[2] += (fwd[2] * fwdIn + upIn) * speed * dt;
    }

    _downloadText(filename, content)
    {
        const blob = new Blob([content], { type: "text/plain;charset=utf-8" });
        const url = URL.createObjectURL(blob);
        const a = document.createElement("a");
        a.href = url;
        a.download = filename;
        document.body.appendChild(a);
        a.click();
        a.remove();
        URL.revokeObjectURL(url);
    }

    _bindEvents()
    {
        document.querySelectorAll("[data-preset]").forEach((btn) => {
            btn.addEventListener("click", () => this.applyPreset(btn.dataset.preset, true));
        });

        document.getElementById("SeedRandomBtn")?.addEventListener("click", () => {
            this.seed = Math.floor(100 + Math.random() * 90000);
            const seedEl = document.getElementById("SeedNumberInput");
            if (seedEl) seedEl.value = String(this.seed);
            this.rebuildScene();
        });

        document.getElementById("SeedNumberInput")?.addEventListener("change", (e) => {
            this.seed = Math.max(1, parseInt(e.target.value, 10) || 1337);
            this.rebuildScene();
        });

        const bindCheck = (id, prop, rebuildHost = false) => {
            const el = document.getElementById(id);
            if (!el) return;
            el.addEventListener("change", () => {
                this[prop] = el.checked;
                if (rebuildHost) this.rebuildScene();
            });
        };
        bindCheck("ToggleOrganics", "showOrganics", true);
        bindCheck("ToggleSheets", "showSheets");
        bindCheck("ToggleStrands", "showStrands");
        bindCheck("ToggleMotes", "showMotes");
        bindCheck("ToggleAnchors", "showAnchors");

        document.getElementById("OpacityRange")?.addEventListener("input", (e) => {
            this.silkOpacityMul = parseFloat(e.target.value);
            const lbl = document.getElementById("OpacityVal");
            if (lbl) lbl.textContent = this.silkOpacityMul.toFixed(2);
        });

        document.getElementById("ShaftRange")?.addEventListener("input", (e) => {
            this.shaftIntensity = parseFloat(e.target.value);
            const lbl = document.getElementById("ShaftVal");
            if (lbl) lbl.textContent = this.shaftIntensity.toFixed(2);
        });

        document.getElementById("ResetCamBtn")?.addEventListener("click", () => {
            const spec = HostSceneSpecs[this.sceneId];
            this.camPos = [...spec.camPos];
            this.camYaw = spec.camYaw;
            this.camPitch = spec.camPitch;
        });

        document.getElementById("ExportObjBtn")?.addEventListener("click", () => {
            if (!this.generated) return;
            this._downloadText(`SpiderWeb_${this.sceneId}_${this.seed}.obj`, exportWebAsObj(this.generated));
        });

        document.getElementById("ExportBlenderBtn")?.addEventListener("click", () => {
            const script = exportBlenderGeometryNodesScript(this.nodes, this.sceneId, this.seed);
            this._downloadText(`SpiderWeb_GeometryNodes_${this.sceneId}.py`, script);
        });

        document.getElementById("ExportGraphBtn")?.addEventListener("click", () => {
            const payload = JSON.stringify({ sceneId: this.sceneId, seed: this.seed, nodes: this.nodes }, null, 2);
            this._downloadText(`SpiderWebGraph_${this.sceneId}.json`, payload);
        });

        this.canvasEl.addEventListener("contextmenu", (e) => e.preventDefault());
        this.canvasEl.addEventListener("pointerdown", (e) => {
            this.dragState = { x: e.clientX, y: e.clientY };
            this.canvasEl.setPointerCapture(e.pointerId);
        });
        this.canvasEl.addEventListener("pointermove", (e) => {
            if (!this.dragState) return;
            const dx = e.clientX - this.dragState.x;
            const dy = e.clientY - this.dragState.y;
            this.dragState.x = e.clientX;
            this.dragState.y = e.clientY;
            this.camYaw -= dx * 0.0045;
            this.camPitch = Math.max(-1.45, Math.min(1.45, this.camPitch - dy * 0.0045));
        });
        this.canvasEl.addEventListener("pointerup", () => { this.dragState = null; });
        this.canvasEl.addEventListener("pointercancel", () => { this.dragState = null; });

        this.canvasEl.addEventListener("wheel", (e) => {
            e.preventDefault();
            const step = e.deltaY < 0 ? 0.45 : -0.45;
            const cy = Math.cos(this.camYaw), sy = Math.sin(this.camYaw);
            const cp = Math.cos(this.camPitch), sp = Math.sin(this.camPitch);
            this.camPos[0] += cp * cy * step;
            this.camPos[1] += cp * sy * step;
            this.camPos[2] += sp * step;
        }, { passive: false });

        window.addEventListener("keydown", (e) => {
            if (e.target.tagName === "INPUT") return;
            this.keysDown.add(e.code);
            if (e.code === "Space") e.preventDefault();
        });
        window.addEventListener("keyup", (e) => { this.keysDown.delete(e.code); });
    }
}
