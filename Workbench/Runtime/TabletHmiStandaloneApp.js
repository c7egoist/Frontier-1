/*============================================================================================================================================
                                                TABLETHMISTANDALONEAPP.JS
============================================================================================================================================*/
// 🧩 Dedicated 2x-HiDPI WebGL2 runner for Surface 3: Android-Automotive Center-Console Tablet HMI & Playable App Suite

import { InstrumentPrimitiveVertexGlsl, InstrumentPrimitiveFragmentGlsl } from "../Shaders/InstrumentPrimitiveShaders.js";
import { CockpitFontPresets, InstrumentPrimitiveBuffer, ProceduralTypefaceSheet } from "./ProceduralTypefaceBuilder.js";
import { CenterConsoleHmiEncoder, HmiCommand, HmiPageId } from "../Units/CenterConsoleHmiEncoder.js";
import { VehicleDynamicsSimulator } from "./VehicleDynamicsSimulator.js";
import { VehicleStudioShowcase } from "./VehicleStudioShowcase.js";

function compileShader(gl, stage, src)
{
    const s = gl.createShader(stage);
    gl.shaderSource(s, src);
    gl.compileShader(s);
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS))
        throw new Error(gl.getShaderInfoLog(s) || "Shader compile error");
    return s;
}

function createProgram(gl, vsSrc, fsSrc)
{
    const p = gl.createProgram();
    gl.attachShader(p, compileShader(gl, gl.VERTEX_SHADER, vsSrc));
    gl.attachShader(p, compileShader(gl, gl.FRAGMENT_SHADER, fsSrc));
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS))
        throw new Error(gl.getProgramInfoLog(p) || "Program link error");
    return p;
}

class TabletHmiStandaloneApp
{
    constructor()
    {
        this.canvas = document.getElementById("TabletHmiCanvas");
        this.gl = this.canvas.getContext("webgl2", { antialias: true, alpha: false, powerPreference: "high-performance" });
        if (!this.gl) throw new Error("WebGL2 context required.");

        this.typeface      = new ProceduralTypefaceSheet();
        this.hmiEncoder    = new CenterConsoleHmiEncoder();
        this.hmiBuffer     = new InstrumentPrimitiveBuffer(8192);
        this.hmiBuffer.configureSurface(1280, 720);
        this.simulator     = new VehicleDynamicsSimulator();
        this.vehicleStudio = new VehicleStudioShowcase(this.gl, 1280, 720);
        this.orbitDrag     = null;
        this.gestureDrag   = null;
        this.paintDrag     = null;

        this.uploadedFontRev    = -1;
        this.customFontRegistry = [];
        this.lastTimeMs         = performance.now();
        this.fpsAccum           = 0;
        this.frameCount         = 0;

        this.config = {
            clusterTheme: 4,
            activePage: HmiPageId.AppLauncherHome,
            driveProfile: 1,
            cameraSource: 2,
            widgetLayout: 2,
            driverCabinCelsius: 20.5,
            passengerCabinCelsius: 21.5,
            blowerFanLevel: 4,
            driverSeatHeatLevel: 2,
            passengerSeatHeatLevel: 1,
            windshieldHudEnabled: true,
            stabilityControlEnabled: true,
            tractionControlEnabled: true,
            activeAeroEnabled: true,
            mediaPlaying: true,
            mediaTrackIndex: 0,
            cabinBalanceX: 0.0,
            cabinFadeY: -0.08,
            navigationZoom: 1.0,
            hoveredCommand: HmiCommand.None,
        };
        CenterConsoleHmiEncoder.ensureAppConfigDefaults(this.config);

        const params = new URLSearchParams(window.location.search);
        if (params.has("app"))
        {
            const rawApp = params.get("app");
            this.config.osLifecycleMode = "active";
            if (rawApp && rawApp.toLowerCase() === "messenger")
            {
                this.config.activePage = HmiPageId.MessagingChatApp;
            }
            else
            {
                const appNum = Number(rawApp);
                if (!Number.isNaN(appNum) && appNum >= 0 && appNum <= 16)
                    this.config.activePage = appNum;
            }
        }
        if (params.get("drawer") === "1")
        {
            this.config.osLifecycleMode     = "active";
            this.config.launcherAllAppsOpen = true;
            this.config.homePageIndex       = 1;
        }
        if (params.has("sub"))
        {
            this.config.osLifecycleMode   = "active";
            this.config.customizerSection = Number(params.get("sub")) || 0;
        }
        if (params.has("game"))
        {
            this.config.osLifecycleMode    = "active";
            this.config.arcadeSelectedGame = Math.max(0, Math.min(2, Number(params.get("game")) || 0));
        }
        if (params.get("bounce") === "1")
        {
            this.config.suspensionBounceDemoActive = true;
        }
        if (params.get("boot") === "0")
        {
            this.config.osLifecycleMode = "active";
        }
        if (params.has("os"))
        {
            const mode = params.get("os");
            if (mode === "boot" || mode === "lock" || mode === "active" || mode === "screensaver")
                this.config.osLifecycleMode = mode;
        }
    }

