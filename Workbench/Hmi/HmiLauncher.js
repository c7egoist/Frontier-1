/*============================================================================================================================================
                                                 HMILAUNCHER.JS
============================================================================================================================================*/
// 🧩 Android-style launcher shell: starfield wallpaper, clock widgets, squircle app grid + dock, search,
//    app open/close lifecycle (one live app at a time; recents reopen instantly), back/home/recents navigation,
//    status bar, toasts, confirmation dialogues and live application of Settings (brightness, wallpaper, accent).

import { Hmi, settings, profile, telemetry } from "./HmiKernel.js";

import "./HmiApps/VehicleApp.js";
import "./HmiApps/PerceptionApp.js";
import "./HmiApps/ConfiguratorApp.js";
import "./HmiApps/RadioApp.js";
import "./HmiApps/ChatApp.js";
import "./HmiApps/FeedApp.js";
import "./HmiApps/GameCentreApp.js";
import "./HmiApps/AppMarketApp.js";
import "./HmiApps/ProfileApp.js";
import "./HmiApps/SettingsApp.js";
import "./HmiApps/NavApp.js";
import "./HmiApps/TyreLogApp.js";

const DockOrder = ["vehicle", "radio", "chat", "games", "settings"];
const AccentPalettes = Object.freeze({
    orange: { accent: "#ff7a1a", soft: "rgba(255, 122, 26, 0.16)" },
    blue:   { accent: "#2f9bff", soft: "rgba(47, 155, 255, 0.16)" },
    green:  { accent: "#3dd68c", soft: "rgba(61, 214, 140, 0.16)" },
});

function byId(id) { return document.getElementById(id); }

function renderStarfield(canvas)
{
    const ratio = Math.min(window.devicePixelRatio || 1, 2);
    const width = window.innerWidth, height = window.innerHeight;
    canvas.width = Math.floor(width * ratio);
    canvas.height = Math.floor(height * ratio);
    const ctx = canvas.getContext("2d");
    ctx.scale(ratio, ratio);
    ctx.fillStyle = "#000";
    ctx.fillRect(0, 0, width, height);
    let seed = 20261202;
    const random = () => { seed = (seed * 1664525 + 1013904223) % 4294967296; return seed / 4294967296; };
    for (let i = 0; i < 320; i++)
    {
        const x = random() * width, y = random() * height;
        const r = random() < 0.08 ? 1.3 + random() * 0.9 : 0.35 + random() * 0.75;
        const a = 0.18 + random() * 0.65;
        ctx.beginPath();
        ctx.fillStyle = `rgba(${random() < 0.15 ? "200, 220, 255" : "255, 255, 255"}, ${a})`;
        ctx.arc(x, y, r, 0, Math.PI * 2);
        ctx.fill();
        if (r > 1.5)
        {
            const glow = ctx.createRadialGradient(x, y, 0, x, y, r * 5);
            glow.addColorStop(0, `rgba(255,255,255,${a * 0.35})`);
            glow.addColorStop(1, "rgba(255,255,255,0)");
            ctx.fillStyle = glow;
            ctx.fillRect(x - r * 5, y - r * 5, r * 10, r * 10);
        }
    }
    const vignette = ctx.createRadialGradient(width * 0.5, height * 0.5, Math.min(width, height) * 0.2, width * 0.5, height * 0.5, Math.max(width, height) * 0.75);
    vignette.addColorStop(0, "rgba(0,0,0,0)");
    vignette.addColorStop(1, "rgba(0,0,0,0.55)");
    ctx.fillStyle = vignette;
    ctx.fillRect(0, 0, width, height);
}

class HmiLauncher
{
    constructor()
    {
        this.root      = byId("HmiRoot");
        this.home      = byId("HmiHome");
        this.grid      = byId("HomeGrid");
        this.dock      = byId("HomeDock");
        this.host      = byId("HmiAppHost");
        this.recents   = byId("HmiRecents");
        this.backBtn   = byId("HmiBackButton");
        this.dimmer    = byId("HmiDimmer");
        this.toastHost = byId("HmiToasts");
        this.dialogue  = byId("HmiDialogue");
        this.search    = byId("HomeSearch");

        this.current    = null;
        this.instance   = null;
        this.frame      = null;
        this.recentIds  = [];
        this.recentsShown = false;
        this.searchQuery = "";
        this.clockTimer  = 0;
        this.tileAccumulator = 0;
        this.dialogueResolver = null;
    }

