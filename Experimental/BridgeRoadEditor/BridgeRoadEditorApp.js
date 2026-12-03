/*============================================================================================================================================
                                                BRIDGEROADEDITORAPP.JS
============================================================================================================================================*/
// Project-Zero Editor UI & Interactive 3D Spline Studio Controller for Roads, Merged Quad Junctions, & 6-Type Bridges.

import {
    clampScalar,
    vec3Add,
    vec3Sub,
    vec3Scale,
    vec3Normalize,
    vec3Cross,
    vec3Dot,
    interpolateSampleAtS,
    pointToSegmentDist2D,
} from "./SplineAlignmentMath.js";
import {
    BridgeTypeLabels,
    PierTypeLabels,
    CenterMarkingLabels,
    EdgeMarkingLabels,
    CrosswalkLabels,
    SpecialLaneLabels,
    ArrowModeLabels,
    JunctionMarkingLabels,
    buildCivilSceneGeometry,
} from "./CivilTopologyBuilder.js";
import { BridgeRoadGpuRenderer } from "./BridgeRoadGpuRenderer.js";
import { BridgeRoadPresetCatalog, createDefaultSpanSpec } from "./BridgeRoadPresets.js";

function escapeHtml(str)
{
    return String(str ?? "")
        .replace(/&/g, "&amp;")
        .replace(/</g, "&lt;")
        .replace(/>/g, "&gt;")
        .replace(/"/g, "&quot;");
}

function deepClone(obj)
{
    return JSON.parse(JSON.stringify(obj));
}

function sliderHtml(id, label, val, min, max, step, unit = "", decimals = 1)
{
    const pct = clampScalar(((val - min) / Math.max(1e-6, max - min)) * 100.0, 0.0, 100.0);
    return `
        <label class="pz-field">
            <span class="pz-field-head">
                <span>${escapeHtml(label)}</span>
                <span class="pz-field-val">${Number(val).toFixed(decimals)}${unit ? " " + unit : ""}</span>
            </span>
            <input type="range" data-bind="${id}" min="${min}" max="${max}" step="${step}" value="${val}" style="--fill:${pct.toFixed(1)}%" />
        </label>
    `;
}

export class BridgeRoadEditorApp
{
    constructor()
    {
        this.canvas = document.getElementById("BridgeViewportCanvas");
        this.gizmoOverlay = document.getElementById("GizmoOverlayLayer");
        this.outlinerRowsEl = document.getElementById("OutlinerTreeContainer");
        this.inspectorEl = document.getElementById("InspectorContainer");

        this.presetIdx = 0;
        this.scene = deepClone(BridgeRoadPresetCatalog[0]);
        this.selectedSpanId = this.scene.spans[0].id;
        this.selectedPointIdx = 1;
        this.inspectorPage = 0; // 0: Alignment, 1: Road, 2: Bridge, 3: Supports, 4: Markings

        this.toolMode = "select"; // "select" | "draw" | "drive"
        this.drawingPoints = [];
        this.driveS = 0.0;

        this.viewSettings = {
            renderMode: 0, // 0=Lit, 1=QuadWire, 2=UVCheck, 3=SeamAudit
            timeOfDay: "golden",
            showGizmos: true,
        };

        this.outlinerFilter = "all"; // "all" | "bridges" | "roads" | "junctions"
        this.outlinerSearch = "";

        this.camera = {
            target: [-10, 0, 4],
            yaw: -0.68,
            pitch: 0.46,
            distance: 145,
            fovDeg: 46,
        };

        this.dragState = null;
        this.latestBuild = null;
        this.lastTimeMs = performance.now();
        this.fpsAccum = 0;
        this.fpsFrames = 0;
        this.fpsText = "60 fps";

        this.renderer = new BridgeRoadGpuRenderer(this.canvas, (backend) => {
            const b = document.getElementById("ViewportBackendBadge");
            if (b) b.textContent = backend.toUpperCase();
        });
    }

    async start()
    {
        await this.renderer.initialize();
        this._resizeCanvas();
        window.addEventListener("resize", () => this._resizeCanvas());
        this._bindChromeEvents();
        this._bindViewportInteraction();
        this._rebuildSceneGeometry();
        this._renderOutliner();
        this._renderInspector();
        this._renderPresetDrawer();
        requestAnimationFrame((ms) => this._frameLoop(ms));
    }

    _resizeCanvas()
    {
        const wrap = this.canvas.parentElement;
        const dpr = Math.min(2.0, window.devicePixelRatio || 1.0);
        const w = Math.max(1, Math.floor(wrap.clientWidth * dpr));
        const h = Math.max(1, Math.floor(wrap.clientHeight * dpr));
        if (this.canvas.width !== w || this.canvas.height !== h)
        {
            this.canvas.width = w;
            this.canvas.height = h;
        }
    }

    _getSelectedSpan()
    {
        return this.scene.spans.find((s) => s.id === this.selectedSpanId) || this.scene.spans[0] || null;
    }

    _rebuildSceneGeometry()
    {
        this.latestBuild = buildCivilSceneGeometry(this.scene);
        this.renderer.uploadGeometry(this.latestBuild.gpu);
        this._uploadSplineGizmoLines();

        const audit = this.latestBuild.gpu.audit;
        const jCount = this.latestBuild.builtJunctions.length;
        const fCount = this.latestBuild.flyoverClearanceZones.length;

        const qEl = document.getElementById("FooterQuadsText");
        const tEl = document.getElementById("FooterTrisText");
        const jEl = document.getElementById("FooterJunctionsText");
        const vSub = document.getElementById("ViewportSubtitle");
        const oSum = document.getElementById("OutlinerSummaryLabel");
        const visCount = document.getElementById("StatVisibleCount");
        const juncCount = document.getElementById("StatJunctionCount");

        if (qEl) qEl.textContent = `${audit.quadCount.toLocaleString()}`;
        if (tEl) tEl.textContent = `${audit.triCount.toLocaleString()}`;
        if (jEl) jEl.textContent = `${jCount} M / ${fCount} F`;
        if (vSub) vSub.textContent = `${this.scene.name} · ${audit.quadCount.toLocaleString()} Quads · ${jCount} Merged Junctions`;
        if (oSum) oSum.textContent = `${this.scene.spans.length} Spans · ${jCount} Junctions`;
        if (visCount) visCount.textContent = `${this.scene.spans.filter((s) => s.visible).length}`;
        if (juncCount) juncCount.textContent = `${jCount}`;
    }

    _uploadSplineGizmoLines()
    {
        const lines = [];
        const pushLine = (a, b, c) => {
            lines.push(a[0], a[1], a[2], c[0], c[1], c[2]);
            lines.push(b[0], b[1], b[2], c[0], c[1], c[2]);
        };

        if (this.latestBuild)
        {
            for (const sampled of this.latestBuild.sampledSpans)
            {
                const isSel = sampled.spec.id === this.selectedSpanId;
                const col = isSel ? [0.22, 0.78, 0.98] : [0.45, 0.50, 0.58];
                const pts = sampled.alignment.samples;
                for (let i = 0; i < pts.length - 1; i++)
                {
                    const a = [pts[i].pos[0], pts[i].pos[1], pts[i].pos[2] + 0.14];
                    const b = [pts[i + 1].pos[0], pts[i + 1].pos[1], pts[i + 1].pos[2] + 0.14];
                    pushLine(a, b, col);
                }
                if (isSel)
                {
                    for (const cp of sampled.spec.points)
                    {
                        pushLine([cp.x, cp.y, 0.0], [cp.x, cp.y, cp.z], [0.95, 0.65, 0.18]);
                    }
                }
            }
        }

        if (this.toolMode === "draw" && this.drawingPoints.length >= 2)
        {
            for (let i = 0; i < this.drawingPoints.length - 1; i++)
            {
                const a = this.drawingPoints[i];
                const b = this.drawingPoints[i + 1];
                pushLine([a.x, a.y, a.z + 0.2], [b.x, b.y, b.z + 0.2], [0.25, 0.92, 0.58]);
            }
        }

        this.renderer.uploadGizmoLines(new Float32Array(lines));
    }

    //--------------------------------------------------------------------------------------------------------------------
    //                                       CAMERA & 3D RAY-PLANE INTERSECTION
    //--------------------------------------------------------------------------------------------------------------------

    _computeCameraVectors()
    {
        if (this.toolMode === "drive")
        {
            const spanIdx = this.scene.spans.findIndex((s) => s.id === this.selectedSpanId);
            const sampled = this.latestBuild?.sampledSpans[Math.max(0, spanIdx)];
            if (sampled && sampled.alignment.samples.length >= 2)
            {
                const totalL = sampled.alignment.totalLengthM;
                const s = this.driveS % Math.max(1.0, totalL);
                const smp = interpolateSampleAtS(sampled.alignment.samples, s);
                const ahead = interpolateSampleAtS(sampled.alignment.samples, Math.min(totalL, s + 14.0));
                const eye = vec3Add(smp.pos, vec3Add(vec3Scale(smp.right, 1.8), [0, 0, 1.95]));
                const target = vec3Add(ahead.pos, vec3Add(vec3Scale(ahead.right, 1.8), [0, 0, 1.4]));
                return { eye, target, up: [0, 0, 1], fovDeg: 58 };
            }
        }

        const { target, yaw, pitch, distance, fovDeg } = this.camera;
        const cp = Math.cos(pitch);
        const eye = [
            target[0] + distance * cp * Math.cos(yaw),
            target[1] + distance * cp * Math.sin(yaw),
            target[2] + distance * Math.sin(pitch),
        ];
        return { eye, target, up: [0, 0, 1], fovDeg };
    }

    _raycastPlaneZ(clientX, clientY, targetZ = 0.4)
    {
        const rect = this.canvas.getBoundingClientRect();
        const ndcX = ((clientX - rect.left) / Math.max(1, rect.width)) * 2.0 - 1.0;
        const ndcY = 1.0 - ((clientY - rect.top) / Math.max(1, rect.height)) * 2.0;

        const cam = this._computeCameraVectors();
        const fwd = vec3Normalize(vec3Sub(cam.target, cam.eye));
        const right = vec3Normalize(vec3Cross(fwd, cam.up));
        const up = vec3Cross(right, fwd);
        const aspect = rect.width / Math.max(1, rect.height);
        const tanHalf = Math.tan((cam.fovDeg * Math.PI / 180.0) * 0.5);

        const rayDir = vec3Normalize([
            fwd[0] + right[0] * ndcX * tanHalf * aspect + up[0] * ndcY * tanHalf,
            fwd[1] + right[1] * ndcX * tanHalf * aspect + up[1] * ndcY * tanHalf,
            fwd[2] + right[2] * ndcX * tanHalf * aspect + up[2] * ndcY * tanHalf,
        ]);

        if (Math.abs(rayDir[2]) < 1e-4) return null;
        const t = (targetZ - cam.eye[2]) / rayDir[2];
        if (t < 0 || t > 900) return null;
        return [
            cam.eye[0] + rayDir[0] * t,
            cam.eye[1] + rayDir[1] * t,
            targetZ,
        ];
    }

    _snapPointToNetwork(wx, wy, wz)
    {
        if (!this.latestBuild) return { x: wx, y: wy, z: wz, snapped: false };
        let bestD = 5.5;
        let best = null;
        for (const sampled of this.latestBuild.sampledSpans)
        {
            if (!sampled.spec.visible) continue;
            const pts = sampled.alignment.samples;
            for (let i = 0; i < pts.length - 1; i++)
            {
                const d = pointToSegmentDist2D(wx, wy, pts[i].pos[0], pts[i].pos[1], pts[i + 1].pos[0], pts[i + 1].pos[1]);
                if (d.dist < bestD)
                {
                    bestD = d.dist;
                    const zHit = pts[i].pos[2] + (pts[i + 1].pos[2] - pts[i].pos[2]) * d.t;
                    best = { x: d.x, y: d.y, z: zHit, snapped: true };
                }
            }
        }
        return best || { x: wx, y: wy, z: wz, snapped: false };
    }

    //--------------------------------------------------------------------------------------------------------------------
    //                                       VIEWPORT POINTER & KEYBOARD BINDINGS
    //--------------------------------------------------------------------------------------------------------------------

    _bindViewportInteraction()
    {
        this.canvas.addEventListener("contextmenu", (e) => e.preventDefault());

        this.canvas.addEventListener("pointerdown", (e) => {
            if (this.toolMode === "draw" && e.button === 0 && !e.altKey)
            {
                const hit = this._raycastPlaneZ(e.clientX, e.clientY, 0.4);
                if (hit)
                {
                    const snapped = this._snapPointToNetwork(hit[0], hit[1], hit[2]);
                    this.drawingPoints.push({ x: +snapped.x.toFixed(2), y: +snapped.y.toFixed(2), z: +snapped.z.toFixed(2), bankDeg: 0 });
                    this._uploadSplineGizmoLines();
                    this._updateHintPill();
                }
                return;
            }
            if (this.toolMode === "draw" && e.button === 2)
            {
                this._commitDrawnSpline();
                return;
            }

            const mode = (e.button === 1 || e.button === 2 || e.shiftKey) ? "pan" : "orbit";
            this.dragState = {
                kind: mode,
                startX: e.clientX,
                startY: e.clientY,
                yaw0: this.camera.yaw,
                pitch0: this.camera.pitch,
                target0: [...this.camera.target],
            };
            this.canvas.setPointerCapture(e.pointerId);
        });

        this.canvas.addEventListener("dblclick", () => {
            if (this.toolMode === "draw" && this.drawingPoints.length >= 2)
            {
                this._commitDrawnSpline();
            }
        });

        window.addEventListener("pointermove", (e) => {
            if (!this.dragState) return;
            const dx = e.clientX - this.dragState.startX;
            const dy = e.clientY - this.dragState.startY;

            if (this.dragState.kind === "orbit")
            {
                this.camera.yaw = this.dragState.yaw0 - dx * 0.0065;
                this.camera.pitch = clampScalar(this.dragState.pitch0 + dy * 0.0065, 0.08, 1.52);
            }
            else if (this.dragState.kind === "pan")
            {
                const scale = this.camera.distance * 0.0014;
                const sy = Math.sin(this.camera.yaw);
                const cy = Math.cos(this.camera.yaw);
                this.camera.target[0] = this.dragState.target0[0] + (-sy * dx - cy * dy) * scale;
                this.camera.target[1] = this.dragState.target0[1] + (cy * dx - sy * dy) * scale;
            }
            else if (this.dragState.kind === "point")
            {
                const span = this._getSelectedSpan();
                const cp = span?.points[this.dragState.pointIdx];
                if (!cp) return;
                if (e.shiftKey)
                {
                    cp.z = clampScalar(this.dragState.z0 - dy * 0.08, 0.0, 48.0);
                }
                else
                {
                    const hit = this._raycastPlaneZ(e.clientX, e.clientY, this.dragState.z0);
                    if (hit)
                    {
                        cp.x = +hit[0].toFixed(2);
                        cp.y = +hit[1].toFixed(2);
                    }
                }
                this._rebuildSceneGeometry();
                this._renderInspector();
            }
        });

        window.addEventListener("pointerup", () => {
            this.dragState = null;
        });

        this.canvas.addEventListener("wheel", (e) => {
            e.preventDefault();
            const factor = e.deltaY > 0 ? 1.1 : 0.91;
            this.camera.distance = clampScalar(this.camera.distance * factor, 18.0, 380.0);
        }, { passive: false });

        // Interactive dragging of projected 2D handle dots over the 3D scene
        this.gizmoOverlay.addEventListener("pointerdown", (e) => {
            const dot = e.target.closest("[data-cp-span]");
            if (!dot) return;
            e.stopPropagation();
            this.selectedSpanId = dot.dataset.cpSpan;
            this.selectedPointIdx = Number.parseInt(dot.dataset.cpIdx, 10);
            const span = this._getSelectedSpan();
            const cp = span?.points[this.selectedPointIdx];
            if (!cp) return;

            this.dragState = {
                kind: "point",
                pointIdx: this.selectedPointIdx,
                startX: e.clientX,
                startY: e.clientY,
                z0: cp.z,
            };
            this._renderOutliner();
            this._renderInspector();
            this._uploadSplineGizmoLines();
        });

        window.addEventListener("keydown", (e) => {
            if (e.target.tagName === "INPUT" || e.target.tagName === "SELECT") return;
            if (e.key === "Enter" && this.toolMode === "draw") { this._commitDrawnSpline(); }
            else if (e.key === "Escape" && this.toolMode === "draw") { this.drawingPoints = []; this._setToolMode("select"); }
            else if (e.key === "t" || e.key === "T") { this.camera.pitch = 1.49; this.camera.yaw = -Math.PI * 0.5; }
            else if (e.key === "f" || e.key === "F") { this.camera.target = [0, 0, 4]; this.camera.pitch = 0.46; this.camera.yaw = -0.68; this.camera.distance = 145; }
            else if (e.key === "g" || e.key === "G") { this.viewSettings.showGizmos = !this.viewSettings.showGizmos; this._syncToolbarActive(); }
        });
    }

    _commitDrawnSpline()
    {
        if (this.drawingPoints.length >= 2)
        {
            const newSpan = createDefaultSpanSpec(this.scene.spans.length + 1);
            newSpan.points = deepClone(this.drawingPoints);
            this.scene.spans.push(newSpan);
            this.selectedSpanId = newSpan.id;
            this.selectedPointIdx = 0;
            this._rebuildSceneGeometry();
            this._renderOutliner();
            this._renderInspector();
        }
        this.drawingPoints = [];
        this._setToolMode("select");
    }

    _setToolMode(mode)
    {
        this.toolMode = mode;
        this.canvas.classList.toggle("drawing-mode", mode === "draw");
        this._syncToolbarActive();
        this._updateHintPill();
    }

    _updateHintPill()
    {
        const el = document.getElementById("ViewportHintPill");
        if (!el) return;
        if (this.toolMode === "draw")
        {
            el.textContent = `Draw Spline (${this.drawingPoints.length} pts) · Click terrain to add points (auto-snaps to roads for T/Y junctions) · Right-click or Enter to finish`;
        }
        else if (this.toolMode === "drive")
        {
            el.textContent = "Drive Cam Active · Riding selected alignment · Click 'Select' to return to orbit";
        }
        else
        {
            el.textContent = "Drag background to Orbit · Right-drag to Pan · Wheel to Zoom · Drag orange/blue dots (Shift+Drag for Elevation Z)";
        }
    }

    //--------------------------------------------------------------------------------------------------------------------
    //                                          PROJECT-ZERO CHROME & TOOLBARS
    //--------------------------------------------------------------------------------------------------------------------

    _bindChromeEvents()
    {
        // Preset select
        const presetSel = document.getElementById("PresetSceneSelect");
        if (presetSel)
        {
            presetSel.innerHTML = BridgeRoadPresetCatalog.map((p, idx) => `<option value="${idx}">${escapeHtml(p.name)}</option>`).join("");
            presetSel.addEventListener("change", () => this._loadPreset(Number.parseInt(presetSel.value, 10)));
        }
        document.getElementById("PrevPresetBtn")?.addEventListener("click", () => {
            this._loadPreset((this.presetIdx - 1 + BridgeRoadPresetCatalog.length) % BridgeRoadPresetCatalog.length);
        });
        document.getElementById("NextPresetBtn")?.addEventListener("click", () => {
            this._loadPreset((this.presetIdx + 1) % BridgeRoadPresetCatalog.length);
        });

        // Tool mode buttons
        document.querySelectorAll("[data-tool-mode]").forEach((btn) => {
            btn.addEventListener("click", () => {
                if (btn.dataset.toolMode !== "draw") this.drawingPoints = [];
                this._setToolMode(btn.dataset.toolMode);
            });
        });

        // Shading / Topology mode buttons
        document.querySelectorAll("[data-render-mode]").forEach((btn) => {
            btn.addEventListener("click", () => {
                this.viewSettings.renderMode = Number.parseInt(btn.dataset.renderMode, 10);
                this._syncToolbarActive();
            });
        });

        // Quick camera & gizmo buttons
        document.getElementById("TopPlanBtn")?.addEventListener("click", () => {
            this.camera.pitch = 1.50;
            this.camera.yaw = -Math.PI * 0.5;
        });
        document.getElementById("IsoViewBtn")?.addEventListener("click", () => {
            this.camera.target = [0, 0, 4];
            this.camera.pitch = 0.46;
            this.camera.yaw = -0.68;
            this.camera.distance = 145;
        });
        document.getElementById("ToggleGizmosBtn")?.addEventListener("click", () => {
            this.viewSettings.showGizmos = !this.viewSettings.showGizmos;
            this._syncToolbarActive();
        });

        // Outliner actions
        document.getElementById("AddRoadBtn")?.addEventListener("click", () => {
            const sp = createDefaultSpanSpec(this.scene.spans.length + 1);
            sp.name = `Road Alignment ${this.scene.spans.length + 1}`;
            sp.points = [
                { x: -65, y: 28, z: 0.4, bankDeg: 0 },
                { x:   0, y: 28, z: 0.4, bankDeg: 0 },
                { x:  65, y: 28, z: 0.4, bankDeg: 0 },
            ];
            this.scene.spans.push(sp);
            this.selectedSpanId = sp.id;
            this.selectedPointIdx = 1;
            this._rebuildSceneGeometry();
            this._renderOutliner();
            this._renderInspector();
        });

        document.getElementById("AddBridgeBtn")?.addEventListener("click", () => {
            const sp = createDefaultSpanSpec(this.scene.spans.length + 1);
            sp.name = `Bridge Span ${this.scene.spans.length + 1}`;
            sp.bridgeType = "arch";
            sp.pierType = "v-strut";
            sp.barrierType = "jersey";
            sp.points = [
                { x: -90, y: -36, z: 1.5, bankDeg: 0 },
                { x:   0, y: -36, z: 11.0, bankDeg: 0 },
                { x:  90, y: -36, z: 1.5, bankDeg: 0 },
            ];
            this.scene.spans.push(sp);
            this.selectedSpanId = sp.id;
            this.selectedPointIdx = 1;
            this.inspectorPage = 2;
            this._rebuildSceneGeometry();
            this._renderOutliner();
            this._renderInspector();
        });

        document.getElementById("OutlinerSearchInput")?.addEventListener("input", (e) => {
            this.outlinerSearch = e.target.value.trim().toLowerCase();
            this._renderOutliner();
        });

        // Drawers (Top Project-Zero Notch + Bottom Export/Presets Notch)
        document.getElementById("TopNotchButton")?.addEventListener("click", () => {
            document.getElementById("ControlCenterDrawer").hidden = false;
        });
        document.getElementById("BottomPresetsNotchBtn")?.addEventListener("click", () => {
            document.getElementById("PresetExportDrawer").hidden = false;
        });
        document.querySelectorAll("[data-close-drawer]").forEach((btn) => {
            btn.addEventListener("click", () => {
                document.getElementById(btn.dataset.closeDrawer).hidden = true;
            });
        });

        // Control center drawer actions
        document.querySelectorAll("[data-tod]").forEach((btn) => {
            btn.addEventListener("click", () => {
                this.viewSettings.timeOfDay = btn.dataset.tod;
                document.querySelectorAll("[data-tod]").forEach((b) => b.classList.toggle("active", b === btn));
            });
        });
        document.getElementById("CcToggleTerrainBtn")?.addEventListener("click", (e) => {
            this.scene.terrainEnabled = !this.scene.terrainEnabled;
            e.currentTarget.classList.toggle("active", this.scene.terrainEnabled);
            this._rebuildSceneGeometry();
        });
        document.getElementById("CcToggleRiverBtn")?.addEventListener("click", (e) => {
            this.scene.riverEnabled = !this.scene.riverEnabled;
            e.currentTarget.classList.toggle("active", this.scene.riverEnabled);
            this._rebuildSceneGeometry();
        });
        document.getElementById("CcExportObjBtn")?.addEventListener("click", () => this._downloadObj());
        document.getElementById("CcExportJsonBtn")?.addEventListener("click", () => this._downloadJson());
        document.getElementById("DrawerExportObjBtn")?.addEventListener("click", () => this._downloadObj());
        document.getElementById("CcResetSceneBtn")?.addEventListener("click", () => this._loadPreset(this.presetIdx));

        this._syncToolbarActive();
        this._updateHintPill();
    }

    _syncToolbarActive()
    {
        document.querySelectorAll("[data-tool-mode]").forEach((b) => b.classList.toggle("active", b.dataset.toolMode === this.toolMode));
        document.querySelectorAll("[data-render-mode]").forEach((b) => b.classList.toggle("active", Number.parseInt(b.dataset.renderMode, 10) === this.viewSettings.renderMode));
        document.getElementById("ToggleGizmosBtn")?.setAttribute("aria-pressed", String(this.viewSettings.showGizmos));
    }

    _loadPreset(idx)
    {
        this.presetIdx = idx;
        this.scene = deepClone(BridgeRoadPresetCatalog[idx]);
        this.selectedSpanId = this.scene.spans[0]?.id || null;
        this.selectedPointIdx = 1;
        const sel = document.getElementById("PresetSceneSelect");
        if (sel) sel.value = String(idx);
        this._rebuildSceneGeometry();
        this._renderOutliner();
        this._renderInspector();
    }

    _downloadObj()
    {
        if (!this.latestBuild) return;
        const blob = new Blob([this.latestBuild.exportObj()], { type: "text/plain" });
        const url = URL.createObjectURL(blob);
        const a = document.createElement("a");
        a.href = url;
        a.download = `${this.scene.id}-quads.obj`;
        a.click();
        URL.revokeObjectURL(url);
    }

    _downloadJson()
    {
        const blob = new Blob([JSON.stringify(this.scene, null, 2)], { type: "application/json" });
        const url = URL.createObjectURL(blob);
        const a = document.createElement("a");
        a.href = url;
        a.download = `${this.scene.id}-scene.json`;
        a.click();
        URL.revokeObjectURL(url);
    }

    _renderPresetDrawer()
    {
        const grid = document.getElementById("PresetCardsGrid");
        if (!grid) return;
        grid.innerHTML = BridgeRoadPresetCatalog.map((p, idx) => {
            const bridgeSpans = p.spans.filter((s) => s.bridgeType && s.bridgeType !== "none").length;
            const roadSpans = p.spans.length - bridgeSpans;
            const tag = bridgeSpans > 0 && roadSpans > 0
                ? `${roadSpans} Road · ${bridgeSpans} Bridge`
                : bridgeSpans > 0
                    ? `${bridgeSpans} Bridge Span${bridgeSpans > 1 ? "s" : ""}`
                    : `${roadSpans} Road Span${roadSpans > 1 ? "s" : ""}`;
            return `
                <button type="button" class="pz-choice-btn" data-pick-preset="${idx}" style="flex-direction:column;align-items:flex-start;gap:4px;padding:11px 12px;">
                    <div style="display:flex;width:100%;justify-content:space-between;align-items:center;gap:8px;">
                        <strong style="color:#f8fafc;font-size:12.5px;">${escapeHtml(p.name)}</strong>
                        <span style="font-size:10px;color:#38bdf8;white-space:nowrap;">${tag}</span>
                    </div>
                    <span style="color:#94a3b8;font-size:11px;line-height:1.3;">${escapeHtml(p.subtitle)}</span>
                </button>
            `;
        }).join("");
        grid.addEventListener("click", (e) => {
            const btn = e.target.closest("[data-pick-preset]");
            if (!btn) return;
            this._loadPreset(Number.parseInt(btn.dataset.pickPreset, 10));
            document.getElementById("PresetExportDrawer").hidden = true;
        });
    }

    //--------------------------------------------------------------------------------------------------------------------
    //                                          OUTLINER HIERARCHY RENDERER
    //--------------------------------------------------------------------------------------------------------------------

    _renderOutliner()
    {
        const q = this.outlinerSearch;
        const rows = [];
        for (const span of this.scene.spans)
        {
            if (q && !span.name.toLowerCase().includes(q)) continue;
            const isSel = span.id === this.selectedSpanId;
            const isBridge = span.bridgeType && span.bridgeType !== "none";
            rows.push(`
                <div class="outliner-row ${isSel ? "selected" : ""}" data-select-span="${escapeHtml(span.id)}">
                    <span>${isBridge ? "🌉" : "🛣️"} ${escapeHtml(span.name)}</span>
                    <span class="outliner-tag ${isBridge ? "bridge" : ""}">${isBridge ? escapeHtml(span.bridgeType) : "road"}</span>
                </div>
            `);
            if (isSel)
            {
                span.points.forEach((pt, idx) => {
                    const ptSel = idx === this.selectedPointIdx;
                    rows.push(`
                        <div class="outliner-row sub ${ptSel ? "selected" : ""}" data-select-cp="${idx}">
                            <span>• Control Pt ${idx + 1} (${pt.x.toFixed(0)}, ${pt.y.toFixed(0)}, ${pt.z.toFixed(1)}m)</span>
                        </div>
                    `);
                });
            }
        }

        if (this.latestBuild?.builtJunctions.length)
        {
            for (const jn of this.latestBuild.builtJunctions)
            {
                rows.push(`
                    <div class="outliner-row" style="cursor:default;">
                        <span>❖ ${escapeHtml(jn.kind)}</span>
                        <span class="outliner-tag junc">${jn.armCount} arms</span>
                    </div>
                `);
            }
        }

        this.outlinerRowsEl.innerHTML = rows.join("");

        this.outlinerRowsEl.querySelectorAll("[data-select-span]").forEach((el) => {
            el.addEventListener("click", () => {
                this.selectedSpanId = el.dataset.selectSpan;
                this.selectedPointIdx = 0;
                this._renderOutliner();
                this._renderInspector();
                this._uploadSplineGizmoLines();
            });
        });

        this.outlinerRowsEl.querySelectorAll("[data-select-cp]").forEach((el) => {
            el.addEventListener("click", () => {
                this.selectedPointIdx = Number.parseInt(el.dataset.selectCp, 10);
                this._renderOutliner();
                this._renderInspector();
            });
        });
    }

    //--------------------------------------------------------------------------------------------------------------------
    //                                  PROJECT-ZERO MULTI-PAGE INSPECTOR
    //--------------------------------------------------------------------------------------------------------------------

    _renderInspector()
    {
        const span = this._getSelectedSpan();
        if (!span)
        {
            this.inspectorEl.innerHTML = `<div class="pz-card"><p>No spline span selected.</p></div>`;
            return;
        }

        const pages = ["Alignment", "Road", "Bridge", "Supports", "Markings"];
        const pageStrip = `
            <nav class="pz-page-strip">
                <button type="button" class="pz-step-btn" id="PagePrevBtn">‹</button>
                <div class="pz-page-rail">
                    ${pages.map((label, idx) => `
                        <button type="button" class="pz-page-pill ${idx === this.inspectorPage ? "active" : ""}" data-page-idx="${idx}">
                            <span class="pz-page-num">${idx + 1}</span>
                            <span>${label}</span>
                        </button>
                    `).join("")}
                </div>
                <button type="button" class="pz-step-btn" id="PageNextBtn">›</button>
                <span class="pz-page-counter">${this.inspectorPage + 1} / ${pages.length}</span>
            </nav>
        `;

        const sampled = this.latestBuild?.sampledSpans.find((s) => s.spec.id === span.id);
        const totalLen = sampled ? sampled.alignment.totalLengthM : 0.0;
        const cp = span.points[clampScalar(this.selectedPointIdx, 0, span.points.length - 1)];

        let bodyHtml = "";

        if (this.inspectorPage === 0)
        {
            bodyHtml = `
                <div class="pz-card">
                    <div class="pz-card-title">
                        <span>Spline Alignment</span>
                        <span class="pz-card-sub">${totalLen.toFixed(1)} m · ${span.points.length} pts</span>
                    </div>
                    <label class="pz-field">
                        <span class="pz-field-head"><span>Span Name</span></span>
                        <input type="text" id="SpanNameInput" value="${escapeHtml(span.name)}" />
                    </label>
                    ${sliderHtml("tension", "Catmull-Rom Alpha", span.tension, 0.05, 0.95, 0.05, "", 2)}
                    ${sliderHtml("sampleStepM", "Adaptive Subdivision", span.sampleStepM, 0.8, 5.5, 0.2, "m", 1)}
                    <div class="pz-grid-2" style="margin-top:8px;">
                        <button type="button" class="pz-choice-btn" id="InsertPtBtn">+ Insert Midpoint</button>
                        <button type="button" class="pz-choice-btn" id="DeletePtBtn">Delete Point</button>
                    </div>
                </div>

                <div class="pz-card">
                    <div class="pz-card-title">
                        <span>Control Point ${this.selectedPointIdx + 1}</span>
                        <span class="pz-card-sub">Drag in Viewport or Shift+Drag Z</span>
                    </div>
                    ${sliderHtml("cp.x", "East X", cp.x, -120, 120, 0.5, "m", 1)}
                    ${sliderHtml("cp.y", "North Y", cp.y, -120, 120, 0.5, "m", 1)}
                    ${sliderHtml("cp.z", "Elevation Z", cp.z, 0.0, 45.0, 0.2, "m", 1)}
                    ${sliderHtml("cp.bankDeg", "Superelevation Bank", cp.bankDeg || 0, -12, 12, 0.5, "deg", 1)}
                    <div class="pz-grid-2" style="margin-top:8px;">
                        <button type="button" class="pz-choice-btn" id="ArchElevateBtn">Sculpt +10m Arch</button>
                        <button type="button" class="pz-choice-btn" id="FlattenGroundBtn">Flatten to Ground</button>
                    </div>
                </div>

                <div class="pz-card">
                    <div class="pz-card-title"><span>Clean Quad Topology Audit</span></div>
                    <div class="pz-stat-grid">
                        <div class="pz-stat-tile"><small>Total Quads</small><b>${this.latestBuild?.gpu.audit.quadCount.toLocaleString() || 0}</b></div>
                        <div class="pz-stat-tile"><small>Merged Junctions</small><b>${this.latestBuild?.builtJunctions.length || 0} (Coons M×M)</b></div>
                        <div class="pz-stat-tile"><small>Bridge Spans</small><b>${this.latestBuild?.gpu.audit.bridgeQuads.toLocaleString() || 0} quads</b></div>
                        <div class="pz-stat-tile"><small>Flyover Clearances</small><b>${this.latestBuild?.flyoverClearanceZones.length || 0} verified</b></div>
                    </div>
                </div>
            `;
        }
        else if (this.inspectorPage === 1)
        {
            bodyHtml = `
                <div class="pz-card">
                    <div class="pz-card-title"><span>Roadway Cross-Section</span></div>
                    ${sliderHtml("roadWidthM", "Asphalt Width", span.roadWidthM, 5.5, 22.0, 0.2, "m", 1)}
                    ${sliderHtml("laneCount", "Lane Count", span.laneCount, 1, 6, 1, "lanes", 0)}
                    ${sliderHtml("sidewalkWidthM", "Sidewalk Width", span.sidewalkWidthM, 0.0, 3.5, 0.1, "m", 1)}
                    ${sliderHtml("curbHeightM", "Curb Height", span.curbHeightM, 0.05, 0.30, 0.01, "m", 2)}
                </div>

                <div class="pz-card">
                    <div class="pz-card-title"><span>Barriers, Median & Street Furniture</span></div>
                    <label class="pz-field">
                        <span class="pz-field-head"><span>Edge Parapet / Guardrail</span></span>
                        <select data-select="barrierType">
                            <option value="none" ${span.barrierType === "none" ? "selected" : ""}>None (Open Curb)</option>
                            <option value="jersey" ${span.barrierType === "jersey" ? "selected" : ""}>Concrete Jersey Parapet</option>
                            <option value="steel-rail" ${span.barrierType === "steel-rail" ? "selected" : ""}>Steel Guardrail Beam</option>
                        </select>
                    </label>
                    <label class="pz-field">
                        <span class="pz-field-head"><span>Center Median</span></span>
                        <select data-select="medianType">
                            <option value="none" ${span.medianType === "none" ? "selected" : ""}>Painted Centerline Only</option>
                            <option value="jersey" ${span.medianType === "jersey" ? "selected" : ""}>Raised Jersey Median Barrier</option>
                        </select>
                    </label>
                    <div class="pz-switch-row">
                        <span>Roadway Streetlights</span>
                        <button type="button" class="pz-toggle ${span.streetlights ? "on" : ""}" data-toggle="streetlights">${span.streetlights ? "ON" : "OFF"}</button>
                    </div>
                    <div class="pz-switch-row">
                        <span>Visible in Scene</span>
                        <button type="button" class="pz-toggle ${span.visible ? "on" : ""}" data-toggle="visible">${span.visible ? "ON" : "OFF"}</button>
                    </div>
                </div>
            `;
        }
        else if (this.inspectorPage === 2)
        {
            bodyHtml = `
                <div class="pz-card">
                    <div class="pz-card-title"><span>Civil Bridge Archetype</span></div>
                    <div style="display:flex;flex-direction:column;gap:6px;">
                        ${BridgeTypeLabels.map((b) => `
                            <button type="button" class="pz-choice-btn ${span.bridgeType === b.id ? "active" : ""}" data-set-bridge="${b.id}">
                                ${escapeHtml(b.label)}
                            </button>
                        `).join("")}
                    </div>
                </div>

                <div class="pz-card">
                    <div class="pz-card-title"><span>Superstructure Geometry</span></div>
                    ${sliderHtml("deckDepthM", "Girder / Box Depth", span.deckDepthM, 0.5, 3.6, 0.05, "m", 2)}
                    ${sliderHtml("towerHeightM", "Pylon / Arch / Truss Height", span.towerHeightM, 10, 55, 1, "m", 0)}
                    ${sliderHtml("bayCount", "Cable / Arch / Truss Bays", span.bayCount, 4, 16, 1, "bays", 0)}
                    ${span.bridgeType === "cable-stayed" ? `
                        <label class="pz-field" style="margin-top:8px;">
                            <span class="pz-field-head"><span>Stay Cable Pattern</span></span>
                            <select data-select="cableLayout">
                                <option value="fan" ${span.cableLayout === "fan" ? "selected" : ""}>Fan (Converging Pylon Saddle)</option>
                                <option value="harp" ${span.cableLayout === "harp" ? "selected" : ""}>Harp (Parallel Stays)</option>
                            </select>
                        </label>
                    ` : ""}
                    ${span.bridgeType === "arch" ? `
                        <label class="pz-field" style="margin-top:8px;">
                            <span class="pz-field-head"><span>Arch Configuration</span></span>
                            <select data-select="archPlacement">
                                <option value="tied" ${span.archPlacement === "tied" ? "selected" : ""}>Tied-Arch (Overhead Bowstring)</option>
                                <option value="deck" ${span.archPlacement === "deck" ? "selected" : ""}>Deck Arch (Under-Deck Spandrel)</option>
                            </select>
                        </label>
                    ` : ""}
                    ${span.bridgeType === "truss" ? `
                        <label class="pz-field" style="margin-top:8px;">
                            <span class="pz-field-head"><span>Truss Web Pattern</span></span>
                            <select data-select="trussPattern">
                                <option value="warren" ${span.trussPattern === "warren" ? "selected" : ""}>Warren (Alternating Diagonals)</option>
                                <option value="pratt" ${span.trussPattern === "pratt" ? "selected" : ""}>Pratt (Symmetric Tension)</option>
                            </select>
                        </label>
                    ` : ""}
                </div>
            `;
        }
        else if (this.inspectorPage === 3)
        {
            bodyHtml = `
                <div class="pz-card">
                    <div class="pz-card-title"><span>Column & Pier Support Family</span></div>
                    <div style="display:flex;flex-direction:column;gap:6px;">
                        ${PierTypeLabels.map((p) => `
                            <button type="button" class="pz-choice-btn ${span.pierType === p.id ? "active" : ""}" data-set-pier="${p.id}">
                                ${escapeHtml(p.label)}
                            </button>
                        `).join("")}
                    </div>
                </div>

                <div class="pz-card">
                    <div class="pz-card-title"><span>Support Stationing & Clearance</span></div>
                    ${sliderHtml("pierSpacingM", "Pier Span Spacing", span.pierSpacingM, 18, 85, 1, "m", 0)}
                    <p style="font-size:11px;color:#94a3b8;line-height:1.45;margin-top:8px;">
                        Flyover Clearance Guard is active: any pier falling within a lower intersecting roadway envelope automatically upgrades to a wide straddling Portal Frame Bent.
                    </p>
                </div>
            `;
        }
        else if (this.inspectorPage === 4)
        {
            const activeArrow = span.arrowMode || (span.turnArrows ? "two-way-lanes" : "none");
            const activeJunc = span.junctionMarking || "guide-ring";
            const periodicOn = span.periodicArrows ?? true;
            bodyHtml = `
                <div class="pz-card">
                    <div class="pz-card-title"><span>Quick Marking Kits</span></div>
                    <div class="pz-grid-2">
                        <button type="button" class="pz-choice-btn" data-mark-kit="urban-transit">Bus &amp; Ladder City</button>
                        <button type="button" class="pz-choice-btn" data-mark-kit="highway-hov">Highway HOV + Rumble</button>
                        <button type="button" class="pz-choice-btn" data-mark-kit="bike-parkway">Bike + Parking Bays</button>
                        <button type="button" class="pz-choice-btn" data-mark-kit="alpine-pass">Alpine Passing + Bars</button>
                    </div>
                </div>

                <div class="pz-card">
                    <div class="pz-card-title"><span>Inlaid Shader Markings (Zero Overlaps)</span></div>
                    <label class="pz-field">
                        <span class="pz-field-head"><span>Centerline Striping</span></span>
                        <select data-select="centerMarking">
                            ${CenterMarkingLabels.map((c) => `<option value="${c.id}" ${span.centerMarking === c.id ? "selected" : ""}>${escapeHtml(c.label)}</option>`).join("")}
                        </select>
                    </label>
                    <label class="pz-field">
                        <span class="pz-field-head"><span>Shoulder &amp; Edge Markings</span></span>
                        <select data-select="edgeMarking">
                            ${EdgeMarkingLabels.map((e) => `<option value="${e.id}" ${span.edgeMarking === e.id ? "selected" : ""}>${escapeHtml(e.label)}</option>`).join("")}
                        </select>
                    </label>
                    <label class="pz-field">
                        <span class="pz-field-head"><span>Junction Approach Crosswalk</span></span>
                        <select data-select="crosswalkType">
                            ${CrosswalkLabels.map((c) => `<option value="${c.id}" ${span.crosswalkType === c.id ? "selected" : ""}>${escapeHtml(c.label)}</option>`).join("")}
                        </select>
                    </label>
                    <label class="pz-field">
                        <span class="pz-field-head"><span>Dedicated Corridor Lane</span></span>
                        <select data-select="specialLane">
                            ${SpecialLaneLabels.map((s) => `<option value="${s.id}" ${span.specialLane === s.id ? "selected" : ""}>${escapeHtml(s.label)}</option>`).join("")}
                        </select>
                    </label>
                    <label class="pz-field">
                        <span class="pz-field-head"><span>Directional Lane Arrows</span></span>
                        <select data-select="arrowMode">
                            ${ArrowModeLabels.map((a) => `<option value="${a.id}" ${activeArrow === a.id ? "selected" : ""}>${escapeHtml(a.label)}</option>`).join("")}
                        </select>
                    </label>
                    <label class="pz-field">
                        <span class="pz-field-head"><span>Merged Junction Interior</span></span>
                        <select data-select="junctionMarking">
                            ${JunctionMarkingLabels.map((j) => `<option value="${j.id}" ${activeJunc === j.id ? "selected" : ""}>${escapeHtml(j.label)}</option>`).join("")}
                        </select>
                    </label>
                    <div class="pz-switch-row">
                        <span>Periodic Corridor Arrows</span>
                        <button type="button" class="pz-toggle ${periodicOn ? "on" : ""}" data-toggle="periodicArrows">${periodicOn ? "ON" : "OFF"}</button>
                    </div>
                </div>
            `;
        }

        this.inspectorEl.innerHTML = pageStrip + `<div style="padding:12px;">${bodyHtml}</div>`;
        this._bindInspectorInputs(span);
    }

    _bindInspectorInputs(span)
    {
        this.inspectorEl.querySelectorAll("[data-page-idx]").forEach((b) => {
            b.addEventListener("click", () => {
                this.inspectorPage = Number.parseInt(b.dataset.pageIdx, 10);
                this._renderInspector();
            });
        });
        document.getElementById("PagePrevBtn")?.addEventListener("click", () => {
            this.inspectorPage = (this.inspectorPage + 4) % 5;
            this._renderInspector();
        });
        document.getElementById("PageNextBtn")?.addEventListener("click", () => {
            this.inspectorPage = (this.inspectorPage + 1) % 5;
            this._renderInspector();
        });

        document.getElementById("SpanNameInput")?.addEventListener("change", (e) => {
            span.name = e.target.value.trim() || span.name;
            this._renderOutliner();
        });

        this.inspectorEl.querySelectorAll("input[type='range']").forEach((inp) => {
            inp.addEventListener("input", () => {
                const v = Number.parseFloat(inp.value);
                const min = Number.parseFloat(inp.min);
                const max = Number.parseFloat(inp.max);
                inp.style.setProperty("--fill", `${clampScalar(((v - min) / (max - min)) * 100.0, 0, 100).toFixed(1)}%`);
                const valBadge = inp.closest(".pz-field")?.querySelector(".pz-field-val");
                const key = inp.dataset.bind;
                if (key.startsWith("cp."))
                {
                    const prop = key.slice(3);
                    const cp = span.points[this.selectedPointIdx];
                    if (cp) cp[prop] = v;
                    if (valBadge) valBadge.textContent = `${v.toFixed(1)} ${prop === "bankDeg" ? "deg" : "m"}`;
                }
                else
                {
                    span[key] = v;
                    if (valBadge) valBadge.textContent = `${v.toFixed(key === "laneCount" || key === "bayCount" || key === "towerHeightM" || key === "pierSpacingM" ? 0 : 2)}`;
                }
                this._rebuildSceneGeometry();
                this._renderOutliner();
            });
        });

        this.inspectorEl.querySelectorAll("[data-select]").forEach((sel) => {
            sel.addEventListener("change", () => {
                span[sel.dataset.select] = sel.value;
                this._rebuildSceneGeometry();
            });
        });

        this.inspectorEl.querySelectorAll("[data-toggle]").forEach((btn) => {
            btn.addEventListener("click", () => {
                const k = btn.dataset.toggle;
                const cur = k === "periodicArrows" ? (span[k] ?? true) : Boolean(span[k]);
                span[k] = !cur;
                this._rebuildSceneGeometry();
                this._renderOutliner();
                this._renderInspector();
            });
        });

        this.inspectorEl.querySelectorAll("[data-mark-kit]").forEach((btn) => {
            btn.addEventListener("click", () => {
                const kit = btn.dataset.markKit;
                if (kit === "urban-transit")
                {
                    span.centerMarking = "two-way-left-turn";
                    span.edgeMarking = "solid-white";
                    span.crosswalkType = "ladder";
                    span.specialLane = "bus-red";
                    span.arrowMode = "two-way-lanes";
                    span.periodicArrows = true;
                    span.junctionMarking = "box-yellow";
                }
                else if (kit === "highway-hov")
                {
                    span.centerMarking = "double-yellow";
                    span.edgeMarking = "rumble-white";
                    span.crosswalkType = "none";
                    span.specialLane = "hov-diamond";
                    span.arrowMode = "two-way-lanes";
                    span.periodicArrows = true;
                    span.junctionMarking = "clean";
                }
                else if (kit === "bike-parkway")
                {
                    span.centerMarking = "diagonal-hatch";
                    span.edgeMarking = "parking-ticks";
                    span.crosswalkType = "ped-zigzag";
                    span.specialLane = "bike-green";
                    span.arrowMode = "straight-right";
                    span.periodicArrows = true;
                    span.junctionMarking = "guide-ring";
                }
                else if (kit === "alpine-pass")
                {
                    span.centerMarking = "passing-left";
                    span.edgeMarking = "rumble-white";
                    span.crosswalkType = "none";
                    span.specialLane = "optical-bars";
                    span.arrowMode = "two-way-lanes";
                    span.periodicArrows = true;
                    span.junctionMarking = "clean";
                }
                this._rebuildSceneGeometry();
                this._renderInspector();
            });
        });

        this.inspectorEl.querySelectorAll("[data-set-bridge]").forEach((btn) => {
            btn.addEventListener("click", () => {
                span.bridgeType = btn.dataset.setBridge;
                if (span.bridgeType !== "none" && span.barrierType === "none") span.barrierType = "jersey";
                this._rebuildSceneGeometry();
                this._renderOutliner();
                this._renderInspector();
            });
        });

        this.inspectorEl.querySelectorAll("[data-set-pier]").forEach((btn) => {
            btn.addEventListener("click", () => {
                span.pierType = btn.dataset.setPier;
                this._rebuildSceneGeometry();
                this._renderInspector();
            });
        });

        document.getElementById("InsertPtBtn")?.addEventListener("click", () => {
            const idx = clampScalar(this.selectedPointIdx, 0, span.points.length - 2);
            const a = span.points[idx];
            const b = span.points[idx + 1];
            if (!a || !b) return;
            span.points.splice(idx + 1, 0, {
                x: +((a.x + b.x) * 0.5).toFixed(2),
                y: +((a.y + b.y) * 0.5).toFixed(2),
                z: +((a.z + b.z) * 0.5).toFixed(2),
                bankDeg: 0,
            });
            this.selectedPointIdx = idx + 1;
            this._rebuildSceneGeometry();
            this._renderOutliner();
            this._renderInspector();
        });

        document.getElementById("DeletePtBtn")?.addEventListener("click", () => {
            if (span.points.length <= 2) return;
            span.points.splice(this.selectedPointIdx, 1);
            this.selectedPointIdx = clampScalar(this.selectedPointIdx, 0, span.points.length - 1);
            this._rebuildSceneGeometry();
            this._renderOutliner();
            this._renderInspector();
        });

        document.getElementById("ArchElevateBtn")?.addEventListener("click", () => {
            const n = span.points.length;
            span.points.forEach((p, idx) => {
                const u = n > 1 ? idx / (n - 1) : 0.5;
                p.z = +(1.5 + 11.5 * Math.sin(u * Math.PI)).toFixed(2);
            });
            if (span.bridgeType === "none") span.bridgeType = "box-girder";
            this._rebuildSceneGeometry();
            this._renderOutliner();
            this._renderInspector();
        });

        document.getElementById("FlattenGroundBtn")?.addEventListener("click", () => {
            span.points.forEach((p) => { p.z = 0.4; p.bankDeg = 0; });
            span.bridgeType = "none";
            span.barrierType = "none";
            this._rebuildSceneGeometry();
            this._renderOutliner();
            this._renderInspector();
        });
    }

    //--------------------------------------------------------------------------------------------------------------------
    //                                      PROJECTED 2D GIZMO HANDLE SYNC & FRAME LOOP
    //--------------------------------------------------------------------------------------------------------------------

    _syncGizmoOverlay()
    {
        if (!this.viewSettings.showGizmos || this.toolMode === "drive")
        {
            this.gizmoOverlay.innerHTML = "";
            return;
        }

        const w = this.gizmoOverlay.clientWidth;
        const h = this.gizmoOverlay.clientHeight;
        const nodes = [];

        for (const span of this.scene.spans)
        {
            if (!span.visible) continue;
            const isSelSpan = span.id === this.selectedSpanId;
            span.points.forEach((cp, idx) => {
                const pr = this.renderer.projectToScreen([cp.x, cp.y, cp.z + 0.25]);
                if (!pr) return;
                const px = pr.nx * w;
                const py = pr.ny * h;
                if (px < -20 || px > w + 20 || py < -20 || py > h + 20) return;
                const cls = isSelSpan
                    ? (idx === this.selectedPointIdx ? "spline-handle-dot selected" : "spline-handle-dot")
                    : "spline-handle-dot inactive";
                nodes.push(`<div class="${cls}" data-cp-span="${escapeHtml(span.id)}" data-cp-idx="${idx}" style="left:${px.toFixed(1)}px;top:${py.toFixed(1)}px" title="${escapeHtml(span.name)} Pt ${idx + 1} (${cp.x.toFixed(1)}, ${cp.y.toFixed(1)}, ${cp.z.toFixed(1)}m)"></div>`);
            });
        }

        if (this.latestBuild)
        {
            for (const jn of this.latestBuild.builtJunctions)
            {
                const pr = this.renderer.projectToScreen([jn.center[0], jn.center[1], jn.center[2] + 0.2]);
                if (!pr) continue;
                nodes.push(`<div class="junction-marker-ring" style="left:${(pr.nx * w).toFixed(1)}px;top:${(pr.ny * h).toFixed(1)}px" title="${escapeHtml(jn.kind)}"></div>`);
            }
        }

        this.gizmoOverlay.innerHTML = nodes.join("");
    }

    _frameLoop(nowMs)
    {
        const dt = Math.min(0.05, Math.max(0.001, (nowMs - this.lastTimeMs) * 0.001));
        this.lastTimeMs = nowMs;

        if (this.toolMode === "drive")
        {
            this.driveS += dt * 18.0;
        }

        const cam = this._computeCameraVectors();
        this.renderer.renderFrame(dt, cam, this.viewSettings);
        this._syncGizmoOverlay();

        this.fpsAccum += dt;
        this.fpsFrames++;
        if (this.fpsAccum >= 0.5)
        {
            const fps = Math.round(this.fpsFrames / this.fpsAccum);
            const fEl = document.getElementById("FooterFpsText");
            if (fEl) fEl.textContent = `${fps} fps`;
            this.fpsAccum = 0;
            this.fpsFrames = 0;
        }

        requestAnimationFrame((ms) => this._frameLoop(ms));
    }
}
