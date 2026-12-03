/*============================================================================================================================================
                                                    ANDROIDHMICONTROLLER.JS
============================================================================================================================================*/
// Landscape Android vehicle shell sharing the authentic ControlVehicle renderer, simulator and persistent local state.

import { ApexRunnerGame } from "./ApexRunnerGame.js";
import { HmiApplications, RadioStations, MagazineArticles, StoreCatalog, ChatContacts, InitialChatMessages, InitialNotifications } from "./HmiContent.js";

const PaintOptions = [
    { id: "copper",  name: "Solar copper", hex: "#d8793c" },
    { id: "emerald", name: "Emerald",      hex: "#328c78" },
    { id: "silver",  name: "Lunar silver", hex: "#abb5bf" },
    { id: "blue",    name: "Circuit blue", hex: "#3276c5" },
    { id: "red",     name: "Apex red",     hex: "#b9433f" },
    { id: "black",   name: "Obsidian",     hex: "#242a30" },
];

const AccentOptions = {
    amber:  { hex: "#f4a340", rgb: "244, 163, 64" },
    cyan:   { hex: "#64d8e8", rgb: "100, 216, 232" },
    green:  { hex: "#77d89c", rgb: "119, 216, 156" },
    violet: { hex: "#b59af5", rgb: "181, 154, 245" },
};

const DefaultState = {
    driverName: "Alex Morgan",
    screen: "home",
    destination: "Sandton City",
    routeActive: false,
    paint: "copper",
    package: "sport",
    driveProfile: 1,
    driveControl: "auto",
    drivingPaused: false,
    cameraMode: 3,
    locked: true,
    radioPlaying: true,
    radioStation: 0,
    radioSeconds: 96,
    volume: 62,
    driverTemperature: 21,
    passengerTemperature: 22,
    fanLevel: 4,
    driverSeatHeat: 2,
    passengerSeatHeat: 1,
    units: "metric",
    brightness: 92,
    accent: "amber",
    activeContact: "madison",
    settingsCategory: "display",
    savedArticles: [],
    installed: { apex: true, route: false, themes: false, podcast: false, charge: false, cinema: false },
    quick: { wifi: true, bluetooth: true, quiet: false, location: true },
    settings: { hud: true, traction: true, stability: true, autoClimate: true, rearClimate: false, notifications: true },
    messages: InitialChatMessages,
};

function cloneDefaults()
{
    return JSON.parse(JSON.stringify(DefaultState));
}