    boot()
    {
        Hmi.bindLauncher(this);
        renderStarfield(byId("HmiStarfield"));
        window.addEventListener("resize", () => renderStarfield(byId("HmiStarfield")));

        byId("NavBack").addEventListener("click", () => this.back());
        byId("NavHome").addEventListener("click", () => this.goHome());
        byId("NavRecents").addEventListener("click", () => this.showRecents());
        this.backBtn.addEventListener("click", () => this.back());
        this.recents.addEventListener("click", (e) => { if (e.target === this.recents) this.hideRecents(); });
        this.search.addEventListener("input", () => { this.searchQuery = this.search.value.trim().toLowerCase(); this.renderHome(); });
        byId("HomeMic").addEventListener("click", () =>
        {
            if (!("webkitSpeechRecognition" in window) && !("SpeechRecognition" in window))
            {
                Hmi.toast("Voice search needs a browser with the Web Speech API", "fa-microphone-slash", "warn");
                return;
            }
            Hmi.toast("Listening…", "fa-microphone");
        });
        document.addEventListener("pointerdown", (e) =>
        {
            if (e.target.closest("button, .hmi-app-entry, .hmi-row, .hmi-ctl, .hmi-swatch, .hmi-tile, .hmi-conv, .cfg-option-row, .radio-preset, .gc-tile, .feed-tile, .feed-hero, .store-row, .hmi-recent-tile")) Hmi.click();
        });
        document.addEventListener("keydown", (e) =>
        {
            if (e.key === "Escape") { e.preventDefault(); this.back(); }
            if (e.key === " " && e.target === document.body) e.preventDefault();
        });

        for (const tile of document.querySelectorAll(".hmi-info-tile[data-app]"))
        {
            tile.addEventListener("click", () => this.openApp(tile.dataset.app));
        }

        Hmi.on("settings", () => this.applySettings());
        Hmi.on("apps", () => this.renderHome());
        Hmi.on("profile", () => this.applyProfile());
        Hmi.on("profile", () => this.renderHome());
        telemetry.subscribe((reason) => { if (reason === "tick") this.refreshTiles(); });
        telemetry.subscribe((reason) => { if (reason === "body" || reason === "climate") this.refreshTiles(); });

        this.applySettings();
        this.applyProfile();
        this.renderHome();
        this.refreshClock();
        this.refreshTiles();
        this.clockTimer = setInterval(() => this.refreshClock(), 15000);
        telemetry.startIdleLoop();
    }

    applyProfile()
    {
        byId("StatusVehicleTag").textContent = profile.signedIn ? profile.vehicleName : "Guest session";
    }

    applySettings()
    {
        const brightness = settings.display.brightness;
        this.dimmer.style.opacity = String(Math.max(0, (1 - brightness)) * 0.82);
        this.root.dataset.wallpaper = settings.display.wallpaper;
        const palette = AccentPalettes[settings.display.accent] ?? AccentPalettes.orange;
        this.root.style.setProperty("--accent", palette.accent);
        this.root.style.setProperty("--accent-soft", palette.soft);
        byId("StatusWifi").style.opacity = settings.connectivity.wifi ? "1" : "0.25";
        byId("StatusBluetooth").style.opacity = settings.connectivity.bluetooth ? "1" : "0.25";
        this.refreshBattery();
    }

    refreshBattery()
    {
        const level01 = telemetry.reading.batteryState01;
        const icon = level01 > 0.75 ? "fa-battery-full" : (level01 > 0.4 ? "fa-battery-half" : "fa-battery-quarter");
        byId("StatusBattery").className = `fa-solid ${icon}`;
        byId("StatusBatteryText").textContent = `${Math.round(level01 * 100)} %`;
    }