    async initialize()
    {
        const gl = this.gl;
        this.prog = createProgram(gl, InstrumentPrimitiveVertexGlsl, InstrumentPrimitiveFragmentGlsl);

        this.typefaceTex = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, this.typefaceTex);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
        this.syncFontTexture();

        this.waveformTex = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, this.waveformTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, 64, 4, 0, gl.RGBA, gl.UNSIGNED_BYTE, this.hmiEncoder.waveformRgba8);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);

        // Synthetic dark road placeholder texture for Camera page
        const camPixels = new Uint8Array(64 * 64 * 4);
        for (let y = 0; y < 64; y++)
        {
            for (let x = 0; x < 64; x++)
            {
                const idx = (y * 64 + x) * 4;
                const road = Math.abs(x - 32) < (8 + y * 0.34);
                camPixels[idx + 0] = road ? 26 : 12;
                camPixels[idx + 1] = road ? 34 : 22;
                camPixels[idx + 2] = road ? 48 : 36;
                camPixels[idx + 3] = 255;
            }
        }
        this.auxCamTex = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, this.auxCamTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, 64, 64, 0, gl.RGBA, gl.UNSIGNED_BYTE, camPixels);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);

        this.vao = gl.createVertexArray();
        this.vbo = gl.createBuffer();
        gl.bindVertexArray(this.vao);
        gl.bindBuffer(gl.ARRAY_BUFFER, this.vbo);
        gl.bufferData(gl.ARRAY_BUFFER, 8192 * 96, gl.DYNAMIC_DRAW);
        for (let loc = 0; loc < 6; loc++)
        {
            gl.enableVertexAttribArray(loc);
            gl.vertexAttribPointer(loc, 4, gl.FLOAT, false, 96, loc * 16);
            gl.vertexAttribDivisor(loc, 1);
        }
        gl.bindVertexArray(null);

        await Promise.all([
            this.typeface.activatePreset("dm-sans-regular"),
            this.vehicleStudio.initialize(),
        ]);
        this.syncFontTexture();
        this.syncFontDropdown();
        this.bindEvents();
        this.resize();
        window.addEventListener("resize", () => this.resize());

        requestAnimationFrame(ts => this.tick(ts));
    }

    syncFontTexture()
    {
        if (this.uploadedFontRev === this.typeface.textureRevision) return;
        const gl = this.gl;
        gl.bindTexture(gl.TEXTURE_2D, this.typefaceTex);
        gl.texImage2D(
            gl.TEXTURE_2D, 0, gl.RGBA8,
            this.typeface.activeWidthPx, this.typeface.activeHeightPx,
            0, gl.RGBA, gl.UNSIGNED_BYTE, this.typeface.rgba8Texels);
        this.uploadedFontRev = this.typeface.textureRevision;
    }

    syncFontDropdown()
    {
        const sel = document.getElementById("TabletFontSelect");
        if (!sel) return;
        const activeId = this.typeface.activeFontId;
        const presets  = CockpitFontPresets.map(f => `<option value="${f.id}" ${f.id === activeId ? "selected" : ""}>${f.label}</option>`).join("");
        const customs  = this.customFontRegistry.map(f => `<option value="${f.id}" ${f.id === activeId ? "selected" : ""}>File · ${f.label}</option>`).join("");
        sel.innerHTML  = customs ? `${presets}<optgroup label="Custom Fonts">${customs}</optgroup>` : presets;
    }

    syncPillButtons()
    {
        document.querySelectorAll("[data-app]").forEach(btn => {
            const appId  = Number(btn.dataset.app);
            const sub    = btn.dataset.sub !== undefined ? Number(btn.dataset.sub) : null;
            const drawer = btn.dataset.drawer !== undefined ? (btn.dataset.drawer === "1") : null;
            const match  = (this.config.activePage === appId)
                && (sub === null || this.config.customizerSection === sub)
                && (drawer === null || Boolean(this.config.launcherAllAppsOpen) === drawer);
            btn.classList.toggle("active", match);
        });
    }

    resize()
    {
        const rect = this.canvas.getBoundingClientRect();
        const dpr  = Math.min(window.devicePixelRatio || 1, 2);
        const w    = Math.max(1280, Math.round(rect.width * dpr));
        const h    = Math.max(720, Math.round(rect.height * dpr));
        if (this.canvas.width !== w || this.canvas.height !== h)
        {
            this.canvas.width  = w;
            this.canvas.height = h;
        }
    }

    bindEvents()
    {
        const uvFromEvent = e => {
            const r = this.canvas.getBoundingClientRect();
            return {
                u: (e.clientX - r.left) / Math.max(1, r.width),
                v: (e.clientY - r.top) / Math.max(1, r.height),
            };
        };

        const isInsideStudioStage = (u, v) => {
            const px = u * 1280.0, py = v * 720.0;
            if (this.config.osLifecycleMode !== "active" || this.config.controlCentreOpen)
                return false;
            if (this.config.activePage === HmiPageId.AppLauncherHome)
            {
                const hp = this.config.launcherAllAppsOpen ? 1 : (this.config.homePageIndex ?? 0);
                if (hp === 0) return py > 34.0 && py < 538.0;
                if (hp === 2) return px > 304.0 && px < 976.0 && py > 40.0 && py < 610.0;
            }
            if (this.config.activePage === HmiPageId.VehicleCustomizerApp)
                return px > 274.0 && px < 1266.0 && py > 40.0 && py < 496.0;
            if (this.config.activePage === HmiPageId.CabinClimate)
                return px > 224.0 && px < 1056.0 && py > 44.0 && py < 584.0;
            if (this.config.activePage === HmiPageId.VehicleSensorsApp)
                return px > 312.0 && px < 1266.0 && py > 44.0 && py < 584.0;
            if (this.config.activePage === HmiPageId.TyreDiagnosticsApp)
                return px > 260.0 && px < 1020.0 && py > 54.0 && py < 584.0;
            if (this.config.activePage === HmiPageId.CameraTelemetry)
                return px > 240.0 && px < 1040.0 && py > 90.0 && py < 580.0;
            if (this.config.activePage === HmiPageId.VehicleDynamics)
                return px > 250.0 && px < 1030.0 && py > 100.0 && py < 520.0;
            return false;
        };

        const isInsidePaintViewport = (px, py) => {
            return (this.config.activePage === HmiPageId.VehicleCustomizerApp &&
                    this.config.customizerSection === 3 &&
                    px >= 274.0 && px <= 1266.0 && py >= 40.0 && py <= 496.0);
        };

        this.canvas.addEventListener("pointermove", e => {
            this.config.osIdleSeconds = 0.0;
            const { u, v } = uvFromEvent(e);
            const px = u * 1280.0, py = v * 720.0;

            // 1. Drag-and-Drop Paint Swatch Orb tracking
            if (this.paintDrag && (e.buttons & 1) !== 0)
            {
                const dist = Math.hypot(px - this.paintDrag.startPx, py - this.paintDrag.startPy);
                if (dist > 10.0) this.paintDrag.moved = true;
                this.config.paintDragActive      = this.paintDrag.moved;
                this.config.paintDragPresetIndex = this.paintDrag.presetIndex;
                this.config.paintDragPx          = px;
                this.config.paintDragPy          = py;
                this.config.paintDragOverCar     = isInsidePaintViewport(px, py);
                return;
            }

            // 2. Android Sliding Gestures (Lock Swipe-Up, Shade Pull-Down, Edge Back, Home Horizontal)
            if (this.gestureDrag && (e.buttons & 1) !== 0)
            {
                const dx = px - this.gestureDrag.startPx;
                const dy = py - this.gestureDrag.startPy;
                if (Math.hypot(dx, dy) > 10.0) this.gestureDrag.moved = true;

                if (this.gestureDrag.kind === "lock-up")
                {
                    this.config.lockSwipeProgress01 = Math.max(0.0, Math.min(1.0, -dy / 280.0));
                }
                else if (this.gestureDrag.kind === "shade-down")
                {
                    this.config.controlCentreSlide01 = Math.max(0.0, Math.min(1.0, dy / 260.0));
                }
                else if (this.gestureDrag.kind === "shade-up")
                {
                    this.config.controlCentreSlide01 = Math.max(0.0, Math.min(1.0, 1.0 + dy / 240.0));
                }
                else if (this.gestureDrag.kind === "edge-back")
                {
                    const inward = this.gestureDrag.side === 0 ? dx : -dx;
                    this.config.edgeBackGestureSide       = this.gestureDrag.side;
                    this.config.edgeBackGestureProgress01 = Math.max(0.0, Math.min(1.0, inward / 90.0));
                }
                return;
            }

            // 3. 3D ControlVehicle Turntable Orbit Drag
            if (this.orbitDrag && (e.buttons & 1) !== 0)
            {
                const du = u - this.orbitDrag.startU;
                const dv = v - this.orbitDrag.startV;
                this.config.vehicleStudioYawRad = this.orbitDrag.baseYaw - du * 4.2;
                if (this.config.activePage === HmiPageId.VehicleCustomizerApp && this.config.customizerSection === 1)
                {
                    this.config.suspensionBounceDemoActive = false;
                    this.config.rideHeightMillimeters = Math.max(-45.0, Math.min(65.0, this.orbitDrag.baseHeightMm - dv * 240.0));
                    this.config.rideHeightPreset = this.config.rideHeightMillimeters <= -15.0 ? 0 : (this.config.rideHeightMillimeters >= 15.0 ? 2 : 1);
                }
                else
                {
                    this.config.vehicleStudioPitchRad = Math.max(-0.22, Math.min(0.45, this.orbitDrag.basePitch + dv * 2.2));
                }
                return;
            }
            this.orbitDrag = null;

            const hit = this.hmiEncoder.resolveTouch(u, v);
            this.config.hoveredCommand = hit.command;
            this.canvas.classList.toggle("interactive-touch", hit.command !== HmiCommand.None || isInsideStudioStage(u, v));
            if ((e.buttons & 1) !== 0 && (
                hit.command === HmiCommand.SliderRideHeightScrub ||
                hit.command === HmiCommand.SliderDamperScrub ||
                hit.command === HmiCommand.SliderSeatReclineScrub ||
                hit.command === HmiCommand.SliderSeatSlideScrub ||
                hit.command === HmiCommand.SliderMediaProgressScrub ||
                hit.command === HmiCommand.SystemSliderBrightness ||
                hit.command === HmiCommand.SystemSliderMediaVol ||
                hit.command === HmiCommand.SensorsSliderFrontSteer ||
                hit.command === HmiCommand.SensorsSliderRearSteer ||
                hit.command === HmiCommand.SoundstagePadTouch))
            {
                CenterConsoleHmiEncoder.applyTouchResult(hit, this.config);
            }
        });

        this.canvas.addEventListener("pointerdown", e => {
            this.config.osIdleSeconds = 0.0;
            const { u, v } = uvFromEvent(e);
            const px = u * 1280.0, py = v * 720.0;

            if (this.config.osLifecycleMode === "boot")
            {
                this.config.osLifecycleMode = "lock";
                return;
            }
            if (this.config.osLifecycleMode === "screensaver")
            {
                CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.SystemWakeFromScreensaver, this.config);
                return;
            }
            if (this.config.osLifecycleMode === "lock")
            {
                this.gestureDrag = { kind: "lock-up", startPx: px, startPy: py, moved: false };
                this.canvas.setPointerCapture?.(e.pointerId);
                return;
            }

            // Edge Predictive Back Gesture (left or right screen bezel)
            if (px < 26.0 || px > 1254.0)
            {
                this.gestureDrag = { kind: "edge-back", side: px < 26.0 ? 0 : 1, startPx: px, startPy: py, moved: false };
                this.canvas.setPointerCapture?.(e.pointerId);
                return;
            }

            // Top Status Bar Swipe-Down for Control Centre
            if (py < 44.0 && !this.config.controlCentreOpen)
            {
                this.gestureDrag = { kind: "shade-down", startPx: px, startPy: py, moved: false };
                this.canvas.setPointerCapture?.(e.pointerId);
                return;
            }

            // Bottom Home/Recents Swipe-Up
            if (py > 684.0 && !this.config.controlCentreOpen)
            {
                this.gestureDrag = { kind: "bottom-up", startPx: px, startPy: py, moved: false };
                this.canvas.setPointerCapture?.(e.pointerId);
                return;
            }

            const hit = this.hmiEncoder.resolveTouch(u, v);

            // Paint Swatch Drag-and-Drop initiation
            if (hit.command >= HmiCommand.SelectPaintPreset0 && hit.command <= HmiCommand.SelectPaintPreset7)
            {
                this.paintDrag = {
                    presetIndex: hit.command - HmiCommand.SelectPaintPreset0,
                    startPx: px, startPy: py, moved: false,
                };
                this.canvas.setPointerCapture?.(e.pointerId);
                return;
            }

            if (hit.command !== HmiCommand.None)
            {
                CenterConsoleHmiEncoder.applyTouchResult(hit, this.config);
                this.syncPillButtons();
            }
            else if (this.config.controlCentreOpen)
            {
                this.gestureDrag = { kind: "shade-up", startPx: px, startPy: py, moved: false };
                this.canvas.setPointerCapture?.(e.pointerId);
            }
            else if (isInsideStudioStage(u, v))
            {
                this.orbitDrag = {
                    startU:       u,
                    startV:       v,
                    baseYaw:      this.config.vehicleStudioYawRad ?? 0.0,
                    basePitch:    this.config.vehicleStudioPitchRad ?? 0.0,
                    baseHeightMm: this.config.rideHeightMillimeters ?? 0.0,
                };
                this.canvas.setPointerCapture?.(e.pointerId);
            }
            else if (this.config.activePage === HmiPageId.AppLauncherHome)
            {
                this.gestureDrag = { kind: "home-horiz", startPx: px, startPy: py, moved: false };
                this.canvas.setPointerCapture?.(e.pointerId);
            }
        });

        this.canvas.addEventListener("pointerup", e => {
            const { u, v } = uvFromEvent(e);
            const px = u * 1280.0, py = v * 720.0;

            if (this.paintDrag)
            {
                const pDrag = this.paintDrag;
                this.paintDrag = null;
                this.config.paintDragActive  = false;
                this.config.paintDragOverCar = false;
                this.canvas.releasePointerCapture?.(e.pointerId);

                if (pDrag.moved && isInsidePaintViewport(px, py))
                {
                    const vpU = (px - 10.0) / 1260.0;
                    const vpV = (py - 40.0) / 620.0;
                    const hit3D = this.vehicleStudio.projectViewportDropToVehicle3D(vpU, vpV);
                    CenterConsoleHmiEncoder.triggerPaintWave(this.config, pDrag.presetIndex, hit3D);
                }
                else if (!pDrag.moved)
                {
                    CenterConsoleHmiEncoder.triggerPaintWave(this.config, pDrag.presetIndex);
                }
                return;
            }

            if (this.gestureDrag)
            {
                const g = this.gestureDrag;
                this.gestureDrag = null;
                this.canvas.releasePointerCapture?.(e.pointerId);
                const dx = px - g.startPx;
                const dy = py - g.startPy;

                if (g.kind === "lock-up")
                {
                    if ((this.config.lockSwipeProgress01 ?? 0.0) > 0.24 || !g.moved)
                    {
                        const hit = this.hmiEncoder.resolveTouch(u, v);
                        if (g.moved || hit.command === HmiCommand.SystemUnlockScreen)
                            CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.SystemUnlockScreen, this.config);
                        else
                            this.config.lockSwipeProgress01 = 0.0;
                    }
                    else
                    {
                        this.config.lockSwipeProgress01 = 0.0;
                    }
                }
                else if (g.kind === "shade-down")
                {
                    if (dy > 55.0 || !g.moved) this.config.controlCentreOpen = true;
                }
                else if (g.kind === "shade-up")
                {
                    if (dy < -48.0) this.config.controlCentreOpen = false;
                }
                else if (g.kind === "edge-back")
                {
                    if ((this.config.edgeBackGestureProgress01 ?? 0.0) > 0.45)
                    {
                        CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.AndroidNavigateBack, this.config);
                        this.syncPillButtons();
                    }
                    this.config.edgeBackGestureProgress01 = 0.0;
                }
                else if (g.kind === "bottom-up")
                {
                    if (dy < -95.0)
                    {
                        CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.OpenRecentAppsOverview, this.config);
                        this.syncPillButtons();
                    }
                    else if (dy < -32.0)
                    {
                        CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.OpenAppLauncherGrid, this.config);
                        this.syncPillButtons();
                    }
                    else
                    {
                        const hit = this.hmiEncoder.resolveTouch(u, v);
                        if (hit.command !== HmiCommand.None)
                        {
                            CenterConsoleHmiEncoder.applyTouchResult(hit, this.config);
                            this.syncPillButtons();
                        }
                    }
                }
                else if (g.kind === "home-horiz")
                {
                    if (Math.abs(dx) > 65.0)
                    {
                        const cur = this.config.launcherAllAppsOpen ? 1 : (this.config.homePageIndex ?? 0);
                        const next = dx < 0 ? Math.min(2, cur + 1) : Math.max(0, cur - 1);
                        const cmds = [HmiCommand.SystemSelectHomePage0, HmiCommand.SystemSelectHomePage1, HmiCommand.SystemSelectHomePage2];
                        CenterConsoleHmiEncoder.applyTouchResult(cmds[next], this.config);
                    }
                }
                return;
            }

            if (this.orbitDrag)
            {
                this.orbitDrag = null;
                this.canvas.releasePointerCapture?.(e.pointerId);
            }
        });

        document.querySelectorAll("[data-os]").forEach(btn => {
            btn.addEventListener("click", () => {
                this.config.osIdleSeconds = 0.0;
                const mode = btn.dataset.os;
                if (mode === "boot")
                    CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.SystemReplayBoot, this.config);
                else if (mode === "lock")
                    CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.SystemLockScreenNow, this.config);
                else if (mode === "screensaver")
                    CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.SystemTriggerScreensaver, this.config);
                else if (mode === "shade")
                {
                    this.config.osLifecycleMode = "active";
                    CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.SystemToggleControlCentre, this.config);
                }
                this.syncPillButtons();
            });
        });

        document.querySelectorAll("[data-app]").forEach(btn => {
            btn.addEventListener("click", () => {
                this.config.osLifecycleMode   = "active";
                this.config.controlCentreOpen = false;
                this.config.osIdleSeconds     = 0.0;
                this.config.activePage        = Number(btn.dataset.app);
                if (btn.dataset.drawer !== undefined)
                {
                    this.config.launcherAllAppsOpen = (btn.dataset.drawer === "1");
                    this.config.homePageIndex = this.config.launcherAllAppsOpen ? 1 : 0;
                }
                if (btn.dataset.sub !== undefined)
                    this.config.customizerSection = Number(btn.dataset.sub);
                this.syncPillButtons();
            });
        });

        window.addEventListener("keydown", e => {
            if (e.code === "Escape")
            {
                CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.AndroidNavigateBack, this.config);
                this.syncPillButtons();
                return;
            }
            if (this.config.activePage === HmiPageId.MessagingChatApp)
            {
                if (e.key === "Enter")
                {
                    e.preventDefault();
                    CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.MessengerSendQuickMessage, this.config);
                    return;
                }
                if (e.key === "Backspace")
                {
                    e.preventDefault();
                    this.config.messengerDraftText = (this.config.messengerDraftText || "").slice(0, -1);
                    return;
                }
                if (e.key.length === 1 && !e.ctrlKey && !e.metaKey && !e.altKey)
                {
                    const cur = this.config.messengerDraftText || "";
                    if (cur.length < 52)
                        this.config.messengerDraftText = cur + e.key;
                    return;
                }
            }
            if (this.config.activePage === HmiPageId.ArcadeRacerApp)
            {
                if (e.code === "Digit1")
                    CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.ArcadeSelectGameOutrun, this.config);
                else if (e.code === "Digit2")
                    CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.ArcadeSelectGameDrift, this.config);
                else if (e.code === "Digit3")
                    CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.ArcadeSelectGameSlalom, this.config);
                else if (e.code === "KeyA" || e.code === "ArrowLeft")
                {
                    this.config.arcadeSteerAnalog = -0.55;
                    if (!e.repeat) CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.ArcadeSteerLeft, this.config);
                }
                else if (e.code === "KeyD" || e.code === "ArrowRight")
                {
                    this.config.arcadeSteerAnalog = 0.55;
                    if (!e.repeat) CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.ArcadeSteerRight, this.config);
                }
                else if (e.code === "KeyR" || e.code === "ArrowDown" || e.code === "KeyS")
                {
                    CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.ArcadeToggleGearReverse, this.config);
                }
                else if (e.code === "Space" || e.code === "ArrowUp" || e.code === "KeyW")
                {
                    e.preventDefault();
                    CenterConsoleHmiEncoder.applyTouchResult(
                        this.config.arcadeRoundOver ? HmiCommand.ArcadePlayAgain : HmiCommand.ArcadeTriggerBoost,
                        this.config);
                }
            }
        });

        window.addEventListener("keyup", e => {
            if (e.code === "KeyA" || e.code === "ArrowLeft" || e.code === "KeyD" || e.code === "ArrowRight")
                this.config.arcadeSteerAnalog = 0.0;
        });

        const selEl   = document.getElementById("TabletFontSelect");
        const loadBtn = document.getElementById("TabletLoadFontBtn");
        const fileEl  = document.getElementById("TabletFontFileInput");
        selEl?.addEventListener("change", async () => {
            const val = selEl.value;
            if (!val.startsWith("custom-"))
                await this.typeface.activatePreset(val);
            this.syncFontTexture();
            this.syncFontDropdown();
        });
        loadBtn?.addEventListener("click", () => fileEl?.click());
        fileEl?.addEventListener("change", async e => {
            const f = e.target.files && e.target.files[0];
            e.target.value = "";
            if (!f) return;
            const loaded = await this.typeface.loadCustomFontFile(f);
            this.customFontRegistry.push({ id: this.typeface.activeFontId, label: loaded.displayLabel });
            this.syncFontTexture();
            this.syncFontDropdown();
        });
    }

    tick(nowMs)
    {
        const dt = Math.min(0.05, Math.max(0.001, (nowMs - this.lastTimeMs) * 0.001));
        this.lastTimeMs = nowMs;

        this.simulator.advance(dt, this.config);
        CenterConsoleHmiEncoder.advanceApplicationTimeline(dt, this.config);

        const gl = this.gl;
        if (this.hmiEncoder.advanceWaveformSamples(this.simulator.reading))
        {
            gl.bindTexture(gl.TEXTURE_2D, this.waveformTex);
            gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 64, 4, gl.RGBA, gl.UNSIGNED_BYTE, this.hmiEncoder.waveformRgba8);
        }

        let activeAuxTex = this.auxCamTex;
        if (VehicleStudioShowcase.requiresStudioViewport(this.config))
        {
            activeAuxTex = this.vehicleStudio.render(dt, this.simulator.reading, this.config) || this.auxCamTex;
        }

        this.hmiEncoder.encodeSurface(this.hmiBuffer, this.typeface, this.simulator.reading, this.config);
        this.syncFontTexture();

        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.viewport(0, 0, this.canvas.width, this.canvas.height);
        gl.disable(gl.DEPTH_TEST);
        gl.enable(gl.BLEND);
        gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
        gl.clearColor(0.02, 0.025, 0.035, 1.0);
        gl.clear(gl.COLOR_BUFFER_BIT);

        gl.useProgram(this.prog);
        gl.uniform2f(gl.getUniformLocation(this.prog, "uSurfaceSizePx"), 1280.0, 720.0);
        gl.uniform1f(gl.getUniformLocation(this.prog, "uElapsedSeconds"), this.simulator.reading.elapsedSeconds);
        gl.uniform1f(gl.getUniformLocation(this.prog, "uDistanceRangePx"), this.typeface.activeDistRangePx || ProceduralTypefaceSheet.DistanceRangePx);

        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, this.typefaceTex);
        gl.uniform1i(gl.getUniformLocation(this.prog, "uTypefaceSheet"), 0);

        gl.activeTexture(gl.TEXTURE1);
        gl.bindTexture(gl.TEXTURE_2D, this.waveformTex);
        gl.uniform1i(gl.getUniformLocation(this.prog, "uWaveformStrip"), 1);

        gl.activeTexture(gl.TEXTURE2);
        gl.bindTexture(gl.TEXTURE_2D, activeAuxTex);
        gl.uniform1i(gl.getUniformLocation(this.prog, "uAuxCameraFeed"), 2);

        gl.bindVertexArray(this.vao);
        gl.bindBuffer(gl.ARRAY_BUFFER, this.vbo);
        gl.bufferSubData(gl.ARRAY_BUFFER, 0, this.hmiBuffer.activeSubarray());
        gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, this.hmiBuffer.count);
        gl.bindVertexArray(null);

        this.fpsAccum += 1.0 / dt;
        this.frameCount++;
        if (this.frameCount >= 15)
        {
            const fpsEl = document.getElementById("TabletMetricFps");
            if (fpsEl) fpsEl.textContent = `${Math.round(this.fpsAccum / this.frameCount)} FPS · ${this.hmiBuffer.count} inst`;
            this.fpsAccum = 0;
            this.frameCount = 0;
            this.syncPillButtons();
        }

        requestAnimationFrame(ts => this.tick(ts));
    }
}

window.addEventListener("DOMContentLoaded", () => {
    const app = new TabletHmiStandaloneApp();
    app.initialize().catch(err => console.error("[TabletHmi] Init error:", err));
});