function escapeHtml(value)
{
    return String(value).replace(/[&<>'"]/g, char => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", "'": "&#39;", '"': "&quot;" }[char]));
}

function formatTime(seconds)
{
    const safe = Math.max(0, Math.floor(seconds));
    return `${Math.floor(safe / 60)}:${String(safe % 60).padStart(2, "0")}`;
}

function hexToLinearRgb(hex)
{
    const channels = [1, 3, 5].map(offset => parseInt(hex.slice(offset, offset + 2), 16) / 255);
    return channels.map(value => value <= 0.04045 ? value / 12.92 : Math.pow((value + 0.055) / 1.055, 2.4));
}

function mapArtwork(full = false)
{
    return `
        <svg viewBox="0 0 400 240" preserveAspectRatio="xMidYMid slice" aria-hidden="true">
            <rect width="400" height="240" fill="#11191d"/>
            ${[30,80,130,180,230,280,330,380].map(x => `<path class="map-grid-line" d="M${x} 0V240"/>`).join("")}
            ${[30,80,130,180,230].map(y => `<path class="map-grid-line" d="M0 ${y}H400"/>`).join("")}
            <path class="map-road" d="M-30 205 C80 180 65 110 170 120 S270 180 430 60"/>
            <path class="map-road" d="M105 -20 C130 60 205 65 215 260" style="stroke-width:9"/>
            <path class="map-road" d="M-20 60 C90 80 250 25 420 120" style="stroke-width:8"/>
            <path class="map-route" d="M45 205 C100 174 84 121 164 123 S247 157 340 92"/>
            <circle cx="45" cy="205" r="7" fill="#64d8e8" stroke="#d5fbff" stroke-width="3"/>
            <circle class="map-pin" cx="340" cy="92" r="7"/>
            <path d="M340 78l-5 8h10z" class="map-pin"/>
            <text class="map-label" x="22" y="225">Benoni</text>
            <text class="map-label" x="270" y="52">Kempton Park</text>
            <text class="map-label" x="300" y="112">${full ? "Sandton" : "R21"}</text>
            <text class="map-label" x="132" y="102">N12</text>
            ${full ? `<text class="map-label" x="25" y="38">OFFLINE MAP · GAUTENG</text>` : ""}
        </svg>`;
}

class AndroidHmiController
{
    constructor()
    {
        this.screenElement = document.getElementById("HmiScreen");
        this.drawer = document.getElementById("AppDrawer");
        this.quickPanel = document.getElementById("QuickPanel");
        this.modalLayer = document.getElementById("ModalLayer");
        this.state = this.loadState();
        this.screen = "home";
        this.vehicle = null;
        this.game = null;
        this.profileEditing = false;
        this.notifications = [...InitialNotifications];
        this.toastTimer = 0;
        this.drawerTouchY = null;
        this.bindShell();
        this.applyAppearance();
        this.renderAppGrid();
        this.renderNotifications();
        this.updateClock();
        this.clockTimer = setInterval(() => this.updateClock(), 15000);
        this.mediaTimer = setInterval(() => this.advanceMedia(), 1000);
        this.telemetryTimer = setInterval(() => this.refreshTelemetry(), 180);
        this.render();
        if (window.FrontierVehicle) this.attachVehicle(window.FrontierVehicle);
        window.addEventListener("frontier-vehicle-ready", () => this.attachVehicle(window.FrontierVehicle));
        window.FrontierHmi = this;
    }

    loadState()
    {
        const defaults = cloneDefaults();
        try
        {
            const saved = JSON.parse(localStorage.getItem("frontier-hmi-state") || "null");
            if (!saved) return defaults;
            return {
                ...defaults,
                ...saved,
                quick: { ...defaults.quick, ...saved.quick },
                settings: { ...defaults.settings, ...saved.settings },
                installed: { ...defaults.installed, ...saved.installed },
                messages: saved.messages || defaults.messages,
                screen: "home",
            };
        }
        catch { return defaults; }
    }

    saveState()
    {
        try { localStorage.setItem("frontier-hmi-state", JSON.stringify({ ...this.state, screen: "home" })); }
        catch { /* Private browsing can disable persistence without disabling the HMI. */ }
    }

    attachVehicle(vehicle)
    {
        if (!vehicle || this.vehicle === vehicle) return;
        this.vehicle = vehicle;
        this.applyVehiclePaint();
        this.applyVehicleSettings();
        this.applyScreenVehicle();
        document.getElementById("HmiLoader").classList.add("loaded");
        this.refreshTelemetry();
    }

    applyVehiclePaint()
    {
        const paint = PaintOptions.find(option => option.id === this.state.paint) || PaintOptions[0];
        this.vehicle?.setVehiclePaint(hexToLinearRgb(paint.hex));
    }

    applyVehicleSettings()
    {
        if (!this.vehicle) return;
        const config = this.vehicle.config;
        config.driveProfile = this.state.driveProfile;
        config.driverCabinCelsius = this.state.driverTemperature;
        config.passengerCabinCelsius = this.state.passengerTemperature;
        config.blowerFanLevel = this.state.fanLevel;
        config.driverSeatHeatLevel = this.state.driverSeatHeat;
        config.passengerSeatHeatLevel = this.state.passengerSeatHeat;
        config.windshieldHudEnabled = this.state.settings.hud;
        config.tractionControlEnabled = this.state.settings.traction;
        config.stabilityControlEnabled = this.state.settings.stability;
    }

    applyScreenVehicle()
    {
        if (!this.vehicle) return;
        const worldVisible = ["home", "vehicle", "configurator"].includes(this.screen);
        this.vehicle.hmiWorldVisible = worldVisible;
        this.vehicle.hmiDriveActive = this.screen === "vehicle" && !this.state.drivingPaused && this.state.driveControl === "manual";
        this.vehicle.config.activePage = 1;
        if (this.screen === "vehicle")
        {
            this.vehicle.cameraMode = this.state.cameraMode;
            this.vehicle.orbitDistance = 6.4;
            this.vehicle.simulator.paused = this.state.drivingPaused;
            this.vehicle.simulator.autoPilot = this.state.driveControl === "auto";
        }
        else if (worldVisible)
        {
            this.vehicle.cameraMode = 3;
            this.vehicle.simulator.paused = true;
            this.vehicle.orbitYaw = this.screen === "configurator" ? -0.72 : 0.62;
            this.vehicle.orbitPitch = this.screen === "configurator" ? 0.19 : 0.25;
            this.vehicle.orbitDistance = this.screen === "configurator" ? 8.2 : 8.8;
        }
        else
        {
            this.vehicle.simulator.paused = true;
        }
        this.applyVehicleSettings();
    }

    bindShell()
    {
        document.addEventListener("click", event => {
            const open = event.target.closest("[data-open]");
            if (open)
            {
                this.openScreen(open.dataset.open);
                return;
            }
            const action = event.target.closest("[data-action]");
            if (action) this.handleAction(action);
        });

        document.getElementById("AppDrawerButton").addEventListener("click", () => this.toggleDrawer());
        document.getElementById("CloseDrawer").addEventListener("click", () => this.toggleDrawer(false));
        document.getElementById("DrawerBackdrop").addEventListener("click", () => this.toggleDrawer(false));
        document.getElementById("AppSearch").addEventListener("input", event => this.renderAppGrid(event.target.value));
        this.drawer.addEventListener("pointerdown", event => { this.drawerTouchY = event.clientY; });
        this.drawer.addEventListener("pointerup", event => {
            if (this.drawerTouchY !== null && this.drawerTouchY - event.clientY > 70) this.toggleDrawer(false);
            this.drawerTouchY = null;
        });

        const toggleQuick = () => this.toggleQuickPanel();
        document.getElementById("ConnectivityButton").addEventListener("click", toggleQuick);
        document.getElementById("NotificationButton").addEventListener("click", toggleQuick);
        document.getElementById("CloseQuickPanel").addEventListener("click", () => this.toggleQuickPanel(false));
        document.getElementById("ClearNotifications").addEventListener("click", () => {
            this.notifications = [];
            this.renderNotifications();
        });
        document.getElementById("QuickBrightness").addEventListener("input", event => this.setBrightness(Number(event.target.value)));
        document.querySelectorAll("[data-quick]").forEach(button => button.addEventListener("click", () => {
            const key = button.dataset.quick;
            this.state.quick[key] = !this.state.quick[key];
            button.classList.toggle("active", this.state.quick[key]);
            button.querySelector("small").textContent = this.quickStatus(key);
            this.saveState();
            this.showToast(`${button.querySelector("span").textContent} ${this.state.quick[key] ? "on" : "off"}`);
        }));

        this.modalLayer.addEventListener("click", event => {
            if (event.target === this.modalLayer) this.closeModal();
        });
        window.addEventListener("keydown", event => {
            if (event.code !== "Escape") return;
            this.closeModal();
            this.toggleDrawer(false);
            this.toggleQuickPanel(false);
        });
        this.syncQuickButtons();
    }

    quickStatus(key)
    {
        if (!this.state.quick[key]) return "Off";
        return { wifi: "Frontier_5G", bluetooth: "Pixel 9 Pro", quiet: "On", location: "High accuracy" }[key];
    }

    syncQuickButtons()
    {
        document.querySelectorAll("[data-quick]").forEach(button => {
            const key = button.dataset.quick;
            button.classList.toggle("active", this.state.quick[key]);
            button.querySelector("small").textContent = this.quickStatus(key);
        });
    }

    toggleDrawer(force)
    {
        const open = force ?? !this.drawer.classList.contains("open");
        this.drawer.classList.toggle("open", open);
        this.drawer.setAttribute("aria-hidden", String(!open));
        document.getElementById("DrawerBackdrop").classList.toggle("open", open);
        if (open)
        {
            this.toggleQuickPanel(false);
            document.getElementById("AppSearch").value = "";
            this.renderAppGrid();
        }
    }

    toggleQuickPanel(force)
    {
        const open = force ?? !this.quickPanel.classList.contains("open");
        this.quickPanel.classList.toggle("open", open);
        this.quickPanel.setAttribute("aria-hidden", String(!open));
        if (open)
        {
            this.toggleDrawer(false);
            this.renderNotifications();
            document.getElementById("QuickBrightness").value = this.state.brightness;
            document.getElementById("QuickBrightnessValue").textContent = `${this.state.brightness}%`;
            document.querySelectorAll("[data-driver-name]").forEach(element => { element.textContent = this.state.driverName.split(" ")[0]; });
        }
    }

    renderAppGrid(filter = "")
    {
        const normalized = filter.trim().toLowerCase();
        const apps = HmiApplications.filter(app => app.name.toLowerCase().includes(normalized));
        document.getElementById("AppGrid").innerHTML = apps.map(app => `
            <button class="app-tile" data-open="${app.id}">
                <span class="app-icon ${app.tone}"><i class="fa-solid ${app.icon}"></i></span>
                <span>${app.name}</span>
            </button>`).join("") || `<p class="text-muted">No applications match “${escapeHtml(filter)}”.</p>`;
        const footer = document.querySelector(".drawer-footer span:last-child");
        if (footer) footer.textContent = `${HmiApplications.length} apps · Vehicle build 26.12`;
    }

    renderNotifications()
    {
        document.getElementById("NotificationList").innerHTML = this.notifications.length
            ? this.notifications.map(note => `<div class="notification-item"><i class="fa-solid ${note.icon}"></i><div><b>${note.title}</b><p>${note.text}</p><time>${note.time}</time></div></div>`).join("")
            : `<div class="notification-item"><i class="fa-solid fa-circle-check"></i><div><b>You're all caught up</b><p>No new vehicle or app notifications.</p></div></div>`;
        const count = document.getElementById("NotificationCount");
        count.textContent = this.notifications.length;
        count.style.display = this.notifications.length ? "grid" : "none";
    }

    updateClock()
    {
        const now = new Date();
        document.getElementById("StatusClock").textContent = now.toLocaleTimeString([], { hour: "2-digit", minute: "2-digit", hour12: false });
        document.getElementById("StatusDate").textContent = now.toLocaleDateString("en-ZA", { weekday: "short", day: "2-digit", month: "short" }).toUpperCase();
    }

    applyAppearance()
    {
        const accent = AccentOptions[this.state.accent] || AccentOptions.amber;
        document.documentElement.style.setProperty("--hmi-accent", accent.hex);
        document.documentElement.style.setProperty("--hmi-accent-rgb", accent.rgb);
        const brightness = 0.62 + this.state.brightness / 260;
        document.getElementById("GpuViewportCanvas").style.filter = `brightness(${brightness})`;
        document.getElementById("QuickBrightnessValue").textContent = `${this.state.brightness}%`;
        const initials = this.state.driverName.split(/\s+/).filter(Boolean).slice(0, 2).map(part => part[0]).join("").toUpperCase() || "DR";
        document.getElementById("ProfileInitials").textContent = initials;
    }

    setBrightness(value)
    {
        this.state.brightness = value;
        document.getElementById("QuickBrightness").value = value;
        document.getElementById("QuickBrightnessValue").textContent = `${value}%`;
        this.applyAppearance();
        this.saveState();
        const output = document.getElementById("SettingsBrightnessValue");
        if (output) output.textContent = `${value}%`;
    }

    openScreen(screen)
    {
        if (!HmiApplications.some(app => app.id === screen)) return;
        this.toggleDrawer(false);
        this.toggleQuickPanel(false);
        this.closeModal();
        if (this.game)
        {
            this.game.destroy();
            this.game = null;
        }
        this.screen = screen;
        this.state.screen = screen;
        this.applyScreenVehicle();
        this.render();
    }

    render()
    {
        const renderers = {
            home: () => this.renderHome(),
            vehicle: () => this.renderVehicle(),
            configurator: () => this.renderConfigurator(),
            navigation: () => this.renderNavigation(),
            radio: () => this.renderRadio(),
            climate: () => this.renderClimate(),
            feed: () => this.renderFeed(),
            games: () => this.renderGames(),
            store: () => this.renderStore(),
            chat: () => this.renderChat(),
            profile: () => this.renderProfile(),
            settings: () => this.renderSettings(),
        };
        const worldVisible = ["home", "vehicle", "configurator"].includes(this.screen);
        document.body.dataset.world = worldVisible ? "visible" : "hidden";
        this.screenElement.className = "hmi-screen screen-enter";
        this.screenElement.innerHTML = (renderers[this.screen] || renderers.home)();
        document.querySelectorAll(".dock-item[data-open]").forEach(button => button.classList.toggle("active", button.dataset.open === this.screen));
        const application = HmiApplications.find(app => app.id === this.screen);
        document.getElementById("SystemRoute").innerHTML = `<i class="fa-solid ${application?.icon || "fa-location-arrow"}"></i><span>${application?.name || "Home"}</span>`;
        this.afterRender();
    }

    sectionHeader(eyebrow, title, subtitle, actions = "")
    {
        return `<div class="section-header"><div><span class="eyebrow">${eyebrow}</span><h1>${title}</h1><p>${subtitle}</p></div><div class="header-actions">${actions}</div></div>`;
    }

    renderHome()
    {
        const station = RadioStations[this.state.radioStation];
        const paint = PaintOptions.find(option => option.id === this.state.paint) || PaintOptions[0];
        return `<div class="home-layout">
            <div class="home-column home-left">
                <section class="card widget">
                    <div class="mini-map">${mapArtwork()}</div>
                    <div class="route-summary"><div><strong>${this.state.routeActive ? "24 min" : "Good evening"}</strong><span>${escapeHtml(this.state.destination)}</span></div><span>${this.state.routeActive ? "18.4 km" : "Ready"}</span></div>
                    <div class="divider"></div>
                    <button class="button-secondary" style="width:100%" data-open="navigation"><i class="fa-solid fa-location-arrow"></i>${this.state.routeActive ? "View route" : "Plan a drive"}</button>
                </section>
                <section class="card widget">
                    <div class="widget-title"><h2>Dual-zone climate</h2><button data-open="climate"><i class="fa-solid fa-chevron-right"></i></button></div>
                    <div class="climate-values">
                        <div class="climate-side"><strong>${this.state.driverTemperature}°</strong><small>Driver</small></div>
                        <div class="climate-fan"><i class="fa-solid fa-fan"></i></div>
                        <div class="climate-side"><strong>${this.state.passengerTemperature}°</strong><small>Passenger</small></div>
                    </div>
                </section>
                <section class="card widget">
                    <div class="quick-car-actions">
                        <button class="${this.state.locked ? "active" : ""}" data-action="toggle-lock"><i class="fa-solid ${this.state.locked ? "fa-lock" : "fa-unlock"}"></i><span>${this.state.locked ? "Locked" : "Unlocked"}</span></button>
                        <button data-open="vehicle"><i class="fa-solid fa-gauge-high"></i><span>Dynamics</span></button>
                        <button data-open="climate"><i class="fa-solid fa-wind"></i><span>Air</span></button>
                    </div>
                </section>
            </div>
            <section class="home-stage">
                <div class="vehicle-heading"><span class="eyebrow">YOUR GARAGE · ${paint.name.toUpperCase()}</span><h1>Control Integrator</h1><p>GT · ${this.state.package.toUpperCase()} · CONNECTED</p></div>
                <div class="orbit-hint"><i class="fa-solid fa-rotate"></i> Drag the vehicle to explore</div>
                <div class="vehicle-hero-actions"><button class="button-secondary" data-open="configurator"><i class="fa-solid fa-palette"></i>Configure</button><button class="button-primary" data-open="vehicle"><i class="fa-solid fa-play"></i>Start drive</button></div>
            </section>
            <div class="home-column home-right">
                <section class="card widget">
                    <div class="widget-title"><h2>Vehicle at a glance</h2><span class="tag green">Ready</span></div>
                    <div class="status-widget">
                        <div class="status-stat"><i class="fa-solid fa-gas-pump"></i><strong id="HomeRange">316 <small>km</small></strong><small>Estimated range</small></div>
                        <div class="status-stat"><i class="fa-solid fa-temperature-half"></i><strong>4 <small>normal</small></strong><small>Tire pressures</small></div>
                        <div class="status-stat"><i class="fa-solid fa-road"></i><strong>1,284 <small>km</small></strong><small>Odometer</small></div>
                        <div class="status-stat"><i class="fa-solid fa-wrench"></i><strong>18 <small>weeks</small></strong><small>Next service</small></div>
                    </div>
                </section>
                <section class="card widget media-widget">
                    <div class="media-art"></div>
                    <div class="track-meta"><div><h3>${station.title}</h3><p>${station.artist} · ${station.name}</p></div><button data-action="favorite-track"><i class="fa-solid fa-heart"></i></button></div>
                    <div class="media-progress"><i id="HomeMediaProgress" style="width:${this.state.radioSeconds / 2.48}%"></i></div>
                    <div class="media-time"><span id="HomeMediaTime">${formatTime(this.state.radioSeconds)}</span><span>4:08</span></div>
                    <div class="media-controls"><button data-action="media-previous"><i class="fa-solid fa-backward-step"></i></button><button class="play-button" data-action="media-toggle"><i class="fa-solid ${this.state.radioPlaying ? "fa-pause" : "fa-play"}"></i></button><button data-action="media-next"><i class="fa-solid fa-forward-step"></i></button></div>
                </section>
            </div>
        </div>`;
    }

    renderVehicle()
    {
        const modes = [
            { id: 0, name: "Touring", detail: "Relaxed throttle · comfort", icon: "fa-road" },
            { id: 1, name: "Sport", detail: "Balanced response · active", icon: "fa-gauge-high" },
            { id: 2, name: "Track", detail: "Maximum attack · dynamic", icon: "fa-bolt" },
        ];
        return `<div class="drive-layout">
            <aside class="card drive-panel">
                <div class="panel-title"><span class="eyebrow">DRIVE DYNAMICS</span><h2>Choose your character</h2><p>Live profiles feed the Control Integrator powertrain simulator.</p></div>
                <div class="mode-list">${modes.map(mode => `<button class="mode-card ${this.state.driveProfile === mode.id ? "active" : ""}" data-action="drive-profile" data-mode="${mode.id}"><i class="fa-solid ${mode.icon}"></i><span><b>${mode.name}</b><small>${mode.detail}</small></span><i class="fa-solid ${this.state.driveProfile === mode.id ? "fa-circle-check" : "fa-chevron-right"}"></i></button>`).join("")}</div>
                <div class="divider"></div>
                <button class="button-secondary" style="width:100%;margin-bottom:8px" data-action="drive-control"><i class="fa-solid ${this.state.driveControl === "auto" ? "fa-gamepad" : "fa-play"}"></i>${this.state.driveControl === "auto" ? "Manual WASD" : "Auto cruise"}</button>
                <button class="button-primary" style="width:100%" data-action="drive-pause"><i class="fa-solid ${this.state.drivingPaused ? "fa-play" : "fa-pause"}"></i>${this.state.drivingPaused ? "Resume simulation" : "Pause simulation"}</button>
                <div class="divider"></div>
                <button class="button-ghost" style="width:100%" data-action="setting-toggle" data-setting="hud"><i class="fa-solid fa-eye"></i>AR HUD ${this.state.settings.hud ? "enabled" : "disabled"}</button>
            </aside>
            <section class="drive-center">
                <div class="drive-readout"><strong><span id="DriveSpeed">0</span> <small id="DriveSpeedUnit">KM/H</small></strong><span>GEAR <b id="DriveGear">4</b> · <span id="DriveRpm">4,800</span> RPM</span></div>
                <div class="drive-camera-bar"><button class="${this.state.cameraMode === 3 ? "active" : ""}" data-action="camera" data-camera="3">Exterior</button><button class="${this.state.cameraMode === 0 ? "active" : ""}" data-action="camera" data-camera="0">Cockpit</button><button class="${this.state.cameraMode === 1 ? "active" : ""}" data-action="camera" data-camera="1">Center HMI</button><button class="${this.state.cameraMode === 2 ? "active" : ""}" data-action="camera" data-camera="2">AR HUD</button></div>
            </section>
            <aside class="card drive-panel">
                <div class="card-heading"><h3>Live vehicle</h3><span class="tag green">CAN · LIVE</span></div>
                <div class="telemetry-grid"><div class="telemetry-cell"><span>Power</span><strong id="DrivePower">310 <small>kW</small></strong></div><div class="telemetry-cell"><span>Boost</span><strong id="DriveBoost">0.92 <small>bar</small></strong></div><div class="telemetry-cell"><span>Longitudinal G</span><strong id="DriveLongG">0.25 <small>g</small></strong></div><div class="telemetry-cell"><span>Range</span><strong id="DriveRange">316 <small>km</small></strong></div></div>
                <div class="card-heading" style="margin-top:20px"><h3>Tire telemetry</h3><small>°C · bar</small></div>
                <div class="tyre-diagram"><div class="tyre-car"></div>${["fl","fr","rl","rr"].map((corner,index) => `<div class="tyre ${corner}"><span id="Tyre${corner.toUpperCase()}">84°</span><small id="Pressure${corner.toUpperCase()}">2.38 bar</small></div>`).join("")}</div>
                <div class="setting-row"><i class="fa-solid fa-shield-halved"></i><div class="setting-copy"><b>Stability control</b><small>Real-time vehicle safety</small></div><button class="switch ${this.state.settings.stability ? "on" : ""}" data-action="setting-toggle" data-setting="stability" aria-label="Toggle stability control"></button></div>
                <div class="setting-row"><i class="fa-solid fa-circle-nodes"></i><div class="setting-copy"><b>Traction control</b><small>Power delivery assistance</small></div><button class="switch ${this.state.settings.traction ? "on" : ""}" data-action="setting-toggle" data-setting="traction" aria-label="Toggle traction control"></button></div>
            </aside>
        </div>`;
    }

    configurationPrice()
    {
        return 1360000 + ({ touring: 0, sport: 126000, track: 248000 }[this.state.package] || 0);
    }

    renderConfigurator()
    {
        const specs = {
            touring: { power: "310 kW", zero: "4.8 s", range: "465 km", top: "250 km/h" },
            sport: { power: "340 kW", zero: "4.3 s", range: "448 km", top: "270 km/h" },
            track: { power: "385 kW", zero: "3.8 s", range: "412 km", top: "290 km/h" },
        }[this.state.package];
        return `<div class="config-layout">
            <aside class="card config-panel">
                <div class="panel-title"><span class="eyebrow">CAR CONFIGURATOR</span><h1>Make it yours.</h1><p>Every paint selection updates the actual Control Integrator body mesh.</p></div>
                <div class="config-section"><label>Exterior paint</label><div class="paint-list">${PaintOptions.map(paint => `<button class="paint-swatch ${this.state.paint === paint.id ? "active" : ""}" data-action="paint" data-paint="${paint.id}"><i style="--swatch:${paint.hex}"></i><span>${paint.name}</span></button>`).join("")}</div></div>
                <div class="config-section"><label>Performance package</label><div class="mode-list">${["touring","sport","track"].map(name => `<button class="mode-card ${this.state.package === name ? "active" : ""}" data-action="package" data-package="${name}"><i class="fa-solid ${name === "track" ? "fa-bolt" : name === "sport" ? "fa-gauge-high" : "fa-road"}"></i><span><b>${name[0].toUpperCase() + name.slice(1)}</b><small>${name === "touring" ? "Included" : name === "sport" ? "+ R 126 000" : "+ R 248 000"}</small></span><i class="fa-solid ${this.state.package === name ? "fa-circle-check" : "fa-chevron-right"}"></i></button>`).join("")}</div></div>
                <div class="config-section"><label>3D view</label><button class="button-secondary" style="width:100%" data-action="reset-orbit"><i class="fa-solid fa-rotate"></i>Reset orbit</button></div>
            </aside>
            <section class="config-stage">
                <div class="vehicle-heading"><span class="eyebrow">CONTROL INTEGRATOR · GT</span><h1>${PaintOptions.find(p => p.id === this.state.paint)?.name}</h1><p>DRAG TO ROTATE · LIVE 3D</p></div>
                <div class="orbit-hint"><i class="fa-solid fa-cube"></i>25,068 authentic vehicle triangles</div>
                <div class="vehicle-hero-actions"><button class="button-secondary" data-action="save-build"><i class="fa-solid fa-bookmark"></i>Save build</button><button class="button-primary" data-open="vehicle">Drive this build<i class="fa-solid fa-arrow-right"></i></button></div>
            </section>
            <aside class="card config-panel">
                <div class="panel-title"><span class="eyebrow">YOUR SPECIFICATION</span><h2>GT ${this.state.package[0].toUpperCase() + this.state.package.slice(1)}</h2><p>Dual motor · All-wheel drive</p></div>
                <div class="spec-list"><div class="spec-row"><span>Maximum power</span><strong>${specs.power}</strong></div><div class="spec-row"><span>0–100 km/h</span><strong>${specs.zero}</strong></div><div class="spec-row"><span>Estimated range</span><strong>${specs.range}</strong></div><div class="spec-row"><span>Top speed</span><strong>${specs.top}</strong></div><div class="spec-row"><span>Body finish</span><strong>${PaintOptions.find(p => p.id === this.state.paint)?.name}</strong></div><div class="spec-row"><span>Cockpit</span><strong>Frontier Drive OS</strong></div></div>
                <div class="config-price"><span>Estimated vehicle price</span><strong>${new Intl.NumberFormat("en-ZA", { style: "currency", currency: "ZAR", maximumFractionDigits: 0 }).format(this.configurationPrice())}</strong><small>Indicative configurator price · not a purchase</small></div>
                <button class="button-primary" style="width:100%;margin-top:12px" data-action="save-build">Save to my garage<i class="fa-solid fa-chevron-right"></i></button>
            </aside>
        </div>`;
    }

    renderNavigation()
    {
        const places = [
            { name: "Home", detail: "Benoni · saved place", icon: "fa-house", distance: "—" },
            { name: "Sandton City", detail: "Rivonia Road · Sandton", icon: "fa-bag-shopping", distance: "18.4 km" },
            { name: "OR Tambo International", detail: "Terminal B · Kempton Park", icon: "fa-location-arrow", distance: "12.7 km" },
            { name: "Frontier Studio", detail: "Design district · Johannesburg", icon: "fa-star", distance: "31.2 km" },
        ];
        return `<div class="section-shell">${this.sectionHeader("OFFLINE NAVIGATION · GAUTENG", "Where to next?", "Live vehicle position · routes remain available without a connection", `<button class="button-secondary" data-action="nav-recenter"><i class="fa-solid fa-location-crosshairs"></i>Recenter</button>`)}
            <div class="navigation-layout">
                <aside class="card route-panel">
                    <form class="destination-search" id="DestinationForm"><i class="fa-solid fa-magnifying-glass"></i><input id="DestinationInput" value="${escapeHtml(this.state.destination)}" aria-label="Destination" placeholder="Search destination"><button class="button-primary" type="submit">Go</button></form>
                    <div class="saved-places">${places.map(place => `<button class="place-row ${this.state.destination === place.name ? "active" : ""}" data-action="destination" data-destination="${place.name}"><i class="fa-solid ${place.icon}"></i><span><b>${place.name}</b><small>${place.detail}</small></span><small>${place.distance}</small></button>`).join("")}</div>
                    <div class="divider"></div>
                    <div class="card-heading"><h3>Route preference</h3><span class="tag">Scenic</span></div>
                    <div class="setting-row"><i class="fa-solid fa-road"></i><div class="setting-copy"><b>Avoid toll roads</b><small>Use local routes where practical</small></div><button class="switch ${this.state.settings.avoidTolls ? "on" : ""}" data-action="setting-toggle" data-setting="avoidTolls"></button></div>
                    <button class="button-primary" style="width:100%;margin-top:16px" data-action="nav-start"><i class="fa-solid fa-location-arrow"></i>${this.state.routeActive ? "End route" : "Start route"}</button>
                </aside>
                <section class="card road-map">${mapArtwork(true)}<div class="map-overlay"><i class="fa-solid fa-circle"></i>GPS locked · 12 satellites</div><div class="next-turn"><i class="fa-solid fa-location-arrow"></i><div><strong>${this.state.routeActive ? "280 m" : "18.4 km"}</strong><span>${this.state.routeActive ? "Turn right onto Rivonia Road" : escapeHtml(this.state.destination)}</span></div></div></section>
            </div>
        </div>`;
    }

    renderRadio()
    {
        const station = RadioStations[this.state.radioStation];
        return `<div class="section-shell">${this.sectionHeader("MEDIA · LOCAL DEMO BROADCAST", "Radio for the road ahead", "Interactive program simulation · no live broadcast or network audio is implied", `<span class="tag green"><i class="fa-solid fa-wifi"></i>Offline ready</span>`)}
            <div class="radio-layout">
                <section class="card radio-hero">
                    <div class="radio-cover"></div>
                    <div class="radio-details ${this.state.radioPlaying ? "playing" : ""}"><span class="radio-frequency">${station.frequency} FM · ${station.name.toUpperCase()}</span><h2>${station.title}</h2><p>${station.artist}</p>
                        <div class="radio-wave">${Array.from({length:34},(_,i)=>`<i style="--i:${i};--h:${8+(i*17%37)}px"></i>`).join("")}</div>
                        <div class="media-time"><span id="RadioElapsed">${formatTime(this.state.radioSeconds)}</span><span>4:08</span></div><div class="media-progress"><i id="RadioProgress" style="width:${this.state.radioSeconds/2.48}%"></i></div>
                        <div class="media-controls"><button data-action="media-previous"><i class="fa-solid fa-backward-step"></i></button><button class="play-button" data-action="media-toggle"><i class="fa-solid ${this.state.radioPlaying ? "fa-pause" : "fa-play"}"></i></button><button data-action="media-next"><i class="fa-solid fa-forward-step"></i></button><button data-action="favorite-track"><i class="fa-solid fa-heart"></i></button></div>
                        <label class="volume-control"><i class="fa-solid fa-volume-high"></i><input id="RadioVolume" type="range" min="0" max="100" value="${this.state.volume}"><span id="RadioVolumeValue">${this.state.volume}%</span></label>
                    </div>
                </section>
                <aside class="card station-panel"><div class="card-heading"><h3>Your stations</h3><small>5 saved</small></div><div class="station-list">${RadioStations.map((item,index)=>`<button class="station-row ${index===this.state.radioStation?"active":""}" data-action="station" data-station="${index}"><strong>${item.frequency}</strong><span><b>${item.name}</b><small>${item.genre}</small></span><i class="fa-solid ${index===this.state.radioStation&&this.state.radioPlaying?"fa-volume-high":"fa-chevron-right"}"></i></button>`).join("")}</div><div class="divider"></div><div class="store-notice"><i class="fa-solid fa-circle-info"></i><span>Connect an audio source in a production vehicle for live sound.</span></div></aside>
            </div>
        </div>`;
    }

    articleCard(article)
    {
        const saved = this.state.savedArticles.includes(article.id);
        return `<article class="card article-card"><button class="article-cover" data-action="article" data-article="${article.id}"><img src="${article.image}" alt="${article.tag} article cover"><span class="tag">${article.tag}</span></button><div class="article-copy"><h3>${article.title}</h3><p>${article.summary}</p><div class="article-footer"><span>${article.minutes} min read · Frontier Journal</span><button class="${saved?"saved":""}" data-action="bookmark" data-article="${article.id}" aria-label="Bookmark article"><i class="fa-solid fa-bookmark"></i></button></div></div></article>`;
    }

    renderFeed()
    {
        return `<div class="section-shell">${this.sectionHeader("FRONTIER JOURNAL", "Discover what moves you", "Design, engineering, and stories selected for your time in the car", `<button class="button-secondary" data-action="show-saved"><i class="fa-solid fa-bookmark"></i>${this.state.savedArticles.length} saved</button>`)}
            <section class="card feed-feature"><img src="Workbench/Assets/Magazine/ControlIntegrator.jpg" alt="Control Integrator design study"><div class="feature-copy"><span class="tag">The design issue</span><h2>Designed around the driver,<br>not the display.</h2><p>Inside the new visual language of Frontier Drive OS—and why the vehicle remains the hero of every screen.</p><div class="feature-meta"><span>6 min read · Issue 026</span><button class="button-primary" data-action="article" data-article="calm-cockpit">Read story<i class="fa-solid fa-arrow-right"></i></button></div></div></section>
            <div class="feed-grid">${MagazineArticles.map(article=>this.articleCard(article)).join("")}</div>
        </div>`;
    }

    renderGames()
    {
        return `<div class="section-shell">${this.sectionHeader("FRONTIER PLAY · PARKED ONLY", "Game Center", "A real local game with touch controls, collision detection, and a persistent best score", `<span class="tag green"><i class="fa-solid fa-lock"></i>Drive locked</span>`)}
            <div class="games-layout">
                <aside class="card game-info"><div class="game-logo"><i class="fa-solid fa-flag-checkered"></i></div><h2>Apex Runner</h2><p>Thread three lanes, avoid the cones, and chase a cleaner run as your speed climbs.</p><span class="tag">Installed · Offline</span><div class="game-stats"><div class="game-stat"><span>Personal best</span><strong id="GameBest">0</strong></div><div class="game-stat"><span>Last score</span><strong id="GameLast">—</strong></div></div><div class="control-hint"><b>Controls</b><br>← → or A D to change lanes<br>Touch arrows on the game screen<br>Space to pause</div><div class="divider"></div><div class="setting-row"><i class="fa-solid fa-trophy"></i><div class="setting-copy"><b>Local leaderboard</b><small>Scores stay on this vehicle</small></div><span class="tag green">Private</span></div></aside>
                <section class="card game-frame"><canvas id="ApexGameCanvas" tabindex="0" aria-label="Apex Runner driving game"></canvas><div class="game-score">SCORE<strong id="GameScore">0</strong></div><div class="game-speed" id="GameSpeed">150 KM/H</div><div class="game-overlay" id="GameOverlay"><h2 id="GameOverlayTitle">Ready to run?</h2><p id="GameOverlayText">Three lanes. One clean run.</p><button class="button-primary" data-action="game-start"><i class="fa-solid fa-play"></i><span id="GameStartLabel">Start Apex Runner</span></button></div><div class="game-touch"><button data-action="game-left" aria-label="Move left"><i class="fa-solid fa-arrow-left"></i></button><button data-action="game-right" aria-label="Move right"><i class="fa-solid fa-arrow-right"></i></button></div></section>
            </div>
        </div>`;
    }

    renderStore()
    {
        return `<div class="section-shell">${this.sectionHeader("CURATED FOR FRONTIER DRIVE", "App Store", "Extend your vehicle with focused, offline-capable experiences", `<button class="button-secondary" data-action="store-updates"><i class="fa-solid fa-arrow-rotate-right"></i>Check updates</button>`)}
            <div class="store-notice"><i class="fa-solid fa-circle-info"></i><span>Offline demo catalog. Install state is stored locally; no purchase, account sign-in, or network download occurs.</span></div>
            <div class="store-grid">${StoreCatalog.map(app=>{ const installed=this.state.installed[app.id]; return `<article class="card store-card"><div class="store-top"><span class="app-icon ${app.tone}"><i class="fa-solid ${app.icon}"></i></span><div class="store-title"><h3>${app.name}</h3><p>${app.developer}</p><div class="store-rating">★ ${app.rating}<span>${app.size}</span></div></div></div><p class="store-description">${app.description}</p><div class="store-footer"><span>${installed?"Installed on this vehicle":"Free · Vehicle verified"}</span>${installed?`<button class="button-secondary" data-open="${app.target}">Open</button>`:`<button class="button-primary" data-action="install" data-app="${app.id}"><i class="fa-solid fa-download"></i>Install</button>`}</div></article>`; }).join("")}</div>
        </div>`;
    }

    renderChat()
    {
        const active = ChatContacts.find(contact=>contact.id===this.state.activeContact) || ChatContacts[0];
        const messages = this.state.messages[active.id] || [];
        return `<div class="section-shell">${this.sectionHeader("ON-DEVICE MESSAGES", "Chat, without the noise", "Local vehicle demo · messages are stored on this device and never transmitted")}
            <div class="card chat-layout">
                <aside class="contact-panel"><label class="drawer-search chat-search"><i class="fa-solid fa-magnifying-glass"></i><input id="ContactSearch" placeholder="Search conversations"></label><div id="ContactList">${this.contactRows()}</div></aside>
                <section class="conversation"><div class="conversation-header"><span class="contact-avatar" style="--avatar:${active.color}">${active.initials}<i></i></span><div><b>${active.name}</b><small>${active.status}</small></div><button data-action="chat-call" aria-label="Call"><i class="fa-solid fa-phone"></i></button><button data-action="chat-video" aria-label="Video call"><i class="fa-solid fa-video"></i></button><button data-action="chat-details" aria-label="Conversation details"><i class="fa-solid fa-ellipsis"></i></button></div><div class="offline-note">Offline demo · no message leaves this vehicle</div><div class="message-scroll" id="MessageScroll">${messages.map(message=>`<div class="message-bubble ${message.mine?"mine":""}">${escapeHtml(message.text)}<time>${message.time}</time></div>`).join("")}</div><div class="quick-replies"><button data-action="quick-reply" data-reply="On my way">On my way</button><button data-action="quick-reply" data-reply="I'll be there in 20 minutes">There in 20 min</button><button data-action="quick-reply" data-reply="Sharing my ETA now">Share ETA</button></div><form class="message-composer" id="MessageForm"><input id="MessageInput" maxlength="240" placeholder="Message ${active.name}" autocomplete="off" aria-label="Message"><button type="submit" aria-label="Send message"><i class="fa-solid fa-paper-plane"></i></button></form></section>
            </div>
        </div>`;
    }

    contactRows(filter = "")
    {
        return ChatContacts.filter(contact=>contact.name.toLowerCase().includes(filter.toLowerCase())).map(contact=>{
            const messages=this.state.messages[contact.id]||[];
            const last=messages[messages.length-1];
            return `<button class="contact-row ${this.state.activeContact===contact.id?"active":""}" data-action="contact" data-contact="${contact.id}"><span class="contact-avatar" style="--avatar:${contact.color}">${contact.initials}<i></i></span><span class="contact-copy"><b>${contact.name}</b><p>${escapeHtml(last?.text||contact.preview)}</p></span><time>${last?.time||contact.time}</time></button>`;
        }).join("") || `<p class="text-muted" style="padding:20px">No conversations found.</p>`;
    }

    renderProfile()
    {
        return `<div class="section-shell">${this.sectionHeader("DRIVER IDENTITY · LOCAL PROFILE", "Your car learns your preferences", "Profile data remains in this vehicle and does not require an online account")}
            <div class="profile-layout"><section class="card profile-card"><div class="profile-avatar">${this.state.driverName.split(/\s+/).map(part=>part[0]).slice(0,2).join("").toUpperCase()}</div>${this.profileEditing?`<form id="ProfileForm" class="profile-edit"><input id="ProfileNameInput" maxlength="32" value="${escapeHtml(this.state.driverName)}" aria-label="Driver name"><button class="button-primary" type="submit">Save</button></form>`:`<h2>${escapeHtml(this.state.driverName)}</h2><p>Primary driver · Johannesburg, ZA</p>`}<span class="tag green"><i class="fa-solid fa-circle-check"></i>Profile synchronized locally</span><div class="profile-garage" style="margin-top:18px"><small>Current vehicle</small><b>Control Integrator GT · ${this.state.package.toUpperCase()}</b><small>${PaintOptions.find(p=>p.id===this.state.paint)?.name} · 1,284 km</small></div><button class="button-secondary" style="width:100%;margin-top:12px" data-action="edit-profile"><i class="fa-solid fa-user"></i>${this.profileEditing?"Cancel edit":"Edit profile"}</button><button class="button-ghost" style="width:100%;margin-top:8px" data-action="guest-profile">Continue as guest</button></section>
                <div><div class="profile-metrics"><section class="card metric-card"><i class="fa-solid fa-road"></i><strong>1,284</strong><span>Kilometres driven</span></section><section class="card metric-card"><i class="fa-solid fa-bolt"></i><strong>17.8</strong><span>kWh / 100 km average</span></section><section class="card metric-card"><i class="fa-solid fa-leaf"></i><strong>94%</strong><span>Efficient driving score</span></section></div><section class="card profile-activity"><div class="card-heading"><h3>Recent activity</h3><small>This vehicle</small></div><div class="activity-row"><i class="fa-solid fa-location-arrow"></i><span>Route saved · Sandton City</span><time>Today, 09:42</time></div><div class="activity-row"><i class="fa-solid fa-palette"></i><span>Vehicle configuration updated · ${PaintOptions.find(p=>p.id===this.state.paint)?.name}</span><time>Today, 08:15</time></div><div class="activity-row"><i class="fa-solid fa-gamepad"></i><span>Apex Runner · parked session</span><time>Yesterday</time></div><div class="activity-row"><i class="fa-solid fa-cloud"></i><span>Offline content refreshed</span><time>Yesterday</time></div></section></div>
            </div>
        </div>`;
    }

    settingSwitch(key, icon, title, detail)
    {
        return `<div class="setting-row"><i class="fa-solid ${icon}"></i><div class="setting-copy"><b>${title}</b><small>${detail}</small></div><button class="switch ${this.state.settings[key]?"on":""}" data-action="setting-toggle" data-setting="${key}" aria-label="Toggle ${title}"></button></div>`;
    }

    renderSettings()
    {
        const categories = [{id:"display",name:"Display & theme",icon:"fa-sun"},{id:"connectivity",name:"Connectivity",icon:"fa-wifi"},{id:"vehicle",name:"Vehicle & safety",icon:"fa-car-side"},{id:"sound",name:"Sound & cabin",icon:"fa-volume-high"},{id:"system",name:"System & storage",icon:"fa-circle-nodes"}];
        let content = "";
        if (this.state.settingsCategory === "display") content = `<section class="card settings-card"><div class="setting-row"><i class="fa-solid fa-sun"></i><div class="setting-copy"><b>Display brightness</b><small>Adjust the vehicle and instrument illumination</small></div><input id="SettingsBrightness" type="range" min="45" max="100" value="${this.state.brightness}"><span class="setting-value" id="SettingsBrightnessValue">${this.state.brightness}%</span></div><div class="setting-row"><i class="fa-solid fa-palette"></i><div class="setting-copy"><b>Interface accent</b><small>Applied across Drive OS and navigation</small></div><div class="accent-options">${Object.entries(AccentOptions).map(([id,accent])=>`<button class="accent-option ${this.state.accent===id?"active":""}" style="--option:${accent.hex}" data-action="accent" data-accent="${id}" aria-label="${id} accent"></button>`).join("")}</div></div>${this.settingSwitch("hud","fa-eye","Augmented reality HUD","Project navigation and alerts onto the windshield")}</section>`;
        if (this.state.settingsCategory === "connectivity") content = `<section class="card settings-card">${["wifi","bluetooth","location"].map(key=>`<div class="setting-row"><i class="fa-solid ${key==="wifi"?"fa-wifi":key==="bluetooth"?"fa-bluetooth-b":"fa-location-crosshairs"}"></i><div class="setting-copy"><b>${key[0].toUpperCase()+key.slice(1)}</b><small>${this.quickStatus(key)}</small></div><button class="switch ${this.state.quick[key]?"on":""}" data-action="quick-setting" data-setting="${key}"></button></div>`).join("")}</section><div class="store-notice"><i class="fa-solid fa-circle-info"></i><span>Demo connectivity state only. No device scan or network request is performed.</span></div>`;
        if (this.state.settingsCategory === "vehicle") content = `<section class="card settings-card">${this.settingSwitch("stability","fa-shield-halved","Stability control","Assist vehicle dynamics during demanding maneuvers")}${this.settingSwitch("traction","fa-circle-nodes","Traction control","Manage driven-wheel slip in the live simulator")}${this.settingSwitch("notifications","fa-bell","Vehicle notifications","Show service, route, and cabin alerts")}</section>`;
        if (this.state.settingsCategory === "sound") content = `<section class="card settings-card"><div class="setting-row"><i class="fa-solid fa-volume-high"></i><div class="setting-copy"><b>Media volume</b><small>Shared with the Radio screen</small></div><input id="SettingsVolume" type="range" min="0" max="100" value="${this.state.volume}"><span class="setting-value" id="SettingsVolumeValue">${this.state.volume}%</span></div><div class="setting-row"><i class="fa-solid fa-moon"></i><div class="setting-copy"><b>Quiet cabin</b><small>Minimize nonessential notifications and media</small></div><button class="switch ${this.state.quick.quiet?"on":""}" data-action="quick-setting" data-setting="quiet"></button></div>${this.settingSwitch("autoClimate","fa-fan","Automatic climate","Maintain the selected dual-zone temperatures")}</section>`;
        if (this.state.settingsCategory === "system") content = `<section class="card settings-card"><div class="setting-row"><i class="fa-solid fa-gauge"></i><div class="setting-copy"><b>Measurement units</b><small>Speed and estimated range</small></div><button class="button-secondary" data-action="units" data-units="metric">${this.state.units==="metric"?"km · km/h":"mi · mph"}</button></div><div class="setting-row"><i class="fa-solid fa-circle-info"></i><div class="setting-copy"><b>Frontier Drive OS</b><small>Version 26.12 · Control Integrator build</small></div><span class="tag green">Up to date</span></div><div class="setting-row"><i class="fa-solid fa-cloud"></i><div class="setting-copy"><b>Local vehicle storage</b><small>Profile, configuration, messages, and app settings</small></div><span class="text-muted">2.4 MB used</span></div><div class="setting-row"><i class="fa-solid fa-trash"></i><div class="setting-copy"><b>Reset local demo data</b><small>Restore all preferences, apps, and messages</small></div><button class="button-ghost" data-action="reset-data">Reset</button></div></section>`;
        return `<div class="section-shell">${this.sectionHeader("FRONTIER DRIVE OS", "Settings", "Tune the cabin, vehicle, and interface to your preferences")}
            <div class="settings-layout"><nav class="settings-nav">${categories.map(category=>`<button class="${this.state.settingsCategory===category.id?"active":""}" data-action="settings-category" data-category="${category.id}"><i class="fa-solid ${category.icon}"></i>${category.name}</button>`).join("")}</nav><div class="settings-content">${content}</div></div>
        </div>`;
    }

    renderClimate()
    {
        const zone = (name, value, heat, key) => `<div class="climate-control"><span>${name}</span><strong>${value}°</strong><div class="stepper"><button data-action="temperature" data-zone="${key}" data-delta="-1"><i class="fa-solid fa-minus"></i></button><button data-action="temperature" data-zone="${key}" data-delta="1"><i class="fa-solid fa-plus"></i></button></div><div class="setting-row" style="margin-top:20px"><i class="fa-solid fa-chair"></i><div class="setting-copy"><b>Seat heat</b><small>Level ${heat} of 3</small></div><button class="button-secondary" data-action="seat-heat" data-zone="${key}">${heat===0?"Off":"Level "+heat}</button></div></div>`;
        return `<div class="section-shell">${this.sectionHeader("DUAL-ZONE CABIN", "Climate that feels personal", "Temperature, airflow, and seat comfort are shared with the live vehicle configuration", `<span class="tag green"><i class="fa-solid fa-fan"></i>Auto climate</span>`)}
            <div class="climate-layout"><section class="card climate-main">${zone("DRIVER",this.state.driverTemperature,this.state.driverSeatHeat,"driver")}<div class="climate-core"><i class="fa-solid fa-fan"></i><span>Fan level ${this.state.fanLevel}</span><div class="fan-levels">${Array.from({length:8},(_,i)=>`<i class="${i<this.state.fanLevel?"active":""}"></i>`).join("")}</div></div>${zone("PASSENGER",this.state.passengerTemperature,this.state.passengerSeatHeat,"passenger")}</section>
                <aside class="card config-panel climate-side"><div class="card-heading"><h3>Airflow</h3><small>Automatic</small></div><div class="setting-row"><i class="fa-solid fa-wind"></i><div class="setting-copy"><b>Blower level</b><small>1 quiet · 8 maximum</small></div><span class="setting-value" id="FanValue">${this.state.fanLevel}</span></div><input id="FanRange" type="range" min="1" max="8" value="${this.state.fanLevel}" style="width:100%">${this.settingSwitch("autoClimate","fa-fan","Automatic climate","Hold both selected temperatures")}${this.settingSwitch("rearClimate","fa-wind","Rear cabin airflow","Balance airflow to rear passengers")}<div class="divider"></div><button class="button-secondary" style="width:100%" data-action="climate-reset"><i class="fa-solid fa-rotate"></i>Reset to 21°C</button></aside>
            </div>
        </div>`;
    }

    afterRender()
    {
        document.getElementById("DestinationForm")?.addEventListener("submit", event => {
            event.preventDefault();
            const input = document.getElementById("DestinationInput");
            if (!input.value.trim()) return;
            this.state.destination = input.value.trim();
            this.state.routeActive = true;
            this.saveState();
            this.render();
            this.showToast(`Route started to ${this.state.destination}`);
        });
        document.getElementById("MessageForm")?.addEventListener("submit", event => {
            event.preventDefault();
            const input = document.getElementById("MessageInput");
            this.sendMessage(input.value);
        });
        document.getElementById("ContactSearch")?.addEventListener("input", event => {
            document.getElementById("ContactList").innerHTML = this.contactRows(event.target.value);
        });
        document.getElementById("ProfileForm")?.addEventListener("submit", event => {
            event.preventDefault();
            const value = document.getElementById("ProfileNameInput").value.trim();
            if (!value) return;
            this.state.driverName = value;
            this.profileEditing = false;
            this.saveState();
            this.applyAppearance();
            this.render();
            this.showToast("Driver profile updated");
        });
        const messageScroll = document.getElementById("MessageScroll");
        if (messageScroll) messageScroll.scrollTop = messageScroll.scrollHeight;

        const volumeHandler = value => {
            this.state.volume = value;
            this.saveState();
            ["RadioVolumeValue","SettingsVolumeValue"].forEach(id=>{ const el=document.getElementById(id); if(el) el.textContent=`${value}%`; });
        };
        document.getElementById("RadioVolume")?.addEventListener("input", event=>volumeHandler(Number(event.target.value)));
        document.getElementById("SettingsVolume")?.addEventListener("input", event=>volumeHandler(Number(event.target.value)));
        document.getElementById("SettingsBrightness")?.addEventListener("input", event=>this.setBrightness(Number(event.target.value)));
        document.getElementById("FanRange")?.addEventListener("input", event => {
            this.state.fanLevel = Number(event.target.value);
            document.getElementById("FanValue").textContent = this.state.fanLevel;
            this.applyVehicleSettings();
            this.saveState();
        });

        if (this.screen === "games") this.initializeGame();
    }

    initializeGame()
    {
        this.game = new ApexRunnerGame(document.getElementById("ApexGameCanvas"), {
            onScore: (score,speed) => {
                document.getElementById("GameScore").textContent = score;
                document.getElementById("GameSpeed").textContent = `${speed} KM/H`;
            },
            onPauseRequested: () => {
                this.game?.stop();
                document.getElementById("GameOverlayTitle").textContent = "Run paused";
                document.getElementById("GameOverlayText").textContent = "Take a breath. Your next run starts fresh.";
                document.getElementById("GameStartLabel").textContent = "Restart run";
                document.getElementById("GameOverlay").classList.remove("hidden");
            },
            onGameOver: (score,best) => {
                document.getElementById("GameBest").textContent = best;
                document.getElementById("GameLast").textContent = score;
                document.getElementById("GameOverlayTitle").textContent = "Run complete";
                document.getElementById("GameOverlayText").textContent = `${score} points · Best ${best}`;
                document.getElementById("GameStartLabel").textContent = "Race again";
                document.getElementById("GameOverlay").classList.remove("hidden");
            },
        });
        document.getElementById("GameBest").textContent = this.game.best;
    }

    handleAction(element)
    {
        const action = element.dataset.action;
        if (action === "media-toggle") { this.state.radioPlaying = !this.state.radioPlaying; this.saveState(); this.render(); }
        else if (action === "media-next" || action === "media-previous") this.changeStation(action === "media-next" ? 1 : -1);
        else if (action === "station") { this.state.radioStation = Number(element.dataset.station); this.state.radioSeconds = 0; this.state.radioPlaying = true; this.saveState(); this.render(); }
        else if (action === "favorite-track") { element.classList.toggle("accent"); this.showToast("Added to your vehicle favorites"); }
        else if (action === "toggle-lock") { this.state.locked = !this.state.locked; this.saveState(); this.render(); this.showToast(this.state.locked ? "Vehicle locked" : "Vehicle unlocked"); }
        else if (action === "drive-profile") { this.state.driveProfile = Number(element.dataset.mode); this.applyVehicleSettings(); this.saveState(); this.render(); this.showToast(`${["Touring","Sport","Track"][this.state.driveProfile]} profile active`); }
        else if (action === "drive-control") { this.state.driveControl = this.state.driveControl === "auto" ? "manual" : "auto"; this.applyScreenVehicle(); this.saveState(); this.render(); this.showToast(this.state.driveControl === "manual" ? "Manual drive · use WASD or arrow keys" : "Auto cruise active"); }
        else if (action === "drive-pause") { this.state.drivingPaused = !this.state.drivingPaused; this.applyScreenVehicle(); this.saveState(); this.render(); }
        else if (action === "camera") { this.state.cameraMode = Number(element.dataset.camera); this.applyScreenVehicle(); this.render(); }
        else if (action === "paint") { this.state.paint = element.dataset.paint; this.applyVehiclePaint(); this.saveState(); this.render(); }
        else if (action === "package") { this.state.package = element.dataset.package; this.saveState(); this.render(); }
        else if (action === "reset-orbit" && this.vehicle) { this.vehicle.orbitYaw = -0.72; this.vehicle.orbitPitch = 0.19; this.showToast("3D view reset"); }
        else if (action === "save-build") { this.saveState(); this.showToast("Configuration saved to your local garage"); }
        else if (action === "destination") { this.state.destination = element.dataset.destination; this.saveState(); this.render(); }
        else if (action === "nav-start") { this.state.routeActive = !this.state.routeActive; this.saveState(); this.render(); this.showToast(this.state.routeActive ? `Navigation started to ${this.state.destination}` : "Route ended"); }
        else if (action === "nav-recenter") this.showToast("Map centered on the Control Integrator");
        else if (action === "article") this.openArticle(element.dataset.article);
        else if (action === "bookmark") this.toggleBookmark(element.dataset.article);
        else if (action === "show-saved") this.showSavedArticles();
        else if (action === "install") this.installApplication(element.dataset.app);
        else if (action === "store-updates") this.showToast("All installed vehicle apps are up to date");
        else if (action === "game-start") { document.getElementById("GameOverlay")?.classList.add("hidden"); this.game?.start(); document.getElementById("ApexGameCanvas")?.focus(); }
        else if (action === "game-left") this.game?.shift(-1);
        else if (action === "game-right") this.game?.shift(1);
        else if (action === "contact") { this.state.activeContact = element.dataset.contact; this.saveState(); this.render(); }
        else if (action === "quick-reply") this.sendMessage(element.dataset.reply);
        else if (["chat-call","chat-video","chat-details"].includes(action)) this.showToast(action === "chat-details" ? "Local conversation · no cloud sync" : "Calling is unavailable while offline");
        else if (action === "edit-profile") { this.profileEditing = !this.profileEditing; this.render(); }
        else if (action === "guest-profile") { this.state.driverName = "Guest Driver"; this.saveState(); this.applyAppearance(); this.render(); this.showToast("Guest profile active"); }
        else if (action === "settings-category") { this.state.settingsCategory = element.dataset.category; this.saveState(); this.render(); }
        else if (action === "setting-toggle") this.toggleSetting(element.dataset.setting);
        else if (action === "quick-setting") { const key=element.dataset.setting; this.state.quick[key]=!this.state.quick[key]; this.syncQuickButtons(); this.saveState(); this.render(); }
        else if (action === "accent") { this.state.accent = element.dataset.accent; this.applyAppearance(); this.saveState(); this.render(); }
        else if (action === "units") { this.state.units = this.state.units === "metric" ? "imperial" : "metric"; this.saveState(); this.render(); this.showToast(`Units set to ${this.state.units === "metric" ? "kilometres" : "miles"}`); }
        else if (action === "temperature") this.changeTemperature(element.dataset.zone, Number(element.dataset.delta));
        else if (action === "seat-heat") this.cycleSeatHeat(element.dataset.zone);
        else if (action === "climate-reset") { this.state.driverTemperature=21; this.state.passengerTemperature=21; this.applyVehicleSettings(); this.saveState(); this.render(); }
        else if (action === "reset-data") this.confirmReset();
        else if (action === "confirm-reset") { localStorage.removeItem("frontier-hmi-state"); localStorage.removeItem("frontier-apex-best"); location.reload(); }
        else if (action === "close-modal") this.closeModal();
    }

    changeStation(direction)
    {
        this.state.radioStation = (this.state.radioStation + direction + RadioStations.length) % RadioStations.length;
        this.state.radioSeconds = 0;
        this.saveState();
        this.render();
    }

    advanceMedia()
    {
        if (this.state.radioPlaying)
        {
            this.state.radioSeconds = (this.state.radioSeconds + 1) % 248;
            const percent = `${this.state.radioSeconds / 2.48}%`;
            const time = formatTime(this.state.radioSeconds);
            [["HomeMediaProgress","HomeMediaTime"],["RadioProgress","RadioElapsed"]].forEach(([barId,timeId])=>{
                const bar=document.getElementById(barId), label=document.getElementById(timeId);
                if(bar) bar.style.width=percent;
                if(label) label.textContent=time;
            });
        }
    }

    refreshTelemetry()
    {
        if (!this.vehicle) return;
        const reading = this.vehicle.simulator.reading;
        const metric = this.state.units === "metric";
        const speed = Math.round(reading.speedKph * (metric ? 1 : 0.621371));
        const range = Math.round(reading.estimatedRangeKm * (metric ? 1 : 0.621371));
        const set = (id,text)=>{ const el=document.getElementById(id); if(el) el.textContent=text; };
        set("DriveSpeed",speed);
        set("DriveSpeedUnit",metric?"KM/H":"MPH");
        set("DriveGear",reading.activeGear);
        set("DriveRpm",Math.round(reading.engineRpm).toLocaleString());
        set("DrivePower",`${Math.round(reading.enginePowerKw)} kW`);
        set("DriveBoost",`${reading.turboBoostBar.toFixed(2)} bar`);
        set("DriveLongG",`${reading.longitudinalG.toFixed(2)} g`);
        set("DriveRange",`${range} ${metric?"km":"mi"}`);
        set("HomeRange",`${range} ${metric?"km":"mi"}`);
        ["FL","FR","RL","RR"].forEach((corner,index)=>{
            const tire=reading.corners[index];
            set(`Tyre${corner}`,`${Math.round(tire.tyreSurfaceCelsius)}°`);
            set(`Pressure${corner}`,`${tire.pressureBar.toFixed(2)} bar`);
        });
    }

    toggleSetting(key)
    {
        this.state.settings[key] = !this.state.settings[key];
        this.applyVehicleSettings();
        this.saveState();
        this.render();
        this.showToast(`${key.replace(/([A-Z])/g," $1")} ${this.state.settings[key]?"enabled":"disabled"}`);
    }

    changeTemperature(zone, delta)
    {
        const key = zone === "driver" ? "driverTemperature" : "passengerTemperature";
        this.state[key] = Math.max(16, Math.min(28, this.state[key] + delta));
        this.applyVehicleSettings();
        this.saveState();
        this.render();
    }

    cycleSeatHeat(zone)
    {
        const key = zone === "driver" ? "driverSeatHeat" : "passengerSeatHeat";
        this.state[key] = (this.state[key] + 1) % 4;
        this.applyVehicleSettings();
        this.saveState();
        this.render();
    }

    sendMessage(value)
    {
        const text = value.trim();
        if (!text) return;
        const contact = this.state.activeContact;
        this.state.messages[contact] ||= [];
        this.state.messages[contact].push({ mine: true, text, time: "Now" });
        this.saveState();
        this.render();
        this.showToast("Saved in the local conversation");
    }

    installApplication(id)
    {
        const app = StoreCatalog.find(item=>item.id===id);
        if (!app) return;
        this.state.installed[id] = true;
        this.saveState();
        this.render();
        this.showToast(`${app.name} installed on this vehicle`);
    }

    toggleBookmark(id)
    {
        const saved = this.state.savedArticles.includes(id);
        this.state.savedArticles = saved ? this.state.savedArticles.filter(item=>item!==id) : [...this.state.savedArticles,id];
        this.saveState();
        this.render();
        this.showToast(saved ? "Removed from saved stories" : "Story saved for later");
    }

    openArticle(id)
    {
        const article = MagazineArticles.find(item=>item.id===id) || MagazineArticles[0];
        this.modalLayer.innerHTML = `<article class="reader-modal"><button class="icon-button reader-close" data-action="close-modal"><i class="fa-solid fa-xmark"></i></button><img src="${article.image}" alt="${article.tag} article cover"><div class="reader-body"><span class="tag">${article.tag} · ${article.minutes} min read</span><h1>${article.title}</h1>${article.body.map(paragraph=>`<p>${paragraph}</p>`).join("")}<button class="button-secondary" data-action="bookmark" data-article="${article.id}"><i class="fa-solid fa-bookmark"></i>${this.state.savedArticles.includes(article.id)?"Saved":"Save for later"}</button></div></article>`;
        this.modalLayer.classList.add("open");
        this.modalLayer.setAttribute("aria-hidden","false");
    }

    showSavedArticles()
    {
        const articles = MagazineArticles.filter(article=>this.state.savedArticles.includes(article.id));
        this.modalLayer.innerHTML = `<div class="card" style="width:min(600px,90vw);padding:28px"><div class="panel-heading"><div><span class="eyebrow">FRONTIER JOURNAL</span><h2>Saved for later</h2></div><button class="icon-button" data-action="close-modal"><i class="fa-solid fa-xmark"></i></button></div>${articles.length?articles.map(article=>`<button class="place-row" data-action="article" data-article="${article.id}"><i class="fa-solid fa-newspaper"></i><span><b>${article.title}</b><small>${article.minutes} min read</small></span><i class="fa-solid fa-chevron-right"></i></button>`).join(""):`<p class="text-muted">No saved stories yet. Tap the bookmark on any article to keep it here.</p>`}</div>`;
        this.modalLayer.classList.add("open");
        this.modalLayer.setAttribute("aria-hidden","false");
    }

    confirmReset()
    {
        this.modalLayer.innerHTML = `<div class="card" style="width:min(430px,90vw);padding:28px"><span class="eyebrow">LOCAL DATA</span><h2 style="margin-bottom:12px">Reset this vehicle demo?</h2><p class="text-muted" style="line-height:1.6;font-size:11px">This clears your profile, configuration, messages, bookmarks, installed apps, settings, and game best score on this device.</p><div style="display:flex;gap:10px;margin-top:24px;justify-content:flex-end"><button class="button-secondary" data-action="close-modal">Cancel</button><button class="button-primary danger" data-action="confirm-reset">Reset data</button></div></div>`;
        this.modalLayer.classList.add("open");
        this.modalLayer.setAttribute("aria-hidden","false");
    }

    closeModal()
    {
        this.modalLayer.classList.remove("open");
        this.modalLayer.setAttribute("aria-hidden","true");
        this.modalLayer.innerHTML = "";
    }

    showToast(message)
    {
        const toast = document.getElementById("HmiToast");
        toast.querySelector("span").textContent = message;
        toast.classList.add("show");
        clearTimeout(this.toastTimer);
        this.toastTimer = setTimeout(()=>toast.classList.remove("show"),2600);
    }
}

window.addEventListener("DOMContentLoaded", () => new AndroidHmiController());