    refreshClock()
    {
        const now = new Date();
        const clock = Hmi.format.clock(now);
        byId("StatusClock").textContent = clock;
        byId("HomeClock").textContent = clock;
        byId("HomeDate").textContent = now.toLocaleDateString(undefined, { weekday: "long", day: "numeric", month: "long" });
    }

    refreshTiles()
    {
        const r = telemetry.reading;
        byId("HomeRangeReading").innerHTML = `${Math.round(settings.units.distance === "mi" ? r.estimatedRangeKm * 0.621371 : r.estimatedRangeKm)}<small>${settings.units.distance === "mi" ? "mi" : "km"}</small>`;
        byId("HomeRangeSub").textContent = `Fuel ${Math.round(r.fuelLevel01 * 100)} % · ${telemetry.driveMode} mode`;
        byId("HomeCabinReading").innerHTML = `${Hmi.format.temperature(telemetry.cabin.leftCelsius, 0).replace(" °C", "").replace(" °F", "")}<small>${settings.units.temperature === "F" ? "°F" : "°C"}</small>`;
        byId("HomeCabinSub").textContent = `Dual zone · fan ${telemetry.cabin.fanLevel}${telemetry.cabin.podsActive ? " · pods on" : ""}`;
        const locked = telemetry.body.locked;
        byId("HomeSecurityTitle").textContent = locked ? "Vehicle locked" : "Vehicle unlocked";
        byId("HomeSecuritySub").textContent = telemetry.body.headlights ? "Lights on · Garage · Benoni" : "Garage · Benoni";
        const icon = byId("HomeSecurityReading").querySelector("i");
        icon.className = `fa-solid ${locked ? "fa-lock" : "fa-lock-open"}`;
        icon.style.color = locked ? "var(--green)" : "var(--amber)";
        this.refreshBattery();
    }

    renderHome()
    {
        const apps = Hmi.installedApps();
        const query = this.searchQuery;
        const filtered = apps.filter((a) => !query || a.name.toLowerCase().includes(query) || (a.keywords ?? "").includes(query));
        this.grid.innerHTML = "";
        for (const app of filtered)
        {
            if (DockOrder.includes(app.id) && !query) continue;
            this.grid.appendChild(this.renderEntry(app, false));
        }
        if (!filtered.length)
        {
            const empty = document.createElement("div");
            empty.className = "hmi-empty-note";
            empty.textContent = `No apps match “${this.search.value}”`;
            this.grid.appendChild(empty);
        }
        this.dock.innerHTML = "";
        for (const id of DockOrder)
        {
            const app = Hmi.appDefinition(id);
            if (app && Hmi.isInstalled(id)) this.dock.appendChild(this.renderEntry(app, true));
        }
    }

    renderEntry(app, small)
    {
        const entry = document.createElement("button");
        entry.className = `hmi-app-entry${small ? " small" : ""}`;
        entry.style.setProperty("--tint", app.tint);
        entry.innerHTML = `<div class="hmi-squircle"><i class="fa-solid ${app.icon}"></i></div><div class="hmi-app-label">${app.name}</div>`;
        entry.addEventListener("click", () => this.openApp(app.id));
        return entry;
    }

    openApp(id)
    {
        const definition = Hmi.appDefinition(id);
        if (!definition) return false;
        if (this.current === id) { this.hideRecents(); return true; }
        this.hideRecents();
        this.unmountCurrent(false);
        this.current = id;
        this.frame = document.createElement("div");
        this.frame.className = "hmi-app-frame";
        const body = document.createElement("div");
        body.className = "hmi-app-body";
        this.frame.appendChild(body);
        this.host.appendChild(this.frame);
        try
        {
            this.instance = definition.mount(body, this) ?? {};
        }
        catch (error)
        {
            console.error(`[HMI] ${id} failed to mount`, error);
            body.innerHTML = `<div style="padding:40px;color:#f06a6a;font-family:monospace;font-size:13px;white-space:pre-wrap">${id} failed to start:\n${String(error?.stack ?? error)}</div>`;
            this.instance = {};
        }
        this.recentIds = [id, ...this.recentIds.filter((r) => r !== id)].slice(0, 8);
        this.home.classList.add("hidden");
        this.backBtn.classList.add("visible");
        byId("NavHome").classList.remove("active");
        return true;
    }

