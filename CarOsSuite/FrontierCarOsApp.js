/*============================================================================================================================================
                                                  FRONTIERCAROSAPP.JS
============================================================================================================================================*/
// Orchestrates 3 distinct Automotive OS designs (Aero HyperOS, Monolith Studio, Terra Expedition) over unified ControlVehicle controls

import {
    VehicleTelemetryKernel,
    VehicleProfileCatalog,
    PaintFinishPresets,
    AccentPaletteSwatches,
    CoreApplicationList,
    MarketInstallableCatalog,
    MagazineIssueArticles,
    NavigationDestinations,
} from "./VehicleTelemetryKernel.js";
import { ControlVehicleViewport } from "./ControlVehicleViewport.js";
import { ParticleAtmosphere } from "./ParticleAtmosphere.js";
import { NavigationMapRenderer, GameCentreEngine } from "./InteractiveCanvases.js";
import { buildRichAppIconTile, SteerRadarCanvas, TpmsRingCanvas } from "./OsVisualCrafts.js";

function escapeHtml(raw)
{
    return String(raw)
        .replace(/&/g, "&amp;")
        .replace(/</g, "&lt;")
        .replace(/>/g, "&gt;")
        .replace(/"/g, "&quot;");
}

function buildMagazineSvgArt(article)
{
    const c = article.accent;
    if (article.id === "aero-sculpt")
    {
        return `<svg viewBox="0 0 360 150" class="mag-art"><defs><linearGradient id="gA" x1="0" y1="0" x2="1" y2="1"><stop offset="0%" stop-color="${c}" stop-opacity="0.38"/><stop offset="100%" stop-color="#131418" stop-opacity="0"/></linearGradient></defs><rect width="360" height="150" rx="12" fill="#0d0f14"/><path d="M18 98 C84 54, 178 44, 342 84" stroke="${c}" stroke-width="2" fill="none"/><path d="M18 112 C96 72, 194 64, 342 98" stroke="${c}" stroke-opacity="0.45" stroke-width="1.2" fill="none"/><path d="M62 108 Q112 72 194 74 L274 86 Q298 94 294 108 Z" fill="url(#gA)" stroke="rgba(255,255,255,0.4)" stroke-width="1.2"/><circle cx="114" cy="110" r="14" fill="#090a0d" stroke="${c}" stroke-width="1.6"/><circle cx="250" cy="110" r="14" fill="#090a0d" stroke="${c}" stroke-width="1.6"/></svg>`;
    }
    if (article.id === "solid-state-800v")
    {
        return `<svg viewBox="0 0 360 150" class="mag-art"><rect width="360" height="150" rx="12" fill="#0d0f14"/><rect x="44" y="42" width="272" height="66" rx="10" fill="none" stroke="rgba(255,255,255,0.16)" stroke-width="1.2"/><rect x="56" y="54" width="184" height="42" rx="6" fill="${c}" fill-opacity="0.22" stroke="${c}" stroke-width="1.2"/><path d="M184 58 L168 77 L180 77 L174 92 L194 72 L182 72 Z" fill="${c}"/><text x="256" y="80" fill="#e2e8f0" font-size="14" font-family="DM Sans, sans-serif">860V</text></svg>`;
    }
    if (article.id === "monolith-hmi")
    {
        return `<svg viewBox="0 0 360 150" class="mag-art"><rect width="360" height="150" rx="12" fill="#0d0f14"/><rect x="34" y="28" width="136" height="94" rx="12" fill="#15171e" stroke="rgba(255,255,255,0.14)"/><rect x="186" y="28" width="140" height="42" rx="10" fill="#15171e" stroke="rgba(255,255,255,0.14)"/><rect x="186" y="80" width="140" height="42" rx="10" fill="#15171e" stroke="${c}" stroke-opacity="0.45"/><circle cx="102" cy="75" r="24" fill="none" stroke="${c}" stroke-width="2" stroke-dasharray="110 40"/></svg>`;
    }
    return `<svg viewBox="0 0 360 150" class="mag-art"><rect width="360" height="150" rx="12" fill="#0d0f14"/><circle cx="180" cy="75" r="54" fill="none" stroke="${c}" stroke-opacity="0.35" stroke-width="1.4"/><circle cx="180" cy="75" r="34" fill="none" stroke="#38d1fa" stroke-opacity="0.45" stroke-width="1.2" stroke-dasharray="6 4"/><path d="M60 105 L130 62 L185 88 L242 48 L310 105" fill="none" stroke="${c}" stroke-width="1.6"/></svg>`;
}

export class FrontierCarOsApplication
{
    constructor(rootEl)
    {
        this.rootEl = rootEl;
        this.kernel = new VehicleTelemetryKernel();
        this.lastFrameMs = performance.now();
        this.liveUiTickAccumulator = 0.0;

        this.shellBarEl = rootEl.querySelector("#car-os-shell-bar");
        this.bezelEl = rootEl.querySelector("#os-bezel");
        this.particleCanvas = rootEl.querySelector("#particle-canvas");
        this.vehicleCanvas = rootEl.querySelector("#vehicle-webgl-canvas");
        this.uiOverlayEl = rootEl.querySelector("#os-ui-overlay");

        this.particles = new ParticleAtmosphere(this.particleCanvas);
        this.viewport = new ControlVehicleViewport(this.vehicleCanvas);
        this.navRenderer = null;
        this.gameEngine = null;
        this.steerRadar = null;
        this.tpmsRing = null;

        this._bindGlobalEvents();
        this._renderShellBar();
        this._renderOsInterface(true);
        requestAnimationFrame((ms) => this._frameLoop(ms));
    }

    _getAllGridApplications()
    {
        const k = this.kernel;
        const otaBadge = k.ota.phase === "available" ? "1" : "";
        const unreadMsg = k.chatThreads.reduce((acc, t) => acc + (t.unread || 0), 0);
        const coreApps = [
            { id: "vehicle",    title: "Vehicle",     badge: otaBadge },
            { id: "navigation", title: "Navigation",  badge: "" },
            { id: "messaging",  title: "Messaging",   badge: unreadMsg > 0 ? String(unreadMsg) : "" },
            { id: "feed",       title: "Feed",        badge: "NEW" },
            { id: "market",     title: "Play Store",  badge: "" },
            { id: "games",      title: "Game Centre", badge: "" },
            { id: "display",    title: "Display",     badge: "" },
            { id: "ota",        title: "OTA Update",  badge: otaBadge },
        ];
        const utilityShortcuts = [
            { id: "xray",       title: "X-Ray Lab",   badge: k.xrayEnabled ? "ON" : "" },
            { id: "climate",    title: "Climate",     badge: `${Math.round(k.driverTempC)}°` },
        ];
        const installedExtras = MarketInstallableCatalog
            .filter((a) => k.installedAppIds.has(a.id))
            .map((a) => ({ id: a.id, title: a.title, badge: "" }));

        return [...coreApps, ...utilityShortcuts, ...installedExtras];
    }

    _bindGlobalEvents()
    {
        this.shellBarEl.addEventListener("click", (ev) => {
            const btn = ev.target.closest("[data-shell-act]");
            if (!btn) return;
            const act = btn.dataset.shellAct;
            if (act === "select-car")
            {
                this.kernel.selectVehicleProfile(btn.dataset.car);
                this.kernel.activeAppId = "home";
                this.kernel.homePageIndex = 0;
                this.kernel.openFolderId = null;
                this.kernel.launcherOpen = false;
                this.kernel.lockMode = "unlocked";
                this.particles.emitBurst(0.5, 0.5, this.kernel.getActiveAccent().hex, 36);
                this._renderShellBar();
                this._renderOsInterface(true);
            }
            else if (act === "set-gear")
            {
                this.kernel.setGear(btn.dataset.gear);
                this._renderShellBar();
                this._renderOsInterface(true);
            }
            else if (act === "toggle-lock")
            {
                this.kernel.doorsLocked = !this.kernel.doorsLocked;
                this._renderShellBar();
                this._renderOsInterface(true);
            }
            else if (act === "screensaver")
            {
                this.kernel.lockMode = this.kernel.lockMode === "screensaver" ? "unlocked" : "screensaver";
                this._renderOsInterface(true);
            }
            else if (act === "lockscreen")
            {
                this.kernel.lockMode = this.kernel.lockMode === "locked" ? "unlocked" : "locked";
                this._renderOsInterface(true);
            }
        });

        let dragging = false;
        let dragMoved = false;
        let lastX = 0;
        let lastY = 0;

        this.bezelEl.addEventListener("pointerdown", (ev) => {
            if (ev.target.closest("button, input, textarea, select, [data-act], .interactive-card, .pin-3d-tag, .scrollable")) return;
            dragging = true;
            dragMoved = false;
            lastX = ev.clientX;
            lastY = ev.clientY;
        });

        window.addEventListener("pointermove", (ev) => {
            if (!dragging) return;
            const dx = ev.clientX - lastX;
            const dy = ev.clientY - lastY;
            if (Math.abs(dx) + Math.abs(dy) > 3) dragMoved = true;
            lastX = ev.clientX;
            lastY = ev.clientY;
            this.kernel.orbitYawOffset -= dx * 0.0085;
            this.kernel.orbitPitchOffset = Math.max(-0.22, Math.min(0.85, this.kernel.orbitPitchOffset + dy * 0.006));
        });

        window.addEventListener("pointerup", (ev) => {
            if (!dragging) return;
            dragging = false;
            if (!dragMoved && this.kernel.activeAppId === "vehicle" && this.kernel.vehicleSubTab === "paint")
            {
                const rect = this.bezelEl.getBoundingClientRect();
                const nx = (ev.clientX - rect.left) / rect.width;
                const ny = (ev.clientY - rect.top) / rect.height;
                const pt3 = this.viewport.projectPointerToVehicle3D(nx, ny);
                this.kernel.applyPaintPreset(this.kernel.paintIndex, pt3);
                this.particles.emitBurst(nx, ny, this.kernel.getActiveAccent().hex, 28);
            }
        });

        this.bezelEl.addEventListener("wheel", (ev) => {
            if (ev.target.closest(".scrollable")) return;
            ev.preventDefault();
            this.kernel.orbitZoomOffset = Math.max(-2.2, Math.min(3.5, this.kernel.orbitZoomOffset + ev.deltaY * 0.003));
        }, { passive: false });

        window.addEventListener("keydown", (ev) => {
            if (this.kernel.activeAppId !== "games" || !this.gameEngine) return;
            if (ev.key === "ArrowLeft" || ev.key === "a" || ev.key === "A") this.gameEngine.triggerInput("left");
            if (ev.key === "ArrowRight" || ev.key === "d" || ev.key === "D") this.gameEngine.triggerInput("right");
            if (ev.key === " " || ev.key === "ArrowUp" || ev.key === "w" || ev.key === "W") this.gameEngine.triggerInput("boost");
            if (ev.key === "ArrowDown" || ev.key === "s" || ev.key === "S") this.gameEngine.triggerInput("reverse");
        });
        window.addEventListener("keyup", (ev) => {
            if (this.kernel.activeAppId !== "games" || !this.gameEngine) return;
            if (["ArrowLeft", "ArrowRight", "ArrowUp", "ArrowDown", "w", "a", "s", "d"].includes(ev.key))
            {
                this.gameEngine.triggerInput("release");
            }
        });

        this.uiOverlayEl.addEventListener("click", (ev) => this._handleUiClick(ev));
        this.uiOverlayEl.addEventListener("input", (ev) => this._handleUiInput(ev));
    }

    _emitTapParticles(ev)
    {
        const rect = this.bezelEl.getBoundingClientRect();
        const nx = Math.max(0.05, Math.min(0.95, (ev.clientX - rect.left) / rect.width));
        const ny = Math.max(0.05, Math.min(0.95, (ev.clientY - rect.top) / rect.height));
        this.particles.emitBurst(nx, ny, this.kernel.getActiveAccent().hex, 16);
    }

    _openApplicationById(id)
    {
        this.kernel.launcherOpen = false;
        this.kernel.controlDrawerOpen = false;
        this.kernel.openFolderId = null;

        if (id === "ota")
        {
            this.kernel.activeAppId = "vehicle";
            this.kernel.vehicleSubTab = "ota";
        }
        else if (id === "xray")
        {
            this.kernel.xrayEnabled = true;
            this.kernel.activeAppId = "vehicle";
            this.kernel.vehicleSubTab = "xray";
        }
        else if (id === "climate")
        {
            this.kernel.controlDrawerOpen = true;
        }
        else if (CoreApplicationList.some((a) => a.id === id))
        {
            this.kernel.activeAppId = id;
        }
        else
        {
            this.kernel.selectedMarketAppId = id;
            this.kernel.activeAppId = "installed-applet";
        }
    }

    _handleUiClick(ev)
    {
        const el = ev.target.closest("[data-act]");
        if (!el) return;
        const act = el.dataset.act;
        this._emitTapParticles(ev);

        if (act === "wake")
        {
            this.kernel.lockMode = "unlocked";
            this._renderOsInterface(true);
            return;
        }
        if (act === "open-app")
        {
            this._openApplicationById(el.dataset.app);
            this._renderOsInterface(true);
        }
        else if (act === "home-page")
        {
            this.kernel.homePageIndex = Number(el.dataset.page);
            this._renderOsInterface(true);
        }
        else if (act === "open-folder")
        {
            this.kernel.openFolderId = this.kernel.openFolderId === el.dataset.folder ? null : el.dataset.folder;
            this._renderOsInterface(true);
        }
        else if (act === "close-folder")
        {
            this.kernel.openFolderId = null;
            this._renderOsInterface(true);
        }
        else if (act === "pin-wheel")
        {
            this.kernel.selectedTyreIndex = Number(el.dataset.idx);
            this.kernel.activeAppId = "vehicle";
            this.kernel.vehicleSubTab = "xray";
            this.kernel.xrayEnabled = true;
            this._renderOsInterface(true);
        }
        else if (act === "go-home")
        {
            this.kernel.activeAppId = "home";
            this.kernel.launcherOpen = false;
            this.kernel.controlDrawerOpen = false;
            this.kernel.openFolderId = null;
            this._renderOsInterface(true);
        }
        else if (act === "toggle-launcher")
        {
            this.kernel.launcherOpen = !this.kernel.launcherOpen;
            this.kernel.controlDrawerOpen = false;
            this._renderOsInterface(true);
        }
        else if (act === "toggle-drawer")
        {
            this.kernel.controlDrawerOpen = !this.kernel.controlDrawerOpen;
            this._renderOsInterface(true);
        }
        else if (act === "vehicle-tab")
        {
            this.kernel.vehicleSubTab = el.dataset.tab;
            if (this.kernel.vehicleSubTab === "xray") this.kernel.xrayEnabled = true;
            this._renderOsInterface(true);
        }
        else if (act === "pick-paint")
        {
            const idx = Number(el.dataset.idx);
            this.kernel.applyPaintPreset(idx, [0.4, 0.35, 0.9]);
            this._renderOsInterface(true);
        }
        else if (act === "pick-accent")
        {
            this.kernel.accentIndex = Number(el.dataset.idx);
            this._renderOsInterface(true);
        }
        else if (act === "set-headlamp")
        {
            this.kernel.headlampMode = Number(el.dataset.mode);
            this._renderOsInterface(true);
        }
        else if (act === "toggle-drl")
        {
            this.kernel.amberDrl = !this.kernel.amberDrl;
            this._renderOsInterface(true);
        }
        else if (act === "toggle-carpet")
        {
            this.kernel.welcomeCarpet = !this.kernel.welcomeCarpet;
            this._renderOsInterface(true);
        }
        else if (act === "set-ride")
        {
            this.kernel.rideHeightMm = Number(el.dataset.mm);
            this._renderOsInterface(true);
        }
        else if (act === "toggle-bounce")
        {
            this.kernel.bounceDemo = !this.kernel.bounceDemo;
            this._renderOsInterface(true);
        }
        else if (act === "set-drive")
        {
            this.kernel.setDriveProfile(el.dataset.profile);
            this._renderOsInterface(true);
        }
        else if (act === "toggle-locks")
        {
            this.kernel.doorsLocked = !this.kernel.doorsLocked;
            this._renderShellBar();
            this._renderOsInterface(true);
        }
        else if (act === "toggle-frunk")
        {
            this.kernel.frunkOpen = !this.kernel.frunkOpen;
            this._renderOsInterface(true);
        }
        else if (act === "toggle-tailgate")
        {
            this.kernel.tailgateOpen = !this.kernel.tailgateOpen;
            this._renderOsInterface(true);
        }
        else if (act === "honk")
        {
            this.kernel.honkPulseSec = 0.85;
            this._renderOsInterface(true);
        }
        else if (act === "toggle-summon")
        {
            this.kernel.summonActive = !this.kernel.summonActive;
            this._renderOsInterface(true);
        }
        else if (act === "toggle-xray")
        {
            this.kernel.xrayEnabled = !this.kernel.xrayEnabled;
            this._renderOsInterface(true);
        }
        else if (act === "toggle-overhead")
        {
            this.kernel.overheadView = !this.kernel.overheadView;
            this._renderOsInterface(true);
        }
        else if (act === "select-tyre")
        {
            this.kernel.selectedTyreIndex = Number(el.dataset.idx);
            this._renderOsInterface(true);
        }
        else if (act === "tyre-step")
        {
            const delta = Number(el.dataset.delta);
            const i = this.kernel.selectedTyreIndex % 4;
            this.kernel.tyreBar[i] = Math.max(1.6, Math.min(3.4, +(this.kernel.tyreBar[i] + delta).toFixed(1)));
            this._renderOsInterface(true);
        }
        else if (act === "tyre-reset")
        {
            this.kernel.tyreBar = [2.5, 2.5, 2.5, 2.5];
            this._renderOsInterface(true);
        }
        else if (act === "start-ota")
        {
            this.kernel.triggerOtaUpdate();
            this._renderOsInterface(true);
        }
        else if (act === "climate-temp")
        {
            const side = el.dataset.side;
            const d = Number(el.dataset.delta);
            if (side === "driver") this.kernel.driverTempC = Math.max(16, Math.min(28, +(this.kernel.driverTempC + d).toFixed(1)));
            else this.kernel.passengerTempC = Math.max(16, Math.min(28, +(this.kernel.passengerTempC + d).toFixed(1)));
            this._renderOsInterface(true);
        }
        else if (act === "fan-step")
        {
            this.kernel.fanLevel = (this.kernel.fanLevel % 7) + 1;
            this._renderOsInterface(true);
        }
        else if (act === "seat-heat")
        {
            const side = el.dataset.side;
            if (side === "driver") this.kernel.driverSeatHeat = (this.kernel.driverSeatHeat + 1) % 4;
            else this.kernel.passengerSeatHeat = (this.kernel.passengerSeatHeat + 1) % 4;
            this._renderOsInterface(true);
        }
        else if (act === "select-route")
        {
            this.kernel.navRouteIndex = Number(el.dataset.idx);
            this._renderOsInterface(true);
        }
        else if (act === "nav-zoom")
        {
            this.kernel.navZoom = Math.max(0.65, Math.min(2.2, this.kernel.navZoom + Number(el.dataset.delta)));
        }
        else if (act === "nav-tilt")
        {
            this.kernel.navPerspective3D = !this.kernel.navPerspective3D;
            this._renderOsInterface(true);
        }
        else if (act === "select-thread")
        {
            this.kernel.activeThreadId = el.dataset.id;
            const thr = this.kernel.chatThreads.find((t) => t.id === el.dataset.id);
            if (thr) thr.unread = 0;
            this._renderOsInterface(true);
        }
        else if (act === "quick-reply")
        {
            this.kernel.sendChatMessage(this.kernel.activeThreadId, el.dataset.text);
            this._renderOsInterface(true);
        }
        else if (act === "send-chat")
        {
            const inp = this.uiOverlayEl.querySelector("#chat-compose-input");
            if (inp && inp.value.trim())
            {
                this.kernel.sendChatMessage(this.kernel.activeThreadId, inp.value);
                this._renderOsInterface(true);
            }
        }
        else if (act === "game-select")
        {
            this.kernel.selectedGameId = el.dataset.mode;
            this._renderOsInterface(true);
            if (this.gameEngine) this.gameEngine.setMode(this.kernel.selectedGameId);
        }
        else if (act === "game-input")
        {
            if (this.gameEngine) this.gameEngine.triggerInput(el.dataset.cmd);
        }
        else if (act === "market-cat")
        {
            this.kernel.marketCategory = el.dataset.cat;
            this._renderOsInterface(true);
        }
        else if (act === "market-install")
        {
            this.kernel.installMarketApp(el.dataset.id);
            this._renderOsInterface(true);
        }
        else if (act === "market-uninstall")
        {
            this.kernel.uninstallMarketApp(el.dataset.id);
            this._renderOsInterface(true);
        }
        else if (act === "feed-cat")
        {
            this.kernel.feedCategory = el.dataset.cat;
            this._renderOsInterface(true);
        }
        else if (act === "feed-open")
        {
            this.kernel.selectedArticleId = el.dataset.id;
            this.kernel.readerOpen = true;
            this._renderOsInterface(true);
        }
        else if (act === "feed-close")
        {
            this.kernel.readerOpen = false;
            this._renderOsInterface(true);
        }
        else if (act === "feed-save")
        {
            const id = el.dataset.id;
            if (this.kernel.savedArticleIds.has(id)) this.kernel.savedArticleIds.delete(id);
            else this.kernel.savedArticleIds.add(id);
            this._renderOsInterface(true);
        }
        else if (act === "trigger-lock")
        {
            this.kernel.lockMode = "locked";
            this.kernel.controlDrawerOpen = false;
            this._renderOsInterface(true);
        }
        else if (act === "trigger-saver")
        {
            this.kernel.lockMode = "screensaver";
            this.kernel.controlDrawerOpen = false;
            this._renderOsInterface(true);
        }
    }

    _handleUiInput(ev)
    {
        const el = ev.target;
        const act = el.dataset.inputAct;
        if (!act) return;
        if (act === "ride-slider")
        {
            this.kernel.rideHeightMm = Number(el.value);
            const lbl = this.uiOverlayEl.querySelector("#ride-mm-readout");
            if (lbl) lbl.textContent = `${this.kernel.rideHeightMm > 0 ? "+" : ""}${this.kernel.rideHeightMm} mm`;
        }
        else if (act === "front-steer")
        {
            this.kernel.frontSteerDeg = Number(el.value);
            const lbl = this.uiOverlayEl.querySelector("#front-steer-readout");
            if (lbl) lbl.textContent = `${this.kernel.frontSteerDeg > 0 ? "+" : ""}${this.kernel.frontSteerDeg} deg`;
        }
        else if (act === "rear-steer")
        {
            this.kernel.rearSteerDeg = Number(el.value);
            const lbl = this.uiOverlayEl.querySelector("#rear-steer-readout");
            if (lbl) lbl.textContent = `${this.kernel.rearSteerDeg > 0 ? "+" : ""}${this.kernel.rearSteerDeg} deg`;
        }
        else if (act === "particle-slider")
        {
            this.kernel.particleIntensity01 = Number(el.value) / 100.0;
        }
        else if (act === "brightness-slider")
        {
            this.kernel.brightness01 = Number(el.value) / 100.0;
            this.bezelEl.style.filter = `brightness(${0.55 + this.kernel.brightness01 * 0.45})`;
        }
        else if (act === "market-search")
        {
            this.kernel.marketSearchQuery = el.value;
            this._renderOsInterface(true);
        }
    }

    _renderShellBar()
    {
        const k = this.kernel;
        const activeCar = k.activeCarId;
        const cars = Object.values(VehicleProfileCatalog);
        this.shellBarEl.innerHTML = `
            <div class="shell-brand">
                <span class="shell-dot"></span>
                <span>FRONTIER // MULTI-OS</span>
            </div>
            <div class="shell-seg-group" title="Switch Generic Vehicle & Dedicated OS">
                ${cars.map((c, idx) => `
                    <button class="shell-btn ${c.id === activeCar ? "active" : ""}" data-shell-act="select-car" data-car="${c.id}">
                        <span class="car-num">0${idx + 1}</span>
                        <span>${escapeHtml(c.vehicleTitle)}</span>
                        <span class="os-tag">${escapeHtml(c.osName)}</span>
                    </button>
                `).join("")}
            </div>
            <div class="shell-shared-bar">
                <div class="gear-strip" title="Shared Transmission">
                    ${["P", "R", "N", "D"].map((g) => `
                        <button class="gear-btn ${k.gear === g ? "active" : ""}" data-shell-act="set-gear" data-gear="${g}">${g}</button>
                    `).join("")}
                </div>
                <button class="shell-pill ${k.doorsLocked ? "" : "lit"}" data-shell-act="toggle-lock">
                    ${k.doorsLocked ? "Locked" : "Unlocked"}
                </button>
                <button class="shell-pill" data-shell-act="lockscreen">Lock</button>
                <button class="shell-pill" data-shell-act="screensaver">Sleep</button>
            </div>
        `;
    }

    _renderOsInterface()
    {
        const k = this.kernel;
        const profile = k.getActiveProfile();
        const accent = k.getActiveAccent();
        this.bezelEl.dataset.os = profile.osId;
        this.bezelEl.style.setProperty("--accent", accent.hex);
        this.bezelEl.style.setProperty("--accent-soft", `rgba(${Math.round(accent.rgb[0] * 255)}, ${Math.round(accent.rgb[1] * 255)}, ${Math.round(accent.rgb[2] * 255)}, 0.16)`);

        if (k.lockMode === "screensaver")
        {
            this.uiOverlayEl.innerHTML = `
                <div class="screensaver-layer" data-act="wake">
                    <div class="ss-clock">10:24</div>
                    <div class="ss-meta">${escapeHtml(profile.vehicleTitle)}  |  ${Math.round(k.rangeKm)} km Range  |  ${k.doorsLocked ? "Locked" : "Unlocked"}</div>
                    <div class="ss-hint">Touch anywhere to wake ${escapeHtml(profile.osName)}</div>
                </div>
            `;
            this.navRenderer = null;
            this.gameEngine = null;
            this.steerRadar = null;
            this.tpmsRing = null;
            return;
        }

        if (k.lockMode === "locked")
        {
            this.uiOverlayEl.innerHTML = `
                <div class="lockscreen-layer" data-act="wake">
                    <div class="ls-top-pill">${escapeHtml(profile.osName)}  |  Secured</div>
                    <div class="ls-clock-stack">
                        <span>10</span>
                        <span>24</span>
                    </div>
                    <div class="ls-date">Thu, Dec 3  |  ${escapeHtml(profile.vehicleTitle)}  |  ${Math.round(k.batteryPct)}% Charge</div>
                    <div class="ls-unlock-pill">Tap anywhere to unlock cabin OS</div>
                </div>
            `;
            this.navRenderer = null;
            this.gameEngine = null;
            this.steerRadar = null;
            this.tpmsRing = null;
            return;
        }

        const statusBar = this._buildStatusHeaderHtml(profile);
        const dockBar = this._buildOsDockHtml(profile);
        const mainBody = this._buildActiveScreenHtml(profile);
        const launcherOverlay = k.launcherOpen ? this._buildLauncherGridHtml(profile) : "";
        const drawerOverlay = k.controlDrawerOpen ? this._buildControlShadeHtml(profile) : "";
        const showPins = k.activeAppId === "home" || (k.activeAppId === "vehicle" && (k.vehicleSubTab === "xray" || k.vehicleSubTab === "doors"));
        const pinOverlay = showPins ? this._build3dCalloutLayerHtml() : "";

        this.uiOverlayEl.innerHTML = `
            ${statusBar}
            <div class="os-stage-content ${k.activeAppId === "home" ? "home-transparent" : "app-surface"}">
                ${pinOverlay}
                ${mainBody}
            </div>
            ${dockBar}
            ${launcherOverlay}
            ${drawerOverlay}
        `;

        const navCanvas = this.uiOverlayEl.querySelector("#nav-map-canvas");
        this.navRenderer = navCanvas ? new NavigationMapRenderer(navCanvas) : null;

        const radarCanvas = this.uiOverlayEl.querySelector("#aero-steer-radar-canvas");
        this.steerRadar = radarCanvas ? new SteerRadarCanvas(radarCanvas) : null;

        const tpmsCanvas = this.uiOverlayEl.querySelector("#terra-tpms-ring-canvas");
        this.tpmsRing = tpmsCanvas ? new TpmsRingCanvas(tpmsCanvas) : null;

        const gameCanvas = this.uiOverlayEl.querySelector("#game-centre-canvas");
        if (gameCanvas)
        {
            this.gameEngine = new GameCentreEngine(gameCanvas, (mode, sc, combo) => {
                if (sc > (k.gameHighScores[mode] ?? 0)) k.gameHighScores[mode] = sc;
                const scEl = this.uiOverlayEl.querySelector("#game-live-score");
                const cbEl = this.uiOverlayEl.querySelector("#game-live-combo");
                if (scEl) scEl.textContent = String(sc);
                if (cbEl) cbEl.textContent = `${combo}x`;
            });
            this.gameEngine.setMode(k.selectedGameId);
        }
        else
        {
            this.gameEngine = null;
        }
    }

    _build3dCalloutLayerHtml()
    {
        const k = this.kernel;
        const wheelPins = ["FL", "FR", "RL", "RR"].map((lbl, idx) => `
            <button class="pin-3d-tag" id="pin-3d-${lbl}" data-act="pin-wheel" data-idx="${idx}" title="Inspect ${lbl} Tyre">
                <span class="pin-dot"></span>
                <span class="pin-txt"><b>${lbl}</b> ${k.tyreBar[idx].toFixed(1)} bar</span>
            </button>
        `).join("");

        return `
            <div class="callout-3d-layer" id="callout-3d-layer">
                ${wheelPins}
                <button class="pin-3d-tag latch" id="pin-3d-frunk" data-act="toggle-frunk">
                    <span class="pin-dot"></span>
                    <span class="pin-txt">Frunk: ${k.frunkOpen ? "OPEN" : "Shut"}</span>
                </button>
                <button class="pin-3d-tag latch" id="pin-3d-tailgate" data-act="toggle-tailgate">
                    <span class="pin-dot"></span>
                    <span class="pin-txt">Tailgate: ${k.tailgateOpen ? "OPEN" : "Shut"}</span>
                </button>
            </div>
        `;
    }

    _buildStatusHeaderHtml(profile)
    {
        const k = this.kernel;
        const otaAlert = k.ota.phase === "available" ? `<span class="status-ota-pill" data-act="open-app" data-app="ota">OTA v${k.ota.availableVersion}</span>` : "";
        return `
            <header class="os-status-bar">
                <div class="sb-left">
                    <span class="sb-time">10:24</span>
                    <span class="sb-sep">|</span>
                    <span class="sb-car">${escapeHtml(profile.vehicleTitle)}</span>
                    <span class="sb-os-badge">${escapeHtml(profile.osName)}</span>
                </div>
                <div class="sb-center" data-act="toggle-drawer" title="Open Quick Controls">
                    <span>${k.gear === "P" ? "Parked" : `Gear ${k.gear}`}</span>
                    <span class="sb-sep">|</span>
                    <span id="live-speed-pill">${Math.round(k.speedKph)} km/h</span>
                    <span class="sb-sep">|</span>
                    <span>${escapeHtml(k.driveProfile)}</span>
                    <span class="sb-drop-chevron">▾</span>
                </div>
                <div class="sb-right">
                    ${otaAlert}
                    <span class="sb-chip">5G</span>
                    <span class="sb-chip">${Math.round(k.batteryPct)}%</span>
                    <button class="sb-drawer-btn" data-act="toggle-drawer">Controls</button>
                </div>
            </header>
        `;
    }

    _buildOsDockHtml(profile)
    {
        const k = this.kernel;
        const quickApps = [
            { id: "vehicle", label: "Vehicle" },
            { id: "navigation", label: "Maps" },
            { id: "messaging", label: "Msgs" },
            { id: "feed", label: "Feed" },
            { id: "market", label: "Store" },
            { id: "games", label: "Games" },
        ];

        return `
            <footer class="os-bottom-dock dock-${profile.osId}">
                <div class="climate-pill">
                    <button class="clim-step" data-act="climate-temp" data-side="driver" data-delta="-0.5">-</button>
                    <span class="clim-val">${k.driverTempC.toFixed(1)}°</span>
                    <button class="clim-step" data-act="climate-temp" data-side="driver" data-delta="0.5">+</button>
                    <button class="seat-dot ${k.driverSeatHeat > 0 ? "on" : ""}" data-act="seat-heat" data-side="driver">S${k.driverSeatHeat}</button>
                </div>

                <nav class="dock-app-strip">
                    <button class="dock-btn ${k.activeAppId === "home" && !k.launcherOpen ? "active" : ""}" data-act="go-home" title="Home">
                        <span class="dock-dot-home"></span>
                    </button>
                    ${quickApps.map((a) => `
                        <button class="dock-btn ${k.activeAppId === a.id && !k.launcherOpen ? "active" : ""}" data-act="open-app" data-app="${a.id}" title="${a.label}">
                            <span class="dock-mini-icon">${buildRichAppIconTile(a.id, "", "", profile.osId)}</span>
                        </button>
                    `).join("")}
                    <button class="dock-btn ${k.launcherOpen ? "active" : ""}" data-act="toggle-launcher" title="All Apps">
                        <span class="dock-grid-9"><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i></span>
                    </button>
                </nav>

                <div class="climate-pill">
                    <button class="fan-chip" data-act="fan-step">Fan ${k.fanLevel}</button>
                    <button class="clim-step" data-act="climate-temp" data-side="pass" data-delta="-0.5">-</button>
                    <span class="clim-val">${k.passengerTempC.toFixed(1)}°</span>
                    <button class="clim-step" data-act="climate-temp" data-side="pass" data-delta="0.5">+</button>
                </div>
            </footer>
        `;
    }

    _buildActiveScreenHtml(profile)
    {
        const k = this.kernel;
        if (k.activeAppId === "home")
        {
            if (profile.osId === "aero") return this._buildAeroHomeHtml();
            if (profile.osId === "monolith") return this._buildMonolithHomeHtml();
            return this._buildTerraHomeHtml();
        }
        if (k.activeAppId === "vehicle") return this._buildVehicleConfiguratorHtml();
        if (k.activeAppId === "navigation") return this._buildNavigationHtml();
        if (k.activeAppId === "messaging") return this._buildMessagingHtml();
        if (k.activeAppId === "games") return this._buildGameCentreHtml();
        if (k.activeAppId === "market") return this._buildPlayStoreHtml();
        if (k.activeAppId === "feed") return this._buildFeedMagazineHtml();
        if (k.activeAppId === "display") return this._buildDisplaySettingsHtml();
        if (k.activeAppId === "installed-applet") return this._buildInstalledAppletHtml();
        return "";
    }

    _buildHomeAppGridPanelHtml(osId, titleLabel, perPage = 8)
    {
        const k = this.kernel;
        const allApps = this._getAllGridApplications();
        const totalPages = Math.max(1, Math.ceil(allApps.length / perPage));
        const page = Math.min(k.homePageIndex, totalPages - 1);
        const slice = allApps.slice(page * perPage, page * perPage + perPage);

        return `
            <div class="home-appgrid-panel grid-${osId}">
                <div class="appgrid-header">
                    <span class="card-kicker">${escapeHtml(titleLabel)}</span>
                    <div class="appgrid-pager">
                        ${Array.from({ length: totalPages }, (_, i) => `
                            <button class="pager-dot ${i === page ? "active" : ""}" data-act="home-page" data-page="${i}" title="Page ${i + 1}"></button>
                        `).join("")}
                    </div>
                </div>
                <div class="home-appgrid-cells">
                    ${slice.map((app) => `
                        <button class="grid-squircle-btn" data-act="open-app" data-app="${app.id}">
                            ${buildRichAppIconTile(app.id, app.title, app.badge, osId)}
                        </button>
                    `).join("")}
                </div>
            </div>
        `;
    }

    // --------------------------------------------------------------------------------------------------------
    // HOME 1: AERO // HYPEROS (Steer-Arc Concentric Radar + Telemetry Rail + Prominent 4x2 ARUI App Grid)
    // --------------------------------------------------------------------------------------------------------
    _buildAeroHomeHtml()
    {
        const k = this.kernel;
        const speedTicks = Array.from({ length: 18 }, (_, i) => `<i class="${(k.speedKph / 160) * 18 > i ? "on" : ""}"></i>`).join("");
        const rpmTicks = Array.from({ length: 18 }, (_, i) => `<i class="${(k.rpm / 7500) * 18 > i ? "on" : ""}"></i>`).join("");

        return `
            <div class="aero-home">
                <div class="aero-left-rail">
                    <div class="aero-brand-tag">AERO // TELEMETRY</div>
                    <div class="aero-metric-row">
                        <div><span class="m-lbl">POWER</span><strong id="aero-pwr-val">${Math.round(k.powerKw)} kW</strong></div>
                        <div><span class="m-lbl">TORQUE</span><strong>${Math.round(k.torqueNm)} Nm</strong></div>
                    </div>
                    <div class="aero-quick-pills">
                        <button class="ui-pill ${k.xrayEnabled ? "lit" : ""}" data-act="toggle-xray">X-Ray Cutaway</button>
                        <button class="ui-pill ${k.headlampMode > 0 ? "lit" : ""}" data-act="set-headlamp" data-mode="${(k.headlampMode + 1) % 4}">
                            Beams: ${["Off", "Low", "Matrix", "Laser"][k.headlampMode]}
                        </button>
                        <button class="ui-pill" data-act="set-drive" data-profile="${k.driveProfile === "Track" ? "Sport" : "Track"}">
                            Mode: ${k.driveProfile}
                        </button>
                        <button class="ui-pill" data-act="toggle-overhead">${k.overheadView ? "3/4 View" : "Overhead"}</button>
                    </div>
                </div>

                <div class="aero-steer-arc">
                    <canvas id="aero-steer-radar-canvas" class="aero-radar-canvas"></canvas>
                </div>

                <div class="aero-right-column">
                    ${this._buildHomeAppGridPanelHtml("aero", "COCKPIT APPS", 8)}
                    <div class="mini-hud-card interactive-card" data-act="open-app" data-app="navigation">
                        <span class="card-kicker">ROUTE CORRIDOR</span>
                        <strong>${escapeHtml(NavigationDestinations[k.navRouteIndex].title)}</strong>
                        <small>${NavigationDestinations[k.navRouteIndex].etaMin} min  |  ${NavigationDestinations[k.navRouteIndex].distanceKm} km</small>
                    </div>
                </div>

                <div class="aero-bottom-gauges">
                    <div class="seg-gauge">
                        <span class="seg-val" id="aero-spd-val">${String(Math.round(k.speedKph)).padStart(3, "0")}</span>
                        <span class="seg-unit">KM/H</span>
                        <div class="seg-bars">${speedTicks}</div>
                    </div>
                    <div class="heading-pill">${Math.round(k.headingDeg)}° SE  |  Drag 360°</div>
                    <div class="seg-gauge right">
                        <div class="seg-bars">${rpmTicks}</div>
                        <span class="seg-unit">RPM</span>
                        <span class="seg-val" id="aero-rpm-val">${String(Math.round(k.rpm)).padStart(4, "0")}</span>
                    </div>
                </div>
            </div>
        `;
    }

    // --------------------------------------------------------------------------------------------------------
    // HOME 2: MONOLITH // STUDIO OS (Minimalist Bento Widgets + Grouped 2x2 App Folders + Multi-Page App Grid)
    // --------------------------------------------------------------------------------------------------------
    _buildMonolithHomeHtml()
    {
        const k = this.kernel;
        const folders = [
            { id: "drive", title: "Drive Suite", apps: ["vehicle", "navigation", "xray", "ota"] },
            { id: "cabin", title: "Cabin Media", apps: ["feed", "games", "messaging", "market"] },
        ];
        const openFolder = folders.find((f) => f.id === k.openFolderId);

        const folderPopupHtml = openFolder ? `
            <div class="folder-modal-backdrop" data-act="close-folder">
                <div class="folder-modal-card" onclick="event.stopPropagation()">
                    <div class="folder-modal-head">
                        <strong>${escapeHtml(openFolder.title)}</strong>
                        <button class="ui-pill" data-act="close-folder">✕</button>
                    </div>
                    <div class="folder-modal-grid">
                        ${openFolder.apps.map((aid) => `
                            <button class="grid-squircle-btn" data-act="open-app" data-app="${aid}">
                                ${buildRichAppIconTile(aid, aid.toUpperCase(), "", "monolith")}
                            </button>
                        `).join("")}
                    </div>
                </div>
            </div>
        ` : "";

        return `
            <div class="monolith-home">
                <div class="mono-left-col">
                    <div class="mono-date-header">
                        <div class="mono-day">Thursday</div>
                        <div class="mono-sub">3 Dec  |  22° Clear</div>
                        <div class="mono-rainbow-hairline"></div>
                    </div>

                    <div class="mono-bento-pair">
                        <div class="mono-card">
                            <div class="mono-card-top"><span>Active charging</span><span>19 min</span></div>
                            <div class="mono-big-stat">${Math.round(k.batteryPct)} <small>/ 100</small></div>
                            <div class="mono-charge-bar"><i style="width:${Math.round(k.batteryPct)}%"></i></div>
                        </div>
                        <div class="mono-card">
                            <div class="mono-card-top"><span>Estimate range</span><span>800V</span></div>
                            <div class="mono-big-stat">${Math.round(k.rangeKm)} <small>km</small></div>
                            <div class="mono-sub-foot">Ride ${k.rideHeightMm > 0 ? "+" : ""}${k.rideHeightMm} mm</div>
                        </div>
                    </div>

                    <div class="mono-card">
                        <div class="mono-card-top"><span>Quick Vehicle</span><span>${k.doorsLocked ? "Locked" : "Ready"}</span></div>
                        <div class="mono-action-grid">
                            <button class="mono-tile ${k.honkPulseSec > 0 ? "lit" : ""}" data-act="honk">Honk</button>
                            <button class="mono-tile ${k.summonActive ? "lit" : ""}" data-act="toggle-summon">Summon</button>
                            <button class="mono-tile ${!k.doorsLocked ? "lit" : ""}" data-act="toggle-locks">${k.doorsLocked ? "Unlock" : "Lock"}</button>
                            <button class="mono-tile ${k.frunkOpen ? "lit" : ""}" data-act="toggle-frunk">Frunk</button>
                        </div>
                    </div>

                    <div class="mono-folder-row">
                        ${folders.map((f) => `
                            <button class="mono-folder-card" data-act="open-folder" data-folder="${f.id}">
                                <div class="folder-2x2">
                                    ${f.apps.map((aid) => `<span class="mini-sq">${buildRichAppIconTile(aid, "", "", "monolith")}</span>`).join("")}
                                </div>
                                <span class="folder-lbl">${escapeHtml(f.title)}</span>
                            </button>
                        `).join("")}
                    </div>
                </div>

                <div class="mono-right-col">
                    <div class="mono-search-pill interactive-card" data-act="toggle-launcher">
                        <span>Search apps, vehicle & Feed</span>
                        <span class="mono-g-dot"></span>
                    </div>
                    ${this._buildHomeAppGridPanelHtml("monolith", "STUDIO APPS", 8)}
                    <div class="mono-card interactive-card" data-act="open-app" data-app="ota">
                        <div class="mono-card-top"><span>Firmware Status</span><span>v${k.ota.currentVersion}</span></div>
                        <div class="mono-agenda-list">
                            <div><i class="dot c1"></i><span>${k.ota.phase === "available" ? `OTA v${k.ota.availableVersion} staged` : "All ECUs verified"}</span></div>
                            <div><i class="dot c2"></i><span>${escapeHtml(k.getActivePaint().label)} finish</span></div>
                        </div>
                    </div>
                </div>
                ${folderPopupHtml}
            </div>
        `;
    }

    // --------------------------------------------------------------------------------------------------------
    // HOME 3: TERRA // EXPEDITION OS (Clinometers + Radial TPMS Ring Canvas + Tactical App Grid)
    // --------------------------------------------------------------------------------------------------------
    _buildTerraHomeHtml()
    {
        const k = this.kernel;
        return `
            <div class="terra-home">
                <div class="terra-left-col">
                    <div class="terra-clino-pair">
                        <div class="terra-clino-card">
                            <span class="card-kicker">PITCH</span>
                            <strong class="clino-deg">${k.pitchDeg.toFixed(1)}°</strong>
                            <div class="clino-line" style="transform: rotate(${k.pitchDeg * 2}deg)"></div>
                        </div>
                        <div class="terra-clino-card">
                            <span class="card-kicker">ROLL</span>
                            <strong class="clino-deg">${k.rollDeg.toFixed(1)}°</strong>
                            <div class="clino-line" style="transform: rotate(${k.rollDeg * 2}deg)"></div>
                        </div>
                    </div>
                    <div class="terra-diff-card">
                        <span class="card-kicker">4X4i TORQUE & CLEARANCE</span>
                        <div class="diff-pills">
                            <span class="diff-badge">FRONT: VECTOR</span>
                            <span class="diff-badge">REAR: LOCKED</span>
                            <span class="diff-badge">LIFT: ${k.rideHeightMm > 0 ? "+" : ""}${k.rideHeightMm} mm</span>
                        </div>
                    </div>
                    <div class="terra-tpms-ring-card interactive-card" data-act="open-app" data-app="xray">
                        <span class="card-kicker">RADIAL TPMS QUAD</span>
                        <canvas id="terra-tpms-ring-canvas" class="terra-tpms-canvas"></canvas>
                    </div>
                </div>

                <div class="terra-center-bezel">
                    <div class="terra-ring-outer"></div>
                    <div class="terra-ring-title">PITCH ${k.pitchDeg.toFixed(0)}°  |  ROLL ${k.rollDeg.toFixed(0)}°</div>
                    <div class="terra-ring-bottom">[${Math.round(k.headingDeg)}° S]  |  TRIP 24.6 km</div>
                </div>

                <div class="terra-right-col">
                    ${this._buildHomeAppGridPanelHtml("terra", "EXPEDITION APPS", 8)}
                    <div class="terra-tabs-stack">
                        <button class="ui-pill ${k.overheadView ? "lit" : ""}" data-act="toggle-overhead">Overhead View</button>
                        <button class="ui-pill ${k.xrayEnabled ? "lit" : ""}" data-act="toggle-xray">Chassis X-Ray</button>
                        <button class="ui-pill" data-act="set-ride" data-mm="${k.rideHeightMm >= 40 ? 0 : 48}">
                            Portal Lift: ${k.rideHeightMm >= 40 ? "MAX +48" : "Std"}
                        </button>
                        <button class="ui-pill" data-act="open-app" data-app="vehicle">Vehicle Lab →</button>
                    </div>
                </div>
            </div>
        `;
    }

    // --------------------------------------------------------------------------------------------------------
    // APP 1: VEHICLE CONFIGURATOR + OTA FIRMWARE UPDATES
    // --------------------------------------------------------------------------------------------------------
    _buildVehicleConfiguratorHtml()
    {
        const k = this.kernel;
        const tabs = [
            { id: "paint", label: "Paint & Wrap" },
            { id: "lighting", label: "Lighting" },
            { id: "suspension", label: "Suspension" },
            { id: "doors", label: "Doors & Locks" },
            { id: "xray", label: "X-Ray & TPMS" },
            { id: "ota", label: k.ota.phase === "available" ? "OTA Update •" : "OTA Update" },
        ];

        let panelHtml = "";
        if (k.vehicleSubTab === "paint")
        {
            panelHtml = `
                <div class="panel-desc">Tap any swatch or click directly on the 3D body to radiate the new finish.</div>
                <div class="paint-swatch-grid">
                    ${PaintFinishPresets.map((p, idx) => `
                        <button class="paint-chip ${k.paintIndex === idx ? "active" : ""}" data-act="pick-paint" data-idx="${idx}">
                            <i class="swatch-dot" style="background:rgb(${Math.round(p.rgb[0] * 255)},${Math.round(p.rgb[1] * 255)},${Math.round(p.rgb[2] * 255)})"></i>
                            <span><strong>${escapeHtml(p.label)}</strong><small>${escapeHtml(p.category)}</small></span>
                        </button>
                    `).join("")}
                </div>
            `;
        }
        else if (k.vehicleSubTab === "lighting")
        {
            panelHtml = `
                <div class="panel-group-lbl">Headlamp Beam Array</div>
                <div class="btn-grid-2">
                    ${["Off", "Low LED", "Matrix", "Laser"].map((lbl, m) => `
                        <button class="ui-pill ${k.headlampMode === m ? "lit" : ""}" data-act="set-headlamp" data-mode="${m}">${lbl}</button>
                    `).join("")}
                </div>
                <div class="btn-col">
                    <button class="ui-pill ${k.amberDrl ? "lit" : ""}" data-act="toggle-drl">Amber DRL Signature: ${k.amberDrl ? "ON" : "OFF"}</button>
                    <button class="ui-pill ${k.welcomeCarpet ? "lit" : ""}" data-act="toggle-carpet">Welcome Carpet: ${k.welcomeCarpet ? "ON" : "OFF"}</button>
                </div>
                <div class="panel-group-lbl">Cabin Ambient Accent</div>
                <div class="accent-row">
                    ${AccentPaletteSwatches.map((sw, idx) => `
                        <button class="accent-dot ${k.accentIndex === idx ? "active" : ""}" style="background:${sw.hex}" data-act="pick-accent" data-idx="${idx}" title="${sw.label}"></button>
                    `).join("")}
                </div>
            `;
        }
        else if (k.vehicleSubTab === "suspension")
        {
            panelHtml = `
                <div class="panel-group-lbl">Air Suspension Height <span id="ride-mm-readout">${k.rideHeightMm > 0 ? "+" : ""}${k.rideHeightMm} mm</span></div>
                <input type="range" min="-45" max="55" value="${k.rideHeightMm}" class="ui-slider" data-input-act="ride-slider" />
                <div class="btn-grid-2">
                    <button class="ui-pill ${k.rideHeightMm <= -35 ? "lit" : ""}" data-act="set-ride" data-mm="-42">Track -42</button>
                    <button class="ui-pill ${k.rideHeightMm === -18 ? "lit" : ""}" data-act="set-ride" data-mm="-18">Sport -18</button>
                    <button class="ui-pill ${k.rideHeightMm === 0 ? "lit" : ""}" data-act="set-ride" data-mm="0">Comfort 0</button>
                    <button class="ui-pill ${k.rideHeightMm >= 40 ? "lit" : ""}" data-act="set-ride" data-mm="48">Overland +48</button>
                </div>
                <button class="ui-pill full ${k.bounceDemo ? "lit" : ""}" data-act="toggle-bounce">${k.bounceDemo ? "Stop Active Bounce" : "Run Suspension Bounce"}</button>
                <div class="panel-group-lbl">Drive Calibration</div>
                <div class="btn-grid-2">
                    ${["Eco", "Comfort", "Sport", "Offroad"].map((pr) => `
                        <button class="ui-pill ${k.driveProfile === pr ? "lit" : ""}" data-act="set-drive" data-profile="${pr}">${pr}</button>
                    `).join("")}
                </div>
            `;
        }
        else if (k.vehicleSubTab === "doors")
        {
            panelHtml = `
                <div class="panel-desc">Access latches, remote security & exterior alerts sync across all 3 vehicles.</div>
                <div class="btn-col">
                    <button class="ui-pill ${!k.doorsLocked ? "lit" : ""}" data-act="toggle-locks">Central Locks: ${k.doorsLocked ? "LOCKED" : "UNLOCKED"}</button>
                    <button class="ui-pill ${k.frunkOpen ? "lit" : ""}" data-act="toggle-frunk">Front Trunk (Frunk): ${k.frunkOpen ? "OPEN" : "CLOSED"}</button>
                    <button class="ui-pill ${k.tailgateOpen ? "lit" : ""}" data-act="toggle-tailgate">Rear Tailgate: ${k.tailgateOpen ? "OPEN" : "CLOSED"}</button>
                    <button class="ui-pill ${k.summonActive ? "lit" : ""}" data-act="toggle-summon">Smart Summon Crawl: ${k.summonActive ? "ACTIVE" : "STANDBY"}</button>
                    <button class="ui-pill ${k.honkPulseSec > 0 ? "lit" : ""}" data-act="honk">Flash Beams & Honk</button>
                </div>
            `;
        }
        else if (k.vehicleSubTab === "xray")
        {
            panelHtml = `
                <div class="btn-grid-2">
                    <button class="ui-pill ${k.xrayEnabled ? "lit" : ""}" data-act="toggle-xray">${k.xrayEnabled ? "X-Ray: ON" : "Enable X-Ray"}</button>
                    <button class="ui-pill ${k.overheadView ? "lit" : ""}" data-act="toggle-overhead">${k.overheadView ? "Top View" : "3/4 View"}</button>
                </div>
                <div class="panel-group-lbl">Front Steer <span id="front-steer-readout">${k.frontSteerDeg > 0 ? "+" : ""}${k.frontSteerDeg} deg</span></div>
                <input type="range" min="-32" max="32" value="${k.frontSteerDeg}" class="ui-slider" data-input-act="front-steer" />
                <div class="panel-group-lbl">Rear Axle Steer <span id="rear-steer-readout">${k.rearSteerDeg > 0 ? "+" : ""}${k.rearSteerDeg} deg</span></div>
                <input type="range" min="-12" max="12" value="${k.rearSteerDeg}" class="ui-slider" data-input-act="rear-steer" />
                <div class="panel-group-lbl">4-Corner TPMS Calibration</div>
                <div class="tpms-mini-grid">
                    ${["FL", "FR", "RL", "RR"].map((lbl, i) => `
                        <button class="tpms-mini-cell ${k.selectedTyreIndex === i ? "active" : ""}" data-act="select-tyre" data-idx="${i}">
                            <span>${lbl}</span>
                            <strong>${k.tyreBar[i].toFixed(1)} bar</strong>
                        </button>
                    `).join("")}
                </div>
                <div class="btn-grid-3">
                    <button class="ui-pill" data-act="tyre-step" data-delta="-0.1">- 0.1</button>
                    <button class="ui-pill" data-act="tyre-reset">Reset 2.5</button>
                    <button class="ui-pill" data-act="tyre-step" data-delta="0.1">+ 0.1</button>
                </div>
            `;
        }
        else
        {
            const ota = k.ota;
            const pct = Math.round(ota.progress01 * 100);
            const phaseLabel = {
                available: `Update Ready: v${ota.availableVersion}`,
                downloading: `Downloading Package... ${pct}%`,
                verifying: `Cryptographic Checksum... ${pct}%`,
                installing: `Flashing Vehicle ECUs... ${pct}%`,
                upToDate: `System Up to Date (v${ota.currentVersion})`,
            }[ota.phase];
            panelHtml = `
                <div class="ota-header-card">
                    <div class="ota-ver">Installed: <strong>v${ota.currentVersion}</strong></div>
                    <div class="ota-status">${phaseLabel}</div>
                    ${ota.phase !== "available" && ota.phase !== "upToDate" ? `<div class="ota-bar"><i style="width:${pct}%"></i></div>` : ""}
                </div>
                <div class="ota-highlights">
                    ${ota.releaseHighlights.map((h) => `<div class="ota-bullet">• ${escapeHtml(h)}</div>`).join("")}
                </div>
                <div class="ota-modules">
                    ${ota.modules.map((m) => `<div class="ota-mod"><span>${escapeHtml(m.name)}</span><code>${m.version}</code></div>`).join("")}
                </div>
                <button class="ui-pill full ${ota.phase === "available" ? "lit" : ""}" data-act="start-ota">
                    ${ota.phase === "available" ? "Download & Install Update" : (ota.phase === "upToDate" ? "Verified & Current" : "Update in Progress...")}
                </button>
            `;
        }

        return `
            <div class="vehicle-app-layout">
                <aside class="vehicle-left-panel scrollable">
                    <div class="app-head-row">
                        <button class="back-circle" data-act="go-home">‹</button>
                        <div>
                            <div class="app-title">Vehicle & OTA</div>
                            <div class="app-sub">${escapeHtml(k.getActiveProfile().vehicleTitle)}</div>
                        </div>
                    </div>
                    <div class="tab-strip">
                        ${tabs.map((t) => `
                            <button class="tab-chip ${k.vehicleSubTab === t.id ? "active" : ""}" data-act="vehicle-tab" data-tab="${t.id}">${t.label}</button>
                        `).join("")}
                    </div>
                    <div class="panel-body">${panelHtml}</div>
                </aside>
                <div class="vehicle-3d-caption">
                    <span>${escapeHtml(k.getActivePaint().label)}  |  ${k.xrayEnabled ? "X-Ray Powertrain Active" : "Studio Orbit"}</span>
                    <small>${k.vehicleSubTab === "paint" ? "Click 3D body to drop paint wave" : "Drag 360°  |  Scroll to Zoom"}</small>
                </div>
            </div>
        `;
    }

    // --------------------------------------------------------------------------------------------------------
    // APP 2: NAVIGATION
    // --------------------------------------------------------------------------------------------------------
    _buildNavigationHtml()
    {
        const k = this.kernel;
        const dest = NavigationDestinations[k.navRouteIndex % NavigationDestinations.length];
        return `
            <div class="nav-app-shell">
                <canvas id="nav-map-canvas" class="nav-canvas"></canvas>
                <div class="nav-left-overlay">
                    <div class="app-head-row">
                        <button class="back-circle" data-act="go-home">‹</button>
                        <div>
                            <div class="app-title">Navigation</div>
                            <div class="app-sub">${dest.distanceKm} km  |  ${dest.etaMin} min  |  ${dest.chargeAtArrivalPct}% Arrival</div>
                        </div>
                    </div>
                    <div class="nav-dest-list">
                        ${NavigationDestinations.map((d, i) => `
                            <button class="nav-dest-card ${k.navRouteIndex === i ? "active" : ""}" data-act="select-route" data-idx="${i}">
                                <strong>${escapeHtml(d.title)}</strong>
                                <small>${escapeHtml(d.subtitle)}</small>
                            </button>
                        `).join("")}
                    </div>
                    <div class="nav-turns-box">
                        <span class="card-kicker">TURN CORRIDOR</span>
                        ${dest.turns.map((t) => `
                            <div class="turn-row">
                                <span>${escapeHtml(t.instruction)}</span>
                                <strong>${t.dist}</strong>
                            </div>
                        `).join("")}
                    </div>
                </div>
                <div class="nav-map-tools">
                    <button class="ui-pill ${k.navPerspective3D ? "lit" : ""}" data-act="nav-tilt">${k.navPerspective3D ? "3D View" : "2D Top"}</button>
                    <button class="ui-pill" data-act="nav-zoom" data-delta="0.2">+</button>
                    <button class="ui-pill" data-act="nav-zoom" data-delta="-0.2">-</button>
                </div>
            </div>
        `;
    }

    // --------------------------------------------------------------------------------------------------------
    // APP 3: MESSAGING
    // --------------------------------------------------------------------------------------------------------
    _buildMessagingHtml()
    {
        const k = this.kernel;
        const active = k.chatThreads.find((t) => t.id === k.activeThreadId) ?? k.chatThreads[0];
        return `
            <div class="msg-app-shell">
                <aside class="msg-sidebar">
                    <div class="app-head-row">
                        <button class="back-circle" data-act="go-home">‹</button>
                        <div>
                            <div class="app-title">Messaging</div>
                            <div class="app-sub">Cabin Comms Synced</div>
                        </div>
                    </div>
                    <div class="msg-thread-list scrollable">
                        ${k.chatThreads.map((t) => `
                            <button class="msg-thread ${t.id === active.id ? "active" : ""}" data-act="select-thread" data-id="${t.id}">
                                <span class="avatar-dot" style="background:${t.avatarColor}">${t.sender[0]}</span>
                                <div class="thr-meta">
                                    <strong>${escapeHtml(t.sender)}</strong>
                                    <small>${escapeHtml(t.messages[t.messages.length - 1].text)}</small>
                                </div>
                                ${t.unread > 0 ? `<span class="unread-dot">${t.unread}</span>` : ""}
                            </button>
                        `).join("")}
                    </div>
                </aside>
                <section class="msg-conversation">
                    <div class="msg-conv-header">
                        <span class="avatar-dot" style="background:${active.avatarColor}">${active.sender[0]}</span>
                        <div>
                            <strong>${escapeHtml(active.sender)}</strong>
                            <small>${escapeHtml(active.role)}  |  Active Link</small>
                        </div>
                    </div>
                    <div class="msg-bubbles scrollable">
                        ${active.messages.map((m) => `
                            <div class="bubble-row ${m.fromMe ? "me" : "them"}">
                                <div class="bubble">${escapeHtml(m.text)}</div>
                                <span class="b-time">${m.time}</span>
                            </div>
                        `).join("")}
                    </div>
                    <div class="msg-quick-replies">
                        ${["On my way (14 min)", "Arriving shortly", "Unlocking remotely"].map((qr) => `
                            <button class="tab-chip" data-act="quick-reply" data-text="${escapeHtml(qr)}">${escapeHtml(qr)}</button>
                        `).join("")}
                    </div>
                    <div class="msg-compose">
                        <input id="chat-compose-input" type="text" placeholder="Type cabin reply..." />
                        <button class="ui-pill lit" data-act="send-chat">Send</button>
                    </div>
                </section>
            </div>
        `;
    }

    // --------------------------------------------------------------------------------------------------------
    // APP 4: GAME CENTRE
    // --------------------------------------------------------------------------------------------------------
    _buildGameCentreHtml()
    {
        const k = this.kernel;
        const modes = [
            { id: "runner", title: "Apex Highway Runner", hint: "A / D or ← / → to weave, Space for Nitro" },
            { id: "drift",  title: "Gymkhana Drift Arena", hint: "← / → to hold clipping radius, Space to boost" },
            { id: "park",   title: "Parktronic Precision", hint: "↑ / ↓ throttle, ← / → steer into bay" },
        ];
        const cur = modes.find((m) => m.id === k.selectedGameId) ?? modes[0];
        return `
            <div class="game-app-shell">
                <div class="game-top-bar">
                    <div class="app-head-row">
                        <button class="back-circle" data-act="go-home">‹</button>
                        <div>
                            <div class="app-title">Game Centre</div>
                            <div class="app-sub">${escapeHtml(cur.hint)}</div>
                        </div>
                    </div>
                    <div class="game-mode-tabs">
                        ${modes.map((m) => `
                            <button class="tab-chip ${k.selectedGameId === m.id ? "active" : ""}" data-act="game-select" data-mode="${m.id}">${escapeHtml(m.title)}</button>
                        `).join("")}
                    </div>
                    <div class="game-score-box">
                        <span>SCORE <strong id="game-live-score">0</strong></span>
                        <span>MULTI <strong id="game-live-combo">1x</strong></span>
                        <span>BEST <strong>${k.gameHighScores[k.selectedGameId] ?? 0}</strong></span>
                    </div>
                </div>
                <div class="game-stage-wrap">
                    <canvas id="game-centre-canvas" class="game-canvas"></canvas>
                    <div class="game-touch-pad">
                        <button class="ui-pill" data-act="game-input" data-cmd="left">◀ Left</button>
                        <button class="ui-pill lit" data-act="game-input" data-cmd="boost">⚡ Boost / Drive</button>
                        ${k.selectedGameId === "park" ? `<button class="ui-pill" data-act="game-input" data-cmd="reverse">▼ Rev</button>` : ""}
                        <button class="ui-pill" data-act="game-input" data-cmd="right">Right ▶</button>
                    </div>
                </div>
            </div>
        `;
    }

    // --------------------------------------------------------------------------------------------------------
    // APP 5: PLAY STORE
    // --------------------------------------------------------------------------------------------------------
    _buildPlayStoreHtml()
    {
        const k = this.kernel;
        const osId = k.getActiveProfile().osId;
        const cats = ["All", "Driving", "Utilities", "Games"];
        const q = (k.marketSearchQuery || "").toLowerCase();
        const filtered = MarketInstallableCatalog.filter((a) =>
            (k.marketCategory === "All" || a.category === k.marketCategory) &&
            (!q || a.title.toLowerCase().includes(q) || a.summary.toLowerCase().includes(q))
        );

        return `
            <div class="market-app-shell scrollable">
                <div class="market-header">
                    <div class="app-head-row">
                        <button class="back-circle" data-act="go-home">‹</button>
                        <div>
                            <div class="app-title">Play Store</div>
                            <div class="app-sub">Automotive Certified Apps  |  ${k.installedAppIds.size} Installed</div>
                        </div>
                    </div>
                    <input class="market-search" type="text" placeholder="Search apps..." value="${escapeHtml(k.marketSearchQuery)}" data-input-act="market-search" />
                </div>

                <div class="market-cats">
                    ${cats.map((c) => `
                        <button class="tab-chip ${k.marketCategory === c ? "active" : ""}" data-act="market-cat" data-cat="${c}">${c}</button>
                    `).join("")}
                </div>

                <div class="market-grid">
                    ${filtered.map((app) => {
                        const installed = k.installedAppIds.has(app.id);
                        const prog = k.marketDownloading[app.id];
                        let btnHtml = "";
                        if (prog !== undefined)
                        {
                            btnHtml = `<button class="ui-pill lit">Installing ${Math.round(prog * 100)}%</button>`;
                        }
                        else if (installed)
                        {
                            btnHtml = `
                                <div class="market-btn-pair">
                                    <button class="ui-pill lit" data-act="open-app" data-app="${app.id}">Open</button>
                                    <button class="ui-pill" data-act="market-uninstall" data-id="${app.id}">Remove</button>
                                </div>
                            `;
                        }
                        else
                        {
                            btnHtml = `<button class="ui-pill lit" data-act="market-install" data-id="${app.id}">Install (${app.sizeMb})</button>`;
                        }
                        return `
                            <div class="market-card">
                                <div class="market-card-top">
                                    <span class="mkt-icon-wrap">${buildRichAppIconTile(app.id, "", "", osId)}</span>
                                    <div>
                                        <strong>${escapeHtml(app.title)}</strong>
                                        <small>${escapeHtml(app.developer)}  |  ★ ${app.rating}</small>
                                    </div>
                                </div>
                                <p>${escapeHtml(app.summary)}</p>
                                <div class="market-card-foot">
                                    <span class="cat-tag">${escapeHtml(app.category)}</span>
                                    ${btnHtml}
                                </div>
                            </div>
                        `;
                    }).join("")}
                </div>
            </div>
        `;
    }

    // --------------------------------------------------------------------------------------------------------
    // APP 6: FEED (DIGITAL MAGAZINE)
    // --------------------------------------------------------------------------------------------------------
    _buildFeedMagazineHtml()
    {
        const k = this.kernel;
        if (k.readerOpen)
        {
            const art = MagazineIssueArticles.find((a) => a.id === k.selectedArticleId) ?? MagazineIssueArticles[0];
            const saved = k.savedArticleIds.has(art.id);
            return `
                <div class="feed-reader scrollable">
                    <div class="reader-top">
                        <button class="ui-pill" data-act="feed-close">← Back to Magazine</button>
                        <button class="ui-pill ${saved ? "lit" : ""}" data-act="feed-save" data-id="${art.id}">${saved ? "Bookmarked" : "Bookmark"}</button>
                    </div>
                    <div class="reader-hero">
                        <span class="issue-kicker" style="color:${art.accent}">${escapeHtml(art.issueTag)}</span>
                        <h1>${escapeHtml(art.title)}</h1>
                        <p class="reader-dek">${escapeHtml(art.dek)}</p>
                        <div class="reader-byline">By ${escapeHtml(art.author)}  |  ${escapeHtml(art.readTime)}</div>
                        ${buildMagazineSvgArt(art)}
                    </div>
                    <div class="reader-metrics">
                        ${art.metrics.map((m) => `
                            <div class="rm-box"><span>${escapeHtml(m.label)}</span><strong>${escapeHtml(m.caption)}</strong></div>
                        `).join("")}
                    </div>
                    <div class="reader-body">
                        ${art.paragraphs.map((p) => `<p>${escapeHtml(p)}</p>`).join("")}
                    </div>
                </div>
            `;
        }

        const cats = ["All", "Engineering", "Telemetry", "Design", "Overland"];
        const list = MagazineIssueArticles.filter((a) => k.feedCategory === "All" || a.category === k.feedCategory);
        const hero = list[0] ?? MagazineIssueArticles[0];
        const rest = list.slice(1);

        return `
            <div class="feed-shell scrollable">
                <div class="feed-masthead">
                    <div class="app-head-row">
                        <button class="back-circle" data-act="go-home">‹</button>
                        <div>
                            <div class="app-title">FRONTIER QUARTERLY</div>
                            <div class="app-sub">Issue 14  |  Automotive Design, Physics & Software</div>
                        </div>
                    </div>
                    <div class="feed-cats">
                        ${cats.map((c) => `
                            <button class="tab-chip ${k.feedCategory === c ? "active" : ""}" data-act="feed-cat" data-cat="${c}">${c}</button>
                        `).join("")}
                    </div>
                </div>

                <div class="feed-hero-card interactive-card" data-act="feed-open" data-id="${hero.id}">
                    <div class="fh-copy">
                        <span class="issue-kicker" style="color:${hero.accent}">${escapeHtml(hero.issueTag)}</span>
                        <h2>${escapeHtml(hero.title)}</h2>
                        <p>${escapeHtml(hero.dek)}</p>
                        <div class="fh-meta">${escapeHtml(hero.author)}  |  ${escapeHtml(hero.readTime)}</div>
                    </div>
                    <div class="fh-art">${buildMagazineSvgArt(hero)}</div>
                </div>

                <div class="feed-grid">
                    ${rest.map((a) => `
                        <div class="feed-card interactive-card" data-act="feed-open" data-id="${a.id}">
                            ${buildMagazineSvgArt(a)}
                            <span class="issue-kicker" style="color:${a.accent}">${escapeHtml(a.issueTag)}</span>
                            <h3>${escapeHtml(a.title)}</h3>
                            <p>${escapeHtml(a.dek)}</p>
                            <div class="fh-meta">${escapeHtml(a.author)}  |  ${escapeHtml(a.readTime)}</div>
                        </div>
                    `).join("")}
                </div>
            </div>
        `;
    }

    // --------------------------------------------------------------------------------------------------------
    // APP 7: DISPLAY & OS SETTINGS
    // --------------------------------------------------------------------------------------------------------
    _buildDisplaySettingsHtml()
    {
        const k = this.kernel;
        return `
            <div class="display-shell scrollable">
                <div class="app-head-row">
                    <button class="back-circle" data-act="go-home">‹</button>
                    <div>
                        <div class="app-title">Display & Atmosphere</div>
                        <div class="app-sub">Panel luminance, particle density & accent palette</div>
                    </div>
                </div>
                <div class="disp-rows">
                    <div class="disp-row">
                        <div><strong>Panel Luminance</strong><small>OLED ambient dimming</small></div>
                        <input type="range" min="35" max="100" value="${Math.round(k.brightness01 * 100)}" class="ui-slider" data-input-act="brightness-slider" />
                    </div>
                    <div class="disp-row">
                        <div><strong>Particle & Optical FX</strong><small>Aero streaks, bokeh & sparks</small></div>
                        <input type="range" min="0" max="100" value="${Math.round(k.particleIntensity01 * 100)}" class="ui-slider" data-input-act="particle-slider" />
                    </div>
                    <div class="disp-row">
                        <div><strong>System Accent Color</strong><small>Synced across OS & cabin LEDs</small></div>
                        <div class="accent-row">
                            ${AccentPaletteSwatches.map((sw, idx) => `
                                <button class="accent-dot ${k.accentIndex === idx ? "active" : ""}" style="background:${sw.hex}" data-act="pick-accent" data-idx="${idx}"></button>
                            `).join("")}
                        </div>
                    </div>
                    <div class="disp-row">
                        <div><strong>Standby & Security</strong><small>Preview lock screen or OLED screensaver</small></div>
                        <div class="btn-grid-2">
                            <button class="ui-pill" data-act="trigger-lock">Lock Screen</button>
                            <button class="ui-pill lit" data-act="trigger-saver">Screensaver</button>
                        </div>
                    </div>
                </div>
            </div>
        `;
    }

    _buildInstalledAppletHtml()
    {
        const k = this.kernel;
        const osId = k.getActiveProfile().osId;
        const app = MarketInstallableCatalog.find((a) => a.id === k.selectedMarketAppId) ?? MarketInstallableCatalog[0];
        return `
            <div class="display-shell">
                <div class="app-head-row">
                    <button class="back-circle" data-act="go-home">‹</button>
                    <div>
                        <div class="app-title">${escapeHtml(app.title)}</div>
                        <div class="app-sub">${escapeHtml(app.developer)}  |  Live Vehicle Bus Linked</div>
                    </div>
                </div>
                <div class="installed-applet-card">
                    <span class="mkt-icon-wrap lg">${buildRichAppIconTile(app.id, "", "", osId)}</span>
                    <h3>${escapeHtml(app.title)} Active</h3>
                    <p>${escapeHtml(app.summary)}</p>
                    <div class="applet-telemetry">
                        <div><span>Vehicle</span><strong>${escapeHtml(k.getActiveProfile().vehicleTitle)}</strong></div>
                        <div><span>Speed</span><strong>${Math.round(k.speedKph)} km/h</strong></div>
                        <div><span>Battery</span><strong>${Math.round(k.batteryPct)}%</strong></div>
                        <div><span>Firmware</span><strong>v${k.ota.currentVersion}</strong></div>
                    </div>
                    <button class="ui-pill" data-act="open-app" data-app="market">Manage in Play Store</button>
                </div>
            </div>
        `;
    }

    // --------------------------------------------------------------------------------------------------------
    // FULL-SCREEN APP GRID LAUNCHER DRAWER & CONTROL SHADE
    // --------------------------------------------------------------------------------------------------------
    _buildLauncherGridHtml(profile)
    {
        const combined = this._getAllGridApplications();
        return `
            <div class="launcher-overlay">
                <div class="launcher-head">
                    <span>${escapeHtml(profile.osName)}  //  App Drawer</span>
                    <button class="ui-pill" data-act="toggle-launcher">Close ✕</button>
                </div>
                <div class="launcher-grid">
                    ${combined.map((app) => `
                        <button class="grid-squircle-btn launcher-cell" data-act="open-app" data-app="${app.id}">
                            ${buildRichAppIconTile(app.id, app.title, app.badge, profile.osId)}
                        </button>
                    `).join("")}
                </div>
            </div>
        `;
    }

    _buildControlShadeHtml(profile)
    {
        const k = this.kernel;
        return `
            <div class="shade-backdrop" data-act="toggle-drawer">
                <div class="shade-sheet" onclick="event.stopPropagation()">
                    <div class="shade-top">
                        <strong>${escapeHtml(profile.vehicleTitle)}  |  Quick Controls</strong>
                        <button class="ui-pill" data-act="toggle-drawer">Close ✕</button>
                    </div>
                    <div class="shade-grid">
                        <button class="ui-pill ${!k.doorsLocked ? "lit" : ""}" data-act="toggle-locks">${k.doorsLocked ? "Doors: Locked" : "Doors: Unlocked"}</button>
                        <button class="ui-pill ${k.headlampMode > 0 ? "lit" : ""}" data-act="set-headlamp" data-mode="${(k.headlampMode + 1) % 4}">Beams: ${["Off", "Low", "Matrix", "Laser"][k.headlampMode]}</button>
                        <button class="ui-pill ${k.xrayEnabled ? "lit" : ""}" data-act="toggle-xray">X-Ray: ${k.xrayEnabled ? "ON" : "OFF"}</button>
                        <button class="ui-pill ${k.frunkOpen ? "lit" : ""}" data-act="toggle-frunk">Frunk: ${k.frunkOpen ? "Open" : "Closed"}</button>
                        <button class="ui-pill ${k.tailgateOpen ? "lit" : ""}" data-act="toggle-tailgate">Tailgate: ${k.tailgateOpen ? "Open" : "Closed"}</button>
                        <button class="ui-pill" data-act="trigger-saver">OLED Screensaver</button>
                    </div>
                </div>
            </div>
        `;
    }

    _sync3dCalloutPositions()
    {
        const layer = this.uiOverlayEl.querySelector("#callout-3d-layer");
        if (!layer) return;
        const anchors = this.viewport.projectedAnchors;
        const stage = this.uiOverlayEl.querySelector(".os-stage-content");
        if (!stage) return;

        const rect = stage.getBoundingClientRect();
        const map = {
            FL: "pin-3d-FL",
            FR: "pin-3d-FR",
            RL: "pin-3d-RL",
            RR: "pin-3d-RR",
            frunk: "pin-3d-frunk",
            tailgate: "pin-3d-tailgate",
        };
        for (const [key, domId] of Object.entries(map))
        {
            const el = layer.querySelector(`#${domId}`);
            const a = anchors[key];
            if (!el || !a || !a.visible)
            {
                if (el) el.style.opacity = "0";
                continue;
            }
            // Convert bezel normalized (0..1) into stage-relative px
            const px = a.nx * rect.width;
            const py = (a.ny - 0.05) * rect.height;
            el.style.opacity = "1";
            el.style.transform = `translate3d(${px.toFixed(1)}px, ${py.toFixed(1)}px, 0) translate(-50%, -100%)`;
        }
    }

    _frameLoop(nowMs)
    {
        const dtSec = Math.min(0.05, Math.max(0.001, (nowMs - this.lastFrameMs) * 0.001));
        this.lastFrameMs = nowMs;

        this.kernel.step(dtSec);
        this.particles.renderFrame(dtSec, this.kernel);
        this.viewport.renderFrame(dtSec, this.kernel);

        if (this.navRenderer) this.navRenderer.renderFrame(dtSec, this.kernel);
        if (this.steerRadar) this.steerRadar.renderFrame(this.kernel);
        if (this.tpmsRing) this.tpmsRing.renderFrame(this.kernel);
        if (this.gameEngine) this.gameEngine.renderFrame(dtSec, this.kernel);
        this._sync3dCalloutPositions();

        this.liveUiTickAccumulator += dtSec;
        if (this.liveUiTickAccumulator >= 0.12)
        {
            this.liveUiTickAccumulator = 0.0;
            const spd = this.uiOverlayEl.querySelector("#live-speed-pill");
            if (spd) spd.textContent = `${Math.round(this.kernel.speedKph)} km/h`;

            const aeroSpd = this.uiOverlayEl.querySelector("#aero-spd-val");
            if (aeroSpd) aeroSpd.textContent = String(Math.round(this.kernel.speedKph)).padStart(3, "0");

            const aeroRpm = this.uiOverlayEl.querySelector("#aero-rpm-val");
            if (aeroRpm) aeroRpm.textContent = String(Math.round(this.kernel.rpm)).padStart(4, "0");

            const aeroPwr = this.uiOverlayEl.querySelector("#aero-pwr-val");
            if (aeroPwr) aeroPwr.textContent = `${Math.round(this.kernel.powerKw)} kW`;

            const otaActive = this.kernel.activeAppId === "vehicle" && this.kernel.vehicleSubTab === "ota" &&
                (this.kernel.ota.phase === "downloading" || this.kernel.ota.phase === "verifying" || this.kernel.ota.phase === "installing");
            const mktActive = this.kernel.activeAppId === "market" && Object.keys(this.kernel.marketDownloading).length > 0;
            if (otaActive || mktActive) this._renderOsInterface();
        }

        requestAnimationFrame((ms) => this._frameLoop(ms));
    }
}