    unmountCurrent(keepInRecents)
    {
        if (!this.current) return;
        try { this.instance?.onPause?.(); } catch (e) { console.warn(e); }
        try { this.instance?.unmount?.(); } catch (e) { console.warn(e); }
        this.frame?.remove();
        this.frame = null;
        this.instance = null;
        if (!keepInRecents) this.current = null;
        else this.current = null;
    }

    closeApp(id)
    {
        if (this.current === id) this.goHome();
    }

    goHome()
    {
        this.hideRecents();
        this.unmountCurrent(true);
        this.home.classList.remove("hidden");
        this.backBtn.classList.remove("visible");
        byId("NavHome").classList.add("active");
        this.renderHome();
    }

    back()
    {
        if (this.recentsShown) { this.hideRecents(); return; }
        if (this.dialogue.classList.contains("visible")) { this.resolveDialogue(false); return; }
        if (!this.current) return;
        let handled = false;
        try { handled = this.instance?.onBack?.() === true; } catch (e) { console.warn(e); }
        if (!handled) this.goHome();
    }

    showRecents()
    {
        if (this.recentsShown) { this.hideRecents(); return; }
        this.recentsShown = true;
        this.recents.innerHTML = "";
        if (!this.recentIds.length)
        {
            const empty = document.createElement("div");
            empty.className = "hmi-recent-empty";
            empty.textContent = "No recent apps yet";
            this.recents.appendChild(empty);
        }
        for (const id of this.recentIds)
        {
            const app = Hmi.appDefinition(id);
            if (!app || !Hmi.isInstalled(id)) continue;
            const tile = document.createElement("div");
            tile.className = "hmi-recent-tile";
            tile.style.setProperty("--tint", app.tint);
            tile.innerHTML = `<div class="hmi-recent-glow"></div><div class="hmi-recent-name"><i class="fa-solid ${app.icon}"></i>${app.name}</div><div class="hmi-recent-sub">${app.summary ?? ""}</div>`;
            tile.addEventListener("click", () => this.openApp(id));
            this.recents.appendChild(tile);
        }
        this.recents.classList.add("visible");
        byId("NavRecents").classList.add("active");
    }

    hideRecents()
    {
        this.recentsShown = false;
        this.recents.classList.remove("visible");
        byId("NavRecents").classList.remove("active");
    }

    currentAppId() { return this.current; }

    toast(text, icon = "fa-circle-info", tone = "neutral")
    {
        const el = document.createElement("div");
        el.className = `hmi-toast ${tone}`;
        el.innerHTML = `<i class="fa-solid ${icon}"></i><span>${text}</span>`;
        this.toastHost.appendChild(el);
        setTimeout(() => { el.classList.add("leaving"); setTimeout(() => el.remove(), 320); }, 2600);
    }

    confirm(options)
    {
        return new Promise((resolve) =>
        {
            byId("DialogTitle").textContent = options.title ?? "Confirm";
            byId("DialogBody").textContent = options.body ?? "";
            const confirmBtn = byId("DialogConfirm");
            confirmBtn.textContent = options.confirmLabel ?? "Confirm";
            confirmBtn.className = `hmi-btn ${options.danger ? "danger" : "primary"}`;
            byId("DialogCancel").textContent = options.cancelLabel ?? "Cancel";
            this.dialogueResolver = resolve;
            this.dialogue.classList.add("visible");
            confirmBtn.onclick = () => this.resolveDialogue(true);
            byId("DialogCancel").onclick = () => this.resolveDialogue(false);
        });
    }

    resolveDialogue(result)
    {
        this.dialogue.classList.remove("visible");
        const resolver = this.dialogueResolver;
        this.dialogueResolver = null;
        resolver?.(result);
    }
}

const launcher = new HmiLauncher();
launcher.boot();
export { launcher };
